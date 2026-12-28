/******************************************************************************
    BW Estúdio ao vivo: saídas de vídeo. Veja BWTelas.hpp.
******************************************************************************/
#include "BWTelas.hpp"

#include <util/config-file.h>

#include <QCloseEvent>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QMoveEvent>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <cmath>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <qscreen_platform.h>
#endif

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

BWTelas *motorDasTelas = nullptr;
std::mutex travaDaPrevia;
OBSWeakSource cenaDaPrevia;

/* os oito números de overlay (nome, logo, artes) são os canais 21 a 28: "sem GC" é o programa sem eles */
/* máquina de prova com uma tela só: um canto da tela faz as vezes do telão (BWEstudio/TelaDeBancada = x,y,l,a) */
const char *const kBancada = "bancada";

QRect AreaDeBancada()
{
	config_t *c = obs_frontend_get_user_config();
	const char *texto = c ? config_get_string(c, "BWEstudio", "TelaDeBancada") : nullptr;
	const QStringList n = QString::fromUtf8(texto ? texto : "").split(',');
	return n.size() == 4 ? QRect(n[0].toInt(), n[1].toInt(), n[2].toInt(), n[3].toInt()) : QRect();
}

const uint32_t PRIMEIRO_OVERLAY = 21, ULTIMO_OVERLAY = 28;

struct Aparelho {
	QString chave;
	QString ligacao; /* HDMI, DisplayPort, USB-C ou dock... */
	QString marca;
};

#ifdef _WIN32
QString Ligacao(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t)
{
	switch (int(t)) {
	case 0:
		return "VGA";
	case 4:
		return "DVI";
	case 5:
		return "HDMI";
	case 10:
		return "DisplayPort";
	case 11:
	case 13:
	case int(0x80000000):
		return T("Tela do notebook");
	case 15:
		return T("Sem fio");
	case 16:
		return T("Dock USB");
	case 17:
		return T("Tela virtual");
	case 18:
		return T("USB-C ou dock");
	default:
		return T("Saída de vídeo");
	}
}
#endif

Aparelho DoAparelho(QScreen *tela)
{
	Aparelho a;
#ifdef _WIN32
	auto *nativa = tela->nativeInterface<QNativeInterface::QWindowsScreen>();
	MONITORINFOEXW info = {};
	info.cbSize = sizeof(info);
	if (nativa && GetMonitorInfoW(nativa->handle(), &info)) {
		UINT32 nCaminhos = 0, nModos = 0;
		if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &nCaminhos, &nModos) == ERROR_SUCCESS) {
			std::vector<DISPLAYCONFIG_PATH_INFO> caminhos(nCaminhos);
			std::vector<DISPLAYCONFIG_MODE_INFO> modos(nModos);
			if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &nCaminhos, caminhos.data(), &nModos, modos.data(), nullptr) ==
			    ERROR_SUCCESS) {
				for (UINT32 i = 0; i < nCaminhos; i++) {
					DISPLAYCONFIG_SOURCE_DEVICE_NAME origem = {};
					origem.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
					origem.header.size = sizeof(origem);
					origem.header.adapterId = caminhos[i].sourceInfo.adapterId;
					origem.header.id = caminhos[i].sourceInfo.id;
					if (DisplayConfigGetDeviceInfo(&origem.header) != ERROR_SUCCESS ||
					    wcscmp(origem.viewGdiDeviceName, info.szDevice) != 0) {
						continue;
					}
					DISPLAYCONFIG_TARGET_DEVICE_NAME alvo = {};
					alvo.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
					alvo.header.size = sizeof(alvo);
					alvo.header.adapterId = caminhos[i].targetInfo.adapterId;
					alvo.header.id = caminhos[i].targetInfo.id;
					if (DisplayConfigGetDeviceInfo(&alvo.header) == ERROR_SUCCESS) {
						a.chave = QString::fromWCharArray(alvo.monitorDevicePath);
						a.marca = QString::fromWCharArray(alvo.monitorFriendlyDeviceName);
						a.ligacao = Ligacao(alvo.outputTechnology);
					}
					break;
				}
			}
		}
	}
#endif
	if (a.chave.isEmpty()) {
		a.chave = QStringList{tela->manufacturer(), tela->model(), tela->serialNumber(), tela->name()}.join('|');
	}
	if (a.marca.isEmpty()) {
		a.marca = tela->model().simplified();
	}
	if (a.ligacao.isEmpty()) {
		a.ligacao = tela->name().simplified();
	}
	return a;
}

QSize EmPontosDeVerdade(QScreen *tela)
{
	const QSizeF s = QSizeF(tela->geometry().size()) * tela->devicePixelRatio();
	return QSize(int(std::lround(s.width() / 2.0) * 2), int(std::lround(s.height() / 2.0) * 2));
}

QJsonObject NomesGuardados()
{
	const char *texto = config_get_string(obs_frontend_get_user_config(), "BWEstudio", "NomesDasTelas");
	return QJsonDocument::fromJson(QByteArray(texto ? texto : "")).object();
}
} // namespace

/* ----- a imagem ----- */

BWImagemDeSaida::BWImagemDeSaida(QWidget *parent, Qt::WindowFlags bandeiras) : OBSQTDisplay(parent, bandeiras)
{
	SetDisplayBackgroundColor(QColor(0, 0, 0));
	connect(this, &OBSQTDisplay::DisplayCreated, this,
		[this]() { obs_display_add_draw_callback(GetDisplay(), BWImagemDeSaida::Desenhar, this); });
}

BWImagemDeSaida::~BWImagemDeSaida()
{
	obs_display_remove_draw_callback(GetDisplay(), BWImagemDeSaida::Desenhar, this);
	Definir(Preta, nullptr, Inteira, false); /* solta a fonte que estava sendo mostrada */
}

void BWImagemDeSaida::Definir(int tipo_, obs_source_t *nova, int modo_, bool ligada_)
{
	OBSSource antes, depois;
	{
		std::lock_guard<std::mutex> l(trava);
		antes = ligada && tipo == Fonte ? OBSGetStrongRef(fonte) : nullptr;
		tipo = tipo_;
		modo = modo_;
		ligada = ligada_;
		fonte = tipo_ == Fonte ? OBSGetWeakRef(nova) : OBSWeakSource();
		depois = ligada && tipo == Fonte ? nova : nullptr;
	}
	/* sendo mostrada = câmera ligada e vídeo andando, mesmo fora do ar */
	if (depois != antes) {
		if (depois) {
			obs_source_inc_showing(depois);
		}
		if (antes) {
			obs_source_dec_showing(antes);
		}
	}
}

void BWImagemDeSaida::DefinirPrevia(obs_source_t *cena)
{
	std::lock_guard<std::mutex> l(travaDaPrevia);
	cenaDaPrevia = OBSGetWeakRef(cena);
}

void BWImagemDeSaida::Desenhar(void *dados, uint32_t cx, uint32_t cy)
{
	BWImagemDeSaida *eu = static_cast<BWImagemDeSaida *>(dados);
	eu->desenhos.fetch_add(1);
	int tipo, modo;
	OBSSource origem;
	{
		std::lock_guard<std::mutex> l(eu->trava);
		if (!eu->ligada || eu->tipo == Preta) {
			return;
		}
		tipo = eu->tipo;
		modo = eu->modo;
		origem = tipo == Fonte ? OBSGetStrongRef(eu->fonte) : nullptr;
	}
	if (tipo == Previa) {
		std::lock_guard<std::mutex> l(travaDaPrevia);
		origem = OBSGetStrongRef(cenaDaPrevia);
		if (!origem) {
			tipo = Master; /* sem prévia separada, a prévia é o que está no ar */
		}
	}
	if (tipo == Fonte && (!origem || obs_source_removed(origem))) {
		return;
	}
	obs_video_info ovi;
	if (!obs_get_video_info(&ovi) || !cx || !cy) {
		return;
	}
	uint32_t largura = ovi.base_width, altura = ovi.base_height;
	if (origem && tipo == Fonte) {
		largura = obs_source_get_width(origem);
		altura = obs_source_get_height(origem);
	}
	if (!largura || !altura) {
		return;
	}
	const double porLado = double(cx) / largura, porAltura = double(cy) / altura;
	const double escala = modo == Preencher ? std::max(porLado, porAltura) : std::min(porLado, porAltura);
	const int w = std::max(1, int(std::lround(largura * escala))), h = std::max(1, int(std::lround(altura * escala)));

	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport((int(cx) - w) / 2, (int(cy) - h) / 2, w, h);
	gs_ortho(0.0f, float(largura), 0.0f, float(altura), -100.0f, 100.0f);
	if (origem) {
		obs_source_video_render(origem);
	} else if (tipo == MasterSemGC) {
		for (uint32_t canal = 0; canal < MAX_CHANNELS; canal++) {
			/* 17 a 19: cronômetro, logo e nome quando entram sem número */
			if ((canal >= PRIMEIRO_OVERLAY && canal <= ULTIMO_OVERLAY) || (canal >= 17 && canal <= 19)) {
				continue;
			}
			OBSSourceAutoRelease camada = obs_get_output_source(canal);
			if (camada && (obs_source_get_output_flags(camada) & OBS_SOURCE_VIDEO || obs_source_get_type(camada) != OBS_SOURCE_TYPE_INPUT)) {
				obs_source_video_render(camada);
			}
		}
	} else {
		obs_render_main_texture();
	}
	gs_viewport_pop();
	gs_projection_pop();
}

/* ----- a janela cheia ----- */

BWTelaCheia::BWTelaCheia(QScreen *tela, const QRect &g, const QString &nome, bool solta_)
	: BWImagemDeSaida(nullptr, solta_ ? Qt::Window
					  : Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus), /* Tool: fora da barra do Windows */
	  minha(tela),
	  solta(solta_)
{
	setWindowTitle(T("BW Estúdio: %1").arg(nome));
	setAttribute(Qt::WA_QuitOnClose, false);
	setAttribute(Qt::WA_ShowWithoutActivating, true); /* o teclado continua na mesa */
	if (windowHandle()) {
		windowHandle()->setProperty("isOBSProjectorWindow", true);
	}
	if (solta) {
		const QSize t(std::min(960, g.width() * 3 / 4), std::min(540, g.height() * 3 / 4));
		setMinimumSize(240, 135);
		setGeometry(QRect(g.center() - QPoint(t.width() / 2, t.height() / 2), t));
	} else {
		setCursor(Qt::BlankCursor);
		setGeometry(g);
	}
}

void BWTelaCheia::closeEvent(QCloseEvent *evento)
{
	if (!solta) {
		evento->ignore(); /* só a mesa desliga uma tela cheia */
		return;
	}
	evento->accept();
	emit Fechada();
}

void BWTelaCheia::moveEvent(QMoveEvent *evento)
{
	BWImagemDeSaida::moveEvent(evento);
	/* cabo solto: o Windows empurra a janela para a tela que sobrou, a do operador. Some antes de cobrir a mesa. */
	if (!solta && isVisible() && (!minha || !minha->geometry().contains(geometry().center()))) {
		hide();
		emit ForaDoLugar();
	}
}

/* ----- o motor ----- */

BWTelas *BWTelas::Instalar(QObject *dono)
{
	if (!motorDasTelas) {
		motorDasTelas = new BWTelas(dono);
	}
	return motorDasTelas;
}

BWTelas *BWTelas::Motor()
{
	return motorDasTelas;
}

BWTelas::BWTelas(QObject *dono) : QObject(dono)
{
	relogio = new QTimer(this);
	relogio->setSingleShot(true);
	connect(relogio, &QTimer::timeout, this, &BWTelas::Conferir);
	connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *tela) {
		/* aqui a janela ainda está na tela que se foi: sai já, antes que o sistema a leve para outra */
		for (Saida &s : saidas) {
			if (s.tela == tela) {
				FecharJanela(s);
				s.tela = nullptr;
				if (s.ligada) {
					blog(LOG_WARNING, "[BW telas] a tela %d sumiu", s.numero);
					emit Aviso(T("%1: o cabo soltou. %2").arg(s.nome, s.voltaSozinha ? T("Quando voltar, a imagem volta sozinha.")
													 : T("Quando voltar, ligue de novo.")));
				}
			}
		}
		Marcar(300);
	});
	connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *) { Marcar(1200); });
	connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this](QScreen *) { Marcar(1200); });
	obs_frontend_add_event_callback(BWTelas::Evento, this);
	obs_frontend_add_save_callback(BWTelas::Guardar, this);
}

BWTelas::~BWTelas()
{
	FecharTudo();
	obs_frontend_remove_event_callback(BWTelas::Evento, this);
	obs_frontend_remove_save_callback(BWTelas::Guardar, this);
	if (motorDasTelas == this) {
		motorDasTelas = nullptr;
	}
}

void BWTelas::Marcar(int ms)
{
	if (!saindo) {
		relogio->start(std::max(ms, relogio->isActive() ? relogio->remainingTime() : 0));
	}
}

QScreen *BWTelas::DoOperador() const
{
	QMainWindow *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	return janela ? janela->screen() : QGuiApplication::primaryScreen();
}

int BWTelas::Indice(const QString &chave) const
{
	for (size_t i = 0; i < saidas.size(); i++) {
		if (saidas[i].chave == chave) {
			return int(i);
		}
	}
	return -1;
}

void BWTelas::Conferir()
{
	if (saindo || !pronto) {
		return;
	}
	QList<QScreen *> telas = QGuiApplication::screens();
	std::sort(telas.begin(), telas.end(), [](QScreen *a, QScreen *b) {
		return a->geometry().x() != b->geometry().x() ? a->geometry().x() < b->geometry().x() : a->geometry().y() < b->geometry().y();
	});
	/* o número 1 é sempre o da mesa; as outras contam da esquerda para a direita */
	QScreen *dele = DoOperador();
	const QJsonObject nomes = NomesGuardados();
	std::vector<QString> vistas;
	int numero = 1;
	for (QScreen *tela : telas) {
		if (tela->geometry().isEmpty()) {
			continue;
		}
		const Aparelho a = DoAparelho(tela);
		QString chave = a.chave;
		for (int n = 2; std::find(vistas.begin(), vistas.end(), chave) != vistas.end(); n++) {
			chave = a.chave + QString("#%1").arg(n); /* dois aparelhos iguais sem número de série */
		}
		vistas.push_back(chave);
		int i = Indice(chave);
		if (i < 0) {
			Saida nova;
			nova.chave = chave;
			saidas.push_back(nova);
			i = int(saidas.size()) - 1;
		}
		Saida &s = saidas[size_t(i)];
		const bool voltou = !s.tela;
		s.tela = tela;
		s.area = tela->geometry();
		s.operador = tela == dele;
		s.numero = s.operador ? 1 : ++numero;
		const QSize t = EmPontosDeVerdade(tela);
		s.onde = T("%1%2, %3 x %4").arg(a.ligacao, a.marca.isEmpty() || a.marca == a.ligacao ? QString() : " (" + a.marca + ")").arg(t.width()).arg(t.height());
		s.nome = nomes[chave].toString();
		s.nomeada = !s.nome.isEmpty();
		if (!s.nomeada) {
			s.nome = T("Tela %1").arg(s.numero);
		}
		if (voltou && s.ligada && !s.voltaSozinha && !s.esperando && !s.operador) {
			s.ligada = false;
			s.esperando = true;
			emit Aviso(T("%1 voltou. Toque em Ligar quando quiser a imagem.").arg(s.nome));
		}
	}
	const QRect bancada = AreaDeBancada();
	if (bancada.isValid()) {
		vistas.push_back(kBancada);
		if (Indice(kBancada) < 0) {
			saidas.emplace_back();
			saidas.back().chave = kBancada;
		}
		Saida &s = saidas[size_t(Indice(kBancada))];
		s.tela = dele;
		s.area = bancada;
		s.numero = ++numero;
		s.nome = T("Tela %1").arg(numero);
		s.onde = T("Bancada, %1 x %2").arg(bancada.width()).arg(bancada.height());
	}
	for (Saida &s : saidas) {
		if (std::find(vistas.begin(), vistas.end(), s.chave) == vistas.end()) {
			s.tela = nullptr;
			s.operador = false;
			s.esperando = false;
			s.onde = T("Sem sinal: confira o cabo");
			if (s.nome.isEmpty()) {
				s.nome = nomes[s.chave].toString(T("Tela guardada"));
			}
		}
	}
	/* tela que não está ligada nem é usada neste evento não precisa ficar na lista */
	saidas.erase(std::remove_if(saidas.begin(), saidas.end(), [](const Saida &s) { return !s.tela && !s.ligada; }), saidas.end());
	std::stable_sort(saidas.begin(), saidas.end(), [](const Saida &a, const Saida &b) {
		return bool(a.tela) != bool(b.tela) ? bool(a.tela) : a.numero < b.numero;
	});
	for (Saida &s : saidas) {
		AcertarJanela(s);
	}
	emit Mudou();
}

OBSSource BWTelas::FonteDa(const Saida &s) const
{
	if (s.tipo != BWImagemDeSaida::Fonte || trocandoDeEvento || saindo) {
		return nullptr;
	}
	OBSSourceAutoRelease f = s.uuid.isEmpty() ? nullptr : obs_get_source_by_uuid(s.uuid.toUtf8().constData());
	if (!f && !s.nomeDaFonte.isEmpty()) {
		f = obs_get_source_by_name(s.nomeDaFonte.toUtf8().constData()); /* evento aberto em outro computador */
	}
	return OBSSource(f.Get());
}

QString BWTelas::Mostra(const Saida &s) const
{
	static const char *const nomes[] = {"Master", "Master sem GC", "Preview", "Tela preta"};
	if (s.tipo != BWImagemDeSaida::Fonte) {
		return T(nomes[std::clamp(s.tipo, 0, 3)]);
	}
	OBSSource f = FonteDa(s);
	return f ? QString::fromUtf8(obs_source_get_name(f)) : T("%1 (não está mais no evento)").arg(s.nomeDaFonte);
}

void BWTelas::FecharJanela(Saida &s)
{
	if (s.janela) {
		s.janela->hide();
		s.janela->Definir(BWImagemDeSaida::Preta, nullptr, 0, false);
		s.janela->deleteLater();
		s.janela = nullptr;
	}
}

void BWTelas::AcertarJanela(Saida &s)
{
	const bool solta = s.modo == BWImagemDeSaida::Janela;
	if (!s.ligada || !s.tela || (s.operador && !solta)) {
		FecharJanela(s);
		return;
	}
	const QString chave = s.chave;
	if (s.janela && s.janela->property("solta").toBool() != solta) {
		FecharJanela(s);
	}
	if (!s.janela) {
		s.janela = new BWTelaCheia(s.tela, s.area, s.nome, solta);
		s.janela->setProperty("solta", solta);
		connect(s.janela, &BWTelaCheia::ForaDoLugar, this, [this]() { Marcar(300); });
		connect(s.janela, &BWTelaCheia::Fechada, this, [this, chave]() {
			QString erro;
			Ligar(chave, false, erro);
		});
	}
	s.janela->Definir(s.tipo, FonteDa(s), s.modo, true);
	if (!solta && s.janela->geometry() != s.area) {
		s.janela->setGeometry(s.area); /* a resolução da tela mudou */
	}
	s.esperando = false;
	if (!s.janela->isVisible()) {
		s.janela->show();
		blog(LOG_INFO, "[BW telas] tela %d ligada, %d x %d, mostrando tipo %d", s.numero, s.area.width(), s.area.height(), s.tipo);
	}
}

bool BWTelas::Ligar(const QString &chave, bool ligar, QString &erro)
{
	const int i = Indice(chave);
	if (i < 0) {
		erro = T("Essa tela não está mais aqui.");
		return false;
	}
	Saida &s = saidas[size_t(i)];
	if (ligar) {
		s.operador = s.tela && s.tela == DoOperador() && s.chave != kBancada; /* a mesa pode ter mudado de tela */
		if (!s.tela) {
			erro = T("%1 está sem sinal. Confira o cabo.").arg(s.nome);
			return false;
		}
		if (s.operador && s.modo != BWImagemDeSaida::Janela) {
			erro = T("Esta é a tela da mesa: a imagem cheia não abre por cima dela.");
			return false;
		}
	}
	s.ligada = ligar;
	s.esperando = false;
	AcertarJanela(s);
	if (!ligar) {
		blog(LOG_INFO, "[BW telas] tela %d desligada", s.numero);
		if (!s.tela) {
			Marcar(0);
		}
	}
	emit Mudou();
	obs_frontend_save();
	return true;
}

void BWTelas::Escolher(const QString &chave, int tipo, obs_source_t *fonte)
{
	const int i = Indice(chave);
	if (i < 0) {
		return;
	}
	Saida &s = saidas[size_t(i)];
	s.tipo = tipo;
	s.uuid = fonte ? QString::fromUtf8(obs_source_get_uuid(fonte)) : QString();
	s.nomeDaFonte = fonte ? QString::fromUtf8(obs_source_get_name(fonte)) : QString();
	AcertarJanela(s);
	emit Mudou();
	obs_frontend_save();
}

void BWTelas::DefinirModo(const QString &chave, int modo)
{
	const int i = Indice(chave);
	if (i >= 0) {
		saidas[size_t(i)].modo = std::clamp(modo, 0, 2);
		AcertarJanela(saidas[size_t(i)]);
		emit Mudou();
		obs_frontend_save();
	}
}

void BWTelas::DefinirVolta(const QString &chave, bool sozinha)
{
	const int i = Indice(chave);
	if (i >= 0) {
		saidas[size_t(i)].voltaSozinha = sozinha;
		emit Mudou();
		obs_frontend_save();
	}
}

void BWTelas::Renomear(const QString &chave, const QString &nome)
{
	const int i = Indice(chave);
	if (i < 0) {
		return;
	}
	/* o nome é da tela deste computador, não do evento */
	QJsonObject nomes = NomesGuardados();
	const QString limpo = nome.simplified().left(24);
	if (limpo.isEmpty()) {
		nomes.remove(chave);
	} else {
		nomes[chave] = limpo;
	}
	config_t *c = obs_frontend_get_user_config();
	config_set_string(c, "BWEstudio", "NomesDasTelas", QJsonDocument(nomes).toJson(QJsonDocument::Compact).constData());
	config_save_safe(c, "tmp", nullptr);
	saidas[size_t(i)].nomeada = !limpo.isEmpty();
	saidas[size_t(i)].nome = limpo.isEmpty() ? T("Tela %1").arg(saidas[size_t(i)].numero) : limpo;
	if (saidas[size_t(i)].janela) {
		saidas[size_t(i)].janela->setWindowTitle(T("BW Estúdio: %1").arg(saidas[size_t(i)].nome));
	}
	emit Mudou();
}

void BWTelas::TudoNoMaster()
{
	for (Saida &s : saidas) {
		s.tipo = BWImagemDeSaida::Master;
		s.uuid.clear();
		s.nomeDaFonte.clear();
		AcertarJanela(s);
	}
	emit Mudou();
	obs_frontend_save();
}

void BWTelas::MostrarNumeros()
{
	for (const Saida &s : saidas) {
		if (!s.tela) {
			continue;
		}
		QLabel *n = new QLabel(QString("%1\n%2").arg(s.numero).arg(s.operador ? T("Mesa") : s.nome), nullptr,
				       Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
		n->setObjectName("bwNumeroDaTela");
		n->setAttribute(Qt::WA_ShowWithoutActivating, true);
		n->setAttribute(Qt::WA_QuitOnClose, false);
		n->setAttribute(Qt::WA_DeleteOnClose, true);
		n->setAlignment(Qt::AlignCenter);
		n->setStyleSheet("background: #06080D; color: #FFB547; font-size: 72px; font-weight: 700; border: 4px solid #FFB547;");
		const QRect g = s.area;
		const QSize t(std::min(460, g.width() - 40), std::min(260, g.height() - 40));
		n->setGeometry(QRect(g.center() - QPoint(t.width() / 2, t.height() / 2), t));
		n->show();
		QTimer::singleShot(5000, n, &QWidget::close);
	}
}

/* ----- evento, cenas e fim ----- */

void BWTelas::PegarPrevia()
{
	OBSSourceAutoRelease cena = obs_frontend_get_current_preview_scene();
	BWImagemDeSaida::DefinirPrevia(cena);
}

void BWTelas::FecharTudo()
{
	for (Saida &s : saidas) {
		/* na saída do programa não dá para deixar para depois: a imagem tem de soltar o motor agora */
		delete s.janela.data();
		s.janela = nullptr;
	}
}

void BWTelas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWTelas *eu = static_cast<BWTelas *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		eu->pronto = true;
		eu->PegarPrevia();
		eu->Marcar(800); /* a mesa já está na tela dela: dá para saber qual é a do operador */
		break;
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		eu->PegarPrevia();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		/* as fontes do evento vão embora: ninguém pode ficar segurando */
		eu->trocandoDeEvento = true;
		BWImagemDeSaida::DefinirPrevia(nullptr);
		for (Saida &s : eu->saidas) {
			if (s.janela && s.tipo == BWImagemDeSaida::Fonte) {
				s.janela->Definir(BWImagemDeSaida::Preta, nullptr, s.modo, true);
			}
		}
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		eu->trocandoDeEvento = false;
		eu->PegarPrevia();
		eu->Marcar(300);
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		eu->saindo = true;
		eu->relogio->stop();
		BWImagemDeSaida::DefinirPrevia(nullptr);
		emit eu->Mudou();
		eu->FecharTudo();
		break;
	default:
		break;
	}
}

void BWTelas::Guardar(obs_data_t *dados, bool guardando, void *para)
{
	BWTelas *eu = static_cast<BWTelas *>(para);
	if (guardando) {
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const Saida &s : eu->saidas) {
			OBSDataAutoRelease um = obs_data_create();
			obs_data_set_string(um, "tela", s.chave.toUtf8().constData());
			obs_data_set_bool(um, "ligada", s.ligada);
			obs_data_set_int(um, "tipo", s.tipo);
			obs_data_set_string(um, "uuid", s.uuid.toUtf8().constData());
			obs_data_set_string(um, "fonte", s.nomeDaFonte.toUtf8().constData());
			obs_data_set_int(um, "modo", s.modo);
			obs_data_set_bool(um, "voltaSozinha", s.voltaSozinha);
			obs_data_array_push_back(lista, um);
		}
		obs_data_set_array(dados, "bw_telas", lista);
		return;
	}
	OBSDataArrayAutoRelease lista = obs_data_get_array(dados, "bw_telas");
	if (!lista) {
		/* evento sem saídas guardadas: as telas ligadas continuam, mas sem fonte de outro evento */
		for (Saida &s : eu->saidas) {
			if (s.tipo == BWImagemDeSaida::Fonte) {
				s.tipo = BWImagemDeSaida::Preta;
				s.uuid.clear();
				s.nomeDaFonte.clear();
			}
		}
		eu->Marcar(500);
		return;
	}
	for (size_t i = 0; i < obs_data_array_count(lista); i++) {
		OBSDataAutoRelease um = obs_data_array_item(lista, i);
		const QString chave = QString::fromUtf8(obs_data_get_string(um, "tela"));
		if (chave.isEmpty()) {
			continue;
		}
		int k = eu->Indice(chave);
		if (k < 0) {
			Saida nova;
			nova.chave = chave;
			eu->saidas.push_back(nova);
			k = int(eu->saidas.size()) - 1;
		}
		Saida &s = eu->saidas[size_t(k)];
		s.ligada = obs_data_get_bool(um, "ligada");
		s.tipo = std::clamp(int(obs_data_get_int(um, "tipo")), 0, 4);
		s.uuid = QString::fromUtf8(obs_data_get_string(um, "uuid"));
		s.nomeDaFonte = QString::fromUtf8(obs_data_get_string(um, "fonte"));
		s.modo = std::clamp(int(obs_data_get_int(um, "modo")), 0, 2);
		s.voltaSozinha = obs_data_get_bool(um, "voltaSozinha");
		s.esperando = true; /* abrir o evento não é "o cabo voltou" */
	}
	eu->Marcar(500);
}
