/******************************************************************************
    BW Estúdio ao vivo: Montar cena, o documento da cena (ver BWCenaDoc.hpp).
******************************************************************************/
#include "BWCenaDoc.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTransform>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace {

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

const double kPi = 3.14159265358979323846;
const int kMaximoDeCamadas = 48;
const qint64 kMaiorImagem = 40 * 1024 * 1024;
const char *const kTipos[] = {"fonte", "fundo", "logo", "placa", "gc", "imagem", "forma"};

double Entre(double v, double menor, double maior, double seRuim)
{
	return std::isfinite(v) ? std::clamp(v, menor, maior) : seRuim;
}

QString CorValida(const QString &texto, const QString &padrao)
{
	const QColor cor(texto);
	return cor.isValid() ? cor.name(QColor::HexRgb).toUpper() : padrao;
}

/* só imagem de verdade, pelo conteúdo e não pela terminação */
QString TerminacaoDaImagem(const QByteArray &dados)
{
	if (dados.startsWith("\x89PNG")) {
		return "png";
	}
	if (dados.startsWith("\xFF\xD8\xFF")) {
		return "jpg";
	}
	if (dados.startsWith("RIFF") && dados.mid(8, 4) == "WEBP") {
		return "webp";
	}
	if (dados.startsWith("BM")) {
		return "bmp";
	}
	return QString();
}

QImage AbrirImagem(const QString &arquivo)
{
	if (arquivo.isEmpty()) {
		return QImage();
	}
	QImageReader leitor(arquivo);
	leitor.setAutoTransform(true);
	const QSize inteira = leitor.size();
	/* foto de câmera de 50 milhões de pontos não precisa entrar inteira na placa de vídeo */
	if (inteira.isValid() && std::max(inteira.width(), inteira.height()) > 3840) {
		leitor.setScaledSize(inteira.scaled(3840, 3840, Qt::KeepAspectRatio));
	}
	return leitor.read();
}

/* degradê reto com o mesmo ângulo do CSS (0 = para cima, 90 = para a direita) */
QLinearGradient Reto(double graus, double l, double a)
{
	const double r = graus * kPi / 180.0;
	const double sx = std::sin(r), sy = -std::cos(r);
	const double meio = (std::fabs(l * std::sin(r)) + std::fabs(a * std::cos(r))) / 2.0;
	return QLinearGradient(l / 2 - sx * meio, a / 2 - sy * meio, l / 2 + sx * meio, a / 2 + sy * meio);
}

QColor Com(QColor cor, int alfa)
{
	cor.setAlpha(alfa);
	return cor;
}

double AteOCanto(double cx, double cy, double l, double a)
{
	return std::hypot(std::max(cx, l - cx), std::max(cy, a - cy));
}

void Luz(QPainter &p, double cx, double cy, double raio, const QColor &cor, double fim, double achata, const QRectF &tudo)
{
	p.save();
	p.translate(cx, cy);
	p.scale(1.0, achata);
	QRadialGradient g(QPointF(0, 0), raio);
	g.setColorAt(0, cor);
	/* curva suave até sumir: sem ela aparece um anel no fim da luz */
	for (int i = 1; i < 12; i++) {
		const double t = double(i) / 12.0;
		g.setColorAt(t * fim, Com(cor, int(cor.alpha() * (0.5 + 0.5 * std::cos(kPi * t)) + 0.5)));
	}
	g.setColorAt(fim, Com(cor, 0));
	g.setColorAt(1, Com(cor, 0));
	QTransform volta;
	volta.scale(1.0, 1.0 / achata);
	p.fillRect(volta.mapRect(tudo.translated(-cx, -cy)), g);
	p.restore();
}

/* Degradê escuro em 8 bits vira degrau na transmissão. Um grão de meio ponto, sempre igual, desmancha o degrau. */
void Grao(QImage &img)
{
	uint32_t n = 0x9E3779B9u;
	for (int y = 0; y < img.height(); y++) {
		QRgb *linha = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < img.width(); x++) {
			n ^= n << 13;
			n ^= n >> 17;
			n ^= n << 5;
			const int g = int(n >> 30) - 1; /* -1, 0, 1 ou 2 */
			const int d = g == 2 ? 0 : g;
			const QRgb c = linha[x];
			linha[x] = qRgb(std::clamp(qRed(c) + d, 0, 255), std::clamp(qGreen(c) + d, 0, 255),
					std::clamp(qBlue(c) + d, 0, 255));
		}
	}
}

QFont Letra(double altura, int peso)
{
	QFont letra;
	letra.setFamilies({"Inter", "Open Sans", "Segoe UI", "Arial"});
	letra.setPixelSize(std::max(1, int(std::lround(altura))));
	letra.setWeight(QFont::Weight(peso));
	letra.setHintingPreference(QFont::PreferNoHinting);
	return letra;
}

/* escreve numa linha só, diminuindo a letra até caber: nome comprido nunca sai da caixa */
double Escrever(QPainter &p, const QRectF &onde, const QString &texto, double altura, int peso, const QColor &cor, int alinhar)
{
	QFont letra = Letra(altura, peso);
	const double precisa = QFontMetricsF(letra).horizontalAdvance(texto);
	if (precisa > onde.width() && precisa > 0) {
		letra = Letra(std::floor(altura * onde.width() / precisa), peso);
	}
	p.setFont(letra);
	p.setPen(cor);
	p.drawText(onde, alinhar | Qt::TextSingleLine, texto);
	return letra.pixelSize();
}

QImage Tela(const QSize &tamanho)
{
	QImage img(tamanho.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	return img;
}

/* os modelos do desenho MontarCena: papel, esquerda, cima, largura, altura, borda */
struct Peca {
	const char *papel;
	double x, y, l, a;
	int borda;
};

struct Receita {
	const char *nome;
	std::vector<Peca> pecas;
};

const std::vector<Receita> &Receitas()
{
	static const std::vector<Receita> todas = {
		{"Completa, pessoa à esquerda",
		 {{"fundo", 0, 0, 100, 100, 0},
		  {"slides", 29, 12, 68, 68, 1},
		  {"corte", 3, 12, 24, 48, 1},
		  {"libras", 3, 63, 24, 32, 1},
		  {"logo", 29, 3, 14, 7, 0},
		  {"aovivo", 86, 3, 11, 6, 0},
		  {"gc", 29, 83, 46, 12, 0}}},
		{"Completa, pessoa à direita",
		 {{"fundo", 0, 0, 100, 100, 0},
		  {"slides", 3, 12, 68, 68, 1},
		  {"corte", 73, 12, 24, 48, 1},
		  {"libras", 73, 63, 24, 32, 1},
		  {"logo", 3, 3, 14, 7, 0},
		  {"aovivo", 86, 3, 11, 6, 0},
		  {"gc", 3, 83, 46, 12, 0}}},
		{"Evento completo",
		 {{"fundo", 0, 0, 100, 100, 0},
		  {"slides", 3, 13, 62, 62, 0},
		  {"corte", 67, 13, 30, 30, 0},
		  {"libras", 67, 46, 30, 30, 0},
		  {"logo", 3, 3, 14, 7, 0},
		  {"aovivo", 86, 3, 11, 6, 0},
		  {"gc", 3, 80, 46, 13, 0}}},
		{"Palestra e palestrante em pé",
		 {{"fundo", 0, 0, 100, 100, 0}, {"slides", 0, 13, 74, 74, 1}, {"corte", 74, 13, 26, 74, 1}}},
		{"Palestrante em pé à esquerda",
		 {{"fundo", 0, 0, 100, 100, 0}, {"slides", 30, 16, 68, 68, 1}, {"corte", 2, 16, 27, 68, 1}}},
		{"Corte limpo da mesa", {{"corte", 0, 0, 100, 100, 0}}},
		{"Slides e palestrante", {{"slides", 0, 0, 100, 100, 0}, {"palestrante", 70, 66, 28, 28, 0}}},
		{"Slides e Libras", {{"slides", 0, 0, 100, 100, 0}, {"libras", 74, 62, 26, 26, 0}}},
		{"Palestrante e Libras", {{"corte", 0, 0, 100, 100, 0}, {"libras", 74, 62, 26, 26, 0}}},
		{"Slides, palestrante e Libras",
		 {{"fundo", 0, 0, 100, 100, 0},
		  {"slides", 2, 14, 68, 68, 0},
		  {"palestrante", 72, 14, 26, 26, 0},
		  {"libras", 72, 56, 26, 26, 0}}},
		{"Lado a lado",
		 {{"fundo", 0, 0, 100, 100, 0}, {"corte", 1, 25, 48.5, 48.5, 0}, {"slides", 50.5, 25, 48.5, 48.5, 0}}},
		{"Reunião e palestrante", {{"zoom", 0, 0, 100, 100, 0}, {"corte", 70, 66, 28, 28, 0}}},
		{"Reunião e slides",
		 {{"fundo", 0, 0, 100, 100, 0}, {"slides", 2, 14, 68, 68, 0}, {"zoom", 72, 14, 26, 26, 0}}},
		{"Tela de espera", {{"espera", 0, 0, 100, 100, 0}}},
		{"Em branco", {}},
	};
	return todas;
}

struct Papel {
	const char *chave;
	const char *nome;
	const char *cor;
	BWCamada::Tipo tipo;
};

const Papel kPapeis[] = {
	{"corte", "Câmera principal", "#FFB547", BWCamada::Fonte},
	{"slides", "Tela do palestrante", "#F5F1EA", BWCamada::Fonte},
	{"libras", "Libras", "#7FE0B0", BWCamada::Fonte},
	{"palestrante", "Câmera do palestrante", "#3FD0E0", BWCamada::Fonte},
	{"zoom", "Reunião", "#8B7BE0", BWCamada::Fonte},
	{"espera", "Tela de espera", "#6C7480", BWCamada::Fonte},
	{"fundo", "Fundo", "#3A2F6B", BWCamada::Fundo},
	{"logo", "Logo", "#FFFFFF", BWCamada::Logo},
	{"aovivo", "Placa AO VIVO", "#C4262E", BWCamada::Placa},
	{"gc", "GC: nome e cargo", "#FFB547", BWCamada::GC},
};

BWCenaDoc Montar(const Receita &receita)
{
	BWCenaDoc cena;
	cena.nome = T(receita.nome);
	for (const Peca &peca : receita.pecas) {
		BWCamada c;
		for (const Papel &papel : kPapeis) {
			if (qstrcmp(papel.chave, peca.papel) == 0) {
				c.papel = T(papel.nome);
				c.tipo = papel.tipo;
			}
		}
		c.id = BWCenaDoc::NovoId();
		c.x = peca.x;
		c.y = peca.y;
		c.l = peca.l;
		c.a = peca.a;
		c.espessura = peca.borda ? 8 : 0;
		if (c.tipo == BWCamada::Placa) {
			c.texto1 = "AO VIVO";
		}
		if (c.tipo == BWCamada::Fundo) {
			/* travado: quem arrasta uma janela não leva o fundo junto sem querer */
			c.fundo = 1;
			c.travada = true;
		}
		cena.camadas.push_back(c);
	}
	return cena;
}

} // namespace

/* ------------------------------------------------------------------------- */

QString BWCamada::Nome() const
{
	if (!papel.isEmpty()) {
		return papel;
	}
	if (!fonte.isEmpty()) {
		return fonte;
	}
	static const char *const nomes[] = {"Janela", "Fundo", "Logo", "Placa", "GC: nome e cargo", "Imagem", "Forma"};
	return T(nomes[int(tipo)]);
}

QString BWCenaDoc::NovoId()
{
	return QUuid::createUuid().toString(QUuid::Id128);
}

int BWCenaDoc::Achar(const QString &id) const
{
	for (size_t i = 0; i < camadas.size(); i++) {
		if (camadas[i].id == id) {
			return int(i);
		}
	}
	return -1;
}

QJsonObject BWCenaDoc::Json(bool paraLevar, QStringList *ficouDeFora) const
{
	QJsonArray lista;
	QJsonObject imagens;
	for (const BWCamada &c : camadas) {
		QJsonObject o;
		o["id"] = c.id;
		o["tipo"] = kTipos[int(c.tipo)];
		o["papel"] = c.Nome();
		o["x"] = c.x;
		o["y"] = c.y;
		o["l"] = c.l;
		o["a"] = c.a;
		o["mascara"] = int(c.mascara);
		/* "borda" fica para uma versão antiga do programa conseguir abrir a cena */
		o["borda"] = c.espessura <= 0 ? 0 : (c.espessura <= 12 ? 1 : 2);
		o["espessura"] = c.espessura;
		o["cantos"] = c.cantos;
		o["desenho"] = c.desenho;
		o["opacidade"] = c.opacidade;
		o["suave"] = c.suave;
		o["espelhar"] = c.espelhar;
		o["forcaDaSombra"] = c.forcaDaSombra;
		o["corDaBorda"] = c.corDaBorda;
		o["sombra"] = c.sombra;
		o["oculta"] = c.oculta;
		o["travada"] = c.travada;
		o["som"] = c.som;
		o["focoX"] = c.focoX;
		o["focoY"] = c.focoY;
		o["zoom"] = c.zoom;
		if (c.corte[0] > 0 || c.corte[1] > 0 || c.corte[2] > 0 || c.corte[3] > 0) {
			o["corte"] = QJsonArray{c.corte[0], c.corte[1], c.corte[2], c.corte[3]};
		}
		if (c.tipo == BWCamada::Forma) {
			o["estilo"] = c.estilo;
			o["furo"] = c.furo;
			o["cor1"] = c.cor1;
		}
		if (c.tipo == BWCamada::Fundo) {
			o["fundo"] = c.fundo;
			o["cor1"] = c.cor1;
			o["cor2"] = c.cor2;
		}
		o["texto1"] = c.texto1;
		o["texto2"] = c.texto2;
		if (!paraLevar) {
			o["fonte"] = c.fonte;
			o["fonteUuid"] = c.fonteUuid;
			o["arquivo"] = c.arquivo;
		} else if (!c.arquivo.isEmpty()) {
			QFile arq(c.arquivo);
			QByteArray dados;
			if (!(c.tipo == BWCamada::Fundo && c.fundo == BWCamada::FundoVideo) && arq.size() <= kMaiorImagem &&
			    arq.open(QIODevice::ReadOnly)) {
				dados = arq.readAll();
			}
			const QString fim = TerminacaoDaImagem(dados);
			if (fim.isEmpty()) {
				if (ficouDeFora) {
					*ficouDeFora << c.Nome();
				}
			} else {
				const QString chave =
					QString::fromLatin1(QCryptographicHash::hash(dados, QCryptographicHash::Sha256).toHex()) + "." + fim;
				imagens[chave] = QString::fromLatin1(dados.toBase64());
				o["imagem"] = chave;
			}
		}
		lista.append(o);
	}
	QJsonObject tudo;
	tudo["bwCena"] = 1;
	tudo["nome"] = nome;
	tudo["som"] = som;
	tudo["camadas"] = lista;
	if (paraLevar) {
		tudo["imagens"] = imagens;
	}
	return tudo;
}

/* O arquivo pode ter vindo de outra pessoa: nada entra sem conferir o tamanho e o tipo */
bool BWCenaDoc::Ler(const QJsonObject &json, BWCenaDoc &saida, const QString &pastaDasImagens)
{
	if (json["bwCena"].toInt() != 1 || !json["camadas"].isArray()) {
		return false;
	}
	BWCenaDoc cena;
	cena.nome = json["nome"].toString().simplified().left(80);
	cena.som = json["som"].toInt(SomDaCena) == SomPrincipal ? SomPrincipal : SomDaCena;
	const QJsonArray lista = json["camadas"].toArray();
	const QJsonObject imagens = json["imagens"].toObject();
	const bool deFora = json.contains("imagens");
	for (const QJsonValue &v : lista) {
		if (int(cena.camadas.size()) >= kMaximoDeCamadas) {
			break;
		}
		const QJsonObject o = v.toObject();
		int tipo = -1;
		for (int i = 0; i < int(sizeof(kTipos) / sizeof(kTipos[0])); i++) {
			if (o["tipo"].toString() == QLatin1String(kTipos[i])) {
				tipo = i;
			}
		}
		if (tipo < 0) {
			continue;
		}
		BWCamada c;
		c.tipo = BWCamada::Tipo(tipo);
		c.id = o["id"].toString().left(64);
		if (c.id.isEmpty() || cena.Achar(c.id) >= 0) {
			c.id = NovoId();
		}
		c.papel = o["papel"].toString().simplified().left(80);
		c.l = Entre(o["l"].toDouble(100), 1, 200, 100);
		c.a = Entre(o["a"].toDouble(100), 1, 200, 100);
		c.x = Entre(o["x"].toDouble(), -200, 200, 0);
		c.y = Entre(o["y"].toDouble(), -200, 200, 0);
		c.mascara = BWCamada::Mascara(std::clamp(o["mascara"].toInt(), 0, 3));
		/* cena de antes da espessura livre: 1 era a fina, 2 a grossa */
		const int antiga = o["borda"].toInt();
		c.espessura = Entre(o["espessura"].toDouble(antiga >= 2 ? 18 : (antiga == 1 ? 8 : 0)), 0, 200, 0);
		c.cantos = Entre(o["cantos"].toDouble(-1), -1, 100, -1);
		c.desenho = std::clamp(o["desenho"].toInt(BWCamada::Elipse), 0, int(BWCamada::TotalDeDesenhos) - 1);
		c.estilo = std::clamp(o["estilo"].toInt(BWCamada::Contorno), 0, 2);
		c.furo = Entre(o["furo"].toDouble(80), 5, 100, 80);
		c.opacidade = Entre(o["opacidade"].toDouble(100), 0, 100, 100);
		c.suave = Entre(o["suave"].toDouble(0), 0, 100, 0);
		c.espelhar = o["espelhar"].toBool();
		c.forcaDaSombra = Entre(o["forcaDaSombra"].toDouble(65), 0, 100, 65);
		c.corDaBorda = CorValida(o["corDaBorda"].toString(), "#FFFFFF");
		c.sombra = o["sombra"].toBool();
		c.oculta = o["oculta"].toBool();
		c.travada = o["travada"].toBool();
		c.som = o["som"].toBool(true);
		{
			const QJsonArray corte = o["corte"].toArray();
			for (int k = 0; k < 4 && k < corte.size(); k++) {
				c.corte[k] = Entre(corte[k].toDouble(), 0, 48, 0);
			}
		}
		c.focoX = Entre(o["focoX"].toDouble(0.5), 0, 1, 0.5);
		c.focoY = Entre(o["focoY"].toDouble(0.5), 0, 1, 0.5);
		c.zoom = Entre(o["zoom"].toDouble(1), 1, 4, 1);
		const int fundo = o["fundo"].toInt();
		c.fundo = (fundo >= 0 && fundo < 16) || fundo == BWCamada::FundoImagem || fundo == BWCamada::FundoVideo ? fundo : 0;
		c.cor1 = CorValida(o["cor1"].toString(), c.cor1);
		c.cor2 = CorValida(o["cor2"].toString(), c.cor2);
		c.texto1 = o["texto1"].toString().simplified().left(120);
		c.texto2 = o["texto2"].toString().simplified().left(120);
		if (!deFora) {
			c.fonte = o["fonte"].toString().left(300);
			c.fonteUuid = o["fonteUuid"].toString().left(64);
			c.arquivo = o["arquivo"].toString().left(4000);
		} else if (o.contains("imagem") && !pastaDasImagens.isEmpty()) {
			const QByteArray dados = QByteArray::fromBase64(imagens[o["imagem"].toString()].toString().toLatin1());
			const QString fim = dados.size() <= kMaiorImagem ? TerminacaoDaImagem(dados) : QString();
			if (!fim.isEmpty()) {
				/* o nome é a conta do conteúdo, feita aqui: nome vindo do arquivo nunca vira caminho */
				const QString caminho =
					QDir(pastaDasImagens)
						.filePath(QString::fromLatin1(
								  QCryptographicHash::hash(dados, QCryptographicHash::Sha256).toHex()) +
							  "." + fim);
				QDir().mkpath(pastaDasImagens);
				QFile arq(caminho);
				if (arq.exists() || (arq.open(QIODevice::WriteOnly) && arq.write(dados) == dados.size())) {
					c.arquivo = caminho;
				}
			}
		}
		if (c.tipo == BWCamada::Fundo && c.fundo >= 100 && c.arquivo.isEmpty()) {
			/* travado: quem arrasta uma janela não leva o fundo junto sem querer */
			c.fundo = 1;
			c.travada = true;
		}
		cena.camadas.push_back(c);
	}
	saida = cena;
	return true;
}

QByteArray BWCenaDoc::Texto() const
{
	return QJsonDocument(Json()).toJson(QJsonDocument::Compact);
}

bool BWCenaDoc::DoTexto(const QByteArray &texto, BWCenaDoc &saida)
{
	const QJsonDocument doc = QJsonDocument::fromJson(texto);
	return doc.isObject() && Ler(doc.object(), saida);
}

/* ------------------------------------------------------------------------- */

const std::vector<BWModeloDeCena> &BWCenaPintura::Modelos()
{
	static const std::vector<BWModeloDeCena> modelos = []() {
		std::vector<BWModeloDeCena> lista;
		for (const Receita &receita : Receitas()) {
			lista.push_back({T(receita.nome), Montar(receita)});
		}
		return lista;
	}();
	return modelos;
}

const std::vector<BWCorDeFundo> &BWCenaPintura::Cores()
{
	static const std::vector<BWCorDeFundo> cores = {
		{"Roxo", "#2A2252", "#6A48C8"},    {"Azul", "#14307F", "#3F7BFF"},     {"Marinho", "#0A1730", "#24508F"},
		{"Petróleo", "#07333B", "#1C8C99"}, {"Verde", "#0F4A3A", "#2FAE83"},    {"Limão", "#33430F", "#A4C639"},
		{"Âmbar", "#7A4300", "#FFB547"},   {"Laranja", "#7A2A0C", "#F0703A"},  {"Vermelho", "#5E0F18", "#D3363F"},
		{"Rosa", "#5A1440", "#E0559B"},    {"Cinza", "#262B36", "#6C7480"},    {"Preto", "#06080D", "#343B4B"},
		{"Claro", "#CDD3DF", "#FFFFFF"},
	};
	return cores;
}

QStringList BWCenaPintura::Fundos()
{
	return {T("Liso"),          T("Degradê"), T("Vertical"), T("Luz central"), T("Dois focos"), T("Aurora"), T("Faixa"),
		T("Corte diagonal"), T("Listras"), T("Pontos"),   T("Grade"),       T("Ondas"),      T("Raios"),  T("Moldura"),
		T("Xadrez"),         T("Horizonte")};
}

QStringList BWCenaPintura::Desenhos()
{
	return {T("Retângulo"), T("Elipse"),  T("Triângulo"),       T("Losango"), T("Pentágono"), T("Hexágono"),
		T("Octógono"),  T("Estrela"), T("Faixa inclinada"), T("Porta"),   T("Seta"),      T("Coração")};
}

QPainterPath BWCenaPintura::Caminho(int desenho, const QRectF &r, double cantos)
{
	const double c = std::clamp(cantos, 0.0, 100.0) / 100.0;
	QPainterPath forma;
	std::vector<QPointF> p;
	const auto regular = [&](int pontas, double dentro) {
		/* polígono de lados iguais, esticado até encostar nos quatro lados da caixa */
		const int n = dentro > 0 ? pontas * 2 : pontas;
		double x0 = 9, x1 = -9, y0 = 9, y1 = -9;
		for (int i = 0; i < n; i++) {
			const double raio = dentro > 0 && i % 2 ? dentro : 1.0;
			const double g = 2 * kPi * i / n;
			p.emplace_back(raio * std::sin(g), -raio * std::cos(g));
			x0 = std::min(x0, p.back().x());
			x1 = std::max(x1, p.back().x());
			y0 = std::min(y0, p.back().y());
			y1 = std::max(y1, p.back().y());
		}
		for (QPointF &q : p) {
			q = QPointF((q.x() - x0) / (x1 - x0), (q.y() - y0) / (y1 - y0));
		}
	};
	switch (desenho) {
	case BWCamada::Elipse:
		forma.addEllipse(r);
		return forma;
	case BWCamada::Porta: {
		/* embaixo reta, em cima meia volta; os cantos de baixo arredondam */
		const double arco = std::min(r.height() * 0.6, r.width() / 2);
		const double q = c * std::min(r.width() / 2, r.height() - arco);
		forma.moveTo(r.left(), r.top() + arco);
		forma.arcTo(QRectF(r.left(), r.top(), r.width(), arco * 2), 180, -180);
		forma.lineTo(r.right(), r.bottom() - q);
		forma.quadTo(r.bottomRight(), QPointF(r.right() - q, r.bottom()));
		forma.lineTo(r.left() + q, r.bottom());
		forma.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - q));
		forma.closeSubpath();
		return forma;
	}
	case BWCamada::Coracao: {
		const auto em = [&](double x, double y) { return QPointF(r.left() + x * r.width(), r.top() + y * r.height()); };
		forma.moveTo(em(0.5, 1.0));
		forma.cubicTo(em(0.12, 0.72), em(0.0, 0.50), em(0.0, 0.29));
		forma.cubicTo(em(0.0, 0.10), em(0.13, 0.0), em(0.27, 0.0));
		forma.cubicTo(em(0.37, 0.0), em(0.46, 0.06), em(0.5, 0.17));
		forma.cubicTo(em(0.54, 0.06), em(0.63, 0.0), em(0.73, 0.0));
		forma.cubicTo(em(0.87, 0.0), em(1.0, 0.10), em(1.0, 0.29));
		forma.cubicTo(em(1.0, 0.50), em(0.88, 0.72), em(0.5, 1.0));
		forma.closeSubpath();
		return forma;
	}
	case BWCamada::Triangulo:
		p = {{0.5, 0}, {1, 1}, {0, 1}};
		break;
	case BWCamada::Losango:
		p = {{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}};
		break;
	case BWCamada::Pentagono:
		regular(5, 0);
		break;
	case BWCamada::Hexagono:
		p = {{0.25, 0}, {0.75, 0}, {1, 0.5}, {0.75, 1}, {0.25, 1}, {0, 0.5}};
		break;
	case BWCamada::Octogono: {
		const double k = 0.29289;
		p = {{k, 0}, {1 - k, 0}, {1, k}, {1, 1 - k}, {1 - k, 1}, {k, 1}, {0, 1 - k}, {0, k}};
		break;
	}
	case BWCamada::Estrela:
		regular(5, 0.45);
		break;
	case BWCamada::Faixa:
		p = {{0.22, 0}, {1, 0}, {0.78, 1}, {0, 1}};
		break;
	case BWCamada::Seta:
		p = {{0, 0.27}, {0.56, 0.27}, {0.56, 0}, {1, 0.5}, {0.56, 1}, {0.56, 0.73}, {0, 0.73}};
		break;
	default: {
		const double raio = c * std::min(r.width(), r.height()) / 2;
		forma.addRoundedRect(r, raio, raio);
		return forma;
	}
	}
	for (QPointF &q : p) {
		q = QPointF(r.left() + q.x() * r.width(), r.top() + q.y() * r.height());
	}
	/* cada ponta vira uma curva que começa no lado de antes e acaba no de depois */
	const size_t n = p.size();
	for (size_t i = 0; i < n; i++) {
		const QPointF antes = p[(i + n - 1) % n], aqui = p[i], depois = p[(i + 1) % n];
		const double la = std::hypot(antes.x() - aqui.x(), antes.y() - aqui.y());
		const double ld = std::hypot(depois.x() - aqui.x(), depois.y() - aqui.y());
		const double corte = c * std::min(la, ld) / 2;
		const QPointF entra = la > 0 ? aqui + (antes - aqui) * (corte / la) : aqui;
		const QPointF sai = ld > 0 ? aqui + (depois - aqui) * (corte / ld) : aqui;
		if (i == 0) {
			forma.moveTo(entra);
		} else {
			forma.lineTo(entra);
		}
		if (corte > 0.01) {
			forma.quadTo(aqui, sai);
		}
	}
	forma.closeSubpath();
	return forma;
}

QPainterPath BWCenaPintura::CaminhoDa(const BWCamada &c, const QSizeF &tamanho)
{
	const QRectF caixa(QPointF(0, 0), tamanho);
	if (c.tipo == BWCamada::Fonte) {
		return c.mascara == BWCamada::PorDesenho ? Caminho(c.desenho, caixa, c.cantos) : QPainterPath();
	}
	if (c.tipo != BWCamada::Forma) {
		return QPainterPath();
	}
	if (c.estilo != BWCamada::Vazada) {
		/* a linha do contorno fica toda dentro da caixa */
		const double meia = c.estilo == BWCamada::Contorno
					    ? std::min(c.espessura * 0.5, std::min(tamanho.width(), tamanho.height()) * 0.24)
					    : 0.0;
		return Caminho(c.desenho, caixa.adjusted(meia, meia, -meia, -meia), c.cantos);
	}
	/* o furo: retângulo, faixa e porta acompanham a caixa; os outros não deformam */
	const double k = c.furo / 100.0;
	double l = tamanho.width() * k, a = tamanho.height() * k;
	if (c.desenho != BWCamada::Retangulo && c.desenho != BWCamada::Faixa && c.desenho != BWCamada::Porta) {
		l = a = std::min(l, a);
	}
	return Caminho(c.desenho, QRectF((tamanho.width() - l) / 2, (tamanho.height() - a) / 2, l, a), c.cantos);
}

bool BWCenaPintura::Cobre(const BWCamada &c, const QPointF &ponto, const QSizeF &tamanho)
{
	const QPainterPath forma = CaminhoDa(c, tamanho);
	if (forma.isEmpty()) {
		return true;
	}
	const QPointF aqui(ponto.x() * tamanho.width(), ponto.y() * tamanho.height());
	if (c.tipo == BWCamada::Forma && c.estilo == BWCamada::Contorno) {
		QPainterPathStroker linha;
		/* linha fina também dá para pegar */
		linha.setWidth(std::max(26.0, c.espessura));
		return linha.createStroke(forma).contains(aqui);
	}
	const bool dentro = forma.contains(aqui);
	return c.tipo == BWCamada::Forma && c.estilo == BWCamada::Vazada ? !dentro : dentro;
}

QImage BWCenaPintura::Fundo(int qual, const QColor &a, const QColor &b, const QSize &tamanho)
{
	QImage img(tamanho.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
	img.fill(a);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	const double l = img.width(), h = img.height();
	const QRectF tudo(0, 0, l, h);
	const double um = l / 100.0;
	bool suave = false;

	switch (qual) {
	case 1: { /* Degradê */
		QLinearGradient g = Reto(135, l, h);
		g.setColorAt(0, a);
		g.setColorAt(1, b);
		p.fillRect(tudo, g);
		suave = true;
		break;
	}
	case 2: { /* Vertical */
		QLinearGradient g(0, 0, 0, h);
		g.setColorAt(0, b);
		g.setColorAt(0.75, a);
		p.fillRect(tudo, g);
		suave = true;
		break;
	}
	case 3: /* Luz central */
		Luz(p, l * 0.5, h * 0.45, AteOCanto(l * 0.5, h * 0.45, l, h), b, 0.7, 1.0, tudo);
		suave = true;
		break;
	case 4: /* Dois focos */
		Luz(p, l * 0.12, 0, AteOCanto(l * 0.12, 0, l, h), b, 0.45, 1.0, tudo);
		Luz(p, l * 0.88, 0, AteOCanto(l * 0.88, 0, l, h), b, 0.45, 1.0, tudo);
		suave = true;
		break;
	case 5: /* Aurora */
		Luz(p, l * 0.85, h * 0.15, l * 1.2, Com(b, 0x99), 0.5, h / l, tudo);
		Luz(p, l * 0.2, h * 0.9, l * 1.13, b, 0.55, h / l, tudo);
		suave = true;
		break;
	case 6: /* Faixa */
		p.fillRect(QRectF(0, h * 0.82, l, h * 0.18), b);
		break;
	case 7: { /* Corte diagonal */
		QPainterPath forma;
		forma.moveTo(l * 0.70, 0);
		forma.lineTo(l, 0);
		forma.lineTo(l, h);
		forma.lineTo(l * 0.70 - h * std::tan(25.0 * kPi / 180.0), h);
		forma.closeSubpath();
		p.fillPath(forma, b);
		break;
	}
	case 8: { /* Listras */
		const double passo = um * 5.0;
		p.setPen(QPen(Com(b, 0x55), passo * 0.5, Qt::SolidLine, Qt::FlatCap));
		const double lado = passo * std::sqrt(2.0);
		for (double x = -h; x < l + h; x += lado) {
			p.drawLine(QPointF(x - 10, h + 10), QPointF(x + h + 10, -10));
		}
		break;
	}
	case 9: { /* Pontos */
		const double passo = l / 24.0;
		const double sobra = (h - std::floor(h / passo) * passo) / 2.0;
		p.setPen(Qt::NoPen);
		p.setBrush(b);
		for (double y = sobra + passo / 2; y < h; y += passo) {
			for (double x = passo / 2; x < l; x += passo) {
				p.drawEllipse(QPointF(x, y), passo * 0.11, passo * 0.11);
			}
		}
		break;
	}
	case 10: { /* Grade */
		const double passo = l / 16.0;
		p.setPen(QPen(Com(b, 0xAA), std::max(1.0, um * 0.12)));
		for (double x = passo / 2; x < l; x += passo) {
			p.drawLine(QPointF(x, 0), QPointF(x, h));
		}
		for (double y = h / 2; y < h; y += passo) {
			p.drawLine(QPointF(0, y), QPointF(l, y));
		}
		for (double y = h / 2 - passo; y > 0; y -= passo) {
			p.drawLine(QPointF(0, y), QPointF(l, y));
		}
		break;
	}
	case 11: { /* Ondas */
		const double raio = std::hypot(l, h);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(Com(b, 0x55), raio * 0.02));
		for (double r = raio * 0.01; r < raio; r += raio * 0.08) {
			p.drawEllipse(QPointF(0, h), r, r);
		}
		break;
	}
	case 12: { /* Raios */
		p.setPen(Qt::NoPen);
		p.setBrush(Com(b, 0x55));
		const double r = std::hypot(l, h) * 1.1;
		for (double g = -90; g < 90; g += 12) {
			const double r1 = g * kPi / 180.0, r2 = (g + 6) * kPi / 180.0;
			QPolygonF raio;
			raio << QPointF(l / 2, h) << QPointF(l / 2 + r * std::sin(r1), h - r * std::cos(r1))
			     << QPointF(l / 2 + r * std::sin(r2), h - r * std::cos(r2));
			p.drawPolygon(raio);
		}
		break;
	}
	case 13: { /* Moldura */
		const double m = l * 0.02;
		img.fill(b);
		p.fillRect(QRectF(m, m, l - 2 * m, h - 2 * m), a);
		break;
	}
	case 14: { /* Xadrez */
		const double lado = l / 16.0;
		for (int y = 0; y * lado < h; y++) {
			for (int x = (y + 1) % 2; x < 16; x += 2) {
				p.fillRect(QRectF(x * lado, y * lado, lado, lado), Com(b, 0x40));
			}
		}
		break;
	}
	case 15: { /* Horizonte */
		QLinearGradient g(0, h * 0.58, 0, h);
		g.setColorAt(0, b);
		g.setColorAt(1, a);
		p.fillRect(QRectF(0, h * 0.58, l, h * 0.42), g);
		suave = true;
		break;
	}
	default:
		break;
	}
	p.end();
	if (suave && l >= 640) {
		Grao(img);
	}
	return img;
}

QImage BWCenaPintura::Arte(const BWCamada &c, const QSize &tamanho, bool rascunho)
{
	QImage img = Tela(tamanho);
	const QRectF tudo(img.rect());
	const double l = tudo.width(), h = tudo.height();
	QPainter p(&img);
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

	switch (c.tipo) {
	case BWCamada::Fundo:
		if (c.fundo == BWCamada::FundoImagem) {
			const QImage foto = AbrirImagem(c.arquivo);
			if (foto.isNull()) {
				img.fill(QColor(c.cor1));
				break;
			}
			/* cobre tudo sem esticar; o que sobra fica de fora, pela parte escolhida */
			const double escala = std::max(l / foto.width(), h / foto.height()) * c.zoom;
			const double fl = foto.width() * escala, fh = foto.height() * escala;
			p.drawImage(QRectF((l - fl) * c.focoX, (h - fh) * c.focoY, fl, fh), foto);
		} else if (c.fundo < 16) {
			p.end();
			return Fundo(c.fundo, QColor(c.cor1), QColor(c.cor2), img.size());
		}
		break;
	case BWCamada::Logo:
	case BWCamada::Imagem: {
		const QImage foto = AbrirImagem(c.arquivo);
		if (!foto.isNull()) {
			/* logo nunca é cortado nem esticado: cabe inteiro na caixa */
			const double escala = std::min(l / foto.width(), h / foto.height());
			const double fl = foto.width() * escala, fh = foto.height() * escala;
			p.drawImage(QRectF((l - fl) * c.focoX, (h - fh) * c.focoY, fl, fh), foto);
		} else if (rascunho) {
			p.setPen(QPen(QColor(255, 255, 255, 150), std::max(1.0, h * 0.02), Qt::DashLine));
			p.drawRect(tudo.adjusted(1, 1, -1, -1));
			Escrever(p, tudo.adjusted(l * 0.06, 0, -l * 0.06, 0), c.tipo == BWCamada::Logo ? T("LOGO") : T("IMAGEM"),
				 std::min(h * 0.5, l * 0.2), QFont::Bold, Qt::white, Qt::AlignCenter);
		}
		break;
	}
	case BWCamada::Forma: {
		if (c.estilo == BWCamada::Cheia) {
			/* só a cor: o recorte, a borda e a sombra são feitos com o quadro, na placa de vídeo */
			img.fill(QColor(c.cor1));
			break;
		}
		/* espessura já chega aqui na medida desta tela */
		const QPainterPath forma = CaminhoDa(c, tudo.size());
		if (c.estilo == BWCamada::Vazada) {
			QPainterPath tudoMenos;
			tudoMenos.setFillRule(Qt::OddEvenFill);
			tudoMenos.addRect(tudo);
			tudoMenos.addPath(forma);
			p.fillPath(tudoMenos, QColor(c.cor1));
		}
		if (c.espessura > 0) {
			const double grossa = c.estilo == BWCamada::Contorno ? std::min(c.espessura, std::min(l, h) * 0.48) : c.espessura;
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(QColor(c.corDaBorda), grossa, Qt::SolidLine, Qt::FlatCap, c.cantos > 0 ? Qt::RoundJoin : Qt::MiterJoin));
			p.setClipRect(tudo);
			p.drawPath(forma);
		}
		break;
	}
	case BWCamada::Placa:
		if (!c.texto1.isEmpty() || rascunho) {
			img.fill(QColor("#C4262E"));
			Escrever(p, tudo.adjusted(l * 0.08, 0, -l * 0.08, 0), c.texto1.isEmpty() ? T("AO VIVO") : c.texto1, h * 0.52,
				 QFont::Bold, Qt::white, Qt::AlignCenter);
		}
		break;
	case BWCamada::GC: {
		QString nome = c.texto1, cargo = c.texto2;
		if (nome.isEmpty() && cargo.isEmpty()) {
			if (!rascunho) {
				break;
			}
			nome = T("Nome da pessoa");
			cargo = T("Cargo");
		}
		const double fio = std::max(2.0, h * 0.08);
		img.fill(QColor("#11141B"));
		p.fillRect(QRectF(0, 0, fio, h), QColor("#FFB547"));
		const QRectF dentro(fio + h * 0.28, 0, l - fio - h * 0.56, h);
		if (nome.isEmpty() || cargo.isEmpty()) {
			Escrever(p, dentro, nome + cargo, h * 0.36, QFont::Bold, Qt::white, Qt::AlignLeft | Qt::AlignVCenter);
		} else {
			const double usada = Escrever(p, QRectF(dentro.x(), h * 0.13, dentro.width(), h * 0.42), nome, h * 0.34, QFont::Bold, Qt::white,
				 Qt::AlignLeft | Qt::AlignVCenter);
			Escrever(p, QRectF(dentro.x(), h * 0.54, dentro.width(), h * 0.32), cargo, std::min(h * 0.23, usada * 0.9), QFont::Medium,
				 QColor("#D5D9E2"), Qt::AlignLeft | Qt::AlignVCenter);
		}
		break;
	}
	default:
		break;
	}
	return img;
}

QImage BWCenaPintura::Vazia(const BWCamada &c, const QSize &tamanho)
{
	QImage img = Tela(tamanho);
	img.fill(QColor("#1B202B"));
	QPainter p(&img);
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
	const double l = img.width(), h = img.height();
	const double letra = std::clamp(l * 0.055, 22.0, 54.0);
	Escrever(p, QRectF(l * 0.06, h / 2 - letra * 1.7, l * 0.88, letra * 1.6), c.Nome(), letra, QFont::Bold, QColor("#F5F1EA"),
		 Qt::AlignCenter);
	Escrever(p, QRectF(l * 0.06, h / 2 + letra * 0.05, l * 0.88, letra * 1.3), T("Toque numa entrada para pôr aqui"), letra * 0.62,
		 QFont::Medium, QColor("#B4B8C2"), Qt::AlignCenter);
	return img;
}

QImage BWCenaPintura::Etiqueta(const QString &texto, double escala)
{
	const QFont letra = Letra(24 * escala, QFont::Bold);
	const QFontMetricsF medida(letra);
	const QSize tamanho(int(medida.horizontalAdvance(texto) + 32 * escala), int(40 * escala));
	QImage img = Tela(tamanho);
	img.fill(QColor("#06080D"));
	QPainter p(&img);
	p.setRenderHint(QPainter::TextAntialiasing);
	p.setFont(letra);
	p.setPen(QColor("#F5F1EA"));
	p.drawText(img.rect(), Qt::AlignCenter, texto);
	return img;
}

QColor BWCenaPintura::CorDoPapel(const BWCamada &camada)
{
	if (camada.tipo == BWCamada::Forma) {
		return QColor(camada.estilo == BWCamada::Contorno ? camada.corDaBorda : camada.cor1);
	}
	for (const Papel &papel : kPapeis) {
		if (camada.tipo != BWCamada::Fonte ? camada.tipo == papel.tipo : camada.papel == T(papel.nome)) {
			return QColor(papel.cor);
		}
	}
	/* papel criado pelo usuário: cor tirada do nome, sempre a mesma */
	static const char *const outras[] = {"#D98BA5", "#9AB6D9", "#A5D98B", "#D9C58B", "#C97B4A", "#3FD0E0", "#8B7BE0"};
	uint32_t conta = 0;
	for (QChar letra : camada.Nome()) {
		conta = conta * 31 + letra.unicode();
	}
	return QColor(outras[conta % 7]);
}

QImage BWCenaPintura::Miniatura(const BWCenaDoc &cena, const QSize &tamanho)
{
	QImage img(tamanho, QImage::Format_ARGB32_Premultiplied);
	img.fill(QColor("#262B36"));
	QPainter p(&img);
	for (const BWCamada &c : cena.camadas) {
		if (c.oculta) {
			continue;
		}
		const QRectF caixa(c.x * tamanho.width() / 100.0, c.y * tamanho.height() / 100.0, c.l * tamanho.width() / 100.0,
				   c.a * tamanho.height() / 100.0);
		if (c.tipo == BWCamada::Forma || c.mascara == BWCamada::PorDesenho) {
			BWCamada pequena = c;
			pequena.espessura = c.espessura * tamanho.width() / 1920.0;
			p.save();
			p.translate(caixa.topLeft());
			p.setRenderHint(QPainter::Antialiasing);
			QPainterPath forma = CaminhoDa(pequena, caixa.size());
			if (c.tipo == BWCamada::Forma && c.estilo == BWCamada::Vazada) {
				forma.addRect(QRectF(QPointF(0, 0), caixa.size()));
				forma.setFillRule(Qt::OddEvenFill);
			}
			if (c.tipo == BWCamada::Forma && c.estilo == BWCamada::Contorno) {
				p.strokePath(forma, QPen(CorDoPapel(c), std::max(1.5, pequena.espessura)));
			} else {
				p.fillPath(forma, CorDoPapel(c));
			}
			p.restore();
			continue;
		}
		p.setPen(QPen(QColor("#06080D"), 1));
		p.setBrush(CorDoPapel(c));
		p.setRenderHint(QPainter::Antialiasing, c.mascara != BWCamada::Inteira);
		const double raio = c.mascara == BWCamada::Redonda ? std::min(caixa.width(), caixa.height()) / 2
								  : (c.mascara == BWCamada::Curva ? 4 : 0);
		p.drawRoundedRect(caixa, raio, raio);
	}
	return img;
}
