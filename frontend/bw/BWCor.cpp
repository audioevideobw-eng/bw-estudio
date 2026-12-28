/******************************************************************************
    BW Estúdio ao vivo: a cor profissional (ver BWCor.hpp).
******************************************************************************/
#include "BWCor.hpp"
#include "BWCenaPainel.hpp"

#include <qt-wrappers.hpp>
#include <graphics/vec4.h>
#include <util/base.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QTimer>
#include <QtMath>
#include <qfloat16.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>

const char *const BWCor::kTipoDoFiltro = "bw_cor_pro";

namespace {

const int kLado = 33; /* a tabela de cores: 33 em cada direção */

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

double Preso(double v, double a = 0.0, double b = 1.0)
{
	return std::clamp(v, a, b);
}

double Luz(const double c[3])
{
	return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
}

/* ---- o arquivo .cube ---- */
struct Lut {
	int lado = 0;
	bool tresD = true;
	double de[3] = {0, 0, 0}, ate[3] = {1, 1, 1};
	std::vector<float> valores; /* r, g, b em sequência; o vermelho anda mais depressa */

	void Ler(const double entra[3], double sai[3]) const
	{
		double p[3];
		for (int k = 0; k < 3; k++) {
			p[k] = Preso((entra[k] - de[k]) / std::max(1e-6, ate[k] - de[k])) * (lado - 1);
		}
		if (!tresD) {
			for (int k = 0; k < 3; k++) {
				const int i = std::min(int(p[k]), lado - 2);
				const double f = p[k] - i;
				sai[k] = valores[size_t(i * 3 + k)] * (1 - f) + valores[size_t((i + 1) * 3 + k)] * f;
			}
			return;
		}
		int i[3];
		double f[3];
		for (int k = 0; k < 3; k++) {
			i[k] = std::min(int(p[k]), lado - 2);
			f[k] = p[k] - i[k];
		}
		sai[0] = sai[1] = sai[2] = 0;
		for (int c = 0; c < 8; c++) {
			const int r = i[0] + (c & 1), g = i[1] + ((c >> 1) & 1), b = i[2] + (c >> 2);
			const double peso = ((c & 1) ? f[0] : 1 - f[0]) * (((c >> 1) & 1) ? f[1] : 1 - f[1]) * ((c >> 2) ? f[2] : 1 - f[2]);
			const size_t onde = (size_t(b) * lado * lado + size_t(g) * lado + r) * 3;
			for (int k = 0; k < 3; k++) {
				sai[k] += peso * valores[onde + size_t(k)];
			}
		}
	}
};

std::shared_ptr<Lut> AbrirLut(const QString &arquivo, QString *erro)
{
	const auto recusar = [erro](const char *porque) {
		if (erro) {
			*erro = T(porque);
		}
		return std::shared_ptr<Lut>();
	};
	QFile f(arquivo);
	if (!f.open(QIODevice::ReadOnly)) {
		return recusar("Não consegui abrir o arquivo da LUT.");
	}
	if (f.size() > 40 * 1024 * 1024) {
		return recusar("Arquivo grande demais para uma LUT.");
	}
	auto lut = std::make_shared<Lut>();
	while (!f.atEnd()) {
		const QByteArray linha = f.readLine().simplified();
		if (linha.isEmpty() || linha.startsWith('#') || linha.startsWith("TITLE")) {
			continue;
		}
		const QList<QByteArray> p = linha.split(' ');
		if (p[0] == "LUT_3D_SIZE" || p[0] == "LUT_1D_SIZE") {
			lut->tresD = p[0] == "LUT_3D_SIZE";
			lut->lado = p.size() > 1 ? p[1].toInt() : 0;
			if (lut->lado < 2 || lut->lado > (lut->tresD ? 129 : 65536)) {
				return recusar("Tamanho de LUT não aceito.");
			}
		} else if ((p[0] == "DOMAIN_MIN" || p[0] == "DOMAIN_MAX") && p.size() >= 4) {
			for (int k = 0; k < 3; k++) {
				(p[0] == "DOMAIN_MIN" ? lut->de : lut->ate)[k] = p[k + 1].toDouble();
			}
		} else if (p.size() >= 3) {
			bool a = false, b = false, c = false;
			const float r = p[0].toFloat(&a), g = p[1].toFloat(&b), z = p[2].toFloat(&c);
			if (a && b && c && std::isfinite(r) && std::isfinite(g) && std::isfinite(z)) {
				lut->valores.insert(lut->valores.end(), {r, g, z});
			}
		}
	}
	const size_t queria = !lut->lado ? 0 : (lut->tresD ? size_t(lut->lado) * lut->lado * lut->lado : size_t(lut->lado)) * 3;
	if (!queria || lut->valores.size() != queria) {
		return recusar("Este arquivo não é uma LUT .cube inteira.");
	}
	return lut;
}

/* a mesma LUT costuma servir a várias câmeras: lida uma vez */
std::shared_ptr<Lut> LutDe(const QString &arquivo)
{
	static std::mutex trava;
	static std::map<QString, std::weak_ptr<Lut>> abertas;
	if (arquivo.isEmpty()) {
		return nullptr;
	}
	std::lock_guard<std::mutex> guarda(trava);
	std::shared_ptr<Lut> lut = abertas[arquivo].lock();
	if (!lut) {
		QString erro;
		lut = AbrirLut(arquivo, &erro);
		if (!lut) {
			blog(LOG_WARNING, "[BW cor] LUT nao aberta: %s", QT_TO_UTF8(erro));
		}
		abertas[arquivo] = lut;
	}
	return lut;
}

/* inclinações da curva de Fritsch e Carlson: passa pelos pontos e nunca volta para trás */
struct CurvaPronta {
	std::vector<double> x, y, m;
	bool reta = true;

	explicit CurvaPronta(QVector<QPointF> p)
	{
		if (p.isEmpty()) {
			return;
		}
		std::sort(p.begin(), p.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
		if (p.first().x() > 0) {
			p.prepend(QPointF(0, p.size() > 1 ? p.first().y() : 0));
		}
		if (p.last().x() < 1) {
			p.append(QPointF(1, p.size() > 2 ? p.last().y() : 1));
		}
		reta = false;
		for (const QPointF &q : p) {
			if (x.empty() || q.x() - x.back() > 1e-4) {
				x.push_back(q.x());
				y.push_back(q.y());
			}
		}
		const size_t quantos = x.size();
		std::vector<double> d(quantos > 1 ? quantos - 1 : 0);
		m.assign(quantos, 0);
		for (size_t i = 0; i + 1 < quantos; i++) {
			d[i] = (y[i + 1] - y[i]) / (x[i + 1] - x[i]);
		}
		for (size_t i = 0; i < quantos && !d.empty(); i++) {
			m[i] = i == 0 ? d[0] : (i + 1 == quantos ? d.back() : (d[i - 1] * d[i] <= 0 ? 0 : (d[i - 1] + d[i]) / 2));
		}
		for (size_t i = 0; i < d.size(); i++) {
			if (std::fabs(d[i]) < 1e-9) {
				m[i] = m[i + 1] = 0;
				continue;
			}
			const double a = m[i] / d[i], b = m[i + 1] / d[i], s = a * a + b * b;
			if (s > 9) {
				const double t = 3 / std::sqrt(s);
				m[i] = t * a * d[i];
				m[i + 1] = t * b * d[i];
			}
		}
	}

	double Em(double v) const
	{
		v = Preso(v);
		if (reta || x.size() < 2) {
			return v;
		}
		size_t i = 0;
		while (i + 2 < x.size() && v > x[i + 1]) {
			i++;
		}
		const double h = x[i + 1] - x[i], t = Preso((v - x[i]) / h), t2 = t * t, t3 = t2 * t;
		return Preso((2 * t3 - 3 * t2 + 1) * y[i] + (t3 - 2 * t2 + t) * h * m[i] + (3 * t2 - 2 * t3) * y[i + 1] + (t3 - t2) * h * m[i + 1]);
	}
};

/* a conta, com tudo o que dá para deixar pronto antes do primeiro ponto */
class Receita {
public:
	explicit Receita(const BWCorPro &c)
		: cor(c),
		  todas(c.curvas[0]),
		  canais{CurvaPronta(c.curvas[1]), CurvaPronta(c.curvas[2]), CurvaPronta(c.curvas[3])},
		  lut(c.n[BWCorPro::LutForca] > 0 ? LutDe(c.lut) : nullptr)
	{
		const double t = c.n[BWCorPro::Temperatura] / 100.0, m = c.n[BWCorPro::Matiz] / 100.0;
		ganho[0] = 1 + 0.3 * t;
		ganho[1] = 1 - 0.2 * m;
		ganho[2] = 1 - 0.3 * t;
		luz = std::pow(2.0, c.n[BWCorPro::Exposicao] / 100.0 / 2.2);
		preto = -c.n[BWCorPro::Pretos] / 100.0 * 0.15;
		branco = 1 - c.n[BWCorPro::Brancos] / 100.0 * 0.15;
		sombra = std::pow(2.0, -c.n[BWCorPro::Sombras] / 100.0);
		realce = std::pow(2.0, c.n[BWCorPro::Realces] / 100.0);
		for (int i = 0; i < 3; i++) {
			const BWCorPro::Roda &r = c.rodas[size_t(i)];
			const double forca = std::min(1.0, std::hypot(r.x, r.y) / 100.0), angulo = std::atan2(-r.y, r.x);
			double rgb[3] = {0, 0, 0};
			if (forca > 0) {
				const QColor q = QColor::fromHsvF(float(std::fmod(angulo / (2 * M_PI) + 1.0, 1.0)), 1.0f, 1.0f);
				rgb[0] = q.redF();
				rgb[1] = q.greenF();
				rgb[2] = q.blueF();
			}
			const double media = Luz(rgb);
			for (int k = 0; k < 3; k++) {
				rodas[i][k] = (rgb[k] - media) * forca * 0.3 + r.nivel / 100.0 * 0.3;
			}
		}
	}

	void Fazer(const double entra[3], double c[3]) const
	{
		for (int k = 0; k < 3; k++) {
			c[k] = Preso(entra[k]) * ganho[k] * luz;
			c[k] = (c[k] - preto) / std::max(0.05, branco - preto);
		}
		/* sombras e realces mexem na luz e guardam a cor */
		const double era = Luz(c);
		if (era > 1e-4 && (sombra != 1 || realce != 1)) {
			double l = Preso(era);
			const auto rampa = [](double v) {
				v = Preso(v);
				return v * v * (3 - 2 * v);
			};
			const double baixa = rampa(l / 0.65), escura = std::pow(l, sombra);
			l = escura + (l - escura) * baixa;
			const double alta = rampa((1 - l) / 0.65), clara = 1 - std::pow(1 - l, realce);
			l = clara + (l - clara) * alta;
			l += era - Preso(era);
			const double razao = std::min(4.0, l / era), soma = l - era;
			for (int k = 0; k < 3; k++) {
				c[k] = 0.65 * c[k] * razao + 0.35 * (c[k] + soma);
			}
		}
		for (int k = 0; k < 3; k++) {
			double v = Preso(c[k]);
			v = v + rodas[0][k] * (1 - v) * (1 - v);                      /* sombras: levantam o preto */
			v = std::pow(Preso(v), std::pow(2.0, -rodas[1][k] * 2.5));    /* meios: a curva no meio */
			v = v * (1 + rodas[2][k]);                                     /* realces: o branco */
			c[k] = canais[k].Em(todas.Em(v));
		}
		const double vibra = cor.n[BWCorPro::Vibracao] / 100.0;
		if (vibra != 0) {
			/* mais em quem tem pouca cor, menos em quem já tem muita: a pele não estoura */
			const double maior = std::max({c[0], c[1], c[2]}), menor = std::min({c[0], c[1], c[2]});
			const double tem = maior > 0 ? (maior - menor) / maior : 0, l = Luz(c);
			const double k = 1 + vibra * (vibra > 0 ? (1 - tem) : 1) * 0.9;
			for (int i = 0; i < 3; i++) {
				c[i] = l + (c[i] - l) * k;
			}
		}
		if (lut) {
			double d[3], p[3] = {Preso(c[0]), Preso(c[1]), Preso(c[2])};
			lut->Ler(p, d);
			const double f = cor.n[BWCorPro::LutForca] / 100.0;
			for (int k = 0; k < 3; k++) {
				c[k] = c[k] + (d[k] - c[k]) * f;
			}
		}
		for (int k = 0; k < 3; k++) {
			c[k] = Preso(c[k]);
		}
	}

private:
	const BWCorPro &cor;
	CurvaPronta todas;
	CurvaPronta canais[3];
	std::shared_ptr<Lut> lut;
	double ganho[3], luz, preto, branco, sombra, realce, rodas[3][3];
};

/* ---- o filtro ---- */
const char *const kEfeito = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture3d tabela;
uniform float2 ponto;
uniform float nitidez;
uniform float ruido;
uniform float vinheta;
uniform float proporcao;
uniform float4 em_volta;

sampler_state lisa {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
	AddressW = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut v)
{
	VertInOut o;
	o.pos = mul(float4(v.pos.xyz, 1.0), ViewProj);
	o.uv = v.uv;
	return o;
}

float4 Acabar(float4 c, float2 uv)
{
	float a = c.a;
	float3 rgb = a > 0.0001 ? clamp(c.rgb / a, 0.0, 1.0) : float3(0.0, 0.0, 0.0);
	rgb = tabela.Sample(lisa, rgb * (32.0 / 33.0) + 0.5 / 33.0).rgb;
	if (vinheta > 0.0) {
		float2 p = (uv - float2(0.5, 0.5)) * float2(proporcao, 1.0) / length(float2(proporcao, 1.0)) * 2.0;
		rgb = rgb * (1.0 - vinheta * smoothstep(0.35, 1.05, length(p)));
	}
	return float4(rgb * a, a) + em_volta * (1.0 - a);
}

float4 PSCor(VertInOut v) : TARGET
{
	return Acabar(image.Sample(lisa, v.uv), v.uv);
}

/* nitidez e ruído olham os oito vizinhos */
float4 PSDetalhe(VertInOut v) : TARGET
{
	float4 c = image.Sample(lisa, v.uv);
	float4 soma = c;
	float pesos = 1.0;
	float4 media = float4(0.0, 0.0, 0.0, 0.0);
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			if (x != 0 || y != 0) {
				float4 o = image.Sample(lisa, v.uv + float2(x, y) * ponto);
				media += o;
				float3 d = o.rgb - c.rgb;
				/* só junta com vizinho parecido: a beirada das coisas fica */
				float p = ruido > 0.0 ? exp(-dot(d, d) / (0.0004 + ruido * ruido * 0.02)) : 0.0;
				soma += o * p;
				pesos += p;
			}
		}
	}
	float4 limpa = soma / pesos;
	float3 fina = limpa.rgb + (c.rgb - media.rgb / 8.0) * nitidez;
	return Acabar(float4(clamp(fina, 0.0, max(c.a, 0.0)), c.a), v.uv);
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSCor(v);
	}
}

technique Detalhe
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSDetalhe(v);
	}
}
)";

struct Filtro {
	obs_source_t *fonte = nullptr;
	gs_effect_t *efeito = nullptr;
	gs_texture_t *tabela = nullptr;
	std::mutex trava;
	QByteArray nova; /* tabela pronta para subir */
	float nitidez = 0, ruido = 0, vinheta = 0;
	struct vec4 emVolta = {};
	QByteArray assinatura;
};

const char *FiltroNome(void *)
{
	return "BW cor profissional";
}

void FiltroAcertar(void *dados, obs_data_t *ajustes)
{
	Filtro *f = static_cast<Filtro *>(dados);
	const BWCorPro cor = BWCorPro::DosDados(ajustes);
	/* a tabela só é refeita quando muda alguma coisa que entra nela */
	BWCorPro soTabela = cor;
	soTabela.n[BWCorPro::Nitidez] = soTabela.n[BWCorPro::Ruido] = soTabela.n[BWCorPro::Vinheta] = 0;
	soTabela.emVolta = -1;
	OBSDataAutoRelease d = soTabela.Dados();
	const QByteArray assinatura(obs_data_get_json(d));
	QByteArray tabela;
	if (assinatura != f->assinatura) {
		f->assinatura = assinatura;
		tabela.resize(kLado * kLado * kLado * 4 * 2);
		qfloat16 *p = reinterpret_cast<qfloat16 *>(tabela.data());
		const Receita receita(cor);
		for (int b = 0; b < kLado; b++) {
			for (int g = 0; g < kLado; g++) {
				for (int r = 0; r < kLado; r++) {
					const double entra[3] = {r / double(kLado - 1), g / double(kLado - 1), b / double(kLado - 1)};
					double sai[3];
					receita.Fazer(entra, sai);
					*p++ = qfloat16(float(sai[0]));
					*p++ = qfloat16(float(sai[1]));
					*p++ = qfloat16(float(sai[2]));
					*p++ = qfloat16(1.0f);
				}
			}
		}
	}
	std::lock_guard<std::mutex> guarda(f->trava);
	if (!tabela.isEmpty()) {
		f->nova = tabela;
	}
	f->nitidez = float(cor.n[BWCorPro::Nitidez]) / 100.0f * 1.5f;
	f->ruido = float(cor.n[BWCorPro::Ruido]) / 100.0f;
	f->vinheta = float(cor.n[BWCorPro::Vinheta]) / 100.0f * 0.9f;
	if (cor.emVolta < 0) {
		vec4_zero(&f->emVolta);
	} else {
		vec4_set(&f->emVolta, float((cor.emVolta >> 16) & 0xFF) / 255.0f, float((cor.emVolta >> 8) & 0xFF) / 255.0f,
			 float(cor.emVolta & 0xFF) / 255.0f, 1.0f);
	}
}

void *FiltroCriar(obs_data_t *ajustes, obs_source_t *fonte)
{
	Filtro *f = new Filtro();
	f->fonte = fonte;
	char *erro = nullptr;
	obs_enter_graphics();
	f->efeito = gs_effect_create(kEfeito, "bw-cor.effect", &erro);
	obs_leave_graphics();
	if (!f->efeito) {
		blog(LOG_ERROR, "[BW cor] o desenho da cor nao pode ser montado: %s", erro ? erro : "sem motivo");
	}
	bfree(erro);
	FiltroAcertar(f, ajustes);
	return f;
}

void FiltroDestruir(void *dados)
{
	Filtro *f = static_cast<Filtro *>(dados);
	obs_enter_graphics();
	gs_effect_destroy(f->efeito);
	gs_voltexture_destroy(f->tabela);
	obs_leave_graphics();
	delete f;
}

void FiltroDesenhar(void *dados, gs_effect_t *)
{
	Filtro *f = static_cast<Filtro *>(dados);
	QByteArray nova;
	float nitidez, ruido, vinheta;
	struct vec4 emVolta;
	{
		std::lock_guard<std::mutex> guarda(f->trava);
		nova.swap(f->nova);
		nitidez = f->nitidez;
		ruido = f->ruido;
		vinheta = f->vinheta;
		emVolta = f->emVolta;
	}
	if (!nova.isEmpty()) {
		gs_voltexture_destroy(f->tabela);
		const uint8_t *linhas = reinterpret_cast<const uint8_t *>(nova.constData());
		f->tabela = gs_voltexture_create(kLado, kLado, kLado, GS_RGBA16F, 1, &linhas, 0);
	}
	obs_source_t *alvo = obs_filter_get_target(f->fonte);
	const float l = alvo ? float(obs_source_get_base_width(alvo)) : 0.0f, a = alvo ? float(obs_source_get_base_height(alvo)) : 0.0f;
	if (!f->efeito || !f->tabela || l < 1.0f || a < 1.0f) {
		obs_source_skip_video_filter(f->fonte);
		return;
	}
	if (!obs_source_process_filter_begin(f->fonte, GS_RGBA, OBS_NO_DIRECT_RENDERING)) {
		return;
	}
	const auto por = [f](const char *nome, float v) { gs_effect_set_float(gs_effect_get_param_by_name(f->efeito, nome), v); };
	struct vec2 ponto;
	vec2_set(&ponto, 1.0f / l, 1.0f / a);
	gs_effect_set_vec2(gs_effect_get_param_by_name(f->efeito, "ponto"), &ponto);
	gs_effect_set_texture(gs_effect_get_param_by_name(f->efeito, "tabela"), f->tabela);
	por("nitidez", nitidez);
	por("ruido", ruido);
	por("vinheta", vinheta);
	por("proporcao", l / a);
	gs_effect_set_vec4(gs_effect_get_param_by_name(f->efeito, "em_volta"), &emVolta);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_tech_end(f->fonte, f->efeito, 0, 0, nitidez > 0 || ruido > 0 ? "Detalhe" : "Draw");
	gs_blend_state_pop();
}

QString ArquivoDosLooks()
{
	return BWCenaPainel::Pasta() + "/modelos/looks.json";
}

QJsonArray LerLooks()
{
	QFile f(ArquivoDosLooks());
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
}

bool GravarLooks(const QJsonArray &todos)
{
	QSaveFile f(ArquivoDosLooks());
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(todos).toJson()) > 0 && f.commit();
}

const char *const kNomes[BWCorPro::TotalDeNumeros] = {"exposicao", "realces", "sombras",   "brancos", "pretos", "temperatura",
						      "matiz",     "vibracao", "lut_forca", "nitidez", "ruido",  "vinheta"};
} // namespace

/* ------------------------------------------------------------------------- */

bool BWCorPro::Neutro() const
{
	BWCorPro o = *this;
	const BWCorPro zero;
	if (o.lut.isEmpty() || o.n[LutForca] == 0) {
		o.lut.clear();
		o.n[LutForca] = zero.n[LutForca];
	}
	return o == zero;
}

OBSDataAutoRelease BWCorPro::Dados() const
{
	OBSDataAutoRelease d = obs_data_create();
	for (int i = 0; i < TotalDeNumeros; i++) {
		obs_data_set_int(d, kNomes[i], n[size_t(i)]);
	}
	for (int i = 0; i < 3; i++) {
		const QByteArray base = "roda" + QByteArray::number(i);
		obs_data_set_int(d, (base + "_x").constData(), rodas[size_t(i)].x);
		obs_data_set_int(d, (base + "_y").constData(), rodas[size_t(i)].y);
		obs_data_set_int(d, (base + "_nivel").constData(), rodas[size_t(i)].nivel);
	}
	for (int i = 0; i < 4; i++) {
		QStringList pontos;
		for (const QPointF &p : curvas[size_t(i)]) {
			pontos << QString("%1:%2").arg(p.x(), 0, 'f', 4).arg(p.y(), 0, 'f', 4);
		}
		obs_data_set_string(d, ("curva" + QByteArray::number(i)).constData(), pontos.join(' ').toLatin1().constData());
	}
	obs_data_set_string(d, "lut", QT_TO_UTF8(lut));
	obs_data_set_int(d, "em_volta", emVolta);
	return d;
}

BWCorPro BWCorPro::DosDados(obs_data_t *d)
{
	BWCorPro c;
	if (!d) {
		return c;
	}
	for (int i = 0; i < TotalDeNumeros; i++) {
		if (obs_data_has_user_value(d, kNomes[i])) {
			const int menor = i == Exposicao ? -300 : (i >= LutForca ? 0 : -100), maior = i == Exposicao ? 300 : 100;
			c.n[size_t(i)] = std::clamp(int(obs_data_get_int(d, kNomes[i])), menor, maior);
		}
	}
	for (int i = 0; i < 3; i++) {
		const QByteArray base = "roda" + QByteArray::number(i);
		c.rodas[size_t(i)].x = std::clamp(int(obs_data_get_int(d, (base + "_x").constData())), -100, 100);
		c.rodas[size_t(i)].y = std::clamp(int(obs_data_get_int(d, (base + "_y").constData())), -100, 100);
		c.rodas[size_t(i)].nivel = std::clamp(int(obs_data_get_int(d, (base + "_nivel").constData())), -100, 100);
	}
	for (int i = 0; i < 4; i++) {
		const QString texto = QString::fromLatin1(obs_data_get_string(d, ("curva" + QByteArray::number(i)).constData()));
		for (const QString &par : texto.split(' ', Qt::SkipEmptyParts)) {
			const QStringList xy = par.split(':');
			if (xy.size() == 2 && c.curvas[size_t(i)].size() < 16) {
				c.curvas[size_t(i)].append(QPointF(Preso(xy[0].toDouble()), Preso(xy[1].toDouble())));
			}
		}
	}
	c.lut = QT_UTF8(obs_data_get_string(d, "lut"));
	c.emVolta = obs_data_has_user_value(d, "em_volta") ? std::clamp(int(obs_data_get_int(d, "em_volta")), -1, 0xFFFFFF) : -1;
	return c;
}

void BWCor::Registrar()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = kTipoDoFiltro;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED;
	info.get_name = FiltroNome;
	info.create = FiltroCriar;
	info.destroy = FiltroDestruir;
	info.update = FiltroAcertar;
	info.video_render = FiltroDesenhar;
	obs_register_source(&info);
}

double BWCor::Curva(const QVector<QPointF> &pontos, double x)
{
	return CurvaPronta(pontos).Em(x);
}

void BWCor::Conta(const BWCorPro &cor, const double entra[3], double sai[3])
{
	Receita(cor).Fazer(entra, sai);
}

QString BWCor::TrazerLut(const QString &arquivo, QString *erro)
{
	if (!AbrirLut(arquivo, erro)) {
		return QString();
	}
	QFile f(arquivo);
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	const QByteArray dados = f.readAll();
	const QString pasta = BWCenaPainel::Pasta() + "/luts";
	QDir().mkpath(pasta);
	/* o nome do dono continua legível; o começo da impressão digital evita misturar dois arquivos de mesmo nome */
	const QString novo = pasta + "/" + QFileInfo(arquivo).completeBaseName().left(60) + "-" +
			     QString::fromLatin1(QCryptographicHash::hash(dados, QCryptographicHash::Sha256).toHex().left(8)) + ".cube";
	if (!QFile::exists(novo)) {
		QSaveFile s(novo);
		if (!s.open(QIODevice::WriteOnly) || s.write(dados) != dados.size() || !s.commit()) {
			if (erro) {
				*erro = T("Não consegui guardar a LUT na pasta do programa.");
			}
			return QString();
		}
	}
	return novo;
}

void BWCor::Equilibrar(int rgb, int &temperatura, int &matiz)
{
	const double r = std::max(1, (rgb >> 16) & 0xFF) / 255.0, g = std::max(1, (rgb >> 8) & 0xFF) / 255.0, b = std::max(1, rgb & 0xFF) / 255.0;
	/* r (1 + 0,3 t) = b (1 - 0,3 t), e o verde encosta nos dois */
	const double t = Preso((b - r) / (0.3 * (b + r)), -1, 1);
	const double alvo = (r * (1 + 0.3 * t) + b * (1 - 0.3 * t)) / 2;
	const double m = Preso((1 - alvo / g) / 0.2, -1, 1);
	temperatura = int(std::lround(t * 100));
	matiz = int(std::lround(m * 100));
}

std::vector<BWCor::Look> BWCor::Looks()
{
	std::vector<Look> todos;
	const auto novo = [&](const char *nome, auto como) {
		Look l;
		l.nome = T(nome);
		como(l);
		todos.push_back(l);
	};
	novo("Natural vivo", [](Look &l) {
		l.cor.n[BWCorPro::Vibracao] = 30;
		l.contraste = 6;
	});
	novo("Palco (luz dura)", [](Look &l) {
		l.cor.n[BWCorPro::Realces] = -45;
		l.cor.n[BWCorPro::Sombras] = 35;
		l.cor.n[BWCorPro::Vibracao] = 10;
	});
	novo("Quente", [](Look &l) {
		l.cor.n[BWCorPro::Temperatura] = 22;
		l.cor.n[BWCorPro::Vibracao] = 12;
	});
	novo("Frio", [](Look &l) { l.cor.n[BWCorPro::Temperatura] = -22; });
	novo("Cinema", [](Look &l) {
		l.cor.rodas[0] = {-28, 22, 0};
		l.cor.rodas[2] = {30, -14, 0};
		l.cor.curvas[0] = {{0, 0.03}, {0.25, 0.21}, {0.75, 0.79}, {1, 0.98}};
		l.cor.n[BWCorPro::Vinheta] = 18;
	});
	novo("Preto e branco", [](Look &l) {
		l.saturacao = -100;
		l.contraste = 10;
	});
	for (const QJsonValue &v : LerLooks()) {
		const QJsonObject o = v.toObject();
		Look l;
		l.nome = o.value("nome").toString().left(40);
		OBSDataAutoRelease d = obs_data_create_from_json(QJsonDocument(o.value("cor").toObject()).toJson().constData());
		l.cor = BWCorPro::DosDados(d);
		l.brilho = std::clamp(o.value("brilho").toInt(), -100, 100);
		l.contraste = std::clamp(o.value("contraste").toInt(), -100, 100);
		l.saturacao = std::clamp(o.value("saturacao").toInt(), -100, 100);
		l.meu = true;
		if (!l.nome.isEmpty()) {
			todos.push_back(l);
		}
	}
	return todos;
}

void BWCor::ApagarLook(const QString &nome)
{
	QJsonArray ficam;
	for (const QJsonValue &v : LerLooks()) {
		if (v.toObject().value("nome").toString() != nome) {
			ficam.append(v);
		}
	}
	GravarLooks(ficam);
}

bool BWCor::SalvarLook(const Look &look)
{
	QJsonArray ficam;
	for (const QJsonValue &v : LerLooks()) {
		if (v.toObject().value("nome").toString() != look.nome) {
			ficam.append(v);
		}
	}
	OBSDataAutoRelease d = look.cor.Dados();
	QJsonObject o;
	o["nome"] = look.nome;
	o["cor"] = QJsonDocument::fromJson(QByteArray(obs_data_get_json(d))).object();
	o["brilho"] = look.brilho;
	o["contraste"] = look.contraste;
	o["saturacao"] = look.saturacao;
	ficam.append(o);
	return GravarLooks(ficam);
}

/* ------------------------------------------------------------ roda de cor */

BWRodaDeCor::BWRodaDeCor(const QString &nome, QWidget *pai) : QWidget(pai)
{
	setAccessibleName(nome);
	setToolTip(T("Arraste o ponto para dar cor. Dois cliques voltam ao meio. Shift: passo fino."));
	setMinimumSize(84, 84);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::CrossCursor);
}

void BWRodaDeCor::Por(int nx, int ny)
{
	if (x != nx || y != ny) {
		x = nx;
		y = ny;
		update();
	}
}

void BWRodaDeCor::resizeEvent(QResizeEvent *)
{
	const int d = std::min(width(), height()) - 4;
	fundo = QImage(std::max(8, d), std::max(8, d), QImage::Format_ARGB32_Premultiplied);
	fundo.fill(Qt::transparent);
	QPainter p(&fundo);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF r(1, 1, fundo.width() - 2, fundo.height() - 2);
	QConicalGradient cores(r.center(), 0);
	for (int i = 0; i <= 12; i++) {
		cores.setColorAt(i / 12.0, QColor::fromHsvF(float((i % 12) / 12.0), 0.75f, 0.85f));
	}
	p.setPen(Qt::NoPen);
	p.setBrush(cores);
	p.drawEllipse(r);
	QRadialGradient meio(r.center(), r.width() / 2);
	meio.setColorAt(0, QColor(28, 32, 42, 255));
	meio.setColorAt(0.55, QColor(28, 32, 42, 215));
	meio.setColorAt(1, QColor(28, 32, 42, 40));
	p.setBrush(meio);
	p.drawEllipse(r);
}

void BWRodaDeCor::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QPointF c = QRectF(rect()).center();
	p.drawImage(QPointF(c.x() - fundo.width() / 2.0, c.y() - fundo.height() / 2.0), fundo);
	const double r = fundo.width() / 2.0 - 5;
	p.setPen(QPen(QColor(255, 255, 255, 60), 1));
	p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
	p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
	if (hasFocus()) {
		p.setPen(QPen(QColor("#3FD0E0"), 2));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(c, r + 4, r + 4);
	}
	p.setPen(QPen(Qt::black, 3));
	p.setBrush(Qt::NoBrush);
	const QPointF onde(c.x() + x / 100.0 * r, c.y() + y / 100.0 * r);
	p.drawEllipse(onde, 6, 6);
	p.setPen(QPen(x || y ? QColor("#FFB547") : QColor("#F5F1EA"), 2));
	p.drawEllipse(onde, 6, 6);
}

void BWRodaDeCor::Pegar(const QPointF &onde)
{
	const QPointF c = QRectF(rect()).center();
	const double r = fundo.width() / 2.0 - 5;
	double dx = (onde.x() - c.x()) / r, dy = (onde.y() - c.y()) / r;
	const double h = std::hypot(dx, dy);
	if (h > 1) {
		dx /= h;
		dy /= h;
	}
	const int nx = int(std::lround(dx * 100)), ny = int(std::lround(dy * 100));
	if (nx != x || ny != y) {
		Por(nx, ny);
		emit Mudou(x, y);
	}
}

void BWRodaDeCor::mousePressEvent(QMouseEvent *evento)
{
	if (evento->button() == Qt::LeftButton) {
		Pegar(evento->position());
	}
}

void BWRodaDeCor::mouseMoveEvent(QMouseEvent *evento)
{
	if (evento->buttons() & Qt::LeftButton) {
		Pegar(evento->position());
	}
}

void BWRodaDeCor::mouseDoubleClickEvent(QMouseEvent *)
{
	Por(0, 0);
	emit Mudou(0, 0);
}

void BWRodaDeCor::keyPressEvent(QKeyEvent *evento)
{
	const int passo = evento->modifiers() & Qt::ShiftModifier ? 1 : 5;
	int nx = x, ny = y;
	switch (evento->key()) {
	case Qt::Key_Left:
		nx -= passo;
		break;
	case Qt::Key_Right:
		nx += passo;
		break;
	case Qt::Key_Up:
		ny -= passo;
		break;
	case Qt::Key_Down:
		ny += passo;
		break;
	default:
		QWidget::keyPressEvent(evento);
		return;
	}
	Por(std::clamp(nx, -100, 100), std::clamp(ny, -100, 100));
	emit Mudou(x, y);
}

/* ------------------------------------------------------------------ curva */

BWCurva::BWCurva(QWidget *pai) : QWidget(pai)
{
	setAccessibleName(T("Curva"));
	setToolTip(T("Toque para criar um ponto e arraste. Botão direito no ponto tira."));
	setMinimumSize(200, 180);
	setMouseTracking(false);
	setCursor(Qt::CrossCursor);
}

void BWCurva::Por(const std::array<QVector<QPointF>, 4> &novas)
{
	if (curvas != novas) {
		curvas = novas;
		if (preso >= curvas[size_t(canal)].size()) {
			preso = -1;
		}
		update();
	}
}

void BWCurva::Canal(int qual)
{
	canal = std::clamp(qual, 0, 3);
	preso = -1;
	update();
}

QPointF BWCurva::ParaTela(const QPointF &p) const
{
	return QPointF(8 + p.x() * (width() - 16), height() - 8 - p.y() * (height() - 16));
}

QPointF BWCurva::DaTela(const QPointF &p) const
{
	return QPointF(Preso((p.x() - 8) / (width() - 16)), Preso((height() - 8 - p.y()) / (height() - 16)));
}

void BWCurva::paintEvent(QPaintEvent *)
{
	static const char *const cores[4] = {"#F5F1EA", "#FF5A5A", "#6FD36F", "#5A9CFF"};
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF q(ParaTela({0, 1}), ParaTela({1, 0}));
	p.fillRect(q, QColor("#06080D"));
	p.setPen(QPen(QColor("#2A2F3A"), 1));
	for (int i = 0; i <= 4; i++) {
		p.drawLine(ParaTela({i / 4.0, 0}), ParaTela({i / 4.0, 1}));
		p.drawLine(ParaTela({0, i / 4.0}), ParaTela({1, i / 4.0}));
	}
	p.setPen(QPen(QColor("#4A5060"), 1, Qt::DashLine));
	p.drawLine(ParaTela({0, 0}), ParaTela({1, 1}));
	for (int volta = 0; volta < 5; volta++) {
		const int i = volta < 4 ? volta : canal; /* a escolhida por cima das outras */
		if ((volta < 4 && (i == canal || curvas[size_t(i)].isEmpty()))) {
			continue;
		}
		const CurvaPronta c(curvas[size_t(i)]);
		QPainterPath linha(ParaTela({0, c.Em(0)}));
		for (int k = 1; k <= 100; k++) {
			linha.lineTo(ParaTela({k / 100.0, c.Em(k / 100.0)}));
		}
		QColor cor(cores[i]);
		cor.setAlpha(volta < 4 ? 110 : 255);
		p.setPen(QPen(cor, volta < 4 ? 1.2 : 2.2));
		p.setBrush(Qt::NoBrush);
		p.drawPath(linha);
	}
	p.setBrush(QColor("#FFB547"));
	p.setPen(QPen(Qt::black, 1.5));
	for (int i = 0; i < curvas[size_t(canal)].size(); i++) {
		p.drawEllipse(ParaTela(curvas[size_t(canal)][i]), i == preso ? 7 : 5.5, i == preso ? 7 : 5.5);
	}
}

void BWCurva::mousePressEvent(QMouseEvent *evento)
{
	QVector<QPointF> &c = curvas[size_t(canal)];
	int perto = -1;
	double menor = 14;
	for (int i = 0; i < c.size(); i++) {
		const double d = QLineF(ParaTela(c[i]), evento->position()).length();
		if (d < menor) {
			menor = d;
			perto = i;
		}
	}
	if (evento->button() == Qt::RightButton) {
		if (perto >= 0) {
			c.removeAt(perto);
			preso = -1;
			update();
			emit Mudou(canal, c);
		}
		return;
	}
	if (evento->button() != Qt::LeftButton) {
		return;
	}
	if (perto < 0) {
		if (c.isEmpty()) {
			c = {QPointF(0, 0), QPointF(1, 1)}; /* as duas pontas também se arrastam */
		}
		if (c.size() >= 16) {
			return;
		}
		c.append(DaTela(evento->position()));
		std::sort(c.begin(), c.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
		perto = int(c.indexOf(DaTela(evento->position())));
		emit Mudou(canal, c);
	}
	preso = perto;
	update();
}

void BWCurva::mouseMoveEvent(QMouseEvent *evento)
{
	QVector<QPointF> &c = curvas[size_t(canal)];
	if (preso < 0 || preso >= c.size()) {
		return;
	}
	QPointF p = DaTela(evento->position());
	/* um ponto não passa por cima do vizinho */
	const double de = preso > 0 ? c[preso - 1].x() + 0.01 : 0, ate = preso + 1 < c.size() ? c[preso + 1].x() - 0.01 : 1;
	p.setX(std::clamp(p.x(), std::min(de, ate), std::max(de, ate)));
	c[preso] = p;
	update();
	emit Mudou(canal, c);
}

void BWCurva::mouseReleaseEvent(QMouseEvent *)
{
	preso = -1;
	update();
}

/* ---------------------------------------------------------------- escopos */

namespace {
const int kLarguraDaMedida = 256, kAlturaDaMedida = 144;
}

BWEscopos::BWEscopos(QWidget *pai) : QWidget(pai)
{
	setAccessibleName(T("Medidores: forma de onda e vetorscópio"));
	setToolTip(T("Forma de onda: embaixo o preto, em cima o branco. Vetorscópio: quanto mais longe do meio, mais cor; "
		     "a linha é o tom da pele."));
	setFixedHeight(130);
	relogio = new QTimer(this);
	relogio->setInterval(150);
	connect(relogio, &QTimer::timeout, this, &BWEscopos::Medir);
}

BWEscopos::~BWEscopos()
{
	obs_enter_graphics();
	gs_texrender_destroy(trabalho);
	gs_stagesurface_destroy(leitura);
	obs_leave_graphics();
}

void BWEscopos::Olhar(obs_source_t *nova)
{
	fonte = nova ? OBSGetWeakRef(nova) : OBSWeakSource();
}

void BWEscopos::showEvent(QShowEvent *evento)
{
	QWidget::showEvent(evento);
	relogio->start();
}

void BWEscopos::hideEvent(QHideEvent *evento)
{
	QWidget::hideEvent(evento);
	relogio->stop();
	pedida = false;
}

/* desenha a imagem pequena numa volta e lê na outra: assim a placa de vídeo nunca espera */
void BWEscopos::Medir()
{
	OBSSource f = OBSGetStrongRef(fonte);
	const uint32_t l = f ? obs_source_get_width(f) : 0, a = f ? obs_source_get_height(f) : 0;
	std::vector<uint8_t> pontos;
	obs_enter_graphics();
	if (!trabalho) {
		trabalho = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		leitura = gs_stagesurface_create(kLarguraDaMedida, kAlturaDaMedida, GS_RGBA);
	}
	uint8_t *dados = nullptr;
	uint32_t passo = 0;
	if (pedida && leitura && gs_stagesurface_map(leitura, &dados, &passo)) {
		pontos.resize(size_t(kLarguraDaMedida) * kAlturaDaMedida * 4);
		for (int y = 0; y < kAlturaDaMedida; y++) {
			memcpy(&pontos[size_t(y) * kLarguraDaMedida * 4], dados + size_t(y) * passo, size_t(kLarguraDaMedida) * 4);
		}
		gs_stagesurface_unmap(leitura);
	}
	pedida = false;
	if (l && a && trabalho && leitura) {
		gs_texrender_reset(trabalho);
		if (gs_texrender_begin(trabalho, kLarguraDaMedida, kAlturaDaMedida)) {
			struct vec4 preto;
			vec4_set(&preto, 0, 0, 0, 1);
			gs_clear(GS_CLEAR_COLOR, &preto, 0, 0);
			gs_ortho(0.0f, float(l), 0.0f, float(a), -100.0f, 100.0f);
			gs_blend_state_push();
			gs_reset_blend_state();
			obs_source_video_render(f);
			gs_blend_state_pop();
			gs_texrender_end(trabalho);
			gs_stage_texture(leitura, gs_texrender_get_texture(trabalho));
			pedida = true;
		}
	}
	obs_leave_graphics();
	if (pontos.empty()) {
		return;
	}
	std::vector<uint16_t> contaOnda(size_t(kLarguraDaMedida) * 100, 0), contaVetor(100 * 100, 0);
	for (int y = 0; y < kAlturaDaMedida; y++) {
		for (int x = 0; x < kLarguraDaMedida; x++) {
			const uint8_t *p = &pontos[(size_t(y) * kLarguraDaMedida + x) * 4];
			const double r = p[0] / 255.0, g = p[1] / 255.0, b = p[2] / 255.0, luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
			contaOnda[size_t(99 - int(luma * 99)) * kLarguraDaMedida + x]++;
			const double cb = (b - luma) / 1.8556, cr = (r - luma) / 1.5748;
			const int vx = std::clamp(int(50 + cb * 98), 0, 99), vy = std::clamp(int(50 - cr * 98), 0, 99);
			contaVetor[size_t(vy) * 100 + vx]++;
		}
	}
	onda = QImage(kLarguraDaMedida, 100, QImage::Format_RGB32);
	vetor = QImage(100, 100, QImage::Format_RGB32);
	for (int y = 0; y < 100; y++) {
		QRgb *lo = reinterpret_cast<QRgb *>(onda.scanLine(y)), *lv = reinterpret_cast<QRgb *>(vetor.scanLine(y));
		for (int x = 0; x < kLarguraDaMedida; x++) {
			const int c = contaOnda[size_t(y) * kLarguraDaMedida + x];
			const int v = c ? std::min(255, 70 + c * 22) : 0;
			lo[x] = c ? qRgb(v * 2 / 5, v, v * 3 / 5) : qRgb(6, 8, 13);
		}
		for (int x = 0; x < 100; x++) {
			const int c = contaVetor[size_t(y) * 100 + x];
			const int v = c ? std::min(255, 80 + int(std::sqrt(double(c)) * 14)) : 0;
			const double cb = (x - 50) / 98.0, cr = (50 - y) / 98.0;
			lv[x] = c ? qRgb(std::clamp(int(v * (0.6 + cr * 1.57)), 0, 255), std::clamp(int(v * (0.6 - cb * 0.19 - cr * 0.47)), 0, 255),
					 std::clamp(int(v * (0.6 + cb * 1.86)), 0, 255))
				  : qRgb(6, 8, 13);
		}
	}
	update();
}

void BWEscopos::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const int lado = height();
	const QRect rOnda(0, 0, width() - lado - 8, height()), rVetor(width() - lado, 0, lado, lado);
	p.fillRect(rOnda, QColor(6, 8, 13));
	p.fillRect(rVetor, QColor(6, 8, 13));
	if (!onda.isNull()) {
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(rOnda, onda);
		p.drawImage(rVetor, vetor);
	}
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(QColor(255, 255, 255, 40), 1));
	for (int i = 1; i < 4; i++) {
		p.drawLine(rOnda.left(), rOnda.height() * i / 4, rOnda.right(), rOnda.height() * i / 4);
	}
	const QPointF c = QRectF(rVetor).center();
	p.setBrush(Qt::NoBrush);
	p.drawEllipse(c, lado * 0.46, lado * 0.46);
	p.drawEllipse(c, lado * 0.23, lado * 0.23);
	/* a linha da pele: 123 graus no vetorscópio */
	const double pele = qDegreesToRadians(123.0);
	p.setPen(QPen(QColor("#FFB547"), 1));
	p.drawLine(c, c + QPointF(std::cos(pele), -std::sin(pele)) * lado * 0.46);
}
