/******************************************************************************
    BW Estúdio ao vivo: janela Ajustar imagem. Veja BWAjustar.hpp.
******************************************************************************/
#include "BWAjustar.hpp"
#include "BWRotasDeVideo.hpp"
#include "BWTelas.hpp"
#include "BWMesa.hpp"
#include "BWArraste.hpp"
#include "BWEstilo.hpp"
#include "BWTocador.hpp"
#include "BWJanela.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>
#include <media-io/video-io.h>

#include <graphics/graphics.h>
#include <graphics/matrix4.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QStackedWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kFiltroFundo = "BW recorte de fundo";
const char *const kFiltroCor = "BW cor";
const char *const kFiltroPro = "BW cor profissional";
const char *const kFiltroEncolher = "BW encolher a borda";
const char *const kGuardado = "bw_ajuste";

const char *const kFiltroMascara = "BW ver mascara";
const char *const kFundoXadrez = "BW fundo da previa: xadrez";
const char *const kFundoBranco = "BW fundo da previa: branco";

const char *const kEstilo = R"(
QWidget#bwAjustar { background: #06080D; }
#bwAjustar QLabel#bwAjustarTitulo { font-size: 24px; font-weight: 700; color: #F5F1EA; }
#bwAjustar QLabel#bwAjustarNota { color: #B4B8C2; font-size: 13px; }
#bwAjustar QLabel#bwAjustarAviso { color: #FFB547; font-size: 13px; font-weight: 600; }
#bwAjustar QLabel#bwAjustarParte { font-size: 14px; font-weight: 700; padding-top: 6px; color: #F5F1EA; }
#bwAjustar QLabel#bwAjustarNome { font-size: 13px; font-weight: 600; color: #F5F1EA; }
#bwAjustar QLabel#bwAjustarValor { color: #F5F1EA; font-size: 13px; font-weight: 600; }
#bwAjustar QWidget#bwAjustarPainel { background: #0E1118; border-radius: 10px; }
#bwAjustar QScrollArea, #bwAjustar QWidget#bwAjustarMiolo { background: transparent; border: none; }
#bwAjustar QPushButton { margin: 0; height: 36px; min-height: 36px; max-height: 36px; padding: 0 12px; border: 1px solid #3A404D; border-radius: 6px; background: #0B0E15; color: #F5F1EA; font-weight: 600; }
#bwAjustar QPushButton:checked { color: #0B0D12; background: #F3EEE6; border-color: #F3EEE6; }
#bwAjustar QPushButton#bwNivel:checked { color: #0B0D12; background: #FFB547; border-color: #FFB547; }
#bwAjustar QPushButton:disabled { color: #5A6070; }
#bwAjustar QComboBox { height: 34px; min-height: 34px; max-height: 34px; margin: 0; border: 1px solid #3A404D; border-radius: 6px; background: #06080D; color: #F5F1EA; padding: 0 10px; font-size: 13px; }
#bwAjustar QComboBox QAbstractItemView { background: #11141B; color: #F5F1EA; selection-background-color: #FFB547; selection-color: #06080D; }
#bwAjustar QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #3A404D; }
#bwAjustar QSlider::sub-page:horizontal { height: 6px; border-radius: 3px; background: #FFB547; }
#bwAjustar QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; background: #FFB547; }
#bwAjustar QSlider::handle:horizontal:disabled { background: #5A6070; }
)";


/* a peça que a mesa pôs na cena da fonte: a primeira (e única) */
bool PrimeiraPeca(obs_scene_t *, obs_sceneitem_t *peca, void *dados)
{
	*static_cast<obs_sceneitem_t **>(dados) = peca;
	return false;
}

obs_sceneitem_t *PecaDa(obs_scene_t *cena)
{
	obs_sceneitem_t *peca = nullptr;
	if (cena) {
		obs_scene_enum_items(cena, PrimeiraPeca, &peca);
	}
	return peca;
}

/* Põe (ou acerta) um filtro na cena sem piscar no ar.
 * Filtro novo nasce JÁ com os ajustes certos e DESLIGADO, entra na cena, vai para o lugar certo na ordem e só então
 * é ligado. Assim nunca existe um quadro com o filtro nos ajustes de fábrica (o recorte de fábrica é verde, ligado). */
void PorFiltro(obs_source_t *cena, const char *nome, const char *tipo, obs_data_t *ajustes)
{
	OBSSourceAutoRelease existente = obs_source_get_filter_by_name(cena, nome);
	if (existente) {
		obs_source_update(existente, ajustes);
		if (!obs_source_enabled(existente)) {
			obs_source_set_enabled(existente, true);
		}
		return;
	}

	OBSSourceAutoRelease novo = obs_source_create(obs_get_latest_input_type_id(tipo), nome, ajustes, nullptr);
	if (!novo) {
		return;
	}
	obs_source_set_enabled(novo, false);
	obs_source_filter_add(cena, novo);

	/* Ordem: primeiro recorta o fundo, depois mexe na cor. No programa, o filtro de índice 0 é o ÚLTIMO a agir e
	 * filtro novo entra no índice 0. Então a cor tem de ficar com índice menor que o do recorte. */
	OBSSourceAutoRelease fundo = obs_source_get_filter_by_name(cena, kFiltroFundo);
	OBSSourceAutoRelease cor = obs_source_get_filter_by_name(cena, kFiltroCor);
	if (fundo && cor) {
		const int doFundo = obs_source_filter_get_index(cena, fundo);
		const int daCor = obs_source_filter_get_index(cena, cor);
		if (doFundo >= 0 && daCor >= 0 && daCor > doFundo) {
			/* quem acabou de nascer ainda está desligado: trocar de lugar agora não aparece no ar */
			obs_source_filter_set_index(cena, novo, size_t(novo.Get() == fundo.Get() ? daCor : doFundo));
		}
	}
	obs_source_set_enabled(novo, true);
}

/* Filtro que deixou de ser usado fica DESLIGADO na cena, em vez de ser apagado: ligar de novo depois não precisa
 * montar o filtro outra vez (montar custa quadros; medido na bancada). Desligado, o programa pula o filtro. */
void TirarFiltro(obs_source_t *cena, const char *nome)
{
	OBSSourceAutoRelease filtro = obs_source_get_filter_by_name(cena, nome);
	if (filtro && obs_source_enabled(filtro)) {
		obs_source_set_enabled(filtro, false);
	}
}

/* ---- a máscara em preto e branco: branco onde a pessoa fica, preto onde o fundo sai. Filtro só nosso, só na prévia. */
struct Mascara {
	obs_source_t *fonte = nullptr;
	gs_effect_t *efeito = nullptr;
};

const char *const kEfeitoDaMascara = R"(
uniform float4x4 ViewProj;
uniform texture2d image;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	return vert_out;
}

float4 PSMascara(VertInOut vert_in) : TARGET
{
	float4 cor = image.Sample(def_sampler, vert_in.uv);
	return float4(cor.a, cor.a, cor.a, 1.0);
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSMascara(vert_in);
	}
}
)";

const char *MascaraNome(void *)
{
	return "BW ver mascara";
}

void *MascaraCriar(obs_data_t *, obs_source_t *fonte)
{
	Mascara *m = new Mascara();
	m->fonte = fonte;
	obs_enter_graphics();
	char *erro = nullptr;
	m->efeito = gs_effect_create(kEfeitoDaMascara, "bw-mascara.effect", &erro);
	if (!m->efeito) {
		blog(LOG_WARNING, "[BW ajustar] o desenho da mascara nao pode ser montado: %s", erro ? erro : "sem motivo");
	}
	bfree(erro);
	obs_leave_graphics();
	return m;
}

void MascaraDestruir(void *dados)
{
	Mascara *m = static_cast<Mascara *>(dados);
	if (m->efeito) {
		obs_enter_graphics();
		gs_effect_destroy(m->efeito);
		obs_leave_graphics();
	}
	delete m;
}

void MascaraDesenhar(void *dados, gs_effect_t *)
{
	Mascara *m = static_cast<Mascara *>(dados);
	if (!m->efeito) {
		obs_source_skip_video_filter(m->fonte);
		return;
	}
	if (!obs_source_process_filter_begin(m->fonte, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING)) {
		return;
	}
	obs_source_process_filter_end(m->fonte, m->efeito, 0, 0);
}

/* ---- "Encolher a borda": come a beirada do recorte. Cada ponto fica com a MENOR transparência da vizinhança (16 pontos
 * em dois círculos e o do meio), então a borda do que ficou recua pelo raio pedido. Filtro só nosso (o recorte do OBS
 * não tem isso). Com raio 0 o filtro é pulado. */
struct Encolher {
	obs_source_t *fonte = nullptr;
	gs_effect_t *efeito = nullptr;
	gs_eparam_t *parRaio = nullptr;
	float raio = 0.0f; /* em pontos da imagem */
};

const char *const kEfeitoDeEncolher = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float2 raio;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	return vert_out;
}

float4 PSEncolher(VertInOut vert_in) : TARGET
{
	float4 cor = image.Sample(def_sampler, vert_in.uv);
	float menor = cor.a;
	for (int i = 0; i < 8; i++) {
		float angulo = 0.78539816 * float(i);
		float2 passo = float2(cos(angulo), sin(angulo)) * raio;
		menor = min(menor, image.Sample(def_sampler, vert_in.uv + passo).a);
		menor = min(menor, image.Sample(def_sampler, vert_in.uv + passo * 0.5).a);
	}
	/* a imagem vem com a cor já multiplicada pela transparência: baixar a transparência é baixar tudo junto */
	return cor * (menor / max(cor.a, 0.0001));
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSEncolher(vert_in);
	}
}
)";

const char *EncolherNome(void *)
{
	return "BW encolher a borda";
}

void EncolherAcertar(void *dados, obs_data_t *ajustes)
{
	static_cast<Encolher *>(dados)->raio = float(std::clamp(obs_data_get_double(ajustes, "raio"), 0.0, 64.0));
}

void *EncolherCriar(obs_data_t *ajustes, obs_source_t *fonte)
{
	Encolher *e = new Encolher();
	e->fonte = fonte;
	obs_enter_graphics();
	char *erro = nullptr;
	e->efeito = gs_effect_create(kEfeitoDeEncolher, "bw-encolher.effect", &erro);
	if (e->efeito) {
		e->parRaio = gs_effect_get_param_by_name(e->efeito, "raio");
	} else {
		blog(LOG_WARNING, "[BW ajustar] o desenho de encolher a borda nao pode ser montado: %s", erro ? erro : "sem motivo");
	}
	bfree(erro);
	obs_leave_graphics();
	EncolherAcertar(e, ajustes);
	return e;
}

void EncolherDestruir(void *dados)
{
	Encolher *e = static_cast<Encolher *>(dados);
	if (e->efeito) {
		obs_enter_graphics();
		gs_effect_destroy(e->efeito);
		obs_leave_graphics();
	}
	delete e;
}

void EncolherDesenhar(void *dados, gs_effect_t *)
{
	Encolher *e = static_cast<Encolher *>(dados);
	obs_source_t *alvo = obs_filter_get_target(e->fonte);
	const float largura = alvo ? float(obs_source_get_base_width(alvo)) : 0.0f;
	const float altura = alvo ? float(obs_source_get_base_height(alvo)) : 0.0f;
	if (!e->efeito || e->raio < 0.05f || largura < 1.0f || altura < 1.0f) {
		obs_source_skip_video_filter(e->fonte);
		return;
	}
	if (!obs_source_process_filter_begin(e->fonte, GS_RGBA, OBS_NO_DIRECT_RENDERING)) {
		return;
	}
	struct vec2 raio;
	vec2_set(&raio, e->raio / largura, e->raio / altura);
	gs_effect_set_vec2(e->parRaio, &raio);
	obs_source_process_filter_end(e->fonte, e->efeito, 0, 0);
}

/* xadrez do tamanho da tela do programa, feito uma vez e guardado na pasta temporária */
QString ArquivoDoXadrez()
{
	struct obs_video_info video = {};
	int largura = 1280, altura = 720;
	if (obs_get_video_info(&video) && video.base_width >= 64 && video.base_height >= 64) {
		largura = int(video.base_width);
		altura = int(video.base_height);
	}
	const QString caminho = QDir(QDir::tempPath()).filePath(QString("bw-estudio-xadrez-%1x%2.png").arg(largura).arg(altura));
	if (QFile::exists(caminho)) {
		return caminho;
	}
	QImage imagem(largura, altura, QImage::Format_RGB32);
	const int lado = std::max(12, altura / 30);
	const QRgb clara = qRgb(0x4A, 0x50, 0x60), escura = qRgb(0x2E, 0x33, 0x40);
	for (int y = 0; y < altura; y++) {
		QRgb *linha = reinterpret_cast<QRgb *>(imagem.scanLine(y));
		for (int x = 0; x < largura; x++) {
			linha[x] = (((x / lado) + (y / lado)) % 2 == 0) ? clara : escura;
		}
	}
	imagem.save(caminho, "PNG");
	return caminho;
}

/* quanto a cor se afasta do cinza, na mesma conta do recorte do OBS (Cb e Cr) */
double ForcaDaCor(int rgb)
{
	const double r = ((rgb >> 16) & 0xFF) / 255.0, g = ((rgb >> 8) & 0xFF) / 255.0, b = (rgb & 0xFF) / 255.0;
	return std::hypot(-0.100644 * r - 0.338572 * g + 0.439216 * b, 0.439216 * r - 0.398942 * g - 0.040274 * b);
}

/* A cor de um ponto da imagem ORIGINAL da fonte (antes de recorte e de cor): desenha a fonte numa imagem de trabalho e
 * lê a média de um quadradinho de 5 x 5. Devolve -1 se não deu para ler. */
int CorDoPonto(obs_source_t *entrada, double parteX, double parteY)
{
	if (!entrada) {
		return -1;
	}
	const uint32_t largura = obs_source_get_width(entrada), altura = obs_source_get_height(entrada);
	if (largura < 16 || altura < 16) {
		return -1;
	}
	int resultado = -1;
	obs_enter_graphics();
	gs_texrender_t *trabalho = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_stagesurf_t *copiaDeLeitura = gs_stagesurface_create(largura, altura, GS_RGBA);
	if (trabalho && copiaDeLeitura && gs_texrender_begin(trabalho, largura, altura)) {
		struct vec4 nada;
		vec4_zero(&nada);
		gs_clear(GS_CLEAR_COLOR, &nada, 0.0f, 0);
		gs_ortho(0.0f, float(largura), 0.0f, float(altura), -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_video_render(entrada);
		gs_blend_state_pop();
		gs_texrender_end(trabalho);
		gs_stage_texture(copiaDeLeitura, gs_texrender_get_texture(trabalho));
		uint8_t *dados = nullptr;
		uint32_t passo = 0;
		if (gs_stagesurface_map(copiaDeLeitura, &dados, &passo) && dados) {
			const int cx = std::clamp(int(parteX * double(largura)), 2, int(largura) - 3);
			const int cy = std::clamp(int(parteY * double(altura)), 2, int(altura) - 3);
			long r = 0, g = 0, b = 0;
			for (int y = cy - 2; y <= cy + 2; y++) {
				for (int x = cx - 2; x <= cx + 2; x++) {
					const uint8_t *ponto = dados + size_t(y) * passo + size_t(x) * 4;
					r += ponto[0];
					g += ponto[1];
					b += ponto[2];
				}
			}
			resultado = (int(r / 25) << 16) | (int(g / 25) << 8) | int(b / 25);
			gs_stagesurface_unmap(copiaDeLeitura);
		}
	}
	if (copiaDeLeitura) {
		gs_stagesurface_destroy(copiaDeLeitura);
	}
	if (trabalho) {
		gs_texrender_destroy(trabalho);
	}
	obs_leave_graphics();
	return resultado;
}

/* os três níveis prontos do recorte (semelhança, suavidade, reflexo) */
/* Semelhança mais suavidade ficam abaixo de 52: acima disso o recorte do OBS começa a comer o BRANCO e o cinza (roupa,
 * cabelo grisalho), medido na rodada 52064995660 com 48 e 30 (o branco ficou cinza no ar). O "Médio" é o ajuste que
 * já estava provado na 3.11a. */
const int kNiveis[3][3] = {{30, 6, 10}, {40, 8, 10}, {44, 8, 40}};
const char *const kDicas[4] = {
	"Tira só o que é bem da cor do fundo. Bom para fundo bem iluminado e pessoa de roupa parecida.",
	"Equilíbrio entre fundo limpo e contorno natural. Comece por aqui.",
	"Tira mais: para fundo com sombra ou amassado. Pode comer a borda do cabelo.",
	"Você escolhe cada medida.",
};
} // namespace

void BWAjustar::Registrar()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = "bw_ver_mascara";
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED;
	info.get_name = MascaraNome;
	info.create = MascaraCriar;
	info.destroy = MascaraDestruir;
	info.video_render = MascaraDesenhar;
	obs_register_source(&info);

	/* este é guardado com o evento (fica na cena da fonte): tem de existir antes de o evento abrir */
	static struct obs_source_info encolher = {};
	encolher.id = "bw_encolher_borda";
	encolher.type = OBS_SOURCE_TYPE_FILTER;
	encolher.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED;
	encolher.get_name = EncolherNome;
	encolher.create = EncolherCriar;
	encolher.destroy = EncolherDestruir;
	encolher.update = EncolherAcertar;
	encolher.video_render = EncolherDesenhar;
	obs_register_source(&encolher);
	BWCor::Registrar();
}

/* ------------------------------------------------------------------------- */

bool BWAjuste::Neutro() const
{
	return *this == BWAjuste();
}

bool BWAjuste::operator==(const BWAjuste &o) const
{
	/* as medidas do recorte só contam com o recorte ligado; a cor pega, só com o conta-gotas */
	const bool recorte = fundo == o.fundo &&
			     (fundo == 0 || (forca == o.forca && borda == o.borda && reflexo == o.reflexo && opacidade == o.opacidade &&
					     encolher == o.encolher &&
					     (fundo != 4 || corPega == o.corPega)));
	return recorte && zoom == o.zoom && ladoALado == o.ladoALado && altoEBaixo == o.altoEBaixo &&
	       corte[0] == o.corte[0] && corte[1] == o.corte[1] && corte[2] == o.corte[2] && corte[3] == o.corte[3] &&
	       brilho == o.brilho && contraste == o.contraste && saturacao == o.saturacao && preencher == o.preencher && giro == o.giro &&
	       espelharH == o.espelharH && espelharV == o.espelharV && pro == o.pro;
}

bool BWAjustar::PodeAjustar(obs_source_t *cena)
{
	if (!cena || !obs_scene_from_source(cena)) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
	return tipo && *tipo;
}

BWAjuste BWAjustar::Guardado(obs_source_t *cena)
{
	BWAjuste ajuste;
	if (!cena) {
		return ajuste;
	}

	OBSDataAutoRelease particular = obs_source_get_private_settings(cena);
	OBSDataAutoRelease dados = obs_data_get_obj(particular, kGuardado);
	if (!dados) {
		return ajuste;
	}

	const auto ler = [&dados](const char *nome, int padrao, int minimo, int maximo) {
		obs_data_set_default_int(dados, nome, padrao);
		return std::clamp(int(obs_data_get_int(dados, nome)), minimo, maximo);
	};
	ajuste.fundo = ler("fundo", 0, 0, 4);
	ajuste.corPega = ler("cor_pega", 0x00B140, 0, 0xFFFFFF);
	ajuste.nivel = ler("nivel", 3, 0, 3); /* evento antigo: as medidas dele valem, como "Manual" */
	ajuste.forca = ler("forca", 40, 0, 100);
	ajuste.borda = ler("borda", 8, 0, 100);
	ajuste.reflexo = ler("reflexo", 10, 0, 100);
	ajuste.opacidade = ler("opacidade", 100, 0, 100);
	ajuste.encolher = ler("encolher", 0, 0, 100);
	ajuste.zoom = ler("zoom", 100, 10, 400);
	ajuste.ladoALado = ler("lado_a_lado", 0, -100, 100);
	ajuste.altoEBaixo = ler("alto_e_baixo", 0, -100, 100);
	ajuste.corte[0] = ler("corte_esquerda", 0, 0, 45);
	ajuste.corte[1] = ler("corte_direita", 0, 0, 45);
	ajuste.corte[2] = ler("corte_em_cima", 0, 0, 45);
	ajuste.corte[3] = ler("corte_embaixo", 0, 0, 45);
	ajuste.brilho = ler("brilho", 0, -100, 100);
	ajuste.contraste = ler("contraste", 0, -100, 100);
	ajuste.saturacao = ler("saturacao", 0, -100, 100);
	ajuste.preencher = obs_data_get_bool(dados, "preencher");
	ajuste.giro = ler("giro", 0, -180, 180);
	ajuste.espelharH = obs_data_get_bool(dados, "espelhar_h");
	ajuste.espelharV = obs_data_get_bool(dados, "espelhar_v");
	OBSDataAutoRelease daCor = obs_data_get_obj(dados, "cor_pro");
	ajuste.pro = BWCorPro::DosDados(daCor);
	return ajuste;
}

static void Guardar(obs_source_t *cena, const BWAjuste &ajuste)
{
	OBSDataAutoRelease particular = obs_source_get_private_settings(cena);
	if (ajuste.Neutro()) {
		obs_data_erase(particular, kGuardado);
		return;
	}

	OBSDataAutoRelease dados = obs_data_create();
	obs_data_set_int(dados, "fundo", ajuste.fundo);
	obs_data_set_int(dados, "forca", ajuste.forca);
	obs_data_set_int(dados, "borda", ajuste.borda);
	obs_data_set_int(dados, "reflexo", ajuste.reflexo);
	obs_data_set_int(dados, "opacidade", ajuste.opacidade);
	obs_data_set_int(dados, "encolher", ajuste.encolher);
	obs_data_set_int(dados, "cor_pega", ajuste.corPega);
	obs_data_set_int(dados, "nivel", ajuste.nivel);
	obs_data_set_int(dados, "zoom", ajuste.zoom);
	obs_data_set_int(dados, "lado_a_lado", ajuste.ladoALado);
	obs_data_set_int(dados, "alto_e_baixo", ajuste.altoEBaixo);
	obs_data_set_int(dados, "corte_esquerda", ajuste.corte[0]);
	obs_data_set_int(dados, "corte_direita", ajuste.corte[1]);
	obs_data_set_int(dados, "corte_em_cima", ajuste.corte[2]);
	obs_data_set_int(dados, "corte_embaixo", ajuste.corte[3]);
	obs_data_set_int(dados, "brilho", ajuste.brilho);
	obs_data_set_int(dados, "contraste", ajuste.contraste);
	obs_data_set_int(dados, "saturacao", ajuste.saturacao);
	obs_data_set_bool(dados, "preencher", ajuste.preencher);
	obs_data_set_int(dados, "giro", ajuste.giro);
	obs_data_set_bool(dados, "espelhar_h", ajuste.espelharH);
	obs_data_set_bool(dados, "espelhar_v", ajuste.espelharV);
	if (!ajuste.pro.Neutro()) {
		OBSDataAutoRelease daCor = ajuste.pro.Dados();
		obs_data_set_obj(dados, "cor_pro", daCor);
	}
	obs_data_set_obj(particular, kGuardado, dados);
}

/* a parte da imagem que se vê (depois dos cortes e do Preencher), em pontos dela, e a caixa em que ela cabe na tela */
struct Enquadre {
	double x0 = 0, y0 = 0, w = 0, h = 0; /* o pedaço da imagem */
	double fl = 100, fa = 100;           /* a caixa dele, inteiro na tela, em % (zoom 100) */
	double telaL = 1920, telaA = 1080;
};

/* O tamanho da imagem da fonte. Vídeo fora do ar fica fechado e diz 0 x 0: aí vale o último tamanho visto, guardado na
 * cena. Sem isso, zoom e posição aplicados num vídeo parado eram pulados calados (teste do dono, 28/12 08h52). */
static const char *const kMedida = "bw_medida";

static bool Medida(obs_scene_t *cena, double &largura, double &altura)
{
	obs_sceneitem_t *peca = PecaDa(cena);
	obs_source_t *entrada = peca ? obs_sceneitem_get_source(peca) : nullptr;
	largura = entrada ? double(obs_source_get_width(entrada)) : 0.0;
	altura = entrada ? double(obs_source_get_height(entrada)) : 0.0;
	if (entrada && (largura < 16.0 || altura < 16.0)) {
		OBSDataAutoRelease particular = obs_source_get_private_settings(obs_scene_get_source(cena));
		OBSDataAutoRelease guardada = obs_data_get_obj(particular, kMedida);
		if (guardada) {
			largura = double(obs_data_get_int(guardada, "largura"));
			altura = double(obs_data_get_int(guardada, "altura"));
		}
	}
	return largura >= 16.0 && altura >= 16.0;
}

/* devolve true se mudou */
static bool GuardarMedida(obs_scene_t *cena, double largura, double altura)
{
	OBSDataAutoRelease particular = obs_source_get_private_settings(obs_scene_get_source(cena));
	OBSDataAutoRelease antes = obs_data_get_obj(particular, kMedida);
	if (largura < 16.0 || altura < 16.0 ||
	    (antes && obs_data_get_int(antes, "largura") == int(largura) && obs_data_get_int(antes, "altura") == int(altura))) {
		return false;
	}
	OBSDataAutoRelease nova = obs_data_create();
	obs_data_set_int(nova, "largura", int(largura));
	obs_data_set_int(nova, "altura", int(altura));
	obs_data_set_obj(particular, kMedida, nova);
	return true;
}

/* A mesa chama uma vez por segundo. Fonte com ajuste cujo tamanho apareceu agora, ou mudou (arquivo trocado, evento
 * antigo): guarda o tamanho e põe o enquadramento de novo, que tinha ficado de fora. */
void BWAjustar::AcertarMedidas(obs_source_t *cenaDaFonte)
{
	obs_scene_t *cena = cenaDaFonte ? obs_scene_from_source(cenaDaFonte) : nullptr;
	obs_sceneitem_t *peca = PecaDa(cena);
	obs_source_t *entrada = peca ? obs_sceneitem_get_source(peca) : nullptr;
	if (!entrada || Guardado(cenaDaFonte).Neutro()) {
		return;
	}
	if (GuardarMedida(cena, double(obs_source_get_width(entrada)), double(obs_source_get_height(entrada)))) {
		Por(cena, Guardado(cenaDaFonte));
		blog(LOG_INFO, "[BW ajustar] '%s': tamanho %u x %u; enquadramento posto de novo", obs_source_get_name(cenaDaFonte),
		     obs_source_get_width(entrada), obs_source_get_height(entrada));
		/* com PREVIEW e NO AR, o que está no ar é uma CÓPIA da cena, feita no corte, antes desta correção: ela também */
		OBSSourceAutoRelease saida = obs_get_output_source(0);
		OBSSourceAutoRelease ativo = saida && obs_source_get_type(saida) == OBS_SOURCE_TYPE_TRANSITION
						     ? obs_transition_get_active_source(saida)
						     : obs_source_get_ref(saida);
		obs_scene_t *noAr = ativo ? obs_scene_from_source(ativo) : nullptr;
		if (noAr && noAr != cena && strcmp(obs_source_get_name(ativo), obs_source_get_name(cenaDaFonte)) == 0) {
			GuardarMedida(noAr, double(obs_source_get_width(entrada)), double(obs_source_get_height(entrada)));
			Por(noAr, Guardado(cenaDaFonte));
		}
	}
}

static bool Enquadrar(obs_scene_t *cena, const BWAjuste &a, Enquadre &e)
{
	double largura = 0.0, altura = 0.0;
	const bool temMedida = Medida(cena, largura, altura);
	obs_source_t *fonteDaCena = obs_scene_get_source(cena);
	e.telaL = std::max(16.0, double(obs_source_get_width(fonteDaCena)));
	e.telaA = std::max(16.0, double(obs_source_get_height(fonteDaCena)));
	if (!temMedida) {
		return false;
	}
	e.x0 = largura * a.corte[0] / 100.0;
	e.y0 = altura * a.corte[2] / 100.0;
	e.w = largura * (1.0 - a.corte[1] / 100.0) - e.x0;
	e.h = altura * (1.0 - a.corte[3] / 100.0) - e.y0;
	const bool deitada = std::abs(a.giro) == 90; /* de lado, a imagem cabe na tela já virada */
	const double cabeL = deitada ? e.telaA : e.telaL, cabeA = deitada ? e.telaL : e.telaA;
	if (a.preencher) {
		/* corta a sobra pelo meio até ficar com a proporção da tela */
		const double quer = cabeL / cabeA;
		if (e.w / e.h > quer) {
			const double novo = e.h * quer;
			e.x0 += (e.w - novo) / 2;
			e.w = novo;
		} else {
			const double novo = e.w / quer;
			e.y0 += (e.h - novo) / 2;
			e.h = novo;
		}
	}
	const double k = std::min(cabeL / e.w, cabeA / e.h);
	const double l = e.w * k, alt = e.h * k;
	e.fl = (deitada ? alt : l) / e.telaL * 100;
	e.fa = (deitada ? l : alt) / e.telaA * 100;
	return true;
}

/* zoom de 100 para cima: a imagem anda dentro da caixa dela (é o corte de sempre). Abaixo de 100: anda pela tela toda. */
QRectF BWAjustar::CaixaDa(obs_scene_t *cena, const BWAjuste &a)
{
	Enquadre e;
	if (!cena || !Enquadrar(cena, a, e)) {
		return QRectF(0, 0, 100, 100);
	}
	const double z = a.zoom / 100.0, l = e.fl * z, alt = e.fa * z;
	const double espacoL = z >= 1 ? e.fl : 100, espacoA = z >= 1 ? e.fa : 100;
	const double x0 = (100 - espacoL) / 2, y0 = (100 - espacoA) / 2;
	return QRectF(x0 + (espacoL - l) / 2 * (1 + a.ladoALado / 100.0), y0 + (espacoA - alt) / 2 * (1 + a.altoEBaixo / 100.0), l, alt);
}

/* Corte e zoom viram o corte da peça (a mesa já mandou a peça caber na tela inteira, então cortar é aproximar).
 * Recorte de fundo e cor viram dois filtros do OBS na cena. Sempre na mesma ordem: primeiro recorta, depois a cor. */
void BWAjustar::Por(obs_scene_t *cena, const BWAjuste &ajuste)
{
	if (!cena) {
		return;
	}
	obs_source_t *fonteDaCena = obs_scene_get_source(cena);

	/* ---- corte e zoom */
	obs_sceneitem_t *peca = PecaDa(cena);
	double largura = 0.0, altura = 0.0;
	Medida(cena, largura, altura);
	Enquadre e;
	if (peca && Enquadrar(cena, ajuste, e)) {
		const double escala = std::max(1.0, ajuste.zoom / 100.0);
		const double w = e.w / escala, h = e.h / escala;
		const double cx = e.x0 + e.w / 2.0 + (ajuste.ladoALado / 100.0) * (e.w - w) / 2.0;
		const double cy = e.y0 + e.h / 2.0 + (ajuste.altoEBaixo / 100.0) * (e.h - h) / 2.0;

		struct obs_sceneitem_crop corte = {};
		corte.left = std::max(0, int(cx - w / 2.0 + 0.5));
		corte.top = std::max(0, int(cy - h / 2.0 + 0.5));
		corte.right = std::max(0, int(largura - (cx + w / 2.0) + 0.5));
		corte.bottom = std::max(0, int(altura - (cy + h / 2.0) + 0.5));

		/* encolher, girar e espelhar mudam o lugar da peça na cena. Sem nada disso a peça volta ao lugar de fábrica (caber
		 * inteira na tela), e quem nunca usou não é nem tocado: evento antigo continua igual. */
		OBSDataAutoRelease daPeca = obs_sceneitem_get_private_settings(peca);
		const bool quer = ajuste.zoom < 100 || ajuste.giro != 0 || ajuste.espelharH || ajuste.espelharV;
		const bool tinha = obs_data_get_bool(daPeca, "bw_lugar");
		obs_sceneitem_defer_update_begin(peca);
		obs_sceneitem_set_crop(peca, &corte);
		if (quer || tinha) {
			struct vec2 lugar, caixa, tamanho;
			const bool deitada = std::abs(ajuste.giro) == 90;
			const double z = std::min(1.0, ajuste.zoom / 100.0);
			const double l = e.fl * z / 100 * e.telaL, a = e.fa * z / 100 * e.telaA;
			double meioX = e.telaL / 2, meioY = e.telaA / 2;
			if (ajuste.zoom < 100) {
				meioX += (e.telaL - l) / 2 * ajuste.ladoALado / 100.0;
				meioY += (e.telaA - a) / 2 * ajuste.altoEBaixo / 100.0;
			}
			vec2_set(&tamanho, ajuste.espelharH ? -1.0f : 1.0f, ajuste.espelharV ? -1.0f : 1.0f);
			if (quer) {
				vec2_set(&lugar, float(meioX), float(meioY));
				vec2_set(&caixa, float(deitada ? a : l), float(deitada ? l : a));
			} else {
				vec2_set(&lugar, 0.0f, 0.0f);
				vec2_set(&caixa, float(e.telaL), float(e.telaA));
			}
			obs_sceneitem_set_alignment(peca, quer ? OBS_ALIGN_CENTER : (OBS_ALIGN_LEFT | OBS_ALIGN_TOP));
			obs_sceneitem_set_scale(peca, &tamanho);
			obs_sceneitem_set_rot(peca, float(ajuste.giro));
			obs_sceneitem_set_bounds_type(peca, OBS_BOUNDS_SCALE_INNER);
			obs_sceneitem_set_bounds_alignment(peca, OBS_ALIGN_CENTER);
			obs_sceneitem_set_bounds(peca, &caixa);
			obs_sceneitem_set_pos(peca, &lugar);
			obs_data_set_bool(daPeca, "bw_lugar", quer);
		}
		obs_sceneitem_defer_update_end(peca);
	}

	/* ---- filtros */
	const bool temCor = ajuste.brilho != 0 || ajuste.contraste != 0 || ajuste.saturacao != 0;
	if (ajuste.pro.Neutro()) {
		TirarFiltro(fonteDaCena, kFiltroPro);
	}
	if (ajuste.fundo == 0 && !temCor && ajuste.pro.Neutro()) {
		TirarFiltro(fonteDaCena, kFiltroCor);
		TirarFiltro(fonteDaCena, kFiltroEncolher);
		TirarFiltro(fonteDaCena, kFiltroFundo);
		return;
	}

	/* cada filtro só existe enquanto é usado: quem aplica só cor nunca ganha um recorte de fundo */
	if (ajuste.fundo != 0) {
		OBSDataAutoRelease dados = obs_data_create();
		/* verde e azul são os prontos do OBS; vermelho e a cor do conta-gotas vão como "cor escolhida" (0xAABBGGRR) */
		if (ajuste.fundo == 3 || ajuste.fundo == 4) {
			const int rgb = ajuste.fundo == 3 ? 0xFF0000 : ajuste.corPega;
			const long long abgr = 0xFF000000LL | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
			obs_data_set_string(dados, "key_color_type", "custom");
			obs_data_set_int(dados, "key_color", abgr);
		} else {
			obs_data_set_string(dados, "key_color_type", ajuste.fundo == 2 ? "blue" : "green");
		}
		/* As medidas foram acertadas para o verde de fábrica. A cor pega numa parede de verdade é mais apagada: fica mais
		 * perto do cinza, da pele e do preto, e a mesma medida engolia a pessoa inteira (vídeo do dono, 27/12 14h50).
		 * A medida encolhe na mesma proporção da cor. */
		const double k = ajuste.fundo == 4 ? std::clamp(ForcaDaCor(ajuste.corPega) / ForcaDaCor(0x00FF00), 0.05, 1.0) : 1.0;
		const auto medida = [k](int valor) { return std::clamp(int(std::lround(valor * 10 * k)), 1, 1000); };
		obs_data_set_double(dados, "opacity", std::clamp(ajuste.opacidade, 0, 100) / 100.0);
		obs_data_set_int(dados, "similarity", medida(ajuste.forca));
		obs_data_set_int(dados, "smoothness", medida(ajuste.borda));
		obs_data_set_int(dados, "spill", medida(ajuste.reflexo));
		PorFiltro(fonteDaCena, kFiltroFundo, "chroma_key_filter", dados);
	} else {
		TirarFiltro(fonteDaCena, kFiltroFundo);
	}

	/* encolher a borda: só com o recorte ligado, e sempre DEPOIS dele (filtro novo entra por último na fila de agir,
	 * e o recorte, que nunca é apagado, já está lá). 100% = 2% da altura da tela do programa (o filtro age na cena da
	 * fonte, que tem o tamanho da tela: em 1080 linhas, 100% come 21,6 pontos de cada lado). */
	if (ajuste.fundo != 0 && ajuste.encolher > 0) {
		OBSDataAutoRelease dados = obs_data_create();
		const double alturaDaCena = std::max(double(obs_source_get_height(fonteDaCena)), 16.0);
		obs_data_set_double(dados, "raio", std::clamp(ajuste.encolher, 0, 100) / 100.0 * 0.02 * alturaDaCena);
		PorFiltro(fonteDaCena, kFiltroEncolher, "bw_encolher_borda", dados);
	} else {
		TirarFiltro(fonteDaCena, kFiltroEncolher);
	}

	if (temCor) {
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_double(dados, "brightness", ajuste.brilho / 100.0 * 0.5);
		obs_data_set_double(dados, "contrast", ajuste.contraste / 100.0);
		obs_data_set_double(dados, "saturation", ajuste.saturacao / 100.0);
		PorFiltro(fonteDaCena, kFiltroCor, "color_filter", dados);
	} else {
		TirarFiltro(fonteDaCena, kFiltroCor);
	}
	/* a cor profissional age por último: depois do recorte e da cor simples */
	if (!ajuste.pro.Neutro()) {
		OBSDataAutoRelease dados = ajuste.pro.Dados();
		PorFiltro(fonteDaCena, kFiltroPro, BWCor::kTipoDoFiltro, dados);
		OBSSourceAutoRelease dela = obs_source_get_filter_by_name(fonteDaCena, kFiltroPro);
		if (dela && obs_source_filter_get_index(fonteDaCena, dela) != 0) {
			obs_source_filter_set_index(fonteDaCena, dela, 0);
		}
	}
}

/* ------------------------------------------------------------------------- */

QSlider *BWAjustar::Deslizante(QGridLayout *grade, int &linha, const char *titulo, int minimo, int maximo, const char *unidade)
{
	/* como no desenho: nome à esquerda, valor à direita e a barra embaixo, na largura toda */
	QWidget *dono = grade->parentWidget();
	QLabel *nome = new QLabel(T(titulo), dono);
	nome->setObjectName("bwAjustarNome");
	QLabel *valor = new QLabel(dono);
	valor->setObjectName("bwAjustarValor");
	valor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	valor->setMinimumWidth(52);
	QSlider *barra = new QSlider(Qt::Horizontal, dono);
	barra->setRange(minimo, maximo);
	barra->setPageStep(10);
	barra->setAccessibleName(T(titulo));
	barra->setMinimumWidth(180);

	const QString sufixo = T(unidade);
	connect(barra, &QSlider::valueChanged, this, [this, valor, sufixo](int v) {
		valor->setText(QString::number(v) + sufixo);
		if (!enchendo) {
			Mudou();
		}
	});
	valor->setText(QString::number(barra->value()) + sufixo);

	grade->addWidget(nome, linha, 0);
	grade->addWidget(valor, linha, 1);
	linha++;
	grade->addWidget(barra, linha, 0, 1, 2);
	linha++;
	return barra;
}

BWAjustar::BWAjustar(QWidget *parent) : QWidget(parent)
{
	Registrar();
	setObjectName("bwAjustar");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(QString::fromUtf8(kEstilo));

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(28, 18, 28, 16);
	coluna->setSpacing(12);

	/* ---- em cima: título, fonte e os botões */
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(10);
	QLabel *titulo = new QLabel(T("Ajustar imagem"), this);
	titulo->setObjectName("bwAjustarTitulo");
	topo->addWidget(titulo);
	fontes = new QComboBox(this);
	fontes->setAccessibleName(T("Input a ajustar"));
	fontes->setMinimumWidth(240);
	connect(fontes, &QComboBox::activated, this, [this](int indice) {
		OBSSourceAutoRelease escolhida = obs_get_source_by_uuid(QT_TO_UTF8(fontes->itemData(indice).toString()));
		Escolher(escolhida);
	});
	topo->addWidget(fontes);
	topo->addStretch(1);
	QHBoxLayout *lados = new QHBoxLayout();
	lados->setSpacing(6);
	topo->addLayout(lados);

	verAntes = new QPushButton(T("Ver antes"), this);
	verAntes->setCheckable(true);
	verAntes->setToolTip(T("Mostra aqui a imagem sem nenhum ajuste, para comparar. Não muda o que está no ar."));
	connect(verAntes, &QPushButton::toggled, this, [this](bool) { Mudou(); });
	topo->addWidget(verAntes);
	/* fora do ar tudo é salvo na hora: este é o caminho de volta para como estava quando a janela abriu */
	comoEstava = new QPushButton(T("Como estava"), this);
	comoEstava->setToolTip(T("Desfaz tudo o que você mudou desde que abriu este input aqui"));
	connect(comoEstava, &QPushButton::clicked, this, [this]() {
		ParaATela(aoAbrir);
		atual = aoAbrir;
		Mudou();
	});
	topo->addWidget(comoEstava);
	original = new QPushButton(T("Zerar"), this);
	original->setAccessibleName(T("Voltar ao original"));
	original->setToolTip(T("Tira todos os ajustes: volta à imagem original"));
	connect(original, &QPushButton::clicked, this, [this]() {
		ParaATela(BWAjuste());
		atual = BWAjuste();
		Mudou();
	});
	topo->addWidget(original); /* sempre à vista: embaixo ele sumia em tela baixa */

	aplicar = new BWBotao(T("Aplicar no ar"), true, this);
	aplicar->setFixedSize(138, 44);
	/* a folha da tela dá 36 px a todo botão; este é o de 44 (a folha do próprio botão vence a da tela) */
	aplicar->setStyleSheet(aplicar->styleSheet() + " QPushButton { height: 44px; min-height: 44px; max-height: 44px; }");
	aplicar->setToolTip(T("Leva os ajustes para o input de verdade. Se ele estiver no ar, o público vê na hora."));
	connect(aplicar, &QAbstractButton::clicked, this, [this]() { Aplicar(); });
	/* Fora do ar não há o que proteger: salva sozinho, e o PREVIEW acompanha (dono, 28/12: "o ideal era o salvamento").
	 * No ar continua esperando o Aplicar no ar. */
	salvar = new QTimer(this);
	salvar->setSingleShot(true);
	salvar->setInterval(200);
	connect(salvar, &QTimer::timeout, this, [this]() {
		if (copia && atual != noAr && !NoArAgora()) {
			Aplicar(true);
		}
	});
	vigiaDoAr = new QTimer(this);
	vigiaDoAr->setInterval(500);
	connect(vigiaDoAr, &QTimer::timeout, this, [this]() {
		if (aberta && copia && NoArAgora() != estavaNoAr) {
			AcertarAviso();
			if (!estavaNoAr && atual != noAr) {
				salvar->start(); /* saiu do ar com ajuste esperando: agora pode salvar */
			}
		}
	});
	vigiaDoAr->start();
	topo->addWidget(aplicar);

	coluna->addLayout(topo);

	/* ---- no meio: a imagem à esquerda (com a linha do Ver), os ajustes à direita */
	QWidget *ladoDaImagem = new QWidget(this);
	QVBoxLayout *esquerda = new QVBoxLayout(ladoDaImagem);
	esquerda->setContentsMargins(0, 0, 0, 0);
	esquerda->setSpacing(10);
	QHBoxLayout *linhaVer = new QHBoxLayout();
	linhaVer->setSpacing(8);
	QLabel *rotuloVer = new QLabel(T("Ver"), this);
	rotuloVer->setObjectName("bwAjustarNota");
	linhaVer->addWidget(rotuloVer);
	const char *const nomesDasVistas[2] = {"Imagem", "Máscara"};
	for (int i = 0; i < 2; i++) {
		vistas[i] = new QPushButton(T(nomesDasVistas[i]), this);
		vistas[i]->setCheckable(true);
		vistas[i]->setAccessibleName(T("Ver: %1").arg(T(nomesDasVistas[i])));
		connect(vistas[i], &QPushButton::clicked, this, [this, i]() {
			vista = i;
			AcertarVista();
		});
		linhaVer->addWidget(vistas[i]);
	}
	vistas[1]->setToolTip(T("Preto e branco: branco é o que fica, preto é o que sai. Cinza na pessoa é buraco no recorte."));
	linhaVer->addSpacing(14);
	QLabel *rotuloFundo = new QLabel(T("Fundo do preview"), this);
	rotuloFundo->setObjectName("bwAjustarNota");
	linhaVer->addWidget(rotuloFundo);
	const char *const nomesDosFundos[3] = {"Xadrez", "Preto", "Branco"};
	for (int i = 0; i < 3; i++) {
		fundosDaPrevia[i] = new QPushButton(T(nomesDosFundos[i]), this);
		fundosDaPrevia[i]->setCheckable(true);
		fundosDaPrevia[i]->setAccessibleName(T("Fundo do preview: %1").arg(T(nomesDosFundos[i])));
		connect(fundosDaPrevia[i], &QPushButton::clicked, this, [this, i]() {
			fundoDaPrevia = i;
			AcertarVista();
		});
		linhaVer->addWidget(fundosDaPrevia[i]);
	}
	medidores = new QPushButton(T("Medidores"), this);
	medidores->setCheckable(true);
	medidores->setToolTip(T("Forma de onda e vetorscópio da imagem ajustada"));
	connect(medidores, &QPushButton::toggled, this, [this](bool sim) { escopos->setVisible(sim); });
	linhaVer->addWidget(medidores);
	estadoDaImagem = new QLabel(this);
	estadoDaImagem->setObjectName("bwAjustarNota");
	/* sem nome próprio: o leitor de tela (e a prova) lê o próprio texto */
	/* o texto chega quase um segundo depois de abrir: ele cabe no que sobrar, sem alargar a tela */
	estadoDaImagem->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	linhaVer->addWidget(estadoDaImagem, 1);
	esquerda->addLayout(linhaVer);

	previa = new BWArraste(this);
	previa->setAccessibleName(T("Preview do ajuste"));
	connect(previa, &BWArraste::Tocou, this, &BWAjustar::PegarCor);
	connect(previa, &BWArraste::Mexeu, this, [this](int, const QRectF &caixa) { Arrastou(caixa); });
	esquerda->addWidget(previa, 1);
	escopos = new BWEscopos(this);
	escopos->hide();
	esquerda->addWidget(escopos);
	/* vídeo: tocar, pausar e escolher o quadro em que se ajusta. É a cópia daqui; o ar não muda. */
	barraDoVideo = new BWBarraMidia(false, this);
	barraDoVideo->setAccessibleName(T("Barra de mídia: Ajustar imagem"));
	barraDoVideo->hide();
	const auto daCopia = [this]() { return copia ? obs_scene_get_source(copia) : nullptr; };
	barraDoVideo->aoTocar = [this, daCopia]() { BWTocador::TocarPausar(daCopia()); AcertarVideo(); };
	barraDoVideo->aoInicio = [this, daCopia]() { BWTocador::IrPara(daCopia(), 0); AcertarVideo(); };
	barraDoVideo->aoRepetir = [this, daCopia](bool sim) { BWTocador::Repetir(daCopia(), sim); AcertarVideo(); };
	barraDoVideo->aoIr = [this, daCopia](double parte) {
		const BWTocador::Estado e = BWTocador::Ler(daCopia());
		if (e.durMs > 0) {
			BWTocador::IrPara(daCopia(), qint64(parte * double(e.durMs)));
		}
	};
	esquerda->addWidget(barraDoVideo);
	relogioDoVideo = new QTimer(this);
	relogioDoVideo->setInterval(250);
	connect(relogioDoVideo, &QTimer::timeout, this, &BWAjustar::AcertarVideo);

	QWidget *painel = new QWidget(this);
	painel->setObjectName("bwAjustarPainel");
	painel->setAttribute(Qt::WA_StyledBackground, true);
	painel->setMinimumWidth(430);
	QVBoxLayout *colunaDoPainel = new QVBoxLayout(painel);
	colunaDoPainel->setContentsMargins(16, 16, 16, 16);
	colunaDoPainel->setSpacing(12);
	controles = painel;

	QHBoxLayout *linhaDasAbas = new QHBoxLayout();
	linhaDasAbas->setSpacing(6);
	const char *const nomesDasAbas[3] = {"Chroma-key", "Enquadrar", "Cor"};
	paginas = new QStackedWidget(painel);
	/* grupo próprio: o "um só marcado" do Qt olha também os botões das folhas de dentro e se confundia com eles */
	QButtonGroup *grupoDasAbas = new QButtonGroup(this);
	for (int i = 0; i < 3; i++) {
		abas[i] = new QPushButton(T(nomesDasAbas[i]), painel);
		abas[i]->setCheckable(true);
		grupoDasAbas->addButton(abas[i]);
		abas[i]->setAccessibleName(T("Aba: %1").arg(T(nomesDasAbas[i])));
		connect(abas[i], &QPushButton::clicked, this, [this, i]() {
			paginas->setCurrentIndex(i);
			AcertarCaixa();
		});
		linhaDasAbas->addWidget(abas[i], 1);
	}
	abas[0]->setChecked(true);
	colunaDoPainel->addLayout(linhaDasAbas);
	colunaDoPainel->addWidget(paginas, 1);

	const auto pagina = [this](QGridLayout *&grade) {
		QScrollArea *rolagem = new QScrollArea(paginas);
		rolagem->setWidgetResizable(true);
		rolagem->setFrameShape(QFrame::NoFrame);
		QWidget *miolo = new QWidget(rolagem);
		miolo->setObjectName("bwAjustarMiolo");
		rolagem->setWidget(miolo);
		grade = new QGridLayout(miolo);
		grade->setContentsMargins(0, 0, 6, 0);
		grade->setHorizontalSpacing(10);
		grade->setVerticalSpacing(8);
		grade->setColumnStretch(0, 1);
		paginas->addWidget(rolagem);
		return miolo;
	};

	/* ---- aba Chroma-key */
	QGridLayout *grade = nullptr;
	QWidget *miolo = pagina(grade);
	int linha = 0;
	{
		QHBoxLayout *linhaDaCor = new QHBoxLayout();
		linhaDaCor->setSpacing(10);
		amostra = new QLabel(miolo);
		amostra->setFixedSize(44, 44);
		amostra->setAccessibleName(T("Cor do recorte"));
		linhaDaCor->addWidget(amostra);
		contaGotas = new QPushButton(T("Conta-gotas: pegar a cor na imagem"), miolo);
		contaGotas->setCheckable(true);
		contaGotas->setToolTip(T("Ligue e toque no fundo, na imagem ao lado. A cor daquele ponto vira a cor do recorte."));
		contaGotas->setAccessibleName(T("Conta-gotas"));
		connect(contaGotas, &QPushButton::toggled, this, [this](bool sim) {
			if (sim && gotasDoBranco) {
				gotasDoBranco->setChecked(false);
			}
			previa->PedirPonto(sim);
			AcertarAviso();
		});
		linhaDaCor->addWidget(contaGotas, 1);
		grade->addLayout(linhaDaCor, linha++, 0, 1, 2);

		QHBoxLayout *linhaFundo = new QHBoxLayout();
		linhaFundo->setSpacing(6);
		const char *const nomes[4] = {"Não recortar", "Verde", "Azul", "Vermelho"};
		for (int i = 0; i < 4; i++) {
			fundos[i] = new QPushButton(T(nomes[i]), miolo);
			fundos[i]->setCheckable(true);
			fundos[i]->setAccessibleName(T("Fundo: %1").arg(T(nomes[i])));
			connect(fundos[i], &QPushButton::clicked, this, [this, i]() {
				for (int k = 0; k < 4; k++) {
					fundos[k]->setChecked(k == i);
				}
				atual.fundo = i;
				Mudou();
			});
			linhaFundo->addWidget(fundos[i], 1);
		}
		grade->addLayout(linhaFundo, linha++, 0, 1, 2);

		QLabel *rotulo = new QLabel(T("Nível do recorte"), miolo);
		rotulo->setObjectName("bwAjustarParte");
		grade->addWidget(rotulo, linha++, 0, 1, 2);
		QHBoxLayout *linhaNivel = new QHBoxLayout();
		linhaNivel->setSpacing(6);
		const char *const nomesDosNiveis[4] = {"Leve", "Médio", "Agressivo", "Manual"};
		for (int i = 0; i < 4; i++) {
			niveis[i] = new QPushButton(T(nomesDosNiveis[i]), miolo);
			niveis[i]->setObjectName("bwNivel");
			niveis[i]->setCheckable(true);
			niveis[i]->setAccessibleName(T("Nível: %1").arg(T(nomesDosNiveis[i])));
			connect(niveis[i], &QPushButton::clicked, this, [this, i]() { PorNivel(i); });
			linhaNivel->addWidget(niveis[i], 1);
		}
		grade->addLayout(linhaNivel, linha++, 0, 1, 2);
		dicaDoNivel = new QLabel(miolo);
		dicaDoNivel->setObjectName("bwAjustarNota");
		dicaDoNivel->setWordWrap(true);
		grade->addWidget(dicaDoNivel, linha++, 0, 1, 2);

		forca = Deslizante(grade, linha, "Semelhança da cor", 0, 100, "%");
		borda = Deslizante(grade, linha, "Suavidade da borda", 0, 100, "%");
		reflexo = Deslizante(grade, linha, "Tirar reflexo da cor", 0, 100, "%");
		encolher = Deslizante(grade, linha, "Encolher a borda", 0, 100, "%");
		opacidade = Deslizante(grade, linha, "Opacidade da pessoa", 0, 100, "%");
		/* mexer numa medida à mão passa o nível para Manual */
		for (QSlider *barra : {forca, borda, reflexo}) {
			connect(barra, &QSlider::sliderMoved, this, [this](int) {
				if (atual.nivel != 3) {
					atual.nivel = 3;
					for (int k = 0; k < 4; k++) {
						niveis[k]->setChecked(k == 3);
					}
					dicaDoNivel->setText(T(kDicas[3]));
				}
			});
		}
		/* "Meus ajustes": recortes guardados com o evento. Tocar num usa; "Salvar este ajuste" guarda o da tela. */
		QLabel *tituloDosMeus = new QLabel(T("Meus ajustes"), miolo);
		tituloDosMeus->setObjectName("bwAjustarParte");
		tituloDosMeus->setStyleSheet("font-size: 15px; font-weight: 700; padding-top: 6px;");
		grade->addWidget(tituloDosMeus, linha++, 0, 1, 2);
		caixaDosMeus = new QWidget(miolo);
		linhaDosMeus = new QHBoxLayout(caixaDosMeus);
		linhaDosMeus->setContentsMargins(0, 0, 0, 0);
		linhaDosMeus->setSpacing(6);
		grade->addWidget(caixaDosMeus, linha++, 0, 1, 2);
		RefazerMeusAjustes();
		grade->setRowStretch(linha, 1);
	}

	/* ---- aba Enquadrar */
	miolo = pagina(grade);
	linha = 0;
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		const char *const nomes[2] = {"Encaixar", "Preencher"};
		const char *const dicas[2] = {"A imagem inteira cabe na tela", "A imagem cobre a tela toda; a sobra é cortada"};
		for (int i = 0; i < 2; i++) {
			preencher[i] = new QPushButton(T(nomes[i]), miolo);
			preencher[i]->setCheckable(true);
			preencher[i]->setToolTip(T(dicas[i]));
			connect(preencher[i], &QPushButton::clicked, this, [this, i]() {
				atual.preencher = i == 1;
				preencher[0]->setChecked(i == 0);
				preencher[1]->setChecked(i == 1);
				Mudou();
			});
			l->addWidget(preencher[i], 1);
		}
		QPushButton *centro = new QPushButton(T("Centralizar"), miolo);
		connect(centro, &QPushButton::clicked, this, [this]() {
			ladoALado->setValue(0);
			altoEBaixo->setValue(0);
		});
		l->addWidget(centro, 1);
		grade->addLayout(l, linha++, 0, 1, 2);
		QLabel *dica = new QLabel(T("Arraste a imagem no preview; puxe pela ponta para aumentar ou encolher."), miolo);
		dica->setObjectName("bwAjustarNota");
		dica->setWordWrap(true);
		grade->addWidget(dica, linha++, 0, 1, 2);
	}
	zoom = Deslizante(grade, linha, "Zoom", 10, 400, "%");
	ladoALado = Deslizante(grade, linha, "Para os lados", -100, 100, "");
	altoEBaixo = Deslizante(grade, linha, "Para cima e para baixo", -100, 100, "");
	giro = Deslizante(grade, linha, "Girar", -180, 180, "°");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		const char *const nomes[2] = {"↺ 90°", "↻ 90°"};
		for (int i = 0; i < 2; i++) {
			QPushButton *b = new QPushButton(T(nomes[i]), miolo);
			b->setAccessibleName(i ? T("Girar 90 graus para a direita") : T("Girar 90 graus para a esquerda"));
			connect(b, &QPushButton::clicked, this, [this, i]() {
				int g = giro->value() + (i ? 90 : -90);
				g = g > 180 ? g - 360 : (g < -180 ? g + 360 : g);
				giro->setValue(g);
			});
			l->addWidget(b, 1);
		}
		const char *const lados2[2] = {"Espelhar ↔", "Espelhar ↕"};
		for (int i = 0; i < 2; i++) {
			espelhos[i] = new QPushButton(T(lados2[i]), miolo);
			espelhos[i]->setAccessibleName(i ? T("Espelhar de cima para baixo") : T("Espelhar da esquerda para a direita"));
			espelhos[i]->setCheckable(true);
			connect(espelhos[i], &QPushButton::clicked, this, [this, i](bool sim) {
				(i ? atual.espelharV : atual.espelharH) = sim;
				Mudou();
			});
			l->addWidget(espelhos[i], 1);
		}
		grade->addLayout(l, linha++, 0, 1, 2);
		QHBoxLayout *v = new QHBoxLayout();
		v->setSpacing(8);
		emVolta = new QPushButton(T("Cor em volta"), miolo);
		emVolta->setCheckable(true);
		emVolta->setToolTip(T("Desligado, em volta da imagem encolhida (e do fundo recortado) fica transparente"));
		connect(emVolta, &QPushButton::clicked, this, [this](bool sim) {
			const QColor c(corEmVolta->property("cor").toString());
			atual.pro.emVolta = sim ? int(c.rgb() & 0xFFFFFF) : -1;
			Mudou();
		});
		corEmVolta = BWEstilos::BotaoDeCor(T("Cor em volta da imagem"), miolo, [this](const QString &c) {
			BWEstilos::Colorir(corEmVolta, c);
			atual.pro.emVolta = int(QColor(c).rgb() & 0xFFFFFF);
			emVolta->setChecked(true);
			Mudou();
		});
		BWEstilos::Colorir(corEmVolta, "#000000");
		v->addWidget(emVolta);
		v->addWidget(corEmVolta);
		v->addStretch(1);
		grade->addLayout(v, linha++, 0, 1, 2);
	}
	cortes[0] = Deslizante(grade, linha, "Cortar à esquerda", 0, 45, "%");
	cortes[1] = Deslizante(grade, linha, "Cortar à direita", 0, 45, "%");
	cortes[2] = Deslizante(grade, linha, "Cortar em cima", 0, 45, "%");
	cortes[3] = Deslizante(grade, linha, "Cortar embaixo", 0, 45, "%");
	grade->setRowStretch(linha, 1);

	/* ---- aba Cor */
	{
		QWidget *dono = new QWidget(paginas);
		paginas->addWidget(dono);
		MontarCor(dono);
	}

	QSplitter *meio = BWDivisorDeLados(ladoDaImagem, painel, this);
	meio->setStretchFactor(0, 1);
	meio->setStretchFactor(1, 0);
	meio->setSizes({900, 504});
	coluna->addWidget(meio, 1);
	BWBotoesDosLados(T("Imagem"), T("Ajustes"), lados, this, [this, ladoDaImagem, painel, titulo](bool imagem, bool ajustes) {
		ladoDaImagem->setVisible(imagem);
		painel->setVisible(ajustes);
		/* um lado só: o topo também encolhe, para a janela ficar estreita */
		titulo->setVisible(imagem && ajustes);
		original->setVisible(ajustes);
		verAntes->setVisible(imagem);
		fontes->setMinimumWidth(imagem && ajustes ? 240 : 120);
		updateGeometry();
	});

	vazio = new QLabel(T("Nenhum input para ajustar. Adicione uma câmera, tela ou vídeo em + Input, na mesa."), this);
	vazio->setObjectName("bwAjustarNota");
	vazio->setWordWrap(true);
	coluna->addWidget(vazio);

	/* ---- embaixo: o aviso que não pode faltar */
	aviso = new QLabel(this);
	aviso->setObjectName("bwAjustarNota");
	aviso->setWordWrap(true);
	coluna->addWidget(aviso);

	enchendo = true;
	ParaATela(BWAjuste());
	enchendo = false;
	AcertarVista();
	AcertarAviso();
}

BWAjustar::~BWAjustar()
{
	Soltar();
}

void BWAjustar::Fechar()
{
	if (!aberta) {
		return;
	}
	aberta = false;
	SalvarPendente();
	blog(LOG_INFO, "[BW ajustar] tela fechada");
	Soltar();
}

void BWAjustar::Soltar()
{
	relogioDoVideo->stop();
	barraDoVideo->hide();
	vezDaConferencia++;
	if (previa) {
		previa->DefinirImagens({});
		previa->DefinirPecas({}, -1);
	}
	escopos->Olhar(nullptr);
	moldura = nullptr;
	copia = nullptr;
	cena = nullptr;
}

void BWAjustar::Abrir(obs_source_t *cenaDaFonte)
{
	RefazerMeusAjustes(); /* o evento pode ter mudado desde a última vez */
	aberta = true;
	if (contaGotas) {
		contaGotas->setChecked(false);
		gotasDoBranco->setChecked(false);
	}
	RefazerLooks();
	EncherFontes(cenaDaFonte);
}

void BWAjustar::TrocarPara(obs_source_t *cenaDaFonte)
{
	OBSSource agora = OBSGetStrongRef(cena);
	if (!aberta || !cenaDaFonte || agora.Get() == cenaDaFonte) {
		return;
	}
	if (copia && atual != noAr && NoArAgora()) {
		return; /* há ajuste que ainda não foi para o ar: não joga fora */
	}
	EncherFontes(cenaDaFonte);
}

void BWAjustar::MesaMudou()
{
	if (!aberta) {
		return;
	}
	OBSSource agora = OBSGetStrongRef(cena);
	if (!agora || obs_source_removed(agora)) {
		/* a fonte que estava sendo ajustada saiu da mesa: solta a cópia dela e mostra a primeira que houver */
		agora = nullptr;
		Soltar();
		EncherFontes(nullptr);
		return;
	}
	/* só a lista muda; o que está sendo ajustado fica como está */
	QSignalBlocker quieto(fontes);
	const QString dela = QString::fromUtf8(obs_source_get_uuid(agora));
	fontes->clear();
	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	for (size_t i = 0; i < cenas.sources.num; i++) {
		obs_source_t *uma = cenas.sources.array[i];
		if (PodeAjustar(uma)) {
			fontes->addItem(QString::fromUtf8(obs_source_get_name(uma)), QString::fromUtf8(obs_source_get_uuid(uma)));
		}
	}
	obs_frontend_source_list_free(&cenas);
	fontes->setCurrentIndex(fontes->findData(dela));
}

void BWAjustar::EncherFontes(obs_source_t *preferida)
{
	QSignalBlocker quieto(fontes);
	fontes->clear();

	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	OBSSource primeira;
	OBSSource escolhida;
	for (size_t i = 0; i < cenas.sources.num; i++) {
		obs_source_t *uma = cenas.sources.array[i];
		if (!PodeAjustar(uma)) {
			continue;
		}
		fontes->addItem(QString::fromUtf8(obs_source_get_name(uma)), QString::fromUtf8(obs_source_get_uuid(uma)));
		if (!primeira) {
			primeira = uma;
		}
		if (uma == preferida) {
			escolhida = uma;
		}
	}
	obs_frontend_source_list_free(&cenas);

	if (!escolhida) {
		escolhida = primeira;
	}
	const bool tem = escolhida != nullptr;
	vazio->setVisible(!tem);
	controles->setEnabled(tem);
	fontes->setEnabled(tem);
	verAntes->setEnabled(tem);
	aplicar->setEnabled(tem);
	for (QPushButton *botao : {vistas[0], vistas[1], fundosDaPrevia[0], fundosDaPrevia[1], fundosDaPrevia[2]}) {
		botao->setEnabled(tem);
	}

	if (tem) {
		fontes->setCurrentIndex(fontes->findData(QString::fromUtf8(obs_source_get_uuid(escolhida))));
	}
	Escolher(escolhida);
}

/* Alguém está vendo este input agora? No programa, num overlay, no telão ou na câmera virtual. */
bool BWAjustar::NoArAgora() const
{
	OBSSource dela = OBSGetStrongRef(cena);
	obs_scene_t *c = dela ? obs_scene_from_source(dela) : nullptr;
	if (!c) {
		return false;
	}
	bool ativa = obs_source_active(dela);
	obs_scene_enum_items(
		c,
		[](obs_scene_t *, obs_sceneitem_t *peca, void *dados) {
			bool *a = static_cast<bool *>(dados);
			*a = *a || obs_source_active(obs_sceneitem_get_source(peca));
			return !*a;
		},
		&ativa);
	if (BWTelas *telas = BWTelas::Motor()) {
		for (const BWTelas::Saida &s : telas->Saidas()) {
			ativa = ativa || (s.ligada && s.tipo == BWImagemDeSaida::Fonte && telas->FonteDa(s).Get() == dela.Get());
		}
	}
	if (BWCameraVirtual *camera = BWCameraVirtual::Motor()) {
		ativa = ativa || (camera->Ligada() && camera->Tipo() == BWImagemDeSaida::Fonte && camera->Fonte().Get() == dela.Get());
	}
	return ativa;
}

/* Antes de largar este input: fora do ar salva; no ar, pergunta na mesa em vez de jogar fora calado. */
void BWAjustar::SalvarPendente()
{
	salvar->stop();
	OBSSource dela = OBSGetStrongRef(cena);
	if (!copia || !dela || obs_source_removed(dela)) {
		return;
	}
	if (atual == noAr) {
		return;
	}
	if (!NoArAgora()) {
		Aplicar(true);
		return;
	}
	double largura = 0.0, altura = 0.0;
	Medida(copia, largura, altura);
	OBSWeakSource fraca = OBSGetWeakRef(dela);
	const BWAjuste guardado = atual;
	const QString nome = QString::fromUtf8(obs_source_get_name(dela));
	blog(LOG_INFO, "[BW ajustar] '%s': fechada com ajustes esperando; a mesa pergunta", obs_source_get_name(dela));
	if (aoPendente) {
		aoPendente(nome, [fraca, guardado, largura, altura]() {
			OBSSource volta = OBSGetStrongRef(fraca);
			if (volta && !obs_source_removed(volta)) {
				AplicarEm(volta, guardado, largura, altura);
			}
		});
	}
}

void BWAjustar::Escolher(obs_source_t *nova)
{
	SalvarPendente();
	Soltar();
	aplicadoAs.clear();
	estadoDaImagem->setText(QString());

	obs_scene_t *deVerdade = nova ? obs_scene_from_source(nova) : nullptr;
	if (!deVerdade || !PodeAjustar(nova)) {
		AcertarAviso();
		return;
	}

	cena = OBSGetWeakRef(nova);
	noAr = Guardado(nova);
	atual = noAr;
	aoAbrir = noAr;
	corPegaAgora = atual.corPega;

	/* a cópia particular usa a MESMA câmera (não abre o aparelho duas vezes) e não aparece em lugar nenhum */
	OBSSceneAutoRelease nasceu = obs_scene_duplicate(deVerdade, obs_source_get_name(nova), OBS_SCENE_DUP_PRIVATE_REFS);
	copia = nasceu.Get();
	const BWTocador::Estado midia = BWTocador::Ler(nova);
	if (midia.midia) {
		/* vídeo: a cópia tem a sua própria mídia, com play aqui embaixo. Ajustar não depende de o vídeo estar tocando,
		 * e mexer aqui não mexe no ar. */
		if (OBSScene doVideo = BWTocador::CriarEnsaio(nova, true)) {
			copia = doVideo;
		}
	}
	barraDoVideo->setVisible(midia.midia);
	larguraVista = 0;
	if (midia.midia) {
		relogioDoVideo->start();
	}

	/* A moldura é o que a prévia mostra: embaixo o fundo (xadrez ou branco), em cima a cópia. Os fundos ficam FORA da
	 * cópia, porque o recorte age na cópia inteira: um fundo lá dentro seria recortado junto. */
	OBSSceneAutoRelease quadro = obs_scene_create_private("BW ajustar: moldura");
	moldura = quadro.Get();
	if (moldura && copia) {
		OBSDataAutoRelease doXadrez = obs_data_create();
		obs_data_set_string(doXadrez, "file", QT_TO_UTF8(ArquivoDoXadrez()));
		OBSSourceAutoRelease xadrez = obs_source_create_private("image_source", kFundoXadrez, doXadrez);
		struct obs_video_info video = {};
		const bool temVideo = obs_get_video_info(&video);
		OBSDataAutoRelease doBranco = obs_data_create();
		obs_data_set_int(doBranco, "color", 0xFFFFFFFF);
		obs_data_set_int(doBranco, "width", temVideo ? video.base_width : 1280);
		obs_data_set_int(doBranco, "height", temVideo ? video.base_height : 720);
		OBSSourceAutoRelease branco = obs_source_create_private(obs_get_latest_input_type_id("color_source"), kFundoBranco, doBranco);
		if (xadrez) {
			obs_scene_add(moldura, xadrez);
		}
		if (branco) {
			obs_scene_add(moldura, branco);
		}
		obs_scene_add(moldura, obs_scene_get_source(copia));
	}
	previa->DefinirImagens({OBSSource(moldura ? obs_scene_get_source(moldura) : (copia ? obs_scene_get_source(copia) : nullptr))});
	escopos->Olhar(copia ? obs_scene_get_source(copia) : nullptr);

	enchendo = true;
	verAntes->setChecked(false);
	ParaATela(atual);
	enchendo = false;

	Por(copia, atual);
	if (midia.midia) {
		BWTocador::IrPara(obs_scene_get_source(copia), midia.tocando || midia.pausada ? midia.posMs : 0);
	}
	AcertarVista();
	AcertarCaixa();
	blog(LOG_INFO, "[BW ajustar] aberta para '%s'", obs_source_get_name(nova));
	AcertarAviso();
	ConferirPrevia(0);
}

void BWAjustar::AcertarVideo()
{
	if (!copia) {
		return;
	}
	obs_source_t *fonte = obs_scene_get_source(copia);
	BWTocador::Estado e = BWTocador::Ler(fonte);
	e.entraMs = 0; /* aqui não se marca começo: o ponto é só para ver */
	barraDoVideo->Mostrar(e, false);
	/* a cópia só sabe o tamanho do vídeo quando chega o primeiro quadro: aí o corte e o zoom são postos de novo */
	obs_sceneitem_t *peca = PecaDa(copia);
	const uint32_t largura = peca ? obs_source_get_width(obs_sceneitem_get_source(peca)) : 0;
	if (largura != larguraVista) {
		larguraVista = largura;
		if (largura >= 16) {
			Por(copia, verAntes->isChecked() ? BWAjuste() : atual);
			AcertarCaixa();
		}
	}
}

/* ---- arrastar na prévia: só na aba Enquadrar */
void BWAjustar::AcertarCaixa()
{
	const bool pega = copia && paginas->currentIndex() == 1 && !verAntes->isChecked() && vista == 0;
	previa->SoOlhar(!pega);
	if (!pega) {
		previa->DefinirPecas({}, -1);
		return;
	}
	BWArraste::Peca peca;
	peca.nome = T("Imagem");
	peca.caixa = CaixaDa(copia, atual);
	peca.sempre = true; /* imagem nunca estica */
	previa->DefinirPecas({peca}, 0);
}

void BWAjustar::Arrastou(const QRectF &caixa)
{
	Enquadre e;
	if (!copia || !Enquadrar(copia, atual, e)) {
		return;
	}
	const int novo = std::clamp(int(std::lround(caixa.width() / e.fl * 100)), 10, 400);
	const double z = novo / 100.0, l = e.fl * z, a = e.fa * z;
	const double espacoL = z >= 1 ? e.fl : 100, espacoA = z >= 1 ? e.fa : 100;
	const auto parte = [](double onde, double espaco, double tamanho) {
		const double folga = (espaco - tamanho) / 2;
		return std::fabs(folga) < 0.05 ? 0 : std::clamp(int(std::lround(((onde - (100 - espaco) / 2) / folga - 1) * 100)), -100, 100);
	};
	const int lado = parte(caixa.x(), espacoL, l), alto = parte(caixa.y(), espacoA, a);
	enchendo = true;
	zoom->setValue(novo);
	ladoALado->setValue(lado);
	altoEBaixo->setValue(alto);
	enchendo = false;
	Mudou();
}

/* ---- a aba Cor ---- */
static BWCor::Look gCorCopiada;
static bool gTemCorCopiada = false;

void BWAjustar::Dizer(const QString &texto)
{
	AcertarAviso();
	aviso->setText(texto);
	aviso->setVisible(true);
}

void BWAjustar::MontarCor(QWidget *dono)
{
	QVBoxLayout *coluna = new QVBoxLayout(dono);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(8);

	QHBoxLayout *linhaL = new QHBoxLayout();
	linhaL->setSpacing(6);
	looks = new QComboBox(dono);
	looks->setAccessibleName(T("Looks prontos"));
	looks->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	coluna->addWidget(looks);
	QPushButton *salvar = new QPushButton(T("Salvar look"), dono);
	salvar->setAccessibleName(T("Salvar look"));
	salvar->setToolTip(T("Guarda esta cor com um nome, para usar em qualquer câmera e evento"));
	linhaL->addWidget(salvar, 1);
	apagarLook = new QPushButton(T("Apagar"), dono);
	apagarLook->setAccessibleName(T("Apagar look"));
	linhaL->addWidget(apagarLook, 1);
	QPushButton *copiar = new QPushButton(T("Copiar cor"), dono);
	copiar->setToolTip(T("Copia só a cor deste input"));
	linhaL->addWidget(copiar, 1);
	QPushButton *colar = new QPushButton(T("Colar"), dono);
	colar->setAccessibleName(T("Colar cor"));
	colar->setToolTip(T("Põe neste input a cor copiada de outro"));
	linhaL->addWidget(colar, 1);
	coluna->addLayout(linhaL);
	connect(looks, &QComboBox::activated, this, [this](int i) {
		const auto todos = BWCor::Looks();
		if (i >= 1 && i <= int(todos.size())) {
			UsarLook(todos[size_t(i - 1)]);
			apagarLook->setEnabled(todos[size_t(i - 1)].meu);
		}
	});
	const auto daqui = [this]() {
		DaTela();
		BWCor::Look l;
		l.cor = atual.pro;
		l.cor.emVolta = -1;
		l.brilho = atual.brilho;
		l.contraste = atual.contraste;
		l.saturacao = atual.saturacao;
		return l;
	};
	connect(salvar, &QPushButton::clicked, this, [this, daqui]() {
		QInputDialog *d = new QInputDialog(window());
		d->setAttribute(Qt::WA_DeleteOnClose);
		d->setWindowTitle(T("Salvar look"));
		d->setLabelText(T("Nome do look"));
		connect(d, &QInputDialog::textValueSelected, this, [this, daqui](const QString &t) {
			BWCor::Look l = daqui();
			l.nome = t.trimmed().left(40);
			if (l.nome.isEmpty()) {
				return;
			}
			const bool deu = BWCor::SalvarLook(l);
			RefazerLooks();
			if (deu) {
				looks->setCurrentIndex(looks->count() - 1);
				apagarLook->setEnabled(true);
			}
			Dizer(deu ? T("Look %1 guardado.").arg(l.nome) : T("Não consegui guardar o look."));
		});
		d->open();
	});
	connect(apagarLook, &QPushButton::clicked, this, [this]() {
		const QString nome = looks->currentText();
		BWCor::ApagarLook(nome);
		RefazerLooks();
		Dizer(T("Look %1 apagado. A imagem não mudou.").arg(nome));
	});
	connect(copiar, &QPushButton::clicked, this, [this, daqui]() {
		gCorCopiada = daqui();
		gTemCorCopiada = true;
		Dizer(T("Cor copiada. Escolha outro input e toque em Colar."));
	});
	connect(colar, &QPushButton::clicked, this, [this]() {
		if (!gTemCorCopiada) {
			Dizer(T("Ainda não há cor copiada. Toque em Copiar cor num input pronto."));
			return;
		}
		UsarLook(gCorCopiada);
		Dizer(T("Cor colada aqui. Só vai para o ar em Aplicar no ar."));
	});

	QHBoxLayout *linhaP = new QHBoxLayout();
	linhaP->setSpacing(4);
	folhasDaCor = new QStackedWidget(dono);
	QButtonGroup *grupoDasPartes = new QButtonGroup(this), *grupoDosCanais = new QButtonGroup(this);
	const char *const nomes[5] = {"Luz e cor", "Rodas", "Curvas", "LUT", "Detalhe"};
	for (int i = 0; i < 5; i++) {
		partesDaCor[i] = new QPushButton(T(nomes[i]), dono);
		partesDaCor[i]->setObjectName("bwNivel");
		partesDaCor[i]->setCheckable(true);
		grupoDasPartes->addButton(partesDaCor[i]);
		partesDaCor[i]->setAccessibleName(T("Cor: %1").arg(T(nomes[i])));
		connect(partesDaCor[i], &QPushButton::clicked, this, [this, i]() { folhasDaCor->setCurrentIndex(i); });
		linhaP->addWidget(partesDaCor[i], 1);
	}
	partesDaCor[0]->setChecked(true);
	coluna->addLayout(linhaP);
	coluna->addWidget(folhasDaCor, 1);

	const auto folha = [this](QGridLayout *&grade) {
		QScrollArea *rolagem = new QScrollArea(folhasDaCor);
		rolagem->setWidgetResizable(true);
		rolagem->setFrameShape(QFrame::NoFrame);
		rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		QWidget *miolo = new QWidget(rolagem);
		miolo->setObjectName("bwAjustarMiolo");
		rolagem->setWidget(miolo);
		grade = new QGridLayout(miolo);
		grade->setContentsMargins(0, 0, 8, 0);
		grade->setHorizontalSpacing(10);
		grade->setVerticalSpacing(6);
		grade->setColumnStretch(0, 1);
		folhasDaCor->addWidget(rolagem);
		return miolo;
	};
	const auto numero = [this](QGridLayout *grade, int &linha, int qual, const char *nome, int de, int ate, const char *sufixo) {
		numeros[qual] = Deslizante(grade, linha, nome, de, ate, sufixo);
	};
	QGridLayout *g = nullptr;
	int linha = 0;
	QWidget *miolo = folha(g);
	gotasDoBranco = new QPushButton(T("Acertar o branco: toque em algo branco ou cinza"), miolo);
	gotasDoBranco->setAccessibleName(T("Conta-gotas do branco"));
	gotasDoBranco->setCheckable(true);
	gotasDoBranco->setToolTip(T("Ligue e toque, na imagem, numa folha, camisa ou parede que deveria ser branca ou cinza"));
	connect(gotasDoBranco, &QPushButton::toggled, this, [this](bool sim) {
		if (sim) {
			contaGotas->setChecked(false);
		}
		previa->PedirPonto(sim);
		AcertarAviso();
	});
	g->addWidget(gotasDoBranco, linha++, 0, 1, 2);
	numero(g, linha, BWCorPro::Exposicao, "Exposição (100 = 1 ponto)", -300, 300, "");
	contraste = Deslizante(g, linha, "Contraste", -100, 100, "");
	numero(g, linha, BWCorPro::Realces, "Realces", -100, 100, "");
	numero(g, linha, BWCorPro::Sombras, "Sombras", -100, 100, "");
	numero(g, linha, BWCorPro::Brancos, "Brancos", -100, 100, "");
	numero(g, linha, BWCorPro::Pretos, "Pretos", -100, 100, "");
	brilho = Deslizante(g, linha, "Brilho", -100, 100, "");
	numero(g, linha, BWCorPro::Temperatura, "Temperatura (azul a laranja)", -100, 100, "");
	numero(g, linha, BWCorPro::Matiz, "Matiz (verde a magenta)", -100, 100, "");
	numero(g, linha, BWCorPro::Vibracao, "Vibração", -100, 100, "");
	saturacao = Deslizante(g, linha, "Saturação", -100, 100, "");
	g->setRowStretch(linha, 1);

	miolo = folha(g);
	linha = 0;
	{
		const char *const quais[3] = {"Sombras", "Meios-tons", "Realces"};
		for (int i = 0; i < 3; i++) {
			QHBoxLayout *l = new QHBoxLayout();
			l->setSpacing(10);
			rodas[i] = new BWRodaDeCor(T("Roda de cor: %1").arg(T(quais[i])), miolo);
			rodas[i]->setFixedSize(112, 112);
			l->addWidget(rodas[i]);
			QWidget *ladoDaRoda = new QWidget(miolo);
			QGridLayout *gl = new QGridLayout(ladoDaRoda);
			gl->setContentsMargins(0, 0, 0, 0);
			int li = 0;
			QLabel *nome = new QLabel(T(quais[i]), ladoDaRoda);
			nome->setObjectName("bwAjustarParte");
			gl->addWidget(nome, li++, 0);
			niveisDasRodas[i] = Deslizante(gl, li, "Nível", -100, 100, "");
			niveisDasRodas[i]->setAccessibleName(T("Nível: %1").arg(T(quais[i])));
			niveisDasRodas[i]->setMinimumWidth(120);
			gl->setRowStretch(li, 1);
			l->addWidget(ladoDaRoda, 1);
			g->addLayout(l, linha++, 0, 1, 2);
			connect(rodas[i], &BWRodaDeCor::Mudou, this, [this, i](int x, int y) {
				atual.pro.rodas[size_t(i)].x = x;
				atual.pro.rodas[size_t(i)].y = y;
				Mudou();
			});
		}
		g->setRowStretch(linha, 1);
	}

	miolo = folha(g);
	linha = 0;
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		const char *const quais[4] = {"RGB", "Vermelho", "Verde", "Azul"};
		curva = new BWCurva(miolo);
		for (int i = 0; i < 4; i++) {
			canais[i] = new QPushButton(T(quais[i]), miolo);
			canais[i]->setCheckable(true);
			grupoDosCanais->addButton(canais[i]);
			canais[i]->setAccessibleName(T("Curva: %1").arg(T(quais[i])));
			connect(canais[i], &QPushButton::clicked, this, [this, i]() { curva->Canal(i); });
			l->addWidget(canais[i], 1);
		}
		canais[0]->setChecked(true);
		g->addLayout(l, linha++, 0, 1, 2);
		curva->setMinimumHeight(190);
		g->addWidget(curva, linha, 0, 1, 2);
		g->setRowStretch(linha++, 1);
		QHBoxLayout *b = new QHBoxLayout();
		QPushButton *reta = new QPushButton(T("Voltar à reta"), miolo);
		connect(reta, &QPushButton::clicked, this, [this]() {
			for (int i = 0; i < 4; i++) {
				if (canais[i]->isChecked()) {
					atual.pro.curvas[size_t(i)].clear();
				}
			}
			curva->Por(atual.pro.curvas);
			Mudou();
		});
		b->addWidget(reta);
		b->addStretch(1);
		g->addLayout(b, linha++, 0, 1, 2);
		connect(curva, &BWCurva::Mudou, this, [this](int canal, const QVector<QPointF> &pontos) {
			atual.pro.curvas[size_t(canal)] = pontos;
			Mudou();
		});
	}

	miolo = folha(g);
	linha = 0;
	{
		nomeDaLut = new QLabel(miolo);
		nomeDaLut->setObjectName("bwAjustarNome");
		nomeDaLut->setWordWrap(true);
		g->addWidget(nomeDaLut, linha++, 0, 1, 2);
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		QPushButton *abrir = new QPushButton(T("Abrir LUT (.cube)"), miolo);
		QPushButton *tirar = new QPushButton(T("Tirar a LUT"), miolo);
		l->addWidget(abrir, 1);
		l->addWidget(tirar, 1);
		g->addLayout(l, linha++, 0, 1, 2);
		connect(abrir, &QPushButton::clicked, this, [this]() {
			const QString escolhida = QFileDialog::getOpenFileName(window(), T("Escolher a LUT"), QString(), T("LUT (*.cube)"));
			if (escolhida.isEmpty()) {
				return;
			}
			QString erro;
			const QString guardada = BWCor::TrazerLut(escolhida, &erro);
			if (guardada.isEmpty()) {
				Dizer(erro);
				return;
			}
			atual.pro.lut = guardada;
			AcertarCor();
			Mudou();
		});
		connect(tirar, &QPushButton::clicked, this, [this]() {
			atual.pro.lut.clear();
			AcertarCor();
			Mudou();
		});
		numero(g, linha, BWCorPro::LutForca, "Força da LUT", 0, 100, "%");
		QLabel *nota = new QLabel(T("A LUT é copiada para a pasta do programa: pode tirar o pendrive."), miolo);
		nota->setObjectName("bwAjustarNota");
		nota->setWordWrap(true);
		g->addWidget(nota, linha++, 0, 1, 2);
		g->setRowStretch(linha, 1);
	}

	miolo = folha(g);
	linha = 0;
	numero(g, linha, BWCorPro::Nitidez, "Nitidez", 0, 100, "");
	numero(g, linha, BWCorPro::Ruido, "Redução de ruído", 0, 100, "");
	numero(g, linha, BWCorPro::Vinheta, "Escurecer as beiradas", 0, 100, "");
	g->setRowStretch(linha, 1);
	numeros[BWCorPro::LutForca]->setValue(100);
	RefazerLooks();
}

void BWAjustar::RefazerLooks()
{
	if (!looks) {
		return;
	}
	looks->clear();
	looks->addItem(T("Looks prontos"));
	for (const BWCor::Look &l : BWCor::Looks()) {
		looks->addItem(l.nome);
	}
	apagarLook->setEnabled(false);
}

/* só a cor muda; recorte e enquadramento ficam */
void BWAjustar::UsarLook(const BWCor::Look &look)
{
	const int emVoltaDeAntes = atual.pro.emVolta;
	atual.pro = look.cor;
	atual.pro.emVolta = emVoltaDeAntes;
	const bool antes = enchendo;
	enchendo = true;
	brilho->setValue(look.brilho);
	contraste->setValue(look.contraste);
	saturacao->setValue(look.saturacao);
	AcertarCor();
	enchendo = antes;
	Mudou();
}

/* os controles da cor profissional mostram o que está em "atual" */
void BWAjustar::AcertarCor()
{
	const bool antes = enchendo;
	enchendo = true;
	for (int i = 0; i < BWCorPro::TotalDeNumeros; i++) {
		numeros[i]->setValue(atual.pro.n[size_t(i)]);
	}
	for (int i = 0; i < 3; i++) {
		rodas[i]->Por(atual.pro.rodas[size_t(i)].x, atual.pro.rodas[size_t(i)].y);
		niveisDasRodas[i]->setValue(atual.pro.rodas[size_t(i)].nivel);
	}
	curva->Por(atual.pro.curvas);
	const bool falta = !atual.pro.lut.isEmpty() && !QFile::exists(atual.pro.lut);
	nomeDaLut->setText(atual.pro.lut.isEmpty() ? T("Nenhuma LUT")
						   : (falta ? T("Falta o arquivo desta LUT: %1") : QString("%1"))
							     .arg(QFileInfo(atual.pro.lut).completeBaseName().section('-', 0, -2)));
	enchendo = antes;
}

/* Ver imagem ou máscara, e o fundo da prévia. Só mexe na cópia e na moldura: nada disto vai para o ar. */
void BWAjustar::AcertarVista()
{
	for (int i = 0; i < 2; i++) {
		vistas[i]->setChecked(vista == i);
	}
	for (int i = 0; i < 3; i++) {
		fundosDaPrevia[i]->setChecked(fundoDaPrevia == i);
		fundosDaPrevia[i]->setEnabled(vista == 0 && copia);
	}
	if (!copia || !moldura) {
		return;
	}
	obs_source_t *daCopia = obs_scene_get_source(copia);
	OBSSourceAutoRelease filtro = obs_source_get_filter_by_name(daCopia, kFiltroMascara);
	if (vista == 1 && !filtro) {
		/* filtro novo entra por último na fila: age depois do recorte e da cor, que é o que a máscara tem de mostrar */
		filtro = obs_source_create_private("bw_ver_mascara", kFiltroMascara, nullptr);
		if (filtro) {
			obs_source_filter_add(daCopia, filtro);
			obs_source_filter_set_index(daCopia, filtro, 0);
		}
	}
	if (filtro) {
		obs_source_set_enabled(filtro, vista == 1);
	}
	obs_sceneitem_t *doXadrez = obs_scene_find_source(moldura, kFundoXadrez);
	obs_sceneitem_t *doBranco = obs_scene_find_source(moldura, kFundoBranco);
	if (doXadrez) {
		obs_sceneitem_set_visible(doXadrez, vista == 0 && fundoDaPrevia == 0);
	}
	if (doBranco) {
		obs_sceneitem_set_visible(doBranco, vista == 0 && fundoDaPrevia == 2);
	}
	blog(LOG_INFO, "[BW ajustar] previa: ver %s, fundo %s", vista == 1 ? "mascara" : "imagem",
	     fundoDaPrevia == 0 ? "xadrez" : (fundoDaPrevia == 1 ? "preto" : "branco"));
}

/* o quadradinho com a cor do recorte */
void BWAjustar::AcertarAmostra()
{
	int rgb = -1;
	switch (atual.fundo) {
	case 1:
		rgb = 0x1F9D46;
		break;
	case 2:
		rgb = 0x1F4FD8;
		break;
	case 3:
		rgb = 0xD32222;
		break;
	case 4:
		rgb = atual.corPega;
		break;
	default:
		break;
	}
	if (rgb < 0) {
		amostra->setStyleSheet("background: #0B0E15; border: 1px dashed #4A5060; border-radius: 6px;");
		amostra->setAccessibleDescription(T("sem recorte"));
	} else {
		amostra->setStyleSheet(QString("background: #%1; border: 1px solid #F5F1EA; border-radius: 6px;").arg(rgb, 6, 16, QChar('0')));
		amostra->setAccessibleDescription(QString("#%1").arg(rgb, 6, 16, QChar('0')).toUpper());
	}
}

/* ---- "Meus ajustes": só as medidas do recorte (cor do fundo, semelhança, suavidade, reflexo, encolher, opacidade).
 * Guardados com o evento em modules/bw_meus_ajustes, que a exportação do Projeto leva junto. No máximo 8. */
namespace {
struct MeuAjuste {
	QString nome;
	BWAjuste ajuste;
};
QList<MeuAjuste> gMeusAjustes;

void GuardarOuCarregarMeus(obs_data_t *modulos, bool guardando, void *)
{
	if (guardando) {
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const MeuAjuste &m : gMeusAjustes) {
			OBSDataAutoRelease um = obs_data_create();
			obs_data_set_string(um, "nome", m.nome.toUtf8().constData());
			obs_data_set_int(um, "fundo", m.ajuste.fundo);
			obs_data_set_int(um, "cor_pega", m.ajuste.corPega);
			obs_data_set_int(um, "forca", m.ajuste.forca);
			obs_data_set_int(um, "borda", m.ajuste.borda);
			obs_data_set_int(um, "reflexo", m.ajuste.reflexo);
			obs_data_set_int(um, "encolher", m.ajuste.encolher);
			obs_data_set_int(um, "opacidade", m.ajuste.opacidade);
			obs_data_array_push_back(lista, um);
		}
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_array(dados, "lista", lista);
		obs_data_set_obj(modulos, "bw_meus_ajustes", dados);
		return;
	}
	gMeusAjustes.clear();
	OBSDataAutoRelease dados = obs_data_get_obj(modulos, "bw_meus_ajustes");
	OBSDataArrayAutoRelease lista = dados ? obs_data_get_array(dados, "lista") : nullptr;
	const size_t quantos = lista ? obs_data_array_count(lista) : 0;
	for (size_t i = 0; i < quantos && gMeusAjustes.size() < 8; i++) {
		OBSDataAutoRelease um = obs_data_array_item(lista, i);
		MeuAjuste m;
		m.nome = QString::fromUtf8(obs_data_get_string(um, "nome")).trimmed().left(24);
		if (m.nome.isEmpty()) {
			continue;
		}
		m.ajuste.fundo = std::clamp(int(obs_data_get_int(um, "fundo")), 1, 4);
		m.ajuste.corPega = std::clamp(int(obs_data_get_int(um, "cor_pega")), 0, 0xFFFFFF);
		m.ajuste.forca = std::clamp(int(obs_data_get_int(um, "forca")), 0, 100);
		m.ajuste.borda = std::clamp(int(obs_data_get_int(um, "borda")), 0, 100);
		m.ajuste.reflexo = std::clamp(int(obs_data_get_int(um, "reflexo")), 0, 100);
		m.ajuste.encolher = std::clamp(int(obs_data_get_int(um, "encolher")), 0, 100);
		m.ajuste.opacidade = std::clamp(int(obs_data_get_int(um, "opacidade")), 0, 100);
		gMeusAjustes.append(m);
	}
	blog(LOG_INFO, "[BW ajustar] meus ajustes do evento: %d", int(gMeusAjustes.size()));
}
} // namespace

void BWAjustar::InstalarMeusAjustes()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	Registrar();
	obs_frontend_add_save_callback(GuardarOuCarregarMeus, nullptr);
}

void BWAjustar::RefazerMeusAjustes()
{
	if (!linhaDosMeus) {
		return;
	}
	while (linhaDosMeus->count() > 0) {
		QLayoutItem *item = linhaDosMeus->takeAt(0);
		if (item->widget()) {
			item->widget()->deleteLater();
		}
		delete item;
	}
	for (int i = 0; i < gMeusAjustes.size(); i++) {
		QPushButton *botao = new QPushButton(gMeusAjustes.at(i).nome, caixaDosMeus);
		botao->setFocusPolicy(Qt::NoFocus);
		botao->setAccessibleName(T("Meu ajuste: %1").arg(gMeusAjustes.at(i).nome));
		botao->setToolTip(T("Tocar: usa este ajuste. Botão direito: apagar da lista."));
		botao->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(botao, &QPushButton::clicked, this, [this, i]() { UsarMeuAjuste(i); });
		connect(botao, &QPushButton::customContextMenuRequested, this, [this, i, botao](const QPoint &onde) {
			QMenu menu(this);
			QAction *apagar = menu.addAction(T("Apagar \"%1\" dos meus ajustes").arg(gMeusAjustes.value(i).nome));
			if (menu.exec(botao->mapToGlobal(onde)) == apagar && i < gMeusAjustes.size()) {
				blog(LOG_INFO, "[BW ajustar] meu ajuste apagado (sobram %d)", int(gMeusAjustes.size()) - 1);
				gMeusAjustes.removeAt(i);
				RefazerMeusAjustes();
			}
		});
		linhaDosMeus->addWidget(botao);
	}
	QPushButton *salvar = new QPushButton(T("Salvar este ajuste"), caixaDosMeus);
	salvar->setFocusPolicy(Qt::NoFocus);
	connect(salvar, &QPushButton::clicked, this, [this]() { SalvarMeuAjuste(); });
	linhaDosMeus->addWidget(salvar);
	/* o nome é escrito aqui mesmo, sem janela por cima da mesa: aparece ao tocar em "Salvar este ajuste" */
	nomeDoMeu = new QLineEdit(caixaDosMeus);
	nomeDoMeu->setAccessibleName(T("Nome do ajuste"));
	nomeDoMeu->setPlaceholderText(T("Nome (ex.: Meu estúdio, verde)"));
	nomeDoMeu->setMaxLength(24);
	nomeDoMeu->setVisible(false);
	connect(nomeDoMeu, &QLineEdit::returnPressed, this, [this]() { SalvarMeuAjuste(); });
	linhaDosMeus->addWidget(nomeDoMeu, 1);
	guardarOMeu = new QPushButton(T("Guardar"), caixaDosMeus);
	guardarOMeu->setAccessibleName(T("Guardar o ajuste com este nome"));
	guardarOMeu->setFocusPolicy(Qt::NoFocus);
	guardarOMeu->setVisible(false);
	connect(guardarOMeu, &QPushButton::clicked, this, [this]() { SalvarMeuAjuste(); });
	linhaDosMeus->addWidget(guardarOMeu);
	linhaDosMeus->addStretch(1);
}

void BWAjustar::UsarMeuAjuste(int qual)
{
	if (qual < 0 || qual >= gMeusAjustes.size() || !copia) {
		return;
	}
	const BWAjuste &meu = gMeusAjustes.at(qual).ajuste;
	/* só o recorte muda; corte, zoom e cor da fonte ficam como estão */
	BWAjuste novo = atual;
	novo.fundo = meu.fundo;
	novo.corPega = meu.corPega;
	novo.nivel = 3;
	novo.forca = meu.forca;
	novo.borda = meu.borda;
	novo.reflexo = meu.reflexo;
	novo.encolher = meu.encolher;
	novo.opacidade = meu.opacidade;
	atual.fundo = novo.fundo;
	atual.corPega = novo.corPega;
	atual.nivel = 3;
	corPegaAgora = novo.corPega;
	ParaATela(novo);
	Mudou();
	blog(LOG_INFO, "[BW ajustar] meu ajuste %d usado (nada foi para o ar)", qual + 1);
}

void BWAjustar::SalvarMeuAjuste()
{
	DaTela();
	if (atual.fundo == 0) {
		aviso->setText(T("Escolha a cor do fundo antes de salvar um ajuste."));
		return;
	}
	if (gMeusAjustes.size() >= 8) {
		aviso->setText(T("Já são 8 ajustes guardados. Apague um (botão direito nele) para salvar outro."));
		return;
	}
	if (!nomeDoMeu || !nomeDoMeu->isVisible()) {
		if (nomeDoMeu) {
			nomeDoMeu->clear();
			nomeDoMeu->setVisible(true);
			guardarOMeu->setVisible(true);
			nomeDoMeu->setFocus();
		}
		aviso->setText(T("Escreva o nome do ajuste e toque em Guardar."));
		return;
	}
	const QString nome = nomeDoMeu->text().trimmed().left(24);
	if (nome.isEmpty()) {
		aviso->setText(T("Falta o nome do ajuste."));
		return;
	}
	MeuAjuste m;
	m.nome = nome;
	m.ajuste = atual;
	for (int i = 0; i < gMeusAjustes.size(); i++) {
		if (gMeusAjustes.at(i).nome.compare(nome, Qt::CaseInsensitive) == 0) {
			gMeusAjustes.removeAt(i); /* mesmo nome: fica o novo */
			break;
		}
	}
	gMeusAjustes.append(m);
	RefazerMeusAjustes();
	aviso->setText(T("Ajuste guardado com o evento. Nada foi para o ar."));
	blog(LOG_INFO, "[BW ajustar] meu ajuste guardado (%d na lista)", int(gMeusAjustes.size()));
}

void BWAjustar::PorNivel(int nivel)
{
	nivel = std::clamp(nivel, 0, 3);
	atual.nivel = nivel;
	const bool antes = enchendo;
	enchendo = true;
	for (int k = 0; k < 4; k++) {
		niveis[k]->setChecked(k == nivel);
	}
	if (nivel < 3) {
		forca->setValue(kNiveis[nivel][0]);
		borda->setValue(kNiveis[nivel][1]);
		reflexo->setValue(kNiveis[nivel][2]);
	}
	dicaDoNivel->setText(T(kDicas[nivel]));
	enchendo = antes;
	if (!enchendo) {
		Mudou();
	}
}

/* Conta-gotas: com o botão ligado, o toque na prévia pega a cor daquele ponto na imagem ORIGINAL da fonte */
void BWAjustar::PegarCor(double x, double y)
{
	const bool doBranco = gotasDoBranco && gotasDoBranco->isChecked();
	if (!contaGotas || (!contaGotas->isChecked() && !doBranco) || !copia) {
		return;
	}
	/* o toque foi gasto; se o ponto não servir, a prévia volta a pedir */
	previa->PedirPonto(true);
	obs_sceneitem_t *peca = PecaDa(copia);
	obs_source_t *entrada = peca ? obs_sceneitem_get_source(peca) : nullptr;
	if (!entrada) {
		return;
	}
	/* o que se vê é a parte da imagem que sobrou do corte e do zoom: o ponto tocado volta para a imagem inteira */
	struct obs_sceneitem_crop corte = {};
	obs_sceneitem_get_crop(peca, &corte);
	const double largura = double(obs_source_get_width(entrada)), altura = double(obs_source_get_height(entrada));
	if (largura < 16.0 || altura < 16.0) {
		return;
	}
	/* a imagem pode não encher a tela (vídeo em pé, com faixas dos lados): o ponto passa pelo lugar da peça na cena */
	struct matrix4 lugar, volta;
	struct vec3 ponto;
	obs_sceneitem_get_draw_transform(peca, &lugar);
	vec3_set(&ponto, float(x * double(obs_source_get_width(obs_scene_get_source(copia)))),
		 float(y * double(obs_source_get_height(obs_scene_get_source(copia)))), 0.0f);
	if (!matrix4_inv(&volta, &lugar)) {
		return;
	}
	vec3_transform(&ponto, &ponto, &volta);
	const double px = (corte.left + double(ponto.x)) / largura;
	const double py = (corte.top + double(ponto.y)) / altura;
	if (px < 0.0 || px > 1.0 || py < 0.0 || py > 1.0) {
		estadoDaImagem->setStyleSheet("color: #FFB547; font-weight: 600;");
		estadoDaImagem->setText(T("Toque dentro da imagem, no fundo colorido."));
		return;
	}
	const int cor = CorDoPonto(entrada, px, py);
	if (cor < 0) {
		blog(LOG_WARNING, "[BW ajustar] conta-gotas: nao consegui ler a cor do ponto");
		estadoDaImagem->setText(T("Não consegui ler a cor desse ponto. Tente de novo."));
		return;
	}
	blog(LOG_INFO, "[BW ajustar] conta-gotas: cor #%06X pega no ponto %.3f x %.3f da imagem", cor, px, py);
	if (doBranco) {
		BWCor::Equilibrar(cor, atual.pro.n[BWCorPro::Temperatura], atual.pro.n[BWCorPro::Matiz]);
		gotasDoBranco->setChecked(false);
		AcertarCor();
		Mudou();
		Dizer(T("Branco acertado: temperatura %1, matiz %2.").arg(atual.pro.n[BWCorPro::Temperatura]).arg(atual.pro.n[BWCorPro::Matiz]));
		return;
	}
	if (ForcaDaCor(cor) < 0.06) {
		/* cinza, preto ou branco não separa a pessoa do fundo: levaria a imagem inteira */
		estadoDaImagem->setStyleSheet("color: #FFB547; font-weight: 600;");
		estadoDaImagem->setText(T("Esse ponto quase não tem cor. Toque no fundo colorido."));
		return;
	}
	atual.corPega = cor;
	corPegaAgora = cor;
	atual.fundo = 4;
	for (int k = 0; k < 4; k++) {
		fundos[k]->setChecked(false);
	}
	contaGotas->setChecked(false);
	Mudou();
}

/* A3: no PC do dono a prévia ficou BRANCA e parada, e o líder não conseguiu repetir. Branco quer dizer que a
 * tela de vídeo desta janela nunca desenhou. Então: 0,8 s depois de escolher a fonte, anota no registro o estado
 * da tela (existe? tamanho? ligada? quantos desenhos?) e o tamanho da fonte. Se a tela não existe ou não
 * desenhou nada, refaz a tela e confere de novo (até 3 vezes). Só mexe na prévia desta janela. */
void BWAjustar::ConferirPrevia(int tentativa)
{
	if (!previa) {
		return;
	}
	const uint32_t antes = previa->Desenhos();
	const int vez = ++vezDaConferencia;
	QTimer::singleShot(800, this, [this, antes, tentativa, vez]() {
		if (!previa || !aberta || vez != vezDaConferencia) {
			return;
		}
		const uint32_t desenhos = previa->Desenhos() - antes;
		OBSSource fonte = copia ? OBSSource(obs_scene_get_source(copia)) : OBSSource();
		const QSize tamanho = previa->size();
		const bool bem = previa->TemTela() && desenhos > 0;
		blog(bem ? LOG_INFO : LOG_WARNING,
		     "[BW ajustar] previa: tela de video %s, %d x %d, %s; %u desenhos em 0,8 s; fonte %s de %u x %u; tentativa %d",
		     previa->TemTela() ? "existe" : "NAO EXISTE", tamanho.width(), tamanho.height(), previa->isVisible() ? "ligada" : "DESLIGADA",
		     desenhos, fonte ? "presente" : "AUSENTE", fonte ? obs_source_get_width(fonte) : 0, fonte ? obs_source_get_height(fonte) : 0,
		     tentativa + 1);
		if (bem) {
			estadoDaImagem->setStyleSheet("color: #7FE3B0; font-weight: 600;");
			estadoDaImagem->setText(T("Imagem em tempo real"));
		} else if (tentativa < 2) {
			blog(LOG_WARNING, "[BW ajustar] previa sem desenho: refazendo a tela de video desta janela");
			estadoDaImagem->setStyleSheet("color: #FFB547; font-weight: 600;");
			estadoDaImagem->setText(T("A imagem ainda não apareceu. Tentando de novo..."));
			previa->RefazerTela();
			ConferirPrevia(tentativa + 1);
		} else {
			/* D4: se faltar imagem, a tela DIZ, em vez de ficar branca sem explicação */
			estadoDaImagem->setStyleSheet("color: #FF5A5A; font-weight: 700;");
			estadoDaImagem->setText(T("A imagem não apareceu nesta tela. Os ajustes continuam valendo: aplique e confira no NO AR."));
			blog(LOG_WARNING, "[BW ajustar] previa sem imagem depois de 3 tentativas: a tela avisa o operador");
		}
	});
}

void BWAjustar::ParaATela(const BWAjuste &a)
{
	const bool antes = enchendo;
	enchendo = true;
	for (int i = 0; i < 4; i++) {
		fundos[i]->setChecked(a.fundo == i);
		niveis[i]->setChecked(a.nivel == i);
	}
	dicaDoNivel->setText(T(kDicas[std::clamp(a.nivel, 0, 3)]));
	forca->setValue(a.forca);
	borda->setValue(a.borda);
	reflexo->setValue(a.reflexo);
	opacidade->setValue(a.opacidade);
	encolher->setValue(a.encolher);
	zoom->setValue(a.zoom);
	ladoALado->setValue(a.ladoALado);
	altoEBaixo->setValue(a.altoEBaixo);
	for (int i = 0; i < 4; i++) {
		cortes[i]->setValue(a.corte[i]);
	}
	brilho->setValue(a.brilho);
	contraste->setValue(a.contraste);
	saturacao->setValue(a.saturacao);
	giro->setValue(a.giro);
	preencher[0]->setChecked(!a.preencher);
	preencher[1]->setChecked(a.preencher);
	espelhos[0]->setChecked(a.espelharH);
	espelhos[1]->setChecked(a.espelharV);
	emVolta->setChecked(a.pro.emVolta >= 0);
	if (a.pro.emVolta >= 0) {
		BWEstilos::Colorir(corEmVolta, QString("#%1").arg(a.pro.emVolta, 6, 16, QChar('0')).toUpper());
	}
	const BWAjuste guardado = atual;
	atual.pro = a.pro;
	AcertarCor();
	enchendo = antes;
	atual.fundo = a.fundo;
	atual.corPega = a.corPega;
	AcertarAmostra();
	atual = guardado;
}

void BWAjustar::DaTela()
{
	/* o fundo, a cor pega e o nível já estão em "atual": quem muda é o toque no botão, não a leitura das barras */
	atual.forca = forca->value();
	atual.borda = borda->value();
	atual.reflexo = reflexo->value();
	atual.opacidade = opacidade->value();
	atual.encolher = encolher->value();
	atual.zoom = zoom->value();
	atual.ladoALado = ladoALado->value();
	atual.altoEBaixo = altoEBaixo->value();
	for (int i = 0; i < 4; i++) {
		atual.corte[i] = cortes[i]->value();
	}
	atual.brilho = brilho->value();
	atual.contraste = contraste->value();
	atual.saturacao = saturacao->value();
	atual.giro = giro->value();
	for (int i = 0; i < BWCorPro::TotalDeNumeros; i++) {
		atual.pro.n[size_t(i)] = numeros[i]->value();
	}
	for (int i = 0; i < 3; i++) {
		atual.pro.rodas[size_t(i)].nivel = niveisDasRodas[i]->value();
	}
}

/* qualquer controle mexido: só a cópia muda */
void BWAjustar::Mudou()
{
	if (enchendo || !copia) {
		return;
	}
	DaTela();
	AcertarAmostra();
	{
		BWAjuste mostrado = verAntes->isChecked() ? BWAjuste() : atual;
		if (vista == 1) {
			mostrado.pro.emVolta = -1; /* a cor em volta esconderia o recorte na máscara */
		}
		Por(copia, mostrado);
	}
	AcertarCaixa();
	/* a máscara tem de ser sempre o último filtro a agir: um recorte que nasceu agora entraria depois dela */
	if (OBSSourceAutoRelease daMascara = obs_source_get_filter_by_name(obs_scene_get_source(copia), kFiltroMascara)) {
		obs_source_filter_set_index(obs_scene_get_source(copia), daMascara, 0);
	}
	AcertarAviso();
	if (atual != noAr) {
		salvar->start();
	}
}

/* Põe os ajustes no input de verdade. Devolve true se o público já está vendo. */
bool BWAjustar::AplicarEm(obs_source_t *deVerdade, const BWAjuste &ajuste, double largura, double altura)
{
	obs_scene_t *cenaDeVerdade = obs_scene_from_source(deVerdade);
	/* 1) a cena de verdade (é o que fica salvo com o evento). Vídeo parado não sabe o próprio tamanho: vai o da cópia. */
	if (largura > 0.0 && altura > 0.0) {
		GuardarMedida(cenaDeVerdade, largura, altura);
	}
	Por(cenaDeVerdade, ajuste);
	Guardar(deVerdade, ajuste);

	/* 2) o que o público está vendo: com preview e programa, o que está no ar é uma cópia da cena.
	 *    Se a cópia no ar é deste input, recebe os mesmos ajustes agora. */
	OBSSourceAutoRelease saida = obs_get_output_source(0);
	if (!saida) {
		return false;
	}
	OBSSourceAutoRelease ativo = obs_source_get_type(saida) == OBS_SOURCE_TYPE_TRANSITION ? obs_transition_get_active_source(saida)
											       : obs_source_get_ref(saida);
	obs_scene_t *cenaNoAr = ativo ? obs_scene_from_source(ativo) : nullptr;
	if (!cenaNoAr || strcmp(obs_source_get_name(ativo), obs_source_get_name(deVerdade)) != 0) {
		return false;
	}
	if (ativo.Get() != deVerdade) {
		if (largura > 0.0 && altura > 0.0) {
			GuardarMedida(cenaNoAr, largura, altura);
		}
		Por(cenaNoAr, ajuste);
		Guardar(ativo, ajuste);
	}
	return true;
}

void BWAjustar::Aplicar(bool sozinho)
{
	OBSSource deVerdade = OBSGetStrongRef(cena);
	if (!deVerdade || !obs_scene_from_source(deVerdade) || !copia) {
		return;
	}
	DaTela();
	double largura = 0.0, altura = 0.0;
	Medida(copia, largura, altura);
	const bool foiParaOAr = AplicarEm(deVerdade, atual, largura, altura);

	/* quanto pesou: quadros atrasados no segundo seguinte, como a mesa faz na troca de formato */
	if (!sozinho) {
		static int aplicacoes = 0;
		const int numero = ++aplicacoes;
		const uint32_t desenhados = obs_get_total_frames();
		const uint32_t atrasados = obs_get_lagged_frames();
		video_t *video = obs_get_video();
		const uint32_t pulados = video ? video_output_get_skipped_frames(video) : 0;
		QTimer::singleShot(1000, this, [numero, desenhados, atrasados, pulados]() {
			video_t *saidaDeVideo = obs_get_video();
			const uint32_t puladosAgora = saidaDeVideo ? video_output_get_skipped_frames(saidaDeVideo) : 0;
			blog(LOG_INFO,
			     "[BW ajustar] aplicacao n. %d: %u quadros atrasados no desenho e %u pulados na codificacao, em %u quadros (1 s depois de aplicar)",
			     numero, obs_get_lagged_frames() - atrasados, puladosAgora - pulados,
			     obs_get_total_frames() - desenhados);
		});
	}

	noAr = atual;
	aplicadoAs = QDateTime::currentDateTime().toString("HH:mm:ss");
	if (!sozinho) {
		blog(LOG_INFO, "[BW ajustar] '%s': ajustes aplicados%s (fundo %d, zoom %d%%, cortes %d/%d/%d/%d, cor %d/%d/%d)",
		     obs_source_get_name(deVerdade), foiParaOAr ? "; a fonte esta no ar, o publico ja ve" : "; a fonte nao esta no ar",
		     atual.fundo, atual.zoom, atual.corte[0], atual.corte[1], atual.corte[2], atual.corte[3], atual.brilho,
		     atual.contraste, atual.saturacao);
	}
	AcertarAviso();
}

void BWAjustar::AcertarAviso()
{
	QString texto;
	bool pendente = false;
	estavaNoAr = copia && NoArAgora();
	const bool falta = copia && atual != noAr;
	const QString doBotao = estavaNoAr ? T("Aplicar no ar") : (falta ? T("Salvando") : T("Salvo"));
	if (aplicar->text() != doBotao) {
		aplicar->setText(doBotao);
		aplicar->setAccessibleName(doBotao);
	}
	aplicar->setEnabled(estavaNoAr && copia);
	comoEstava->setEnabled(copia && atual != aoAbrir);

	if (!copia) {
		texto = QString();
	} else if (!estavaNoAr) {
		texto = T("Fora do ar: o que você muda aqui fica salvo na hora, e o PREVIEW acompanha.");
	} else if (atual != noAr) {
		pendente = true;
		texto = T("Este input está NO AR: o público só vê a mudança quando você tocar em Aplicar no ar.");
	} else if (!aplicadoAs.isEmpty()) {
		texto = T("Aplicado às %1. O que está aqui é igual ao que vale para o ar.").arg(aplicadoAs);
	} else {
		texto = T("Este input está NO AR: mexa à vontade; o público só vê em Aplicar no ar.");
	}
	if (copia && verAntes->isChecked()) {
		texto = T("Vendo a imagem sem ajustes, só para comparar. ") + texto;
	}
	if (copia && gotasDoBranco && gotasDoBranco->isChecked()) {
		texto = T("Toque, na imagem, em algo que deveria ser branco ou cinza. ") + texto;
	}
	if (copia && contaGotas && contaGotas->isChecked()) {
		texto = T("Conta-gotas ligado: toque no fundo, na imagem, para pegar a cor do recorte. ") + texto;
	}

	aviso->setObjectName(pendente ? "bwAjustarAviso" : "bwAjustarNota");
	aviso->setStyleSheet(pendente ? "color: #FFB547; font-weight: 600;" : "color: #B4B8C2; font-weight: 400;");
	aviso->setText(texto);
	aviso->setAccessibleName(texto);
	aviso->setVisible(!texto.isEmpty());
}
