/******************************************************************************
    BW Estúdio ao vivo: tela Som e rotas. Veja BWRotasPainel.hpp.
******************************************************************************/
#include "BWRotasPainel.hpp"
#include "BWMistura.hpp"
#include "BWJanela.hpp"
#include "BWMedidor.hpp"
#include "BWMesa.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"
#include "BWSom.hpp"

#include <media-io/audio-io.h>
#include <qt-wrappers.hpp>

#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const int kPrimeiraLinhaDeSom = 1;
/* ordem das colunas no desenho: Gravação, Ao vivo, Reunião, e as de aparelho com o Fone por último */
const int kOrdem[6] = {BWRotas::Gravacao, BWRotas::Transmissao, BWRotas::Reuniao, BWRotas::Sala, BWRotas::Telao, BWRotas::Fone};
/* título e linha de baixo de cada coluna (o nome de operador da saída aparece sempre, para não haver dúvida) */
const char *const kTitulos[6] = {"Gravação", "Ao vivo", "Reunião", "", "", ""};
const char *const kLinhaDeBaixo[6] = {"Arquivo", "Transmissão", "", "", "", ""};
/* cor do risco em cima de cada coluna: claro (arquivo e reunião), vermelho (ao vivo), âmbar (aparelhos) */
const char *const kRisco[6] = {"#F3EEE6", "#C4262E", "#F3EEE6", "#FFB547", "#FFB547", "#FFB547"};

/* linha da fonte numa linha só; Mudo e chaves Envia/Não com a mesma altura (pedido do dono, 28/12) */
const int kAlturaDoBotao = 32;
const int kAlturaDaLinha = 40;

/* o tema define a altura de todo botão: aqui vão as três medidas escritas */
const char *const kEstilo = R"(
QWidget#bwRotas { background: #06080D; }
#bwRotas QLabel { color: #F5F1EA; }
#bwRotas QLabel#bwRotasTitulo { font-size: 26px; font-weight: 700; }
#bwRotas QLabel#bwRotasNota { color: #B4B8C2; font-size: 14px; }
#bwRotas QLabel#bwRotasCabeca { font-size: 14px; font-weight: 700; }
#bwRotas QLabel#bwRotasEstado { color: #B4B8C2; font-size: 12px; }
#bwRotas QLabel#bwRotasTipo { color: #B4B8C2; font-size: 12px; }
#bwRotas QLabel#bwRotasDb { font-size: 13px; }
#bwRotas QLabel#bwRotasParte { font-size: 16px; font-weight: 600; }
#bwRotas QFrame#bwRotasCaixa, #bwRotas QFrame#bwRotasFonte, #bwRotas QFrame#bwRotasPe { background: #0E1118; border-radius: 6px; }
#bwRotas QScrollArea, #bwRotas QWidget#bwRotasMiolo { background: transparent; border: none; }
#bwRotas QPushButton { margin: 0; height: 36px; min-height: 36px; max-height: 36px; padding: 0 12px; border: 1px solid #3A404D;
	border-radius: 6px; background: #0B0E15; color: #F5F1EA; font-weight: 600; }
#bwRotas QPushButton#bwRotasNome { height: 22px; min-height: 22px; max-height: 22px; padding: 0; border: none; background: transparent;
	text-align: left; font-size: 14px; font-weight: 700; color: #F5F1EA; }
#bwRotas QPushButton#bwRotasNome[escolhida="true"] { color: #FFB547; }
#bwRotas QPushButton#bwRotasSegue { height: 22px; min-height: 22px; max-height: 22px; padding: 0 6px; font-size: 11px; font-weight: 500;
	color: #B4B8C2; border-color: #2A2F3A; }
#bwRotas QPushButton#bwRotasSegue:checked { color: #0B0D12; background: #FFB547; border-color: #FFB547; }
#bwRotas QPushButton#bwRotasAbre { height: 30px; min-height: 30px; max-height: 30px; padding: 0 12px; font-size: 12px; font-weight: 700;
	color: #0B0D12; background: #FFB547; border-color: #FFB547; }
#bwRotas QComboBox { margin: 0; padding: 0 6px; height: 22px; min-height: 22px; max-height: 22px; font-size: 13px; font-weight: 700; }
#bwRotas QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #3A404D; }
#bwRotas QSlider::sub-page:horizontal { height: 6px; border-radius: 3px; background: #FFB547; }
#bwRotas QSlider::handle:horizontal { width: 14px; height: 14px; margin: -4px 0; border-radius: 7px; background: #FFB547; }
)";

QString TextoDoDb(float db)
{
	if (db <= -59.9f) {
		return T("-\xE2\x88\x9E dB");
	}
	const int inteiro = int(std::lround(db));
	return (inteiro > 0 ? QString("+%1 dB") : QString("%1 dB")).arg(inteiro);
}

QString TipoDaFonte(obs_source_t *fonte)
{
	const char *id = obs_source_get_unversioned_id(fonte);
	const QString tipo = id ? QString::fromUtf8(id) : QString();
	if (tipo == "ffmpeg_source" || tipo == "vlc_source") {
		return T("Mídia");
	}
	if (tipo == "wasapi_input_capture") {
		return T("Input de som");
	}
	if (tipo == "wasapi_output_capture") {
		return T("Som do computador");
	}
	if (tipo == "wasapi_process_output_capture") {
		return T("Programa, só ele");
	}
	if (tipo == "dshow_input") {
		return T("Placa de captura ou câmera");
	}
	if (tipo == "window_capture") {
		return T("Janela, com o som do programa");
	}
	if (tipo == "browser_source") {
		return T("Página");
	}
	const char *nome = obs_source_get_display_name(obs_source_get_id(fonte));
	return nome ? QString::fromUtf8(nome) : QString();
}
} // namespace

BWRotasPainel::BWRotasPainel(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwRotas");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(QString::fromUtf8(kEstilo));

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(28, 18, 28, 16);
	coluna->setSpacing(10);

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(18);
	QLabel *titulo = new QLabel(T("Rotas de áudio"), this);
	titulo->setObjectName("bwRotasTitulo");
	topo->addWidget(titulo);
	QLabel *nota = new QLabel(T("Cada input vai só para onde você ligar"), this);
	nota->setObjectName("bwRotasNota");
	topo->addWidget(nota);
	notaDoTopo = nota;
	topo->addStretch(1);
	/* pedido do dono (27/12 16h21): fechar um lado, para a janela caber num canto */
	const auto dosLados = BWBotoesDosLados(T("Inputs"), T("Saídas"), topo, this, [this](bool deFontes, bool deSaidas) {
		verFontes = deFontes;
		verSaidas = deSaidas;
		AcertarVista();
	});
	botaoFontes = dosLados.first;
	botaoSaidas = dosLados.second;
	QPushButton *voltar = new QPushButton(T("Voltar para a mesa"), this);
	voltar->setFocusPolicy(Qt::NoFocus);
	connect(voltar, &QPushButton::clicked, this, [this]() {
		if (aoVoltar) {
			aoVoltar();
		}
	});
	topo->addWidget(voltar);
	this->voltar = voltar;
	coluna->addLayout(topo);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	/* sem a barra, numa janela estreita as últimas saídas (OUT HDMI, OUT P2 FONE) sumiam sem aviso */
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	rolagem->setAccessibleName(T("Tabela das rotas de áudio"));
	miolo = new QWidget(rolagem);
	miolo->setObjectName("bwRotasMiolo");
	rolagem->setWidget(miolo);
	coluna->addWidget(rolagem, 1);

	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 6, 4);
	grade->setHorizontalSpacing(8);
	grade->setVerticalSpacing(6);
	grade->setColumnStretch(0, 30);
	grade->setColumnMinimumWidth(0, 372);

	dica = new QLabel(T("Toque no nome do input para ajustar o volume dele em cada saída, lá embaixo."), miolo);
	dica->setObjectName("bwRotasNota");
	dica->setStyleSheet("font-size: 13px;");
	dica->setWordWrap(true);
	{
		/* pedido do dono (28/12): no espaço vazio à esquerda do cabeçalho, os botões das duas janelas de som */
		QWidget *canto = new QWidget(miolo);
		QVBoxLayout *noCanto = new QVBoxLayout(canto);
		noCanto->setContentsMargins(0, 0, 0, 0);
		noCanto->setSpacing(6);
		QHBoxLayout *doisBotoes = new QHBoxLayout();
		doisBotoes->setSpacing(8);
		QPushButton *somDaGravacao = new QPushButton(T("SOM DA GRAVAÇÃO"), canto);
		somDaGravacao->setObjectName("bwRotasAbre");
		somDaGravacao->setFocusPolicy(Qt::NoFocus);
		somDaGravacao->setAccessibleName(T("Abrir Som da gravação"));
		somDaGravacao->setToolTip(T("Marcar, input por input, o que entra no arquivo gravado"));
		connect(somDaGravacao, &QPushButton::clicked, this, [this, somDaGravacao]() {
			BWMistura::Abrir(somDaGravacao);
			emit PedirSomDaGravacao();
		});
		doisBotoes->addWidget(somDaGravacao);
		QPushButton *reuniao = new QPushButton(T("REUNIÃO"), canto);
		reuniao->setObjectName("bwRotasAbre");
		reuniao->setFocusPolicy(Qt::NoFocus);
		reuniao->setAccessibleName(T("Abrir Reunião"));
		reuniao->setToolTip(T("Zoom, Teams e Meet: ouvir o remoto no fone e liberar para o PA"));
		connect(reuniao, &QPushButton::clicked, this, [this]() { emit PedirReuniao(); });
		doisBotoes->addWidget(reuniao);
		doisBotoes->addStretch(1);
		noCanto->addLayout(doisBotoes);
		noCanto->addStretch(1);
		noCanto->addWidget(dica);
		cantoDosBotoes = canto;
		grade->addWidget(canto, 0, 0);
	}

	for (int posicao = 0; posicao < 6; posicao++) {
		const int mistura = kOrdem[posicao];
		const QString nome = T(BWRotas::Nome(mistura));
		const bool deAparelho = BWSaidas::TemSaida(mistura);
		grade->setColumnStretch(posicao + 1, 10);
		grade->setColumnMinimumWidth(posicao + 1, 122);

		QFrame *caixa = new QFrame(miolo);
		caixa->setObjectName("bwRotasCaixa");
		caixa->setStyleSheet(QString("QFrame#bwRotasCaixa { border-top: 3px solid %1; }").arg(kRisco[posicao]));
		QVBoxLayout *dentro = new QVBoxLayout(caixa);
		dentro->setContentsMargins(10, 8, 10, 8);
		dentro->setSpacing(5);
		/* as seis colunas têm as mesmas seis peças, cada uma com altura fixa: título (24), papel (22), medidor (8),
		 * volume (16), estado (16) e o botão de baixo (22). Assim tudo cai na mesma linha de base (pedido do dono, 28/12). */
		QHBoxLayout *linhaDoPapel = new QHBoxLayout();
		linhaDoPapel->setContentsMargins(0, 0, 0, 0);
		linhaDoPapel->setSpacing(6);

		if (deAparelho) {
			/* o título da coluna é o próprio aparelho, e é nele que se escolhe */
			QComboBox *aparelho = new QComboBox(caixa);
			aparelho->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
			aparelho->setMinimumContentsLength(6);
			aparelho->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			aparelho->view()->setMinimumWidth(360);
			aparelho->setAccessibleName(T("Aparelho de %1").arg(nome));
			aparelho->setToolTip(T("Aparelho de som em que a saída %1 toca").arg(nome));
			connect(aparelho, &QComboBox::activated, this, [this, aparelho, mistura](int indice) {
				BWSaidas *motor = BWSaidas::Motor();
				if (motor && indice >= 0) {
					/* escolha de quem opera: no OUT HDMI ela vale mais que a tela ligada em Saídas */
					motor->EscolherAMao(mistura, aparelho->itemData(indice).toString().toStdString());
					AcertarSaidas();
				}
			});
			aparelhos[mistura] = aparelho;
			aparelho->setFixedHeight(24);
			dentro->addWidget(aparelho);
			QLabel *papel = new QLabel(nome, caixa);
			papel->setObjectName("bwRotasEstado");
			papel->setFixedHeight(22);
			linhaDoPapel->addWidget(papel, 1);
			if (mistura == BWRotas::Telao) {
				/* A: o som do OUT HDMI acompanha a tela ligada em Saídas; aqui se desliga */
				segueATela = new QPushButton(T("Som da tela"), caixa);
				segueATela->setObjectName("bwRotasSegue");
				segueATela->setCheckable(true);
				segueATela->setFocusPolicy(Qt::NoFocus);
				segueATela->setToolTip(T("Ligado: ao ligar uma tela em Saídas, o OUT HDMI passa para o som dela. "
							 "Aparelho escolhido aqui à mão não é trocado."));
				connect(segueATela, &QPushButton::clicked, this, [this](bool ligado) {
					if (BWSaidas *motor = BWSaidas::Motor()) {
						motor->DefinirHdmiSegueATela(ligado);
					}
					AcertarSaidas();
				});
				/* ao lado do nome da saída, na mesma linha: não empurra mais a coluna do OUT HDMI para baixo */
				linhaDoPapel->addWidget(segueATela);
			}
		} else {
			QLabel *cabeca = new QLabel(T(kTitulos[mistura]), caixa);
			cabeca->setObjectName("bwRotasCabeca");
			cabeca->setFixedHeight(24);
			dentro->addWidget(cabeca);
			if (!BWRotas::Envia(mistura)) {
				/* a coluna não finge que envia: diz por onde o som chega de verdade */
				QLabel *aviso = new QLabel(T(BWRotas::Aviso(mistura)), caixa);
				aviso->setObjectName("bwRotasEstado");
				aviso->setAccessibleName(T("%1: %2").arg(nome, T(BWRotas::Aviso(mistura))));
				aviso->setToolTip(T(BWRotas::Aviso(mistura)));
				/* uma linha só (o texto inteiro fica na dica): com quebra de linha esta coluna ficava mais alta que as outras */
				aviso->setFixedHeight(22);
				aviso->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
				linhaDoPapel->addWidget(aviso, 1);
			} else {
				QLabel *papel = new QLabel(T(kLinhaDeBaixo[mistura]), caixa);
				papel->setObjectName("bwRotasEstado");
				papel->setFixedHeight(22);
				linhaDoPapel->addWidget(papel, 1);
			}
		}
		QWidget *alturaDoPapel = new QWidget(caixa);
		alturaDoPapel->setFixedHeight(22);
		alturaDoPapel->setLayout(linhaDoPapel);
		dentro->addWidget(alturaDoPapel);

		Saida &saida = saidas[mistura];
		saida.dona = this;
		saida.mistura = mistura;
		saida.barra = new BWNivel(caixa);
		saida.barra->setAccessibleName(T("Nível da saída %1").arg(nome));
		dentro->addWidget(saida.barra);
		saida.volume = new QSlider(Qt::Horizontal, caixa);
		saida.volume->setRange(0, 100);
		saida.volume->setPageStep(5);
		saida.volume->setFocusPolicy(Qt::NoFocus);
		saida.volume->setAccessibleName(T("Volume da saída %1").arg(nome));
		connect(saida.volume, &QSlider::valueChanged, this, [this, mistura](int valor) {
			BWMaster::DefinirVolumeDaSaida(mistura, float(valor) / 100.0f);
			AcertarSaidas();
		});
		connect(saida.volume, &QSlider::sliderReleased, this, [mistura]() {
			blog(LOG_INFO, "[BW rotas] volume da saida %s: %d%%", BWRotas::Nome(mistura),
			     int(std::lround(BWMaster::VolumeDaSaida(mistura) * 100.0f)));
		});
		saida.volume->setFixedHeight(16);
		dentro->addWidget(saida.volume);
		QHBoxLayout *embaixo = new QHBoxLayout();
		embaixo->setContentsMargins(0, 0, 0, 0);
		embaixo->setSpacing(4);
		saida.porcento = new QLabel(caixa);
		saida.porcento->setObjectName("bwRotasEstado");
		saida.porcento->setFixedHeight(16);
		embaixo->addWidget(saida.porcento);
		embaixo->addStretch(1);
		if (deAparelho) {
			estados[mistura] = new QLabel(caixa);
			estados[mistura]->setObjectName("bwRotasEstado");
			estados[mistura]->setFixedHeight(16);
			embaixo->addWidget(estados[mistura]);
		}
		dentro->addLayout(embaixo);
		/* D7: quem segue o volume e o Mudo do MASTER. A Gravação segue pela escolha do REC; a Reunião nunca. */
		if (mistura != BWRotas::Gravacao && mistura != BWRotas::Reuniao) {
			saida.segue = new QPushButton(T("Segue o Master"), caixa);
			saida.segue->setObjectName("bwRotasSegue");
			saida.segue->setCheckable(true);
			saida.segue->setFocusPolicy(Qt::NoFocus);
			saida.segue->setToolTip(T("Ligado: o volume e o Mudo do MASTER comandam esta saída."));
			connect(saida.segue, &QPushButton::clicked, this, [this, mistura](bool marcado) {
				BWMaster::DefinirSegue(mistura, marcado);
				AcertarSaidas();
			});
			dentro->addWidget(saida.segue);
		} else if (mistura == BWRotas::Gravacao) {
			/* o que o arquivo grava: mistura própria, Master, switcher ou interface (dono, 27/12 16h22) */
			grava = new QPushButton(caixa);
			grava->setObjectName("bwRotasSegue");
			grava->setFocusPolicy(Qt::NoFocus);
			grava->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			grava->setToolTip(T("Escolha qual som vai para o arquivo: a mistura desta coluna, o Master, o som do switcher ou o da interface."));
			connect(grava, &QPushButton::clicked, this, [this]() { BWMedidorDeMistura::EscolherSomDoRec(grava); });
			dentro->addWidget(grava);
		} else {
			/* sem botão embaixo (Reunião): um vão da mesma altura do botão das outras */
			QWidget *vao = new QWidget(caixa);
			vao->setFixedHeight(22);
			dentro->addWidget(vao);
		}
		caixa->setFixedHeight(8 + 24 + 22 + 8 + 16 + 16 + 22 + 5 * 5 + 8 + 3); /* margens, as seis peças, cinco vãos e o risco de cima */
		colunasDeSaida.push_back(caixa);
		grade->addWidget(caixa, 0, posicao + 1, Qt::AlignBottom);
	}

	vazio = new QLabel(T("Nenhum input com som neste evento."), miolo);
	vazio->setObjectName("bwRotasNota");
	grade->addWidget(vazio, kPrimeiraLinhaDeSom, 0, 1, 7);
	grade->setRowStretch(1000, 1);

	/* embaixo: a fonte escolhida, os três modelos e o volume dela em cada saída de aparelho */
	QFrame *pe = new QFrame(this);
	this->pe = pe;
	pe->setObjectName("bwRotasPe");
	QHBoxLayout *linhaDoPe = new QHBoxLayout(pe);
	linhaDoPe->setContentsMargins(14, 10, 14, 10);
	linhaDoPe->setSpacing(18);
	QVBoxLayout *esquerdaDoPe = new QVBoxLayout();
	esquerdaDoPe->setSpacing(8);
	tituloDaEscolhida = new QLabel(pe);
	tituloDaEscolhida->setObjectName("bwRotasParte");
	esquerdaDoPe->addWidget(tituloDaEscolhida);
	QHBoxLayout *linhaDosModelos = new QHBoxLayout();
	linhaDosModelos->setSpacing(6);
	const char *const nomes[3] = {"Todos ouvem", "Só no fone", "Só gravação e ao vivo"};
	for (int i = 0; i < 3; i++) {
		modelos[i] = new QPushButton(T(nomes[i]), pe);
		modelos[i]->setFocusPolicy(Qt::NoFocus);
		modelos[i]->setAccessibleName(T("Modelo: %1").arg(T(nomes[i])));
		connect(modelos[i], &QPushButton::clicked, this, [this, i]() { Modelo(i); });
		linhaDosModelos->addWidget(modelos[i]);
	}
	linhaDosModelos->addStretch(1);
	esquerdaDoPe->addLayout(linhaDosModelos);
	linhaDoPe->addLayout(esquerdaDoPe, 30);
	for (int mistura : {int(BWRotas::Sala), int(BWRotas::Telao), int(BWRotas::Fone)}) {
		const QString nome = T(BWRotas::Nome(mistura));
		QVBoxLayout *uma = new QVBoxLayout();
		uma->setSpacing(4);
		QLabel *rotulo = new QLabel(nome, pe);
		rotulo->setObjectName("bwRotasEstado");
		uma->addWidget(rotulo);
		Saida &saida = saidas[mistura];
		saida.daFonte = new QSlider(Qt::Horizontal, pe);
		saida.daFonte->setRange(0, 100);
		saida.daFonte->setPageStep(5);
		saida.daFonte->setFocusPolicy(Qt::NoFocus);
		connect(saida.daFonte, &QSlider::valueChanged, this, [this, mistura](int valor) {
			OBSSource fonte = Escolhida();
			if (fonte) {
				BWSaidas::DefinirVolumeDaFonte(fonte, mistura, float(valor) / 100.0f);
				AcertarEscolhida();
			}
		});
		uma->addWidget(saida.daFonte);
		saida.daFontePorcento = new QLabel(pe);
		saida.daFontePorcento->setObjectName("bwRotasDb");
		uma->addWidget(saida.daFontePorcento);
		linhaDoPe->addLayout(uma, 10);
	}
	notaDaEscolhida = new QLabel(T("Na Gravação, no Ao vivo e na Reunião vale o volume do próprio input."), pe);
	notaDaEscolhida->setObjectName("bwRotasEstado");
	notaDaEscolhida->setWordWrap(true);
	linhaDoPe->addWidget(notaDaEscolhida, 12);
	coluna->addWidget(pe);

	recado = new QLabel(this);
	recado->setStyleSheet("background: #0E1118; border-radius: 6px; padding: 12px 16px; font-size: 15px;");
	recado->setWordWrap(true);
	coluna->addWidget(recado);

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, &BWRotasPainel::Atualizar);
	rapido = new QTimer(this);
	rapido->setInterval(50);
	connect(rapido, &QTimer::timeout, this, [this]() { Niveis(); });

	if (BWRotas *motor = BWRotas::Motor()) {
		connect(motor, &BWRotas::Mudou, this, [this]() {
			if (aberta) {
				Atualizar();
			}
		});
	}
}

BWRotasPainel::~BWRotasPainel()
{
	Fechar();
	Limpar();
}

void BWRotasPainel::Abrir()
{
	if (aberta) {
		return;
	}
	aberta = true;
	/* nível de cada saída: a mistura pronta (o que de fato sai). Só mede. */
	audio_t *som = obs_get_audio();
	struct audio_convert_info pedido = {};
	pedido.samples_per_sec = som ? audio_output_get_sample_rate(som) : 48000;
	pedido.format = AUDIO_FORMAT_FLOAT_PLANAR;
	pedido.speakers = SPEAKERS_STEREO;
	for (Saida &saida : saidas) {
		saida.pico.store(0.0f);
		saida.ligada = som && audio_output_connect(som, size_t(saida.mistura), &pedido, SomDaMistura, &saida);
	}
	EncherAparelhos(true);
	retrato.clear();
	Atualizar();
	relogio->start();
	rapido->start();
	blog(LOG_INFO, "[BW rotas] painel aberto");
}

void BWRotasPainel::Fechar()
{
	if (!aberta) {
		return;
	}
	aberta = false;
	relogio->stop();
	rapido->stop();
	audio_t *som = obs_get_audio();
	for (Saida &saida : saidas) {
		if (saida.ligada && som) {
			audio_output_disconnect(som, size_t(saida.mistura), SomDaMistura, &saida);
		}
		saida.ligada = false;
	}
	blog(LOG_INFO, "[BW rotas] painel fechado");
}

/* linha do som do programa: só guarda o maior pico; nunca espera */
void BWRotasPainel::SomDaMistura(void *param, size_t, struct audio_data *dados)
{
	Saida *saida = static_cast<Saida *>(param);
	if (!dados || !dados->frames) {
		return;
	}
	float maior = 0.0f;
	for (int lado = 0; lado < 2; lado++) {
		const float *amostras = reinterpret_cast<const float *>(dados->data[lado]);
		if (!amostras) {
			continue;
		}
		for (uint32_t i = 0; i < dados->frames; i++) {
			const float valor = std::fabs(amostras[i]);
			if (valor > maior) {
				maior = valor;
			}
		}
	}
	float atual = saida->pico.load();
	while (maior > atual && !saida->pico.compare_exchange_weak(atual, maior)) {
	}
}

void BWRotasPainel::Medido(void *dados, const float[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float[MAX_AUDIO_CHANNELS])
{
	Linha *linha = static_cast<Linha *>(dados);
	float maior = -96.0f;
	for (int canal = 0; canal < MAX_AUDIO_CHANNELS; canal++) {
		if (pico[canal] > maior) {
			maior = pico[canal];
		}
	}
	float atual = linha->pico.load();
	while (maior > atual && !linha->pico.compare_exchange_weak(atual, maior)) {
	}
}

void BWRotasPainel::Niveis()
{
	for (Linha *linha : linhas) {
		const float novo = linha->pico.exchange(-96.0f);
		linha->mostrado = std::max(novo, linha->mostrado - 1.5f);
		linha->barra->Definir(linha->mostrado);
	}
	for (Saida &saida : saidas) {
		const float pico = saida.pico.exchange(0.0f);
		float db = pico > 0.000001f ? 20.0f * std::log10(pico) : -96.0f;
		/* nas saídas de aparelho o volume da saída entra depois da mistura: a barra mostra o que o aparelho recebe */
		if (BWSaidas::TemSaida(saida.mistura)) {
			const float volume = BWMaster::VolumeDaSaida(saida.mistura);
			db = volume > 0.000001f ? db + 20.0f * std::log10(volume) : -96.0f;
		}
		saida.mostrado = std::max(db, saida.mostrado - 1.5f);
		if (saida.barra) {
			saida.barra->Definir(saida.mostrado);
		}
	}
}

OBSSource BWRotasPainel::Escolhida() const
{
	return OBSGetStrongRef(escolhida);
}

void BWRotasPainel::Atualizar()
{
	BWRotas *motor = BWRotas::Motor();
	if (!motor || !aberta) {
		return;
	}

	const std::vector<OBSSource> lista = motor->Fontes();
	std::string agora;
	for (const OBSSource &fonte : lista) {
		agora += obs_source_get_uuid(fonte);
		agora += '\n';
	}
	if (agora != retrato) {
		retrato = agora;
		Refazer(lista);
	}
	if (!Escolhida() && !lista.empty()) {
		escolhida = OBSGetWeakRef(lista.front());
	}

	AcertarChaves();
	AcertarSaidas();
	AcertarEscolhida();

	/* a lista de aparelhos é conferida a cada 3 s, e só é refeita se mudou e nenhuma caixa está aberta */
	if (++voltas % 3 == 0) {
		EncherAparelhos(false);
	}
}

void BWRotasPainel::Limpar()
{
	for (Linha *linha : linhas) {
		if (linha->medidor) {
			obs_volmeter_remove_callback(linha->medidor, BWRotasPainel::Medido, linha);
			obs_volmeter_destroy(linha->medidor);
		}
		delete linha->quadro; /* leva o nome, o nível, o volume, o Aberto/Mudo e o botão de travar de novo */
		for (BWBotao *chave : linha->chaves) {
			delete chave;
		}
		delete linha;
	}
	linhas.clear();
}

void BWRotasPainel::Refazer(const std::vector<OBSSource> &lista)
{
	Limpar();

	QWidget *miolo = grade->parentWidget();
	int fila = kPrimeiraLinhaDeSom;

	for (const OBSSource &fonte : lista) {
		Linha *linha = new Linha();
		linha->fonte = OBSGetWeakRef(fonte);
		OBSWeakSource fraca = linha->fonte;

		QFrame *quadro = new QFrame(miolo);
		quadro->setObjectName("bwRotasFonte");
		quadro->setFixedHeight(kAlturaDaLinha);
		linha->quadro = quadro;
		QHBoxLayout *deitado = new QHBoxLayout(quadro);
		deitado->setContentsMargins(10, 4, 10, 4);
		deitado->setSpacing(10);

		/* nome e tipo na MESMA linha (pedido do dono, 28/12): a linha da fonte ficou da altura do Mudo */
		QHBoxLayout *nomes = new QHBoxLayout();
		nomes->setContentsMargins(0, 0, 0, 0);
		nomes->setSpacing(8);
		/* o nome é um botão: tocar escolhe a fonte para os volumes lá de baixo */
		linha->nome = new QPushButton(quadro);
		linha->nome->setObjectName("bwRotasNome");
		linha->nome->setFlat(true);
		linha->nome->setFocusPolicy(Qt::NoFocus);
		linha->nome->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		linha->nome->setCursor(Qt::PointingHandCursor);
		connect(linha->nome, &QAbstractButton::clicked, this, [this, fraca]() {
			escolhida = fraca;
			AcertarChaves();
			AcertarEscolhida();
		});
		nomes->addWidget(linha->nome, 3);
		linha->tipo = new QLabel(TipoDaFonte(fonte), quadro);
		linha->tipo->setObjectName("bwRotasTipo");
		linha->tipo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		linha->tipo->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		linha->tipo->hide(); /* na mesma linha os dois se cortavam ("Som do co mputador"): o nome fica inteiro e o tipo vai para a dica */
		deitado->addLayout(nomes, 20);

		/* só aparece na fonte que teve a trava da Sala liberada: um toque trava de novo */
		linha->travar = new BWBotao(T("Travar o OUT PA SOM"), false, quadro);
		linha->travar->setFixedSize(98, 28);
		linha->travar->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0xB4, 0xB8, 0xC2), 12);
		linha->travar->setVisible(false);
		connect(linha->travar, &QAbstractButton::clicked, this, [this, fraca]() {
			BWRotas *motor = BWRotas::Motor();
			OBSSource alvo = OBSGetStrongRef(fraca);
			if (motor && alvo) {
				motor->Liberar(alvo, false);
				AcertarChaves();
			}
		});
		deitado->addWidget(linha->travar);

		QVBoxLayout *nivel = new QVBoxLayout();
		nivel->setContentsMargins(0, 0, 0, 0);
		nivel->setSpacing(4);
		linha->barra = new BWNivel(quadro);
		linha->volume = new QSlider(Qt::Horizontal, quadro);
		linha->volume->setRange(-120, 12); /* de meio em meio dB: -60 a +6 */
		linha->volume->setPageStep(6);
		linha->volume->setFocusPolicy(Qt::NoFocus);
		connect(linha->volume, &QSlider::valueChanged, this, [this, fraca](int valor) {
			OBSSource alvo = OBSGetStrongRef(fraca);
			if (alvo) {
				obs_source_set_volume(alvo, valor <= -120 ? 0.0f : obs_db_to_mul(float(valor) / 2.0f));
				AcertarChaves();
			}
		});
		nivel->addWidget(linha->barra);
		nivel->addWidget(linha->volume);
		deitado->addLayout(nivel, 7);

		linha->db = new QLabel(quadro);
		linha->db->setObjectName("bwRotasDb");
		linha->db->setFixedWidth(44);
		linha->db->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		deitado->addWidget(linha->db);

		linha->mudo = new BWBotao(QString(), false, quadro);
		linha->mudo->setFixedSize(66, kAlturaDoBotao);
		connect(linha->mudo, &QAbstractButton::clicked, this, [this, fraca]() {
			OBSSource alvo = OBSGetStrongRef(fraca);
			if (alvo) {
				const bool mudo = !obs_source_muted(alvo);
				obs_source_set_muted(alvo, mudo);
				blog(LOG_INFO, "[BW som] '%s': %s (Som e rotas)", obs_source_get_name(alvo), mudo ? "mudo" : "aberto");
				AcertarChaves();
			}
		});
		deitado->addWidget(linha->mudo);
		grade->addWidget(quadro, fila, 0);

		for (int posicao = 0; posicao < 6; posicao++) {
			const int mistura = kOrdem[posicao];
			BWBotao *chave = new BWBotao(QString(), false, miolo);
			chave->setFixedHeight(kAlturaDoBotao); /* a mesma do Mudo */
			chave->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			connect(chave, &QAbstractButton::clicked, this, [this, fraca, mistura]() {
				BWRotas *motor = BWRotas::Motor();
				OBSSource alvo = OBSGetStrongRef(fraca);
				if (!motor || !alvo) {
					return;
				}
				if (BWRotas::Trava(alvo, mistura)) {
					/* trava que se libera: o primeiro toque pergunta por 5 s, o segundo libera */
					if (!BWRotas::PodeLiberar(alvo, mistura)) {
						return;
					}
					const qint64 agora = QDateTime::currentMSecsSinceEpoch();
					if (pedindo == fraca && agora < pedindoAte) {
						pedindo = OBSWeakSource();
						motor->Liberar(alvo, true);
					} else {
						pedindo = fraca;
						pedindoAte = agora + 5000;
						QTimer::singleShot(5100, this, [this]() { AcertarChaves(); });
					}
					AcertarChaves();
					return;
				}
				motor->Ligar(alvo, mistura, !motor->Ligada(alvo, mistura));
				AcertarChaves();
				AcertarEscolhida();
			});
			linha->chaves[mistura] = chave;
			grade->addWidget(chave, fila, posicao + 1, Qt::AlignVCenter);
		}

		linha->medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(linha->medidor, BWRotasPainel::Medido, linha);
		obs_volmeter_attach_source(linha->medidor, fonte);

		linhas.push_back(linha);
		fila++;
	}

	vazio->setVisible(linhas.empty());
	AcertarVista();
}

void BWRotasPainel::AcertarVista()
{
	const bool tudo = verFontes && verSaidas;
	botaoFontes->setChecked(verFontes);
	botaoSaidas->setChecked(verSaidas);
	for (Linha *linha : linhas) {
		for (QWidget *peca : {static_cast<QWidget *>(linha->barra), static_cast<QWidget *>(linha->volume), static_cast<QWidget *>(linha->db),
				      static_cast<QWidget *>(linha->mudo)}) {
			peca->setVisible(verFontes);
		}
		for (BWBotao *chave : linha->chaves) {
			chave->setVisible(verSaidas);
		}
	}
	for (QWidget *coluna : colunasDeSaida) {
		coluna->setVisible(verSaidas);
	}
	grade->setColumnMinimumWidth(0, verFontes ? 372 : 150);
	for (int i = 1; i <= 6; i++) {
		grade->setColumnMinimumWidth(i, verSaidas ? 122 : 0);
		grade->setColumnStretch(i, verSaidas ? 10 : 0);
	}
	pe->setVisible(tudo);
	notaDoTopo->setVisible(tudo);
	dica->setVisible(tudo);
	if (cantoDosBotoes) {
		cantoDosBotoes->setVisible(verSaidas);
	}
	voltar->setVisible(tudo);
	updateGeometry();
}

void BWRotasPainel::AcertarChaves()
{
	BWRotas *motor = BWRotas::Motor();
	if (!motor) {
		return;
	}
	OBSSource marcada = Escolhida();

	for (Linha *linha : linhas) {
		OBSSource fonte = OBSGetStrongRef(linha->fonte);
		if (!fonte) {
			continue;
		}

		const QString nome = QString::fromUtf8(obs_source_get_name(fonte));
		const bool eEscolhida = marcada.Get() == fonte.Get();
		const QString nomeDoBotao = T("Input de som: %1%2").arg(nome, eEscolhida ? T(" (escolhido)") : QString());
		const QString cabe = linha->nome->width() > 40 ? linha->nome->fontMetrics().elidedText(nome, Qt::ElideRight, linha->nome->width() - 6) : nome;
		if (linha->nome->text() != cabe || linha->nome->accessibleName() != nomeDoBotao) {
			linha->nome->setText(cabe);
			linha->nome->setToolTip(T("%1 (%2). Tocar para ajustar o volume em cada saída, lá embaixo").arg(nome, TipoDaFonte(fonte)));
			linha->nome->setAccessibleName(nomeDoBotao);
			/* a escolhida fica em âmbar, como no desenho; sem moldura, encostada à esquerda */
			linha->nome->setProperty("escolhida", eEscolhida);
			linha->nome->style()->unpolish(linha->nome);
			linha->nome->style()->polish(linha->nome);
		}

		const bool liberada = BWRotas::Liberada(fonte);
		if (linha->travar->isHidden() == liberada) {
			linha->travar->setVisible(liberada);
			linha->travar->setAccessibleName(T("Travar %1 no OUT PA SOM de novo").arg(nome));
			linha->travar->setToolTip(T("O OUT PA SOM volta a ficar travado para %1").arg(nome));
		}

		/* volume e Aberto/Mudo da fonte */
		const float multiplicador = obs_source_get_volume(fonte);
		const float db = multiplicador > 0.0f ? obs_mul_to_db(multiplicador) : -60.0f;
		const int noCursor = int(std::lround(std::clamp(db, -60.0f, 6.0f) * 2.0f));
		if (!linha->volume->isSliderDown() && linha->volume->value() != noCursor) {
			QSignalBlocker quieto(linha->volume);
			linha->volume->setValue(noCursor);
		}
		const QString textoDoDb = TextoDoDb(db);
		if (linha->db->text() != textoDoDb || linha->volume->accessibleName().isEmpty()) {
			linha->db->setText(textoDoDb);
			linha->db->setAccessibleName(T("Volume de %1: %2").arg(nome, textoDoDb));
			linha->volume->setAccessibleName(T("Volume de %1").arg(nome));
			linha->barra->setAccessibleName(T("Nível de %1").arg(nome));
		}
		const bool mudo = obs_source_muted(fonte);
		const QString estadoDoSom = mudo ? T("Mudo") : T("Aberto");
		if (linha->mudo->text() != estadoDoSom) {
			linha->mudo->setText(estadoDoSom);
			linha->mudo->setToolTip(mudo ? T("Ligar o som de %1").arg(nome) : T("Deixar %1 mudo").arg(nome));
			linha->mudo->setAccessibleName(T("%1: %2").arg(nome, estadoDoSom));
			if (mudo) {
				linha->mudo->DefinirCores(QColor(0x2B, 0x10, 0x12), QColor(0xE0, 0x3A, 0x3A), QColor(0xFF, 0xD0, 0xD0), 13);
			} else {
				linha->mudo->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0xF5, 0xF1, 0xEA), 13);
			}
		}

		const qint64 agora = QDateTime::currentMSecsSinceEpoch();
		for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
			BWBotao *chave = linha->chaves[mistura];
			const QString saida = T(BWRotas::Nome(mistura));
			const char *trava = BWRotas::Trava(fonte, mistura);
			const bool libera = trava && BWRotas::PodeLiberar(fonte, mistura);
			const bool perguntando = libera && pedindo == linha->fonte && agora < pedindoAte;
			const bool ligada = !trava && motor->Ligada(fonte, mistura);

			/* As palavras do desenho aprovado: "Envia" e "Não"; a trava diz o motivo ("Microfonia", "Daria eco").
			 * Palavra escrita E cor: claro cheio envia, escuro não, apagado travado, âmbar na pergunta. */
			const QString texto = perguntando ? T("Liberar mesmo?")
							  : (trava ? (mistura == BWRotas::Sala ? T("Microfonia") : T("Daria eco"))
								   : (ligada ? T("Envia") : T("Não")));
			const QString estado = perguntando ? T("travada, liberar mesmo?")
							   : (trava ? (libera ? T("travada, toque para liberar") : T("travada"))
								    : (ligada ? T("ligada") : T("desligada")));
			const QString nomeDaChave = T("%1 em %2: %3").arg(nome, saida, estado);
			if (chave->text() == texto && chave->accessibleName() == nomeDaChave) {
				continue;
			}

			chave->setText(texto);
			chave->setEnabled(!trava || libera);
			chave->setCursor((trava && !libera) ? Qt::ForbiddenCursor : Qt::PointingHandCursor);
			chave->setToolTip(trava ? T(trava) : QString());
			chave->setAccessibleName(nomeDaChave);
			if (perguntando) {
				chave->DefinirCores(QColor(0x2B, 0x21, 0x10), QColor(0xFF, 0xB5, 0x47), QColor(0xFF, 0xB5, 0x47), 13);
			} else if (trava) {
				chave->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x2A, 0x2F, 0x3A), QColor(0xB4, 0xB8, 0xC2), 14);
			} else if (ligada) {
				chave->DefinirCores(QColor(0xF3, 0xEE, 0xE6), QColor(0xF3, 0xEE, 0xE6), QColor(0x0B, 0x0D, 0x12), 14);
			} else {
				chave->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x2A, 0x2F, 0x3A), QColor(0xB4, 0xB8, 0xC2), 14);
			}
		}
	}
}

void BWRotasPainel::AcertarSaidas()
{
	if (grava) {
		const QString texto = BWMedidorDeMistura::TextoDoSomDoRec();
		if (grava->text() != texto) {
			grava->setText(texto);
			grava->setAccessibleName(T("Som da gravação. %1").arg(texto));
		}
	}
	BWSaidas *motor = BWSaidas::Motor();
	if (segueATela && motor) {
		const bool segue = motor->HdmiSegueATela();
		const bool aMao = motor->EscolhidoAMao(BWRotas::Telao);
		const QString nome = !segue ? T("OUT HDMI acompanha a tela: não")
					    : (aMao ? T("OUT HDMI acompanha a tela: sim, mas o aparelho foi escolhido à mão")
						    : T("OUT HDMI acompanha a tela: sim"));
		if (segueATela->isChecked() != segue || segueATela->accessibleName() != nome) {
			segueATela->setChecked(segue);
			segueATela->setAccessibleName(nome);
		}
		if (!ouvindoAvisos) {
			ouvindoAvisos = true;
			connect(motor, &BWSaidas::Aviso, this, [this](const QString &texto) {
				if (dica) {
					dica->setText(texto);
				}
			});
		}
	}

	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		Saida &saida = saidas[mistura];
		const QString nome = T(BWRotas::Nome(mistura));
		const int porcento = int(std::lround(BWMaster::VolumeDaSaida(mistura) * 100.0f));
		if (saida.volume && !saida.volume->isSliderDown() && saida.volume->value() != porcento) {
			QSignalBlocker quieto(saida.volume);
			saida.volume->setValue(porcento);
		}
		const QString texto = QString("%1%").arg(porcento);
		if (saida.porcento && saida.porcento->text() != texto) {
			saida.porcento->setText(texto);
			saida.porcento->setAccessibleName(T("Volume da saída %1: %2").arg(nome, texto));
		}
		if (saida.segue) {
			const bool segue = BWMaster::Segue(mistura);
			const QString nomeDoBotao = T("%1 segue o Master: %2").arg(nome, segue ? T("sim") : T("não"));
			if (saida.segue->isChecked() != segue || saida.segue->accessibleName() != nomeDoBotao) {
				saida.segue->setChecked(segue);
				saida.segue->setAccessibleName(nomeDoBotao);
			}
		}

		if (!estados[mistura] || !motor) {
			continue;
		}
		QString curto, comprido;
		switch (motor->EstadoDa(mistura)) {
		case BWSaidas::Tocando: {
			const int atraso = motor->AtrasoMs(mistura);
			curto = atraso > 0 ? T("%1 ms").arg(atraso) : T("tocando");
			comprido = atraso > 0 ? T("tocando · %1 ms").arg(atraso) : T("tocando");
			break;
		}
		case BWSaidas::Procurando:
			curto = T("procurando");
			comprido = T("procurando o aparelho");
			break;
		default:
			curto = T("sem aparelho");
			comprido = T("sem aparelho");
			break;
		}
		if (estados[mistura]->text() != curto) {
			estados[mistura]->setText(curto);
			estados[mistura]->setToolTip(comprido);
			estados[mistura]->setAccessibleName(T("%1: %2").arg(nome, comprido));
		}
	}
}

/* a fonte escolhida: título, volume dela em cada saída de aparelho e a frase que diz para onde ela vai */
void BWRotasPainel::AcertarEscolhida()
{
	BWRotas *motor = BWRotas::Motor();
	OBSSource fonte = Escolhida();
	const QString nome = fonte ? QString::fromUtf8(obs_source_get_name(fonte)) : QString();
	const QString titulo = fonte ? T("%1: volume em cada saída").arg(nome) : T("Nenhum input escolhido");
	if (tituloDaEscolhida->text() != titulo) {
		tituloDaEscolhida->setText(titulo);
	}
	for (QPushButton *modelo : modelos) {
		modelo->setEnabled(bool(fonte));
	}
	for (int mistura : {int(BWRotas::Sala), int(BWRotas::Telao), int(BWRotas::Fone)}) {
		Saida &saida = saidas[mistura];
		const int porcento = fonte ? int(std::lround(BWSaidas::VolumeDaFonte(fonte, mistura) * 100.0f)) : 100;
		saida.daFonte->setEnabled(bool(fonte));
		if (!saida.daFonte->isSliderDown() && saida.daFonte->value() != porcento) {
			QSignalBlocker quieto(saida.daFonte);
			saida.daFonte->setValue(porcento);
		}
		const QString texto = QString("%1%").arg(porcento);
		const QString nomeDoCursor = T("Volume de %1 em %2").arg(nome, T(BWRotas::Nome(mistura)));
		if (saida.daFontePorcento->text() != texto || saida.daFonte->accessibleName() != nomeDoCursor) {
			saida.daFontePorcento->setText(texto);
			saida.daFontePorcento->setAccessibleName(T("%1: %2").arg(nomeDoCursor, texto));
			saida.daFonte->setAccessibleName(nomeDoCursor);
		}
	}

	QString frase = T("Toque no nome de um input para ver para onde ele vai.");
	if (fonte && motor) {
		QStringList vai, naoVai;
		for (int posicao = 0; posicao < 6; posicao++) {
			const int mistura = kOrdem[posicao];
			const QString saida = mistura == BWRotas::Transmissao ? T("Ao vivo") : T(BWRotas::Nome(mistura));
			if (!BWRotas::Trava(fonte, mistura) && motor->Ligada(fonte, mistura)) {
				vai << saida;
			} else {
				naoVai << saida;
			}
		}
		const auto junta = [](const QStringList &lista) {
			if (lista.size() <= 1) {
				return lista.join(QString());
			}
			return lista.mid(0, lista.size() - 1).join(", ") + QString::fromUtf8(" e ") + lista.last();
		};
		if (vai.isEmpty()) {
			frase = T("%1 não vai para nenhuma saída.").arg(nome);
		} else if (naoVai.isEmpty()) {
			frase = T("%1 vai para todas as saídas.").arg(nome);
		} else if (vai.size() == 1) {
			frase = T("%1 toca só em: %2. Não entra em: %3.").arg(nome, vai.first(), junta(naoVai));
		} else {
			frase = T("%1 vai para: %2. Não entra em: %3.").arg(nome, junta(vai), junta(naoVai));
		}
	}
	if (recado->text() != frase) {
		recado->setText(frase);
	}
}

/* Os três modelos prontos, para a fonte escolhida. Viram só as chaves que precisam mudar, uma a uma, pelo mesmo
 * caminho do toque (com rampa e com as travas): a chave travada continua travada. */
void BWRotasPainel::Modelo(int qual)
{
	BWRotas *motor = BWRotas::Motor();
	OBSSource fonte = Escolhida();
	if (!motor || !fonte) {
		return;
	}
	int mudadas = 0;
	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		bool quer = false;
		if (qual == 0) {
			quer = true;
		} else if (qual == 1) {
			quer = mistura == BWRotas::Fone;
		} else {
			quer = mistura == BWRotas::Gravacao || mistura == BWRotas::Transmissao;
		}
		if (BWRotas::Trava(fonte, mistura)) {
			continue;
		}
		if (motor->Ligada(fonte, mistura) != quer) {
			motor->Ligar(fonte, mistura, quer);
			mudadas++;
		}
	}
	static const char *const nomes[3] = {"Todos ouvem", "So no fone", "So gravacao e ao vivo"};
	blog(LOG_INFO, "[BW rotas] modelo '%s' numa fonte: %d chaves mudaram", nomes[qual < 0 || qual > 2 ? 0 : qual], mudadas);
	AcertarChaves();
	AcertarEscolhida();
}

void BWRotasPainel::EncherAparelhos(bool forcar)
{
	BWSaidas *motor = BWSaidas::Motor();
	if (!motor) {
		return;
	}

	const std::vector<BWSaidas::Aparelho> lista = BWSaidas::Aparelhos();
	std::string agora;
	for (const BWSaidas::Aparelho &aparelho : lista) {
		agora += aparelho.id;
		agora += '\n';
	}
	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		if (aparelhos[mistura]) {
			agora += motor->AparelhoDa(mistura);
			agora += '\n';
			/* com uma caixa aberta, não mexe: a lista sumiria debaixo do dedo */
			if (!forcar && aparelhos[mistura]->view() && aparelhos[mistura]->view()->isVisible()) {
				return;
			}
		}
	}
	if (!forcar && agora == retratoDosAparelhos) {
		return;
	}
	retratoDosAparelhos = agora;

	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		QComboBox *caixa = aparelhos[mistura];
		if (!caixa) {
			continue;
		}

		const QString escolhido = QString::fromStdString(motor->AparelhoDa(mistura));
		QSignalBlocker quieto(caixa);
		caixa->clear();
		caixa->addItem(T("Sem aparelho"), QString());
		for (const BWSaidas::Aparelho &aparelho : lista) {
			caixa->addItem(QString::fromStdString(aparelho.nome), QString::fromStdString(aparelho.id));
		}

		int indice = caixa->findData(escolhido);
		if (indice < 0) {
			/* o aparelho escolhido não está ligado agora: continua escolhido, e a saída volta quando ele voltar */
			caixa->addItem(T("Aparelho escolhido (fora do ar)"), escolhido);
			indice = caixa->count() - 1;
		}
		caixa->setCurrentIndex(indice);
		caixa->setToolTip(T("Aparelho de som da saída %1: %2").arg(T(BWRotas::Nome(mistura)), caixa->currentText()));
	}
}

/* a janela abre do tamanho da tabela inteira, se a tela deixar */
QSize BWRotasPainel::sizeHint() const
{
	const QSize base = QWidget::sizeHint();
	return miolo ? QSize(std::max(base.width(), miolo->sizeHint().width() + 84), base.height() + 150) : base;
}
