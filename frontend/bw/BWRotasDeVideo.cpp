/******************************************************************************
    BW Estúdio ao vivo: ROTAS DE VÍDEO (item K, pedido do dono em 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWEstilo.hpp"
#include "BWRotasDeVideo.hpp"
#include "BWCena.hpp"
#include "BWTelas.hpp"

#include <obs-frontend-api.h>
#include <util/platform.h>
#include <utility/VCamConfig.hpp>

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QMetaObject>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}
const char *const kFixas[4] = {"PROGRAMA (NO AR)", "PROGRAMA sem GC", "PREVIEW", "TELA PRETA"};
} // namespace


/* ===================== CÂMERA VIRTUAL com imagem própria (item L) ===================== */

namespace {
BWCameraVirtual *gCamera = nullptr;

/* o motor guarda a escolha em OBSBasic::vcamConfig e só a troca por estes dois caminhos (os mesmos da janela do OBS) */
bool MandarAoMotor(const VCamConfig &escolha, bool reiniciar)
{
	QMainWindow *principal = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!principal) {
		return false;
	}
	return QMetaObject::invokeMethod(principal, reiniciar ? "RestartVirtualCam" : "UpdateVirtualCamConfig", Qt::DirectConnection,
					 Q_ARG(VCamConfig, escolha));
}
} // namespace

BWCameraVirtual::BWCameraVirtual(QObject *dono) : QObject(dono)
{
	vigia = new QTimer(this);
	vigia->setInterval(1000);
	connect(vigia, &QTimer::timeout, this, [this]() { Vigiar(); });
	vigia->start();
}

BWCameraVirtual *BWCameraVirtual::Instalar(QObject *dono)
{
	if (!gCamera) {
		gCamera = new BWCameraVirtual(dono);
		obs_frontend_add_event_callback(BWCameraVirtual::Evento, gCamera);
		obs_frontend_add_save_callback(BWCameraVirtual::GuardarOuCarregar, gCamera);
	}
	return gCamera;
}

BWCameraVirtual *BWCameraVirtual::Motor()
{
	return gCamera;
}

bool BWCameraVirtual::Existe() const
{
	if ((obs_get_output_flags(VIRTUAL_CAM_ID) & OBS_OUTPUT_VIDEO) == 0) {
		return false;
	}
#ifdef _WIN32
	/* O Windows conhece a câmera? E o arquivo dela ainda existe (a pasta do pacote pode ter sido apagada)? Olha 1 vez por segundo. */
	static qint64 quando = 0;
	static bool resposta = false;
	const qint64 agora = QDateTime::currentMSecsSinceEpoch();
	if (agora - quando > 900 || agora < quando) {
		quando = agora;
		const QSettings registro("HKEY_LOCAL_MACHINE\\SOFTWARE\\Classes\\CLSID\\{A241F251-9EB7-48DC-90EE-43A72AAFE8AA}\\InprocServer32", QSettings::Registry64Format);
		const QString arquivo = registro.value(".").toString();
		resposta = !arquivo.isEmpty() && QFileInfo::exists(arquivo);
	}
	return resposta;
#else
	return true;
#endif
}

/* Um toque do operador e o "Sim" dele na pergunta do Windows: registra a "BW Estudio Camera". Não mexe na do OBS nem na do vMix. */
bool BWCameraVirtual::LigarNestePC(QString &erro)
{
#ifdef _WIN32
	const QDir dados(QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../data/obs-plugins/win-dshow"));
	const QString de64 = QDir::toNativeSeparators(dados.filePath("obs-virtualcam-module64.dll"));
	const QString de32 = QDir::toNativeSeparators(dados.filePath("obs-virtualcam-module32.dll"));
	if (!QFileInfo::exists(de64)) {
		erro = QString::fromUtf8("Este pacote veio sem o arquivo da câmera virtual.");
		return false;
	}
	const QString pasta = QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot", "C:\\Windows"));
	const QString comando = QString("/c \"\"%1\\System32\\regsvr32.exe\" /s \"%2\" & \"%1\\SysWOW64\\regsvr32.exe\" /s \"%3\"\"").arg(pasta, de64, de32);
	const QString programa = pasta + "\\System32\\cmd.exe";
	const auto deu = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"runas", reinterpret_cast<const wchar_t *>(programa.utf16()),
								 reinterpret_cast<const wchar_t *>(comando.utf16()), nullptr, SW_HIDE));
	blog(LOG_INFO, "[BW camera virtual] pedido de registro no Windows: %s", deu > 32 ? "aceito" : "recusado");
	if (deu <= 32) {
		erro = QString::fromUtf8("O Windows não recebeu a sua permissão. Nada mudou neste PC.");
		return false;
	}
	return true;
#else
	erro = QString::fromUtf8("Só no Windows.");
	return false;
#endif
}

bool BWCameraVirtual::Ligada() const
{
	return obs_frontend_virtualcam_active();
}

OBSSource BWCameraVirtual::Fonte() const
{
	return OBSGetStrongRef(fonte);
}

void BWCameraVirtual::GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *dados)
{
	BWCameraVirtual *eu = static_cast<BWCameraVirtual *>(dados);
	if (guardando) {
		OBSDataAutoRelease d = obs_data_create();
		obs_data_set_int(d, "tipo", eu->tipo);
		obs_data_set_string(d, "fonte", eu->tipo == BWImagemDeSaida::Fonte ? eu->nomeDaFonte.c_str() : "");
		obs_data_set_string(d, "fonte_uuid", eu->tipo == BWImagemDeSaida::Fonte ? eu->uuidDaFonte.c_str() : "");
		obs_data_set_obj(modulos, "bw_camera_virtual", d);
		return;
	}
	/* abrindo o evento: só lê; quem aplica é o fim da abertura (as fontes já estão todas de pé) */
	OBSDataAutoRelease d = obs_data_get_obj(modulos, "bw_camera_virtual");
	eu->tipo = BWImagemDeSaida::Master; /* de fábrica, e em evento salvo antes de isto existir */
	eu->motorSabe = false;
	eu->fonte = nullptr;
	eu->nomeDaFonte.clear();
	eu->uuidDaFonte.clear();
	if (!d) {
		return;
	}
	const int lido = int(obs_data_get_int(d, "tipo"));
	if (lido == BWImagemDeSaida::Previa) {
		eu->tipo = lido;
	} else if (lido == BWImagemDeSaida::Fonte) {
		OBSSourceAutoRelease f = obs_get_source_by_uuid(obs_data_get_string(d, "fonte_uuid"));
		if (!f) {
			f = obs_get_source_by_name(obs_data_get_string(d, "fonte"));
		}
		if (f) {
			eu->tipo = lido;
			eu->fonte = OBSGetWeakRef(f);
			eu->nomeDaFonte = obs_source_get_name(f);
			eu->uuidDaFonte = obs_source_get_uuid(f);
		} else {
			blog(LOG_WARNING, "[BW camera virtual] a fonte guardada no evento nao existe mais: fica no PROGRAMA");
		}
	}
}

void BWCameraVirtual::Evento(enum obs_frontend_event evento, void *dados)
{
	BWCameraVirtual *eu = static_cast<BWCameraVirtual *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		eu->pronto = true;
		eu->Aplicar();
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		/* as fontes do evento vão embora. O próprio motor põe a câmera no PROGRAMA ao limpar o evento; aqui só
		 * paramos de vigiar e soltamos a fonte. O evento novo traz a escolha dele e ela é aplicada no fim da abertura. */
		eu->pronto = false;
		eu->motorSabe = false;
		eu->fonte = nullptr;
		break;
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STARTED:
		if (eu->reiniciando) {
			const uint64_t ms = (os_gettime_ns() - eu->pedidoDeReinicio) / 1000000ULL;
			eu->reiniciando = false;
			blog(LOG_INFO, "[BW camera virtual] reiniciada para trocar de imagem: %llu ms sem sinal", (unsigned long long)ms);
			emit eu->Aviso(QString::fromUtf8("A câmera virtual reiniciou para trocar de imagem: ficou %1 ms sem sinal.").arg(ms));
			if (eu->trocaPendente) {
				eu->trocaPendente = false;
				eu->Aplicar();
			}
		} else {
			blog(LOG_INFO, "[BW camera virtual] ligada");
		}
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STOPPED:
		if (!eu->reiniciando) {
			blog(LOG_INFO, "[BW camera virtual] desligada");
		}
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		eu->saindo = true;
		eu->pronto = false;
		eu->vigia->stop();
		break;
	default:
		break;
	}
}

/* leva a escolha ao motor. Entre PROGRAMA e as outras o motor pede reinício da câmera (a imagem vem de outro lugar):
 * faz sozinho e mede quanto tempo ficou sem sinal. Entre PRÉVIA e fontes, troca sem cair. */
void BWCameraVirtual::Aplicar()
{
	if (saindo || !Existe()) {
		return;
	}
	if (reiniciando) {
		trocaPendente = true; /* a câmera está no meio de um reinício: a troca nova entra quando ela voltar */
		return;
	}
	VCamConfig escolha;
	std::string nome;
	if (tipo == BWImagemDeSaida::Previa) {
		escolha.type = VCamOutputType::PreviewOutput;
	} else if (tipo == BWImagemDeSaida::Fonte) {
		escolha.type = VCamOutputType::SourceOutput;
		escolha.source = nomeDaFonte;
		nome = nomeDaFonte;
	} else {
		escolha.type = VCamOutputType::ProgramView;
	}
	const bool ligada = Ligada();
	const bool eraPrograma = tipoNoMotor == BWImagemDeSaida::Master;
	const bool seraPrograma = tipo == BWImagemDeSaida::Master;
	if (motorSabe && tipoNoMotor == tipo && fonteNoMotor == nome) {
		return; /* nada mudou */
	}
	/* logo depois de abrir um evento não dá para saber o que o motor tinha: com a câmera ligada, reinicia (serve nos dois casos) */
	const bool reiniciar = ligada && (!motorSabe || eraPrograma != seraPrograma);
	if (reiniciar) {
		reiniciando = true;
		pedidoDeReinicio = os_gettime_ns();
	}
	if (!MandarAoMotor(escolha, reiniciar)) {
		reiniciando = false;
		blog(LOG_ERROR, "[BW camera virtual] o motor nao aceitou a troca de imagem");
		emit Aviso(QString::fromUtf8("A câmera virtual não aceitou a troca de imagem."));
		return;
	}
	tipoNoMotor = tipo;
	fonteNoMotor = nome;
	motorSabe = true;
	blog(LOG_INFO, "[BW camera virtual] imagem: %s%s%s",
	     tipo == BWImagemDeSaida::Previa ? "PREVIA" : (tipo == BWImagemDeSaida::Fonte ? "fonte" : "PROGRAMA"),
	     ligada ? " (ligada" : " (desligada", reiniciar ? ", reiniciando)" : ")");
}

bool BWCameraVirtual::Escolher(int novoTipo, obs_source_t *novaFonte, QString &erro)
{
	if (novoTipo != BWImagemDeSaida::Master && novoTipo != BWImagemDeSaida::Previa && novoTipo != BWImagemDeSaida::Fonte) {
		erro = QString::fromUtf8("A câmera virtual mostra o PROGRAMA, o PREVIEW ou um input.");
		return false;
	}
	if (novoTipo == BWImagemDeSaida::Fonte && (!novaFonte || obs_source_removed(novaFonte))) {
		erro = QString::fromUtf8("Esse input não está mais na mesa.");
		return false;
	}
	if (!pronto) {
		erro = QString::fromUtf8("O evento ainda está abrindo.");
		return false;
	}
	tipo = novoTipo;
	if (novoTipo == BWImagemDeSaida::Fonte) {
		fonte = OBSGetWeakRef(novaFonte);
		nomeDaFonte = obs_source_get_name(novaFonte);
		uuidDaFonte = obs_source_get_uuid(novaFonte);
	} else {
		fonte = nullptr;
		nomeDaFonte.clear();
		uuidDaFonte.clear();
	}
	Aplicar();
	obs_frontend_save(); /* fica no evento já, não só ao fechar */
	emit Mudou();
	return true;
}

bool BWCameraVirtual::Ligar(bool ligar, QString &erro)
{
	if (!Existe()) {
		erro = QString::fromUtf8("Toque em Ligar neste PC, na coluna Câmera virtual.");
		return false;
	}
	if (reiniciando) {
		erro = QString::fromUtf8("A câmera virtual está trocando de imagem. Espere um instante.");
		return false;
	}
	if (ligar == Ligada()) {
		return true;
	}
	if (ligar) {
		Vigiar(); /* nunca liga apontando para uma fonte que já foi embora */
		obs_frontend_start_virtualcam();
	} else {
		obs_frontend_stop_virtualcam();
	}
	return true;
}

void BWCameraVirtual::VoltarAoPrograma(const QString &porque)
{
	tipo = BWImagemDeSaida::Master;
	fonte = nullptr;
	nomeDaFonte.clear();
	uuidDaFonte.clear();
	Aplicar();
	blog(LOG_WARNING, "[BW camera virtual] a fonte escolhida saiu: voltou para o PROGRAMA");
	emit Aviso(porque);
	emit Mudou();
}

/* uma vez por segundo: fonte apagada ou tirada da mesa nunca deixa a câmera com imagem parada */
void BWCameraVirtual::Vigiar()
{
	if (saindo || !pronto) {
		return;
	}
	if (reiniciando && os_gettime_ns() - pedidoDeReinicio > 6000000000ULL) {
		reiniciando = false;
		trocaPendente = false;
		blog(LOG_ERROR, "[BW camera virtual] nao voltou em 6 s depois da troca de imagem");
		emit Aviso(QString::fromUtf8("A câmera virtual não voltou depois da troca de imagem. Ligue de novo."));
		emit Mudou();
	}
	if (tipo != BWImagemDeSaida::Fonte) {
		return;
	}
	OBSSource f = OBSGetStrongRef(fonte);
	bool naMesa = false;
	if (f && !obs_source_removed(f)) {
		for (const OBSSource &daMesa : BWCena::FontesDaMesa()) {
			if (daMesa.Get() == f.Get()) {
				naMesa = true;
				break;
			}
		}
	}
	if (!naMesa) {
		VoltarAoPrograma(QString::fromUtf8("O input da câmera virtual saiu da mesa: ela voltou para o PROGRAMA."));
		return;
	}
	const char *nome = obs_source_get_name(f);
	if (nome && nomeDaFonte != nome) {
		nomeDaFonte = nome; /* trocaram o nome da fonte: o motor acha pelo nome */
		Aplicar();
	}
}

/* ===================== a tela ===================== */

BWRotasDeVideo::BWRotasDeVideo(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwRotasDeVideo");
	setAccessibleName(T("Rotas de vídeo"));
	setStyleSheet(BWEstilos::Folha("bwRotasDeVideo"));

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);
	QHBoxLayout *alto = new QHBoxLayout();
	alto->setSpacing(8);
	QLabel *titulo = new QLabel(T("Rotas de vídeo"), this);
	titulo->setObjectName("bwTituloDaTela");
	alto->addWidget(titulo);
	alto->addStretch(1);
	/* pedido do dono (28/12): daqui se chega às Saídas e ao REC. Quem abre as janelas é a mesa, pelos dois sinais. */
	QPushButton *paraSaidas = new QPushButton(T("SAÍDAS"), this);
	paraSaidas->setObjectName("bwForte");
	paraSaidas->setFocusPolicy(Qt::NoFocus);
	paraSaidas->setAccessibleName(T("Abrir Saídas"));
	paraSaidas->setToolTip(T("As telas ligadas neste computador: enquadrar, janela ou tela cheia"));
	connect(paraSaidas, &QPushButton::clicked, this, [this]() { emit PedirSaidas(); });
	alto->addWidget(paraSaidas);
	QPushButton *paraRec = new QPushButton(T("REC"), this);
	paraRec->setObjectName("bwForte");
	paraRec->setFocusPolicy(Qt::NoFocus);
	paraRec->setAccessibleName(T("Abrir REC"));
	paraRec->setToolTip(T("Pasta, formato e qualidade da gravação"));
	connect(paraRec, &QPushButton::clicked, this, [this]() { emit PedirRec(); });
	alto->addWidget(paraRec);
	tudo->addLayout(alto);
	QLabel *apoio = new QLabel(T("1. Marque a imagem na coluna da tela.  2. Ligue no alto da coluna. O mesmo botão desliga. Cada tela mostra uma imagem por vez."), this);
	apoio->setObjectName("bwNota");
	apoio->setWordWrap(true);
	tudo->addWidget(apoio);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setAccessibleName(T("Tabela das rotas de vídeo"));
	miolo = new QWidget(rolagem);
	miolo->setObjectName("bwMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setHorizontalSpacing(6);
	grade->setVerticalSpacing(4);
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	dito = new QLabel(this);
	dito->setObjectName("bwNota");
	dito->setWordWrap(true);
	tudo->addWidget(dito);

	if (BWTelas *telas = BWTelas::Motor()) {
		connect(telas, &BWTelas::Mudou, this, [this]() { Acertar(); });
		connect(telas, &BWTelas::Aviso, this, [this](const QString &texto) { Dizer(texto); });
	}
	if (BWCameraVirtual *camera = BWCameraVirtual::Motor()) {
		connect(camera, &BWCameraVirtual::Mudou, this, [this]() { Acertar(); });
		connect(camera, &BWCameraVirtual::Aviso, this, [this](const QString &texto) { Dizer(texto); });
	}
	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, [this]() { Acertar(); });
	relogio->start();
	setMinimumSize(480, 320);
	Acertar();
}

void BWRotasDeVideo::Dizer(const QString &texto)
{
	dito->setText(texto);
	dito->setAccessibleName(texto);
	emit Aviso(texto);
}

/* o que decide se a tabela precisa ser refeita: as saídas que existem e as fontes da mesa */
QString BWRotasDeVideo::Assinatura() const
{
	QString a;
	if (BWTelas *telas = BWTelas::Motor()) {
		for (const BWTelas::Saida &s : telas->Saidas()) {
			if (s.operador) {
				continue;
			}
			a += s.chave + '=' + s.nome + '=' + s.onde + (s.operador ? "o" : "") + (s.tela ? "t" : "") + '|';
		}
	}
	a += '#';
	for (const OBSSource &fonte : BWCena::FontesDaMesa()) {
		a += QString::fromUtf8(obs_source_get_uuid(fonte)) + QString::fromUtf8(obs_source_get_name(fonte)) + '|';
	}
	return a;
}

void BWRotasDeVideo::Refazer()
{
	while (QLayoutItem *item = grade->takeAt(0)) {
		if (item->widget()) {
			item->widget()->deleteLater();
		}
		delete item;
	}
	linhas.clear();
	colunas.clear();
	celulas.clear();
	estadoExterno[0] = estadoExterno[1] = nullptr;
	mostraDaCamera = nullptr;
	celulasDaCamera.clear();

	for (int i = 0; i < 4; i++) {
		Linha l;
		l.tipo = i; /* Master, MasterSemGC, Previa, Preta: na ordem do motor */
		l.nome = T(kFixas[i]);
		linhas.push_back(l);
	}
	for (const OBSSource &fonte : BWCena::FontesDaMesa()) {
		Linha l;
		l.tipo = BWImagemDeSaida::Fonte;
		l.fonte = OBSGetWeakRef(fonte);
		l.nome = QString::fromUtf8(obs_source_get_name(fonte));
		linhas.push_back(l);
	}

	BWTelas *telas = BWTelas::Motor();
	/* a tela da mesa nunca recebe imagem cheia: não vira coluna (dono, 28/12: coluna que não serve só confunde) */
	std::vector<BWTelas::Saida> saidas;
	if (telas) {
		for (const BWTelas::Saida &s : telas->Saidas()) {
			if (!s.operador) {
				saidas.push_back(s);
			}
		}
	}
	const int deVideo = int(saidas.size());
	/* uma coluna vazia separa as duas partes: os títulos não encostam */
	const int separador = 1 + std::max(deVideo, 1);
	const int primeiraExterna = separador + 1;
	grade->setColumnMinimumWidth(separador, 28);

	/* linha 0: os títulos das duas partes; linha 1: cabeça de cada coluna; da 2 em diante, as imagens */
	QLabel *parteVideo = new QLabel(T("SAÍDAS DE VÍDEO  ·  HDMI, placa, dock"), miolo);
	parteVideo->setObjectName("bwParte");
	grade->addWidget(parteVideo, 0, 1, 1, std::max(deVideo, 1));
	QLabel *parteExterna = new QLabel(T("EXTERNO  ·  internet e reunião"), miolo);
	parteExterna->setObjectName("bwParte");
	grade->addWidget(parteExterna, 0, primeiraExterna, 1, 2);
	grade->setColumnMinimumWidth(0, 170);

	if (deVideo == 0) {
		QLabel *nenhuma = new QLabel(T("Nenhuma tela além da mesa. Ligue um cabo HDMI, a placa ou a dock."), miolo);
		nenhuma->setObjectName("bwNota");
		nenhuma->setWordWrap(true);
		grade->addWidget(nenhuma, 1, 1);
	}
	for (int c = 0; c < deVideo; c++) {
		const BWTelas::Saida &s = saidas[size_t(c)];
		Coluna coluna;
		coluna.chave = s.chave;
		QWidget *cabeca = new QWidget(miolo);
		QVBoxLayout *dentro = new QVBoxLayout(cabeca);
		dentro->setContentsMargins(0, 0, 0, 0);
		dentro->setSpacing(3);
		QLabel *nome = new QLabel(s.nome, cabeca);
		nome->setObjectName("bwParte");
		dentro->addWidget(nome);
		coluna.onde = new QLabel(cabeca);
		coluna.onde->setObjectName("bwNota");
		dentro->addWidget(coluna.onde);
		coluna.ligar = new QPushButton(cabeca);
		coluna.ligar->setObjectName("bwLigarSaida");
		coluna.ligar->setCheckable(true);
		coluna.ligar->setFocusPolicy(Qt::NoFocus);
		const QString chave = s.chave;
		/* "toggled" e não "clicked": o leitor de tela (e a prova) vira o botão sem rato, e isso só avisa por aqui.
		 * Quando é a própria tela que acerta o botão, o aviso fica calado (QSignalBlocker em Acertar). */
		connect(coluna.ligar, &QPushButton::toggled, this, [this, chave](bool quer) {
			BWTelas *motor = BWTelas::Motor();
			QString erro;
			if (motor && !motor->Ligar(chave, quer, erro)) {
				Dizer(erro);
			}
			Acertar();
		});
		dentro->addWidget(coluna.ligar);
		grade->addWidget(cabeca, 1, 1 + c);
		grade->setColumnMinimumWidth(1 + c, 128);
		colunas.push_back(coluna);

		for (int l = 0; l < int(linhas.size()); l++) {
			Celula celula;
			celula.linha = l;
			celula.chave = s.chave;
			celula.botao = new QPushButton(miolo);
			celula.botao->setCheckable(true);
			celula.botao->setFocusPolicy(Qt::NoFocus);
			connect(celula.botao, &QPushButton::toggled, this, [this, chave, l](bool marcar) {
				BWTelas *motor = BWTelas::Motor();
				/* desmarcar a que já está escolhida não escolhe nada: a coluna sempre mostra uma imagem */
				if (marcar && motor && l >= 0 && l < int(linhas.size())) {
					const Linha &linha = linhas[size_t(l)];
					OBSSource fonte = OBSGetStrongRef(linha.fonte);
					if (linha.tipo == BWImagemDeSaida::Fonte && !fonte) {
						Dizer(T("Esse input não está mais na mesa."));
					} else {
						motor->Escolher(chave, linha.tipo, fonte);
						blog(LOG_INFO, "[BW rotas de video] saida mudou de imagem (linha %d)", l + 1);
					}
				}
				Acertar();
			});
			grade->addWidget(celula.botao, 2 + l, 1 + c);
			celulas.push_back(celula);
		}
	}

	/* EXTERNO: a transmissão mostra sempre o PROGRAMA (coluna fixa, sem fingir escolha);
	 * a câmera virtual tem imagem própria (item L): PROGRAMA, PRÉVIA ou uma fonte, e liga no alto da coluna */
	const char *const externas[2] = {"Transmissão", "Câmera virtual"};
	for (int e = 0; e < 2; e++) {
		/* a mesma cabeça das saídas de vídeo: nome, o que mostra e o estado, nas mesmas alturas */
		QWidget *cabeca = new QWidget(miolo);
		QVBoxLayout *dentro = new QVBoxLayout(cabeca);
		dentro->setContentsMargins(0, 0, 0, 0);
		dentro->setSpacing(3);
		QLabel *nome = new QLabel(T(externas[e]), cabeca);
		nome->setObjectName("bwParte");
		dentro->addWidget(nome);
		QLabel *mostra = new QLabel(e == 0 ? T("mostra o PROGRAMA") : T("imagem própria"), cabeca);
		mostra->setObjectName("bwNota");
		dentro->addWidget(mostra);
		estadoExterno[e] = new QPushButton(cabeca);
		estadoExterno[e]->setCheckable(true);
		estadoExterno[e]->setFocusPolicy(Qt::NoFocus);
		dentro->addWidget(estadoExterno[e]);
		grade->addWidget(cabeca, 1, primeiraExterna + e);
		grade->setColumnMinimumWidth(primeiraExterna + e, 128);
		if (e == 0) {
			estadoExterno[e]->setEnabled(false); /* só mostra: pôr a transmissão no ar é na mesa */
			QLabel *fixa = new QLabel(T("sempre"), miolo);
			fixa->setObjectName("bwNota");
			fixa->setAlignment(Qt::AlignCenter);
			fixa->setAccessibleName(T("Transmissão: mostra sempre o PROGRAMA"));
			grade->addWidget(fixa, 2, primeiraExterna + e);
			continue;
		}
		mostraDaCamera = mostra;
		estadoExterno[e]->setObjectName("bwLigarSaida");
		connect(estadoExterno[e], &QPushButton::toggled, this, [this](bool quer) {
			BWCameraVirtual *camera = BWCameraVirtual::Motor();
			QString erro;
			if (camera && !camera->Existe()) {
				Dizer(camera->LigarNestePC(erro) ? T("Se o Windows perguntar, toque em Sim. Em alguns segundos este botão passa a dizer Desligada.") : erro);
			} else if (camera && !camera->Ligar(quer, erro)) {
				Dizer(erro);
			}
			Acertar();
		});
		for (int l = 0; l < int(linhas.size()); l++) {
			const int tipoDaLinha = linhas[size_t(l)].tipo;
			if (tipoDaLinha == BWImagemDeSaida::MasterSemGC || tipoDaLinha == BWImagemDeSaida::Preta) {
				/* o motor da câmera virtual não tem estas duas: a coluna diz, em vez de fingir */
				QLabel *naoTem = new QLabel(T("—"), miolo);
				naoTem->setObjectName("bwNota");
				naoTem->setAlignment(Qt::AlignCenter);
				naoTem->setAccessibleName(T("%1 em Câmera virtual: não tem").arg(linhas[size_t(l)].nome));
				grade->addWidget(naoTem, 2 + l, primeiraExterna + e);
				continue;
			}
			Celula celula;
			celula.linha = l;
			celula.botao = new QPushButton(miolo);
			celula.botao->setCheckable(true);
			celula.botao->setFocusPolicy(Qt::NoFocus);
			connect(celula.botao, &QPushButton::toggled, this, [this, l](bool marcar) {
				BWCameraVirtual *camera = BWCameraVirtual::Motor();
				if (marcar && camera && l >= 0 && l < int(linhas.size())) {
					const Linha &linha = linhas[size_t(l)];
					OBSSource fonte = OBSGetStrongRef(linha.fonte);
					QString erro;
					if (!camera->Escolher(linha.tipo, fonte, erro)) {
						Dizer(erro);
					}
				}
				Acertar();
			});
			grade->addWidget(celula.botao, 2 + l, primeiraExterna + e);
			celulasDaCamera.push_back(celula);
		}
	}

	for (int l = 0; l < int(linhas.size()); l++) {
		QLabel *nome = new QLabel(linhas[size_t(l)].nome, miolo);
		nome->setAccessibleName(T("Imagem: %1").arg(linhas[size_t(l)].nome));
		grade->addWidget(nome, 2 + l, 0);
	}
	grade->setRowStretch(2 + int(linhas.size()), 1);
	grade->setColumnStretch(primeiraExterna + 2, 1);
	/* a tabela inteira à vista: a janela cresce até onde a tela deixa, para o botão de ligar não sumir rolando */
	QTimer::singleShot(0, this, [this]() {
		QWidget *janela = window();
		QWidget *vista = miolo->parentWidget();
		if (!janela || !vista || !janela->isVisible() || janela->isMaximized() || !janela->screen()) {
			return;
		}
		const QRect livre = janela->screen()->availableGeometry();
		const int faltaA = miolo->sizeHint().height() - vista->height(), faltaL = miolo->sizeHint().width() - vista->width();
		const int a = std::min(janela->height() + std::max(0, faltaA), livre.height() - 60);
		const int l = std::min(janela->width() + std::max(0, faltaL), livre.width() - 20);
		if (a > janela->height() || l > janela->width()) {
			janela->resize(std::max(l, janela->width()), std::max(a, janela->height()));
			janela->move(std::clamp(janela->x(), livre.left(), std::max(livre.left(), livre.right() - janela->width())),
				     std::clamp(janela->y(), livre.top(), std::max(livre.top(), livre.bottom() - janela->height() - 40)));
		}
	});
}

void BWRotasDeVideo::Acertar()
{
	if (!isVisible() && !assinatura.isEmpty()) {
		return;
	}
	const QString agora = Assinatura();
	if (agora != assinatura) {
		assinatura = agora;
		Refazer();
	}
	BWTelas *telas = BWTelas::Motor();
	if (!telas) {
		return;
	}
	for (Coluna &coluna : colunas) {
		const int i = telas->Indice(coluna.chave);
		if (i < 0) {
			continue;
		}
		const BWTelas::Saida &s = telas->Saidas()[size_t(i)];
		const QString onde = !s.tela ? T("sem sinal") : (s.operador ? T("tela da mesa") : s.onde);
		if (coluna.onde->text() != onde) {
			coluna.onde->setText(onde);
		}
		const QString texto = s.ligada ? T("LIGADA") : (s.esperando ? T("Esperando o toque") : T("Desligada"));
		if (coluna.ligar->text() != texto || coluna.ligar->isChecked() != s.ligada) {
			QSignalBlocker calado(coluna.ligar);
			coluna.ligar->setText(texto);
			coluna.ligar->setChecked(s.ligada);
			coluna.ligar->setAccessibleName(T("%1: %2").arg(s.nome, s.ligada ? T("ligada") : T("desligada")));
		}
	}
	if (estadoExterno[0]) {
		const bool noAr = obs_frontend_streaming_active();
		const QString texto = noAr ? T("NO AR") : T("Parada");
		if (estadoExterno[0]->text() != texto) {
			QSignalBlocker calado(estadoExterno[0]);
			estadoExterno[0]->setText(texto);
			estadoExterno[0]->setChecked(noAr);
			estadoExterno[0]->setAccessibleName(T("Transmissão: %1").arg(texto.toLower()));
		}
	}
	BWCameraVirtual *camera = BWCameraVirtual::Motor();
	if (estadoExterno[1] && camera) {
		const bool existe = camera->Existe();
		const bool ligada = existe && camera->Ligada();
		const QString texto = !existe ? T("Ligar neste PC") : (camera->Trocando() ? T("Trocando…") : (ligada ? T("LIGADA") : T("Desligada")));
		if (estadoExterno[1]->text() != texto || estadoExterno[1]->isChecked() != ligada || !estadoExterno[1]->isEnabled()) {
			QSignalBlocker calado(estadoExterno[1]);
			estadoExterno[1]->setText(texto);
			estadoExterno[1]->setChecked(ligada);
			estadoExterno[1]->setEnabled(true);
			estadoExterno[1]->setAccessibleName(T("Câmera virtual: %1").arg(!existe ? T("não registrada neste PC") : (ligada ? T("ligada") : T("desligada"))));
		}
		const QString nota = existe ? T("aparece no Zoom e no Teams") : T("falta ligar neste PC (uma vez só)");
		if (mostraDaCamera && mostraDaCamera->text() != nota) {
			mostraDaCamera->setText(nota);
		}
		for (Celula &celula : celulasDaCamera) {
			if (celula.linha >= int(linhas.size())) {
				continue;
			}
			const Linha &linha = linhas[size_t(celula.linha)];
			bool marcada = camera->Tipo() == linha.tipo;
			if (marcada && linha.tipo == BWImagemDeSaida::Fonte) {
				OBSSource daLinha = OBSGetStrongRef(linha.fonte);
				OBSSource daCamera = camera->Fonte();
				marcada = daLinha && daCamera.Get() == daLinha.Get();
			}
			const QString dito = marcada ? (ligada ? T("NA CÂMERA") : T("Escolhida")) : QString();
			const QString falado = T("%1 em Câmera virtual: %2").arg(linha.nome, marcada ? (ligada ? T("na câmera") : T("escolhida")) : T("não"));
			if (celula.botao->isChecked() != marcada || celula.botao->text() != dito || celula.botao->accessibleName() != falado ||
			    celula.botao->isEnabled() != existe) {
				QSignalBlocker calado(celula.botao);
				celula.botao->setChecked(marcada);
				celula.botao->setText(dito);
				celula.botao->setAccessibleName(falado);
				celula.botao->setEnabled(existe);
			}
		}
	}
	for (Celula &celula : celulas) {
		const int i = telas->Indice(celula.chave);
		if (i < 0 || celula.linha >= int(linhas.size())) {
			continue;
		}
		const BWTelas::Saida &s = telas->Saidas()[size_t(i)];
		const Linha &linha = linhas[size_t(celula.linha)];
		bool marcada = s.tipo == linha.tipo;
		if (marcada && linha.tipo == BWImagemDeSaida::Fonte) {
			OBSSource daLinha = OBSGetStrongRef(linha.fonte);
			OBSSource daSaida = telas->FonteDa(s);
			marcada = daLinha && daSaida.Get() == daLinha.Get();
		}
		const QString texto = marcada ? (s.ligada ? T("NA TELA") : T("Escolhida")) : QString();
		const QString falado = T("%1 em %2: %3").arg(linha.nome, s.nome, marcada ? (s.ligada ? T("na tela") : T("escolhida")) : T("não"));
		if (celula.botao->isChecked() != marcada || celula.botao->text() != texto || celula.botao->accessibleName() != falado) {
			QSignalBlocker calado(celula.botao);
			celula.botao->setChecked(marcada);
			celula.botao->setText(texto);
			celula.botao->setAccessibleName(falado);
		}
	}
}
