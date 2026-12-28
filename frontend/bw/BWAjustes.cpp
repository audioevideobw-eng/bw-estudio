/******************************************************************************
    BW Estúdio ao vivo: janela AJUSTES (item I da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWAjustes.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <graphics/graphics.h>

#include <QComboBox>
#include <QColor>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMap>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <string>
#include <vector>

namespace {
QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

struct Tamanho {
	int cx, cy;
	const char *nome;
};
const Tamanho kTamanhos[] = {{1920, 1080, "Full HD (1920 x 1080)"}, {1280, 720, "HD (1280 x 720)"}, {3840, 2160, "4K (3840 x 2160)"}};
/* os nomes são os que o OBS guarda em Video/FPSCommon */
const char *const kQuadros[] = {"30", "60", "29.97", "59.94", "25 PAL", "50 PAL", "24 NTSC"};
const char *const kQuadrosDitos[] = {"30", "60", "29,97", "59,94", "25", "50", "23,976"};

/* serviço: o que se lê, o tipo do OBS e o nome que o OBS dá ao serviço (rtmp_common) */
struct Servico {
	const char *dito, *tipo, *nome;
};
const Servico kServicos[] = {{"YouTube", "rtmp_common", "YouTube - RTMPS"},
			     {"Facebook Live", "rtmp_common", "Facebook Live"},
			     {"Twitch", "rtmp_common", "Twitch"},
			     {"Outro servidor (RTMP ou SRT)", "rtmp_custom", ""}};

/* perfis: tamanho, quadros, qualidade da imagem (kbps) e do som (kbps) */
struct Perfil {
	const char *nome, *dica;
	int tamanho, quadros, video, som;
};
const Perfil kPerfis[3] = {
	{"Evento com transmissão", "Full HD, 30 quadros, 6000 kbps: o comum para YouTube", 0, 0, 6000, 160},
	{"Só gravação", "Full HD, 60 quadros; não muda nada da transmissão", 0, 1, 0, 0},
	{"Reunião", "HD, 30 quadros, 2500 kbps: leve, para Zoom, Teams e Meet", 1, 0, 2500, 128},
};

/* o primeiro servidor que o OBS oferece para o serviço (o "principal") */
std::string ServidorDoServico(const char *nomeDoServico)
{
	std::string servidor;
	obs_properties_t *props = obs_get_service_properties("rtmp_common");
	if (!props) {
		return servidor;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_string(ajustes, "service", nomeDoServico);
	obs_property_t *doServico = obs_properties_get(props, "service");
	if (doServico) {
		obs_property_modified(doServico, ajustes);
	}
	obs_property_t *lista = obs_properties_get(props, "server");
	if (lista && obs_property_list_item_count(lista) > 0) {
		const char *primeiro = obs_property_list_item_string(lista, 0);
		servidor = primeiro ? primeiro : "";
	}
	obs_properties_destroy(props);
	return servidor;
}

struct Ligacao {
	obs_hotkey_id atalho;
	QString tecla;
};
} // namespace

BWAjustes::BWAjustes(QWidget *parent) : QWidget(parent)
{
	Montar();
	Carregar();
}

void BWAjustes::Montar()
{
	setObjectName("bwAjustes");
	setAccessibleName(T("Ajustes"));
	setStyleSheet("QWidget#bwAjustes { background: #0E1117; }"
		      "QLabel { color: #E7EAF0; font-size: 14px; }"
		      "QLabel#bwAjustesTitulo { font-size: 18px; font-weight: 700; }"
		      "QLabel#bwAjustesApoio { color: #9AA3B2; font-size: 13px; }"
		      "QLabel#bwAjustesTravado { color: #FFB74D; font-size: 13px; font-weight: 700; }"
		      "QComboBox, QLineEdit, QSpinBox { height: 30px; min-height: 30px; max-height: 30px; font-size: 13px; }"
		      "QPushButton { height: 32px; min-height: 32px; max-height: 32px; margin: 0; padding: 0 12px; border-radius: 6px;"
		      " background: #232A36; color: #E7EAF0; font-size: 13px; border: 1px solid #323B4A; }"
		      "QPushButton#bwAjustesAplicar { background: #1E6FD9; border-color: #4C93F0; color: white; font-weight: 700; }"
		      "QPushButton:disabled { color: #6B7483; background: #1A1F29; }");

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);

	QLabel *titulo = new QLabel(T("Ajustes"), this);
	titulo->setObjectName("bwAjustesTitulo");
	tudo->addWidget(titulo);

	QHBoxLayout *linhaDosPerfis = new QHBoxLayout();
	linhaDosPerfis->setSpacing(6);
	QLabel *rotuloDosPerfis = new QLabel(T("Perfil pronto:"), this);
	rotuloDosPerfis->setObjectName("bwAjustesApoio");
	linhaDosPerfis->addWidget(rotuloDosPerfis);
	for (int i = 0; i < 3; i++) {
		perfis[i] = new QPushButton(T(kPerfis[i].nome), this);
		perfis[i]->setFocusPolicy(Qt::NoFocus);
		perfis[i]->setToolTip(T(kPerfis[i].dica));
		perfis[i]->setAccessibleName(T("Perfil: %1").arg(T(kPerfis[i].nome)));
		connect(perfis[i], &QPushButton::clicked, this, [this, i]() { UsarPerfil(i); });
		linhaDosPerfis->addWidget(perfis[i]);
	}
	linhaDosPerfis->addStretch(1);
	tudo->addLayout(linhaDosPerfis);

	travado = new QLabel(this);
	travado->setObjectName("bwAjustesTravado");
	travado->setWordWrap(true);
	tudo->addWidget(travado);

	abas = new QTabWidget(this);
	abas->setAccessibleName(T("Partes dos ajustes"));
	tudo->addWidget(abas, 1);

	/* ---- Evento */
	{
		QWidget *pagina = new QWidget(abas);
		QFormLayout *forma = new QFormLayout(pagina);
		tamanho = new QComboBox(pagina);
		tamanho->setAccessibleName(T("Tamanho da imagem"));
		for (const Tamanho &t : kTamanhos) {
			tamanho->addItem(T(t.nome));
		}
		forma->addRow(T("Tamanho da imagem"), tamanho);
		quadros = new QComboBox(pagina);
		quadros->setAccessibleName(T("Quadros por segundo"));
		for (size_t i = 0; i < sizeof(kQuadros) / sizeof(kQuadros[0]); i++) {
			quadros->addItem(T(kQuadrosDitos[i]), T(kQuadros[i]));
		}
		forma->addRow(T("Quadros por segundo"), quadros);
		idioma = new QComboBox(pagina);
		idioma->setAccessibleName(T("Idioma"));
		idioma->addItem(T("Português (Brasil)"), "pt-BR");
		idioma->addItem(T("English"), "en-US");
		idioma->addItem(T("Español"), "es-ES");
		forma->addRow(T("Idioma"), idioma);
		QLabel *nota = new QLabel(T("O programa e a gravação saem neste tamanho. O idioma vale na próxima abertura."), pagina);
		nota->setObjectName("bwAjustesApoio");
		nota->setWordWrap(true);
		forma->addRow(nota);
		abas->addTab(pagina, T("Evento"));
	}

	/* ---- Transmissão */
	{
		QWidget *pagina = new QWidget(abas);
		QFormLayout *forma = new QFormLayout(pagina);
		servico = new QComboBox(pagina);
		servico->setAccessibleName(T("Serviço de transmissão"));
		for (const Servico &s : kServicos) {
			servico->addItem(T(s.dito));
		}
		forma->addRow(T("Serviço"), servico);
		servidor = new QLineEdit(pagina);
		servidor->setAccessibleName(T("Servidor de transmissão"));
		servidor->setPlaceholderText(T("rtmp://... ou srt://..."));
		forma->addRow(T("Servidor"), servidor);
		chave = new QLineEdit(pagina);
		chave->setAccessibleName(T("Chave de transmissão"));
		chave->setEchoMode(QLineEdit::Password);
		forma->addRow(T("Chave"), chave);
		notaDaChave = new QLabel(pagina);
		notaDaChave->setObjectName("bwAjustesApoio");
		notaDaChave->setWordWrap(true);
		forma->addRow(notaDaChave);
		qualidade = new QSpinBox(pagina);
		qualidade->setAccessibleName(T("Qualidade da imagem na transmissão"));
		qualidade->setRange(500, 51000);
		qualidade->setSingleStep(500);
		qualidade->setSuffix(T(" kbps"));
		forma->addRow(T("Qualidade da imagem"), qualidade);
		qualidadeDoSom = new QSpinBox(pagina);
		qualidadeDoSom->setAccessibleName(T("Qualidade do som na transmissão"));
		qualidadeDoSom->setRange(64, 320);
		qualidadeDoSom->setSingleStep(32);
		qualidadeDoSom->setSuffix(T(" kbps"));
		forma->addRow(T("Qualidade do som"), qualidadeDoSom);
		notaDaQualidade = new QLabel(pagina);
		notaDaQualidade->setObjectName("bwAjustesApoio");
		notaDaQualidade->setWordWrap(true);
		forma->addRow(notaDaQualidade);
		connect(servico, &QComboBox::currentIndexChanged, this, [this](int qual) {
			const bool outro = qual >= 0 && qual < int(sizeof(kServicos) / sizeof(kServicos[0])) && !*kServicos[qual].nome;
			servidor->setEnabled(outro && !NoArOuGravando());
			if (!outro && qual >= 0) {
				servidor->setText(T("escolhido pelo serviço"));
			} else if (servidor->text() == T("escolhido pelo serviço")) {
				servidor->clear();
			}
		});
		abas->addTab(pagina, T("Transmissão"));
	}

	/* ---- Som */
	{
		QWidget *pagina = new QWidget(abas);
		QFormLayout *forma = new QFormLayout(pagina);
		taxa = new QComboBox(pagina);
		taxa->setAccessibleName(T("Taxa do som"));
		taxa->addItem(T("48 kHz (vídeo)"), 48000);
		taxa->addItem(T("44,1 kHz"), 44100);
		forma->addRow(T("Taxa"), taxa);
		canais = new QComboBox(pagina);
		canais->setAccessibleName(T("Canais do som"));
		canais->addItem(T("Estéreo"), "Stereo");
		canais->addItem(T("Mono"), "Mono");
		forma->addRow(T("Canais"), canais);
		QLabel *nota = new QLabel(T("Mudar a taxa ou os canais só vale na próxima abertura do programa. "
					    "Aparelhos, volumes e para onde cada som vai ficam em Rotas de áudio."),
					  pagina);
		nota->setObjectName("bwAjustesApoio");
		nota->setWordWrap(true);
		forma->addRow(nota);
		abas->addTab(pagina, T("Som"));
	}

	/* ---- Atalhos */
	{
		QWidget *pagina = new QWidget(abas);
		QVBoxLayout *coluna = new QVBoxLayout(pagina);
		resumoDosAtalhos = new QLabel(pagina);
		resumoDosAtalhos->setWordWrap(true);
		coluna->addWidget(resumoDosAtalhos);
		atalhos = new QListWidget(pagina);
		atalhos->setAccessibleName(T("Atalhos de teclado com tecla"));
		coluna->addWidget(atalhos, 1);
		QPushButton *mudar = new QPushButton(T("Mudar atalhos (Avançado)"), pagina);
		mudar->setFocusPolicy(Qt::NoFocus);
		connect(mudar, &QPushButton::clicked, this, [this]() { AbrirAvancado(); });
		coluna->addWidget(mudar, 0, Qt::AlignLeft);
		abas->addTab(pagina, T("Atalhos"));
	}

	/* ---- Computador */
	{
		QWidget *pagina = new QWidget(abas);
		QVBoxLayout *coluna = new QVBoxLayout(pagina);
		computador = new QLabel(pagina);
		computador->setAccessibleName(T("Dados do computador"));
		computador->setWordWrap(true);
		computador->setTextInteractionFlags(Qt::TextSelectableByMouse);
		coluna->addWidget(computador);
		QPushButton *rec = new QPushButton(T("Abrir o REC (pasta, formato e qualidade da gravação)"), pagina);
		rec->setFocusPolicy(Qt::NoFocus);
		connect(rec, &QPushButton::clicked, this, [this]() { emit PedirRec(); });
		coluna->addWidget(rec, 0, Qt::AlignLeft);
		coluna->addStretch(1);
		abas->addTab(pagina, T("Computador"));
	}

	dito = new QLabel(this);
	dito->setObjectName("bwAjustesApoio");
	dito->setWordWrap(true);
	tudo->addWidget(dito);

	QHBoxLayout *pe = new QHBoxLayout();
	QPushButton *avancado = new QPushButton(T("Avançado"), this);
	avancado->setFocusPolicy(Qt::NoFocus);
	avancado->setToolTip(T("Abre as configurações completas do motor (OBS Studio)"));
	connect(avancado, &QPushButton::clicked, this, [this]() { AbrirAvancado(); });
	pe->addWidget(avancado);
	pe->addStretch(1);
	aplicar = new QPushButton(T("Aplicar"), this);
	aplicar->setObjectName("bwAjustesAplicar");
	aplicar->setFocusPolicy(Qt::NoFocus);
	connect(aplicar, &QPushButton::clicked, this, [this]() { Aplicar(); });
	pe->addWidget(aplicar);
	tudo->addLayout(pe);

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (isVisible()) {
			AcertarTravas();
		}
	});
	relogio->start();
	setMinimumSize(520, 420);
}

void BWAjustes::Dizer(const QString &texto)
{
	dito->setText(texto);
	dito->setAccessibleName(texto);
	emit Aviso(texto);
}

bool BWAjustes::NoArOuGravando() const
{
	return obs_frontend_streaming_active() || obs_frontend_recording_active() || obs_frontend_virtualcam_active() ||
	       obs_frontend_replay_buffer_active();
}

void BWAjustes::AcertarTravas()
{
	const bool preso = NoArOuGravando();
	const QString texto = preso ? T("No ar ou gravando: tamanho, quadros, som e servidor ficam travados. Pare para mudar.") : QString();
	if (travado->text() != texto) {
		travado->setText(texto);
		travado->setAccessibleName(texto);
		travado->setVisible(preso);
	}
	tamanho->setEnabled(!preso);
	quadros->setEnabled(!preso);
	taxa->setEnabled(!preso);
	canais->setEnabled(!preso);
	servico->setEnabled(!preso);
	chave->setEnabled(!preso);
	const int qual = servico->currentIndex();
	servidor->setEnabled(!preso && qual >= 0 && !*kServicos[qual].nome);
	qualidade->setEnabled(!preso && modoSimples);
	qualidadeDoSom->setEnabled(!preso && modoSimples);
	for (QPushButton *perfil : perfis) {
		perfil->setEnabled(!preso);
	}
}

void BWAjustes::Carregar()
{
	config_t *perfil = obs_frontend_get_profile_config();
	config_t *geral = obs_frontend_get_user_config();
	if (!perfil || !geral) {
		Dizer(T("Os ajustes não puderam ser lidos agora."));
		return;
	}

	/* Evento */
	const int cx = int(config_get_uint(perfil, "Video", "BaseCX")), cy = int(config_get_uint(perfil, "Video", "BaseCY"));
	int doTamanho = -1;
	for (int i = 0; i < int(sizeof(kTamanhos) / sizeof(kTamanhos[0])); i++) {
		if (kTamanhos[i].cx == cx && kTamanhos[i].cy == cy) {
			doTamanho = i;
		}
	}
	while (tamanho->count() > int(sizeof(kTamanhos) / sizeof(kTamanhos[0]))) {
		tamanho->removeItem(tamanho->count() - 1);
	}
	if (doTamanho < 0) {
		/* tamanho fora da lista (posto no Avançado): aparece como está e não é trocado sem querer */
		tamanho->addItem(T("Como está (%1 x %2)").arg(cx).arg(cy));
		doTamanho = tamanho->count() - 1;
	}
	tamanho->setCurrentIndex(doTamanho);
	const char *comum = config_get_string(perfil, "Video", "FPSCommon");
	const int doQuadro = config_get_uint(perfil, "Video", "FPSType") == 0 ? quadros->findData(T(comum ? comum : "30")) : -1;
	while (quadros->count() > int(sizeof(kQuadros) / sizeof(kQuadros[0]))) {
		quadros->removeItem(quadros->count() - 1);
	}
	if (doQuadro < 0) {
		quadros->addItem(T("Como está (posto no Avançado)"), QString());
		quadros->setCurrentIndex(quadros->count() - 1);
	} else {
		quadros->setCurrentIndex(doQuadro);
	}
	const char *lingua = config_get_string(geral, "General", "Language");
	idiomaAoAbrir = T(lingua && *lingua ? lingua : "pt-BR");
	int daLingua = idioma->findData(idiomaAoAbrir);
	if (daLingua < 0) {
		idioma->addItem(idiomaAoAbrir, idiomaAoAbrir);
		daLingua = idioma->count() - 1;
	}
	idioma->setCurrentIndex(daLingua);

	/* Transmissão: a chave nunca é mostrada nem lida para a tela; só se sabe se existe */
	OBSService atual = obs_frontend_get_streaming_service();
	bool temChave = false;
	int doServico = int(sizeof(kServicos) / sizeof(kServicos[0])) - 1;
	QString servidorGuardado;
	if (atual) {
		OBSDataAutoRelease ajustes = obs_service_get_settings(atual);
		const char *guardada = obs_data_get_string(ajustes, "key");
		temChave = guardada && *guardada;
		const char *tipo = obs_service_get_type(atual);
		const char *nome = obs_data_get_string(ajustes, "service");
		servidorGuardado = QString::fromUtf8(obs_data_get_string(ajustes, "server"));
		if (tipo && strcmp(tipo, "rtmp_common") == 0) {
			for (int i = 0; i < int(sizeof(kServicos) / sizeof(kServicos[0])); i++) {
				if (*kServicos[i].nome && nome && strcmp(kServicos[i].nome, nome) == 0) {
					doServico = i;
				}
			}
			if (doServico == int(sizeof(kServicos) / sizeof(kServicos[0])) - 1) {
				/* serviço da lista do OBS que não está na nossa: fica como está, e mudar é no Avançado */
				servidorGuardado = T("%1 (posto no Avançado)").arg(QString::fromUtf8(nome ? nome : ""));
			}
		}
	}
	servico->setCurrentIndex(doServico);
	if (!*kServicos[doServico].nome) {
		servidor->setText(servidorGuardado);
	}
	chave->clear();
	chave->setPlaceholderText(temChave ? T("chave guardada (escondida); digite para trocar") : T("sem chave; quem digita é você"));
	notaDaChave->setText(T("A chave fica só neste computador e nunca aparece na tela, no registro nem em arquivo exportado."));

	const char *modo = config_get_string(perfil, "Output", "Mode");
	modoSimples = !modo || astrcmpi(modo, "Simple") == 0;
	if (modoSimples) {
		qualidade->setValue(int(config_get_uint(perfil, "SimpleOutput", "VBitrate")));
		qualidadeDoSom->setValue(int(config_get_uint(perfil, "SimpleOutput", "ABitrate")));
		notaDaQualidade->setText(T("YouTube em Full HD a 30 quadros: 4500 a 9000 kbps. A internet do local precisa do dobro, de subida."));
	} else {
		notaDaQualidade->setText(T("A qualidade está no modo completo do motor: mude em Avançado, Saída."));
	}

	/* Som */
	taxaAoAbrir = int(config_get_uint(perfil, "Audio", "SampleRate"));
	const char *canal = config_get_string(perfil, "Audio", "ChannelSetup");
	canaisAoAbrir = T(canal && *canal ? canal : "Stereo");
	int daTaxa = taxa->findData(taxaAoAbrir);
	taxa->setCurrentIndex(daTaxa < 0 ? 0 : daTaxa);
	int doCanal = canais->findData(canaisAoAbrir);
	if (doCanal < 0) {
		canais->addItem(T("Como está (%1)").arg(canaisAoAbrir), canaisAoAbrir);
		doCanal = canais->count() - 1;
	}
	canais->setCurrentIndex(doCanal);

	EncherAtalhos();
	EncherComputador();
	AcertarTravas();
	dito->clear();
}

void BWAjustes::UsarPerfil(int qual)
{
	if (qual < 0 || qual > 2 || NoArOuGravando()) {
		return;
	}
	const Perfil &p = kPerfis[qual];
	tamanho->setCurrentIndex(p.tamanho);
	quadros->setCurrentIndex(p.quadros);
	if (p.video > 0 && modoSimples) {
		qualidade->setValue(p.video);
		qualidadeDoSom->setValue(p.som);
	}
	Dizer(T("Perfil \"%1\" posto na tela (%2). Toque em Aplicar para valer.").arg(T(p.nome), T(p.dica)));
}

void BWAjustes::Aplicar()
{
	config_t *perfil = obs_frontend_get_profile_config();
	config_t *geral = obs_frontend_get_user_config();
	if (!perfil || !geral) {
		return;
	}
	const bool preso = NoArOuGravando();
	QStringList feito;
	bool pedeReabrir = false;

	/* Evento: tamanho e quadros, pelas mesmas chaves das Configurações */
	if (!preso) {
		bool mudouVideo = false;
		const int doTamanho = tamanho->currentIndex();
		if (doTamanho >= 0 && doTamanho < int(sizeof(kTamanhos) / sizeof(kTamanhos[0]))) {
			const Tamanho &t = kTamanhos[doTamanho];
			if (int(config_get_uint(perfil, "Video", "BaseCX")) != t.cx || int(config_get_uint(perfil, "Video", "BaseCY")) != t.cy ||
			    int(config_get_uint(perfil, "Video", "OutputCX")) != t.cx || int(config_get_uint(perfil, "Video", "OutputCY")) != t.cy) {
				config_set_uint(perfil, "Video", "BaseCX", uint64_t(t.cx));
				config_set_uint(perfil, "Video", "BaseCY", uint64_t(t.cy));
				config_set_uint(perfil, "Video", "OutputCX", uint64_t(t.cx));
				config_set_uint(perfil, "Video", "OutputCY", uint64_t(t.cy));
				mudouVideo = true;
				feito << T("imagem em %1 x %2").arg(t.cx).arg(t.cy);
			}
		}
		const QString pedido = quadros->currentData().toString();
		if (!pedido.isEmpty()) {
			const char *tinha = config_get_string(perfil, "Video", "FPSCommon");
			if (config_get_uint(perfil, "Video", "FPSType") != 0 || pedido != T(tinha ? tinha : "")) {
				config_set_uint(perfil, "Video", "FPSType", 0);
				config_set_string(perfil, "Video", "FPSCommon", pedido.toUtf8().constData());
				mudouVideo = true;
				feito << T("%1 quadros por segundo").arg(quadros->currentText());
			}
		}
		if (mudouVideo) {
			config_save_safe(perfil, "tmp", nullptr);
			obs_frontend_reset_video();
			blog(LOG_INFO, "[BW ajustes] imagem do evento mudada pelos Ajustes (mesmas chaves das Configuracoes)");
		}

		/* Som: só vale ao reabrir, como no OBS */
		const int novaTaxa = taxa->currentData().toInt();
		const QString novoCanal = canais->currentData().toString();
		if (novaTaxa != taxaAoAbrir || novoCanal != canaisAoAbrir) {
			config_set_uint(perfil, "Audio", "SampleRate", uint64_t(novaTaxa));
			config_set_string(perfil, "Audio", "ChannelSetup", novoCanal.toUtf8().constData());
			config_save_safe(perfil, "tmp", nullptr);
			taxaAoAbrir = novaTaxa;
			canaisAoAbrir = novoCanal;
			pedeReabrir = true;
			feito << T("som em %1").arg(taxa->currentText());
			blog(LOG_INFO, "[BW ajustes] taxa ou canais do som mudados (vale ao reabrir)");
		}

		/* Transmissão */
		const int doServico = servico->currentIndex();
		OBSService atual = obs_frontend_get_streaming_service();
		if (doServico >= 0 && doServico < int(sizeof(kServicos) / sizeof(kServicos[0]))) {
			const Servico &s = kServicos[doServico];
			OBSDataAutoRelease antigos = atual ? obs_service_get_settings(atual) : obs_data_create();
			const std::string chaveAntiga = obs_data_get_string(antigos, "key");
			const std::string servidorAntigo = obs_data_get_string(antigos, "server");
			const std::string nomeAntigo = obs_data_get_string(antigos, "service");
			const char *tipoAntigo = atual ? obs_service_get_type(atual) : "";
			const QString digitada = chave->text();
			const bool eOutro = !*s.nome;
			std::string novoServidor = eOutro ? servidor->text().trimmed().toStdString() : ServidorDoServico(s.nome);
			if (!eOutro && novoServidor.empty()) {
				novoServidor = "auto";
			}
			/* serviço posto no Avançado que não está na nossa lista: só se troca se a pessoa escreveu um servidor */
			const bool postoNoAvancado = eOutro && tipoAntigo && strcmp(tipoAntigo, "rtmp_common") == 0;
			const bool mudouServico = !postoNoAvancado && (strcmp(tipoAntigo ? tipoAntigo : "", s.tipo) != 0 ||
								      (!eOutro && nomeAntigo != s.nome) || (eOutro && servidorAntigo != novoServidor));
			if (mudouServico || !digitada.isEmpty()) {
				OBSDataAutoRelease novos = obs_data_create();
				const bool trocaTipo = mudouServico;
				if (trocaTipo) {
					if (!eOutro) {
						obs_data_set_string(novos, "service", s.nome);
					}
					obs_data_set_string(novos, "server", novoServidor.c_str());
				} else {
					obs_data_apply(novos, antigos);
				}
				obs_data_set_string(novos, "key", digitada.isEmpty() ? chaveAntiga.c_str() : digitada.toUtf8().constData());
				OBSServiceAutoRelease novo =
					obs_service_create(trocaTipo ? s.tipo : (tipoAntigo && *tipoAntigo ? tipoAntigo : s.tipo), "default_service", novos, nullptr);
				if (novo) {
					obs_frontend_set_streaming_service(novo);
					obs_frontend_save_streaming_service();
					if (mudouServico) {
						feito << T("transmissão para %1").arg(T(s.dito));
					}
					if (!digitada.isEmpty()) {
						feito << T("chave trocada");
					}
					/* a chave não vai para o registro, nem o servidor (pode levar a chave dentro) */
					blog(LOG_INFO, "[BW ajustes] servico de transmissao gravado pelos Ajustes (%s%s)", mudouServico ? "servico mudou" : "mesmo servico",
					     digitada.isEmpty() ? "" : "; chave nova");
				}
				chave->clear();
				chave->setPlaceholderText(T("chave guardada (escondida); digite para trocar"));
			}
		}
		if (modoSimples) {
			if (int(config_get_uint(perfil, "SimpleOutput", "VBitrate")) != qualidade->value() ||
			    int(config_get_uint(perfil, "SimpleOutput", "ABitrate")) != qualidadeDoSom->value()) {
				config_set_uint(perfil, "SimpleOutput", "VBitrate", uint64_t(qualidade->value()));
				config_set_uint(perfil, "SimpleOutput", "ABitrate", uint64_t(qualidadeDoSom->value()));
				config_save_safe(perfil, "tmp", nullptr);
				feito << T("qualidade em %1 kbps").arg(qualidade->value());
				blog(LOG_INFO, "[BW ajustes] qualidade da transmissao: %d kbps de imagem, %d de som", qualidade->value(), qualidadeDoSom->value());
			}
		}
	}

	/* idioma: pode mudar a qualquer hora, vale ao reabrir */
	const QString novaLingua = idioma->currentData().toString();
	if (!novaLingua.isEmpty() && novaLingua != idiomaAoAbrir) {
		config_set_string(geral, "General", "Language", novaLingua.toUtf8().constData());
		config_save_safe(geral, "tmp", nullptr);
		idiomaAoAbrir = novaLingua;
		pedeReabrir = true;
		feito << T("idioma: %1").arg(idioma->currentText());
	}

	if (feito.isEmpty()) {
		Dizer(preso ? T("No ar ou gravando: nada que derruba o sinal foi mudado.") : T("Nada mudou."));
	} else {
		Dizer(T("Feito: %1.%2").arg(feito.join(", "), pedeReabrir ? T(" O que é de som ou idioma vale na próxima abertura do programa.") : QString()));
	}
	AcertarTravas();
}

void BWAjustes::AbrirAvancado()
{
	QMainWindow *principal = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (principal) {
		/* a janela completa do motor; ao fechar, relê o que ela pode ter mudado */
		QMetaObject::invokeMethod(principal, "on_action_Settings_triggered", Qt::DirectConnection);
		Carregar();
	}
}

/* Atalhos: lista o que tem tecla e avisa de tecla repetida. Mudar continua no Avançado (por enquanto). */
void BWAjustes::EncherAtalhos()
{
	std::vector<Ligacao> ligacoes;
	obs_enum_hotkey_bindings(
		[](void *dados, size_t, obs_hotkey_binding_t *ligacao) {
			std::vector<Ligacao> *lista = static_cast<std::vector<Ligacao> *>(dados);
			const obs_key_combination_t tecla = obs_hotkey_binding_get_key_combination(ligacao);
			if (tecla.key == OBS_KEY_NONE) {
				return true;
			}
			struct dstr texto = {0};
			obs_key_combination_to_str(tecla, &texto);
			lista->push_back({obs_hotkey_binding_get_hotkey_id(ligacao), QString::fromUtf8(texto.array ? texto.array : "")});
			dstr_free(&texto);
			return true;
		},
		&ligacoes);
	QMap<obs_hotkey_id, QString> nomes;
	obs_enum_hotkeys(
		[](void *dados, obs_hotkey_id id, obs_hotkey_t *atalho) {
			QMap<obs_hotkey_id, QString> *mapa = static_cast<QMap<obs_hotkey_id, QString> *>(dados);
			const char *descricao = obs_hotkey_get_description(atalho);
			mapa->insert(id, QString::fromUtf8(descricao ? descricao : obs_hotkey_get_name(atalho)));
			return true;
		},
		&nomes);

	QMap<QString, QStringList> porTecla;
	for (const Ligacao &l : ligacoes) {
		porTecla[l.tecla] << nomes.value(l.atalho, T("(sem nome)"));
	}
	atalhos->clear();
	int repetidas = 0;
	for (auto it = porTecla.constBegin(); it != porTecla.constEnd(); ++it) {
		const bool repetida = it.value().size() > 1;
		repetidas += repetida ? 1 : 0;
		QListWidgetItem *item = new QListWidgetItem(
			repetida ? T("%1  ·  REPETIDA: %2").arg(it.key(), it.value().join(T(" e "))) : T("%1  ·  %2").arg(it.key(), it.value().first()));
		if (repetida) {
			item->setForeground(QColor("#FFB74D"));
		}
		atalhos->addItem(item);
	}
	const QString resumo = porTecla.isEmpty() ? T("Nenhum atalho do motor com tecla. As teclas da mesa (1 a 9, Espaço, Shift + número) são fixas.")
						  : (repetidas > 0 ? T("ATENÇÃO: %1 tecla(s) fazem duas coisas ao mesmo tempo.").arg(repetidas)
								   : T("%1 atalho(s) com tecla, nenhuma tecla repetida.").arg(porTecla.size()));
	resumoDosAtalhos->setText(resumo);
	resumoDosAtalhos->setAccessibleName(resumo);
}

void BWAjustes::EncherComputador()
{
	QStringList linhas;
	QSettings processador("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", QSettings::NativeFormat);
	const QString nomeDoProcessador = processador.value("ProcessorNameString").toString().simplified();
	linhas << T("Processador: %1 (%2 núcleos, %3 linhas)")
			  .arg(nomeDoProcessador.isEmpty() ? T("não informado") : nomeDoProcessador)
			  .arg(os_get_physical_cores())
			  .arg(os_get_logical_cores());
	linhas << T("Memória: %1 GB").arg(double(os_get_sys_total_size()) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 1);

	QStringList placas;
	obs_enter_graphics();
	gs_enum_adapters(
		[](void *dados, const char *nome, uint32_t) {
			static_cast<QStringList *>(dados)->append(QString::fromUtf8(nome ? nome : ""));
			return true;
		},
		&placas);
	obs_leave_graphics();
	linhas << T("Placa de vídeo: %1").arg(placas.isEmpty() ? T("não informada") : placas.join(T("; ")));

	config_t *perfil = obs_frontend_get_profile_config();
	if (perfil) {
		const char *modo = config_get_string(perfil, "Output", "Mode");
		const bool simples = !modo || astrcmpi(modo, "Simple") == 0;
		const char *pasta = config_get_string(perfil, simples ? "SimpleOutput" : "AdvOut", simples ? "FilePath" : "RecFilePath");
		if (pasta && *pasta) {
			const double livres = double(os_get_free_disk_space(pasta)) / (1024.0 * 1024.0 * 1024.0);
			linhas << T("Disco da gravação: %1 GB livres").arg(livres, 0, 'f', 0);
		}
		struct obs_video_info video = {};
		if (obs_get_video_info(&video)) {
			linhas << T("Imagem agora: %1 x %2 a %3 quadros")
					  .arg(video.output_width)
					  .arg(video.output_height)
					  .arg(double(video.fps_num) / double(video.fps_den ? video.fps_den : 1), 0, 'f', 2);
		}
	}
	const QString texto = linhas.join('\n');
	computador->setText(texto);
}
