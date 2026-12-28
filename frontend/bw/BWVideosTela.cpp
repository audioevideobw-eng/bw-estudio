/******************************************************************************
    BW Estúdio ao vivo: tela Vídeos (B2). Veja BWVideosTela.hpp.
******************************************************************************/
#include "BWVideosTela.hpp"
#include "BWArquivos.hpp"
#include "BWMesa.hpp"
#include "BWJanela.hpp"
#include "BWMidia.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"
#include "BWVideos.hpp"

#include <QButtonGroup>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kEstiloDaTela = R"(
#bwVideosTela { background: #06080D; }
#bwVideosTela QLabel#vdTitulo { font-size: 24px; font-weight: 600; }
#bwVideosTela QLabel#vdApoio { color: #B4B8C2; font-size: 13px; }
#bwVideosTela QLabel#vdSoVoce { color: #3FD0E0; font-size: 13px; font-weight: 500; }
#bwVideosTela QLabel#vdSecao { font-size: 16px; font-weight: 600; }
#bwVideosTela QLabel#vdNome { font-size: 14px; font-weight: 600; }
#bwVideosTela QLabel#vdRegra { color: #B4B8C2; font-size: 12px; }
#bwVideosTela QLabel#vdDuracao { font-size: 14px; font-weight: 600; }
#bwVideosTela QLabel#vdFalta { font-size: 24px; font-weight: 700; }
#bwVideosTela QLabel#vdSelo { background: #2A2F3A; border-radius: 4px; padding: 5px 9px; font-size: 12px; font-weight: 700; }
#bwVideosTela QLabel#vdSelo[noAr="true"] { background: #C4262E; }
#bwVideosTela #vdDoAr { background: #11141B; border: 2px solid #2A2F3A; border-radius: 6px; }
#bwVideosTela #vdDoAr[noAr="true"] { border-color: #C4262E; }
#bwVideosTela #vdLinha { background: #11141B; border: 2px solid #11141B; border-radius: 6px; }
#bwVideosTela #vdLinha[marca="ar"] { border-color: #C4262E; }
#bwVideosTela #vdLinha[marca="escolhida"] { border-color: #3FD0E0; }
#bwVideosTela #vdCaixa, #bwVideosTela #vdRodape { background: #11141B; border-radius: 6px; }
#bwVideosTela #vdQuadro { background: #06080D; border: 2px solid #3FD0E0; border-radius: 4px; }
#bwVideosTela #vdSolta { background: #3FD0E0; }
#bwVideosTela QScrollArea, #bwVideosTela #vdMiolo { background: transparent; border: none; }
#bwVideosTela QLabel#vdTravado { border: 1px solid #2A2F3A; border-radius: 6px; padding: 10px; color: #B4B8C2; font-size: 12px; }
#bwVideosTela QPushButton {
	margin: 0; background: transparent; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px;
	height: 36px; min-height: 36px; max-height: 36px; font-size: 13px; font-weight: 600;
}
#bwVideosTela QPushButton:checked { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwVideosTela QPushButton:disabled { color: #6A7080; border-color: #2A2F3A; }
#bwVideosTela QPushButton:focus { border-color: #3FD0E0; }
#bwVideosTela QPushButton#vdAdicionar { color: #FFB547; border-color: #FFB547; height: 40px; min-height: 40px; max-height: 40px; }
#bwVideosTela QPushButton#vdVoltar { height: 40px; min-height: 40px; max-height: 40px; }
#bwVideosTela QPushButton#vdForte { background: #FFB547; color: #06080D; border-color: #FFB547; }
#bwVideosTela QPushButton#vdForte:disabled { background: #2A2F3A; color: #6A7080; border-color: #2A2F3A; }
#bwVideosTela QPushButton#vdEscopo:checked { background: #FFB547; border-color: #FFB547; }
#bwVideosTela QPushButton#vdPergunta { background: #C4262E; color: #FFFFFF; border-color: #C4262E; }
#bwVideosTela QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
#bwVideosTela QScrollBar::handle:vertical { background: #3A404D; border-radius: 4px; min-height: 28px; }
#bwVideosTela QScrollBar::add-line:vertical, #bwVideosTela QScrollBar::sub-line:vertical { height: 0; }
)";

const char *const kEntrar[] = {"Tocar do começo", "Esperar meu toque", "Continuar de onde parou"};
const char *const kAcabar[] = {"Ir para o próximo", "Segurar o último quadro", "Repetir", "Voltar para a câmera",
			       "Tela preta"};
/* o que se lê no botão quando o nome inteiro não cabe na linha (o inteiro fica na dica) */
QString Curto(const char *texto)
{
	static const std::pair<const char *, const char *> curtos[] = {{"Ir para o próximo", "Próximo"},
								      {"Segurar o último quadro", "Segurar quadro"},
								      {"Voltar para a câmera", "Voltar à câmera"},
								      {"Continuar de onde parou", "Continuar"},
								      {"Recomeçar a lista", "Recomeçar"}};
	for (const auto &par : curtos) {
		if (strcmp(par.first, texto) == 0) {
			return T(par.second);
		}
	}
	return T(texto);
}
const char *const kSom[] = {"Som principal", "Sem som"};
const char *const kFilme = "*.mp4 *.mov *.mkv *.avi *.webm *.ts *.m4v *.mpg *.wmv";

QString Relogio(qint64 ms)
{
	const qint64 s = std::max<qint64>(0, ms) / 1000;
	return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

void Trocar(QWidget *w, const char *qual, const QVariant &valor)
{
	if (w->property(qual) != valor) {
		w->setProperty(qual, valor);
		w->style()->unpolish(w);
		w->style()->polish(w);
	}
}

void Escrever(QLabel *rotulo, const QString &texto)
{
	if (rotulo->text() != texto) {
		rotulo->setText(texto);
	}
}
} // namespace

QString BWFolhaDaLista(const char *tela)
{
	return T(kEstiloDaTela).replace("bwVideosTela", tela);
}

/* ----- a linha da lista ----- */

BWLinhaDeVideo::BWLinhaDeVideo(int indice_, QWidget *parent) : QWidget(parent), indice(indice_)
{
	setObjectName("vdLinha");
	setAttribute(Qt::WA_StyledBackground, true);
	setFixedHeight(78);
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::PointingHandCursor);
	QHBoxLayout *caixa = new QHBoxLayout(this);
	caixa->setContentsMargins(2, 2, 14, 2);
	caixa->setSpacing(12);
	capa = new BWCapa(this);
	capa->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed); /* ela nasce sem medida e cobriria o nome */
	capa->setFixedSize(128, 72);
	capa->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	caixa->addWidget(capa);
	QVBoxLayout *textos = new QVBoxLayout();
	textos->setSpacing(3);
	rotulo = new QLabel(this);
	rotulo->setObjectName("vdNome");
	regra = new QLabel(this);
	regra->setObjectName("vdRegra");
	for (QLabel *um : {rotulo, regra}) {
		um->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}
	textos->addStretch(1);
	textos->addWidget(rotulo);
	textos->addWidget(regra);
	textos->addStretch(1);
	caixa->addLayout(textos, 1);
	duracao = new QLabel(this);
	duracao->setObjectName("vdDuracao");
	caixa->addWidget(duracao);
}

void BWLinhaDeVideo::SemCapa()
{
	capa->hide();
	regra->hide();
	layout()->setContentsMargins(14, 2, 14, 2);
	setFixedHeight(44);
}

void BWLinhaDeVideo::Definir(const QString &arquivo, const QString &textoDaRegra, bool existe_)
{
	caminho = arquivo;
	existe = existe_;
	nome = QFileInfo(arquivo).completeBaseName();
	aviso = textoDaRegra;
	Escrever(rotulo, QString("%1. %2").arg(indice + 1).arg(nome));
	Escrever(regra, existe ? textoDaRegra : T("Arquivo não encontrado neste computador"));
	if (capa->isHidden()) {
		regra->setVisible(!existe);
	}
	regra->setStyleSheet(existe ? QString() : "color: #FF8A8F;");
	setToolTip(arquivo);
	AcertarCapa();
}

void BWLinhaDeVideo::AcertarCapa()
{
	/* a lista de áudio usa a mesma linha */
	const BWMidia::Tipo tipo = BWMidia::TipoDoArquivo(caminho) == BWMidia::Audio ? BWMidia::Audio : BWMidia::Video;
	const BWCapas::Capa c = BWCapas::Motor()->Pedir(caminho, tipo);
	capa->Definir(tipo, c, QFileInfo(caminho).fileName());
	Escrever(duracao, c.duracaoMs > 0 ? Relogio(c.duracaoMs) : QString());
}

void BWLinhaDeVideo::Marcar(bool escolhida, bool noAr, bool proxima)
{
	Trocar(this, "marca", noAr ? "ar" : (escolhida ? "escolhida" : ""));
	setAccessibleName(QString("%1. %2; %3%4%5%6")
				  .arg(indice + 1)
				  .arg(nome, existe ? aviso : T("arquivo não encontrado"),
				       escolhida ? T("; escolhido") : QString(), noAr ? T("; no ar") : QString(),
				       proxima ? (capa->isHidden() ? T("; é a próxima") : T("; é o próximo")) : QString()));
	Escrever(rotulo, QString("%1. %2%3").arg(indice + 1).arg(nome, proxima ? (capa->isHidden() ? T("  (próxima)") : T("  (próximo)")) : QString()));
}

void BWLinhaDeVideo::mousePressEvent(QMouseEvent *evento)
{
	if (evento->button() == Qt::LeftButton) {
		pegouEm = evento->position().toPoint().y();
		arrastando = false;
		emit Tocada(indice);
	}
}

void BWLinhaDeVideo::mouseMoveEvent(QMouseEvent *evento)
{
	const int y = evento->position().toPoint().y();
	if (pegouEm < 0 || (!arrastando && std::abs(y - pegouEm) < 10)) {
		return;
	}
	arrastando = true;
	setCursor(Qt::ClosedHandCursor);
	emit Arrastando(indice, mapToParent(QPoint(0, y)).y());
}

void BWLinhaDeVideo::mouseReleaseEvent(QMouseEvent *evento)
{
	const bool soltou = arrastando;
	pegouEm = -1;
	arrastando = false;
	setCursor(Qt::PointingHandCursor);
	if (soltou) {
		emit Solta(indice, mapToParent(evento->position().toPoint()).y());
	}
}

void BWLinhaDeVideo::mouseDoubleClickEvent(QMouseEvent *)
{
	emit DoisToques(indice);
}

void BWLinhaDeVideo::keyPressEvent(QKeyEvent *evento)
{
	if (evento->key() == Qt::Key_Space || evento->key() == Qt::Key_Return || evento->key() == Qt::Key_Enter) {
		emit Tocada(indice);
		return;
	}
	QWidget::keyPressEvent(evento);
}

/* ----- a tela ----- */

BWVideosTela::BWVideosTela(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwVideosTela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstiloDaTela);
	setAcceptDrops(true);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(12);

	const auto botao = [this](const char *texto, const char *nome, QWidget *pai = nullptr) {
		QPushButton *b = new QPushButton(T(texto), pai ? pai : this);
		b->setObjectName(nome);
		b->setCursor(Qt::PointingHandCursor);
		b->setFocusPolicy(Qt::TabFocus);
		return b;
	};
	const auto rotulo = [this](const char *texto, const char *nome) {
		QLabel *l = new QLabel(T(texto), this);
		l->setObjectName(nome);
		return l;
	};

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(12);
	topo->addWidget(rotulo("Vídeos", "vdTitulo"));
	QLabel *apoioDoTopo = rotulo("Dois cliques tocam o vídeo. Arraste para mudar a ordem", "vdApoio");
	topo->addWidget(apoioDoTopo);
	topo->addStretch(1);
	QPushButton *adicionar = botao("Adicionar vídeos", "vdAdicionar");
	QPushButton *voltar = botao("Voltar para a mesa", "vdVoltar");
	connect(adicionar, &QPushButton::clicked, this, &BWVideosTela::EscolherArquivos);
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	topo->addWidget(adicionar);
	QHBoxLayout *lados = new QHBoxLayout();
	lados->setSpacing(6);
	topo->addLayout(lados);
	topo->addWidget(voltar);
	coluna->addLayout(topo);

	QWidget *ladoDaLista = new QWidget(this), *ladoDaConferencia = new QWidget(this);
	ladoDaLista->setMinimumWidth(300);
	QSplitter *corpo = BWDivisorDeLados(ladoDaLista, ladoDaConferencia, this);
	corpo->setStretchFactor(0, 39);
	corpo->setStretchFactor(1, 61);
	corpo->setSizes({390, 610});
	coluna->addWidget(corpo, 1);
	BWBotoesDosLados(T("Lista"), T("Conferência"), lados, this, [this, ladoDaLista, ladoDaConferencia, apoioDoTopo, voltar](bool lista, bool conferencia) {
		const bool tudo = lista && conferencia;
		ladoDaLista->setVisible(lista);
		ladoDaConferencia->setVisible(conferencia);
		apoioDoTopo->setVisible(tudo);
		voltar->setVisible(tudo);
		menorLargura = tudo ? 1000 : (lista ? 480 : 740);
		updateGeometry();
	});

	/* ----- esquerda: o que está no ar e a lista ----- */
	QVBoxLayout *esquerda = new QVBoxLayout(ladoDaLista);
	esquerda->setContentsMargins(0, 0, 0, 0);
	esquerda->setSpacing(8);

	doAr = new QWidget(this);
	doAr->setObjectName("vdDoAr");
	doAr->setAttribute(Qt::WA_StyledBackground, true);
	doAr->setFixedHeight(68);
	QHBoxLayout *linhaDoAr = new QHBoxLayout(doAr);
	linhaDoAr->setContentsMargins(14, 6, 14, 6);
	linhaDoAr->setSpacing(12);
	selo = rotulo("FORA DO AR", "vdSelo");
	nomeDoAr = rotulo("", "vdNome");
	depois = rotulo("", "vdRegra");
	falta = rotulo("", "vdFalta");
	for (QLabel *um : {nomeDoAr, depois}) {
		um->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}
	QVBoxLayout *textosDoAr = new QVBoxLayout();
	textosDoAr->setSpacing(2);
	textosDoAr->addStretch(1);
	textosDoAr->addWidget(nomeDoAr);
	textosDoAr->addWidget(depois);
	textosDoAr->addStretch(1);
	tocarNoAr = botao("Pausar", "vdPausar", doAr);
	proximo = botao("Próximo", "vdForte", doAr);
	proximo->setToolTip(T("No ar, troca agora e já toca. Fora do ar, deixa o próximo pronto."));
	connect(tocarNoAr, &QPushButton::clicked, this, []() {
		if (BWVideos *m = BWVideos::Motor()) {
			const enum obs_media_state e = m->Estado();
			if (e == OBS_MEDIA_STATE_PLAYING) {
				m->Pausar(true);
			} else if (e == OBS_MEDIA_STATE_PAUSED) {
				m->Pausar(false);
			} else {
				m->Tocar();
			}
		}
	});
	connect(proximo, &QPushButton::clicked, this, []() {
		if (BWVideos *m = BWVideos::Motor()) {
			m->Proximo();
		}
	});
	linhaDoAr->addWidget(selo, 0, Qt::AlignVCenter);
	linhaDoAr->addLayout(textosDoAr, 1);
	linhaDoAr->addWidget(falta);
	linhaDoAr->addWidget(tocarNoAr);
	linhaDoAr->addWidget(proximo);
	esquerda->addWidget(doAr);

	rolagem = new QScrollArea(this);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	miolo = new QWidget(rolagem);
	miolo->setObjectName("vdMiolo");
	linhas = new QVBoxLayout(miolo);
	linhas->setContentsMargins(0, 0, 4, 0);
	linhas->setSpacing(8);
	vazia = rotulo("Lista vazia. Arraste os vídeos para cá ou toque em Adicionar vídeos.", "vdApoio");
	vazia->setWordWrap(true);
	linhas->addWidget(vazia);
	linhas->addStretch(1);
	ondeSolta = new QWidget(miolo);
	ondeSolta->setObjectName("vdSolta");
	ondeSolta->setAttribute(Qt::WA_StyledBackground, true);
	ondeSolta->hide();
	rolagem->setWidget(miolo);
	esquerda->addWidget(rolagem, 1);

	QHBoxLayout *acoes = new QHBoxLayout();
	acoes->setSpacing(8);
	pronto = botao("Deixar pronto", "vdPronto");
	pronto->setToolTip(
		T("É o vídeo que entra quando você cortar para Vídeos. Com um vídeo no ar, entra depois dele."));
	subir = botao("Subir", "vdSubir");
	descer = botao("Descer", "vdDescer");
	tirar = botao("Tirar da lista", "vdTirar");
	tirar->setToolTip(T("O arquivo continua no computador"));
	for (QPushButton *b : {pronto, subir, descer, tirar}) {
		acoes->addWidget(b);
	}
	acoes->addStretch(1);
	esquerda->addLayout(acoes);
	connect(pronto, &QPushButton::clicked, this, [this]() {
		BWVideos *m = BWVideos::Motor();
		if (m && escolhido >= 0) {
			m->Escolher(escolhido, false);
			Dizer(m->NoAr() ? T("%1 entra depois do vídeo que está no ar.")
						  .arg(QFileInfo(m->Lista().value(escolhido)).completeBaseName())
					: T("%1 está pronto. Corte para Vídeos para pôr no ar.")
						  .arg(QFileInfo(m->Lista().value(escolhido)).completeBaseName()));
		}
	});
	const auto mover = [this](int passo) {
		BWVideos *m = BWVideos::Motor();
		const int destino = escolhido + passo;
		if (m && escolhido >= 0 && destino >= 0 && destino < int(m->Lista().size())) {
			escolhido = destino;
			m->Mover(destino - passo, passo);
		}
	};
	connect(subir, &QPushButton::clicked, this, [mover]() { mover(-1); });
	connect(descer, &QPushButton::clicked, this, [mover]() { mover(1); });
	connect(tirar, &QPushButton::clicked, this, [this]() {
		BWVideos *m = BWVideos::Motor();
		if (m && escolhido >= 0) {
			m->Tirar(escolhido);
		}
	});

	/* ----- direita: conferência, escuta e comportamento ----- */
	QVBoxLayout *direita = new QVBoxLayout(ladoDaConferencia);
	direita->setContentsMargins(0, 0, 0, 0);
	direita->setSpacing(12);
	QHBoxLayout *deCima = new QHBoxLayout();
	deCima->setSpacing(18);
	direita->addLayout(deCima, 1);

	QVBoxLayout *conferir = new QVBoxLayout();
	conferir->setSpacing(8);
	deCima->addLayout(conferir, 1);
	QHBoxLayout *cabeca = new QHBoxLayout();
	cabeca->setSpacing(10);
	cabeca->addWidget(rotulo("Conferir", "vdSecao"));
	cabeca->addWidget(rotulo("Só você vê. Não vai para o ar nem para a mesa.", "vdSoVoce"));
	cabeca->addStretch(1);
	conferir->addLayout(cabeca);
	QWidget *moldura = new QWidget(this);
	moldura->setObjectName("vdQuadro");
	moldura->setAttribute(Qt::WA_StyledBackground, true);
	moldura->setMinimumSize(320, 170);
	QVBoxLayout *naMoldura = new QVBoxLayout(moldura);
	naMoldura->setContentsMargins(2, 2, 2, 2);
	quadro = new BWVideo(BWVideo::Tipo::Miniatura, moldura);
	quadro->setAccessibleName(T("Quadro da conferência"));
	naMoldura->addWidget(quadro, 1);
	conferir->addWidget(moldura, 1);
	QHBoxLayout *comandos = new QHBoxLayout();
	comandos->setSpacing(12);
	tocar = botao("Tocar", "vdTocar");
	tocar->setMinimumWidth(84);
	trilho = new QSlider(Qt::Horizontal, this);
	trilho->setRange(0, 1000);
	trilho->setAccessibleName(T("Ponto da conferência"));
	trilho->setFocusPolicy(Qt::TabFocus);
	tempo = rotulo("0:00 / 0:00", "vdRegra");
	comandos->addWidget(tocar);
	comandos->addWidget(trilho, 1);
	comandos->addWidget(tempo);
	conferir->addLayout(comandos);
	connect(tocar, &QPushButton::clicked, this, &BWVideosTela::TocarConferencia);
	connect(trilho, &QSlider::sliderPressed, this, [this]() { mexendoNoTrilho = true; });
	connect(trilho, &QSlider::sliderReleased, this, [this]() { mexendoNoTrilho = false; });
	connect(trilho, &QSlider::valueChanged, this, [this](int valor) {
		/* só quando é o operador: o relógio também mexe no trilho, com os avisos presos */
		if (particular) {
			const int64_t total = obs_source_media_get_duration(particular);
			if (total > 0) {
				obs_source_media_set_time(particular, total * valor / 1000);
			}
		}
	});

	QWidget *escuta = new QWidget(this);
	escuta->setObjectName("vdCaixa");
	escuta->setAttribute(Qt::WA_StyledBackground, true);
	escuta->setFixedWidth(250);
	QVBoxLayout *dentro = new QVBoxLayout(escuta);
	dentro->setContentsMargins(14, 12, 14, 12);
	dentro->setSpacing(8);
	dentro->addWidget(rotulo("Ouvir a conferência em", "vdSecao"));
	QGridLayout *quatro = new QGridLayout();
	quatro->setSpacing(8);
	static const int kOnde[] = {-1, BWRotas::Fone, BWRotas::Telao, BWRotas::Sala};
	for (int onde : kOnde) {
		QPushButton *b = botao(onde < 0 ? "Mudo" : BWRotas::Nome(onde), "vdSaida", escuta);
		b->setCheckable(true);
		b->setProperty("onde", onde);
		connect(b, &QPushButton::clicked, this, [this, onde]() { PedirEscuta(onde); });
		quatro->addWidget(b, int(saidas.size()) / 2, int(saidas.size()) % 2);
		saidas.push_back(b);
	}
	dentro->addLayout(quatro);
	semAparelho = rotulo("Escolha o aparelho de cada saída em Rotas de áudio.", "vdApoio");
	semAparelho->setWordWrap(true);
	dentro->addWidget(semAparelho);
	QLabel *textoDoVolume = rotulo("Volume da escuta", "vdApoio");
	dentro->addWidget(textoDoVolume);
	volume = new QSlider(Qt::Horizontal, escuta);
	volume->setRange(0, 100);
	volume->setValue(60);
	volume->setAccessibleName(T("Volume da escuta"));
	connect(volume, &QSlider::valueChanged, this, [this](int) { MandarSom(); });
	dentro->addWidget(volume);
	dentro->addStretch(1);
	QLabel *travado = rotulo("", "vdTravado");
	travado->setTextFormat(Qt::RichText);
	travado->setText(T(
		"<b style='color:#7FE0B0'>Travado:</b> este som nunca entra na gravação, no ao vivo nem na reunião."));
	travado->setWordWrap(true);
	dentro->addWidget(travado);
	deCima->addWidget(escuta);

	QWidget *regras = new QWidget(this);
	regras->setObjectName("vdCaixa");
	regras->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *grade = new QVBoxLayout(regras);
	grade->setContentsMargins(14, 12, 14, 12);
	grade->setSpacing(8);
	QHBoxLayout *escopo = new QHBoxLayout();
	escopo->setSpacing(8);
	escopo->addWidget(rotulo("Comportamento", "vdSecao"));
	todos = botao("Todos os vídeos", "vdEscopo", regras);
	soEste = botao("Só este", "vdEscopo", regras);
	for (QPushButton *b : {todos, soEste}) {
		b->setCheckable(true);
		escopo->addWidget(b);
	}
	escopo->addStretch(1);
	connect(todos, &QPushButton::clicked, this, [this]() {
		regraSoDele = false;
		AcertarRegras();
	});
	connect(soEste, &QPushButton::clicked, this, [this]() {
		regraSoDele = escolhido >= 0;
		AcertarRegras();
	});
	grade->addLayout(escopo);
	const auto linhaDeRegra = [&](const char *titulo) {
		QHBoxLayout *h = new QHBoxLayout();
		h->setSpacing(8);
		QLabel *l = rotulo(titulo, "vdApoio");
		l->setFixedWidth(104);
		h->addWidget(l);
		grade->addLayout(h);
		return h;
	};
	const struct {
		const char *titulo;
		const char *const *opcoes;
		int quantas;
	} tres[3] = {{"Ao entrar", kEntrar, 3}, {"Ao acabar", kAcabar, 5}, {"Som no ar", kSom, 2}};
	for (int g = 0; g < 3; g++) {
		QHBoxLayout *h = linhaDeRegra(tres[g].titulo);
		grupos[g] = new QButtonGroup(this);
		grupos[g]->setExclusive(true);
		for (int i = 0; i < tres[g].quantas; i++) {
			QPushButton *b = botao(tres[g].opcoes[i], "vdOpcao", regras);
			b->setCheckable(true);
			b->setAccessibleName(QString("%1: %2").arg(T(tres[g].titulo), T(tres[g].opcoes[i])));
			b->setText(Curto(tres[g].opcoes[i]));
			b->setToolTip(T(tres[g].opcoes[i]));
			grupos[g]->addButton(b, i);
			h->addWidget(b);
		}
		h->addStretch(1);
		connect(grupos[g], &QButtonGroup::idClicked, this, [this, g](int valor) {
			if (BWVideos *m = BWVideos::Motor()) {
				m->DefinirRegra(regraSoDele ? escolhido : -1, BWVideos::Qual(g), valor);
				Dizer(regraSoDele ? T("Mudou só neste vídeo.")
						  : T("Mudou em todos os vídeos que seguem a regra geral."));
			}
		});
	}
	QHBoxLayout *ultima = linhaDeRegra("No fim da lista");
	for (const char *texto : {"Segurar o último quadro", "Tela preta", "Recomeçar a lista"}) {
		QPushButton *b = botao(texto, "vdOpcao", regras);
		b->setCheckable(true);
		b->setAccessibleName(T("No fim da lista: %1").arg(T(texto)));
		b->setText(Curto(texto));
		b->setToolTip(T(texto));
		const int qual = int(fim.size());
		connect(b, &QPushButton::clicked, this, [this, qual]() {
			if (BWVideos *m = BWVideos::Motor()) {
				m->DefinirRepetir(qual == 2);
				m->DefinirFimPreto(qual == 1);
			}
			AcertarRegras();
		});
		fim.push_back(b);
		ultima->addWidget(b);
	}
	ultima->addStretch(1);
	direita->addWidget(regras);

	QWidget *rodape = new QWidget(this);
	rodape->setObjectName("vdRodape");
	rodape->setAttribute(Qt::WA_StyledBackground, true);
	rodape->setMinimumHeight(42);
	QHBoxLayout *pe = new QHBoxLayout(rodape);
	pe->setContentsMargins(16, 4, 16, 4);
	recado = rotulo("", "vdNome");
	recado->setWordWrap(true);
	pe->addWidget(recado);
	coluna->addWidget(rodape);

	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, &BWVideosTela::Atualizar);
	tempoDoPedido = new QTimer(this);
	tempoDoPedido->setSingleShot(true);
	tempoDoPedido->setInterval(5000);
	connect(tempoDoPedido, &QTimer::timeout, this, [this]() {
		pedindoEm = -1;
		AcertarEscuta();
	});
	connect(BWCapas::Motor(), &BWCapas::Pronta, this, [this](const QString &caminho) {
		for (BWLinhaDeVideo *linha : todas) {
			if (linha->Arquivo() == caminho) {
				linha->AcertarCapa();
			}
		}
	});
	if (BWVideos *m = BWVideos::Motor()) {
		connect(m, &BWVideos::Mudou, this, [this]() {
			if (isVisible()) {
				Refazer();
			}
		});
		connect(m, &BWVideos::Aviso, this, [this](const QString &texto) {
			if (isVisible()) {
				Dizer(texto);
			}
		});
	}
	hide();
}

BWVideosTela::~BWVideosTela()
{
	FecharConferencia();
}

void BWVideosTela::Abrir()
{
	show();
	raise();
	retrato.clear();
	regraSoDele = false;
	escutaEm = -1; /* a escuta nasce muda toda vez */
	pedindoEm = -1;
	BWVideos *m = BWVideos::Motor();
	const int total = m ? int(m->Lista().size()) : 0;
	if (escolhido < 0 || escolhido >= total) {
		escolhido = total ? std::clamp(m->Atual(), 0, total - 1) : -1;
	}
	Dizer(T("Próximo já toca do começo. Para um vídeo esperar o seu toque, mude em Ao entrar."));
	Refazer();
	AcertarEscuta();
	relogio->start();
}

void BWVideosTela::Fechar()
{
	relogio->stop();
	tempoDoPedido->stop();
	FecharConferencia();
	hide();
}

void BWVideosTela::Dizer(const QString &texto)
{
	Escrever(recado, texto);
}

QString BWVideosTela::TextoDaRegra(int indice) const
{
	BWVideos *m = BWVideos::Motor();
	if (!m) {
		return QString();
	}
	bool propria = false;
	for (int q = 0; q < 3; q++) {
		propria = propria || m->RegraPropria(indice, BWVideos::Qual(q)) >= 0;
	}
	QString texto = QString("%1: %2; %3")
				.arg(propria ? T("Regra própria") : T("Regra geral"),
				     T(kEntrar[m->Regra(indice, BWVideos::AoEntrar)]).toLower(),
				     T(kAcabar[m->Regra(indice, BWVideos::AoAcabar_)]).toLower());
	if (m->Regra(indice, BWVideos::SomNoAr) == BWVideos::SemSom) {
		texto += T("; sem som");
	}
	return texto;
}

void BWVideosTela::Refazer()
{
	BWVideos *m = BWVideos::Motor();
	if (!m) {
		return;
	}
	const QStringList lista = m->Lista();
	if (escolhido >= lista.size()) {
		escolhido = int(lista.size()) - 1;
	}
	if (escolhido < 0 && !lista.isEmpty()) {
		escolhido = 0;
	}
	if (int(todas.size()) != lista.size()) {
		for (BWLinhaDeVideo *linha : todas) {
			linhas->removeWidget(linha);
			linha->hide();
			linha->deleteLater();
		}
		todas.clear();
		for (int i = 0; i < lista.size(); i++) {
			BWLinhaDeVideo *linha = new BWLinhaDeVideo(i, miolo);
			linhas->insertWidget(i + 1, linha);
			linha->show();
			connect(linha, &BWLinhaDeVideo::Tocada, this, &BWVideosTela::Escolher);
			/* dois cliques TOCAM aquele vídeo (dono, 28/12 16h33): com a lista no ar, na hora; fora do ar, ele fica pronto para
			 * o corte. Conferir continua no botão Tocar da conferência. */
			connect(linha, &BWLinhaDeVideo::DoisToques, this, [this](int qual) {
				BWVideos *m = BWVideos::Motor();
				if (!m || qual < 0 || qual >= int(m->Lista().size())) {
					return;
				}
				const QString nome = QFileInfo(m->Lista().value(qual)).completeBaseName();
				const bool noAr = m->NoAr();
				m->Escolher(qual, noAr, noAr);
				Dizer(noAr ? T("%1 está tocando no ar.").arg(nome) : T("%1 está pronto. Corte para Vídeos para pôr no ar.").arg(nome));
			});
			const auto destino = [this](int y) {
				int d = 0;
				while (d < int(todas.size()) && y > todas[size_t(d)]->geometry().center().y()) {
					d++;
				}
				return d; /* entra antes da linha d */
			};
			connect(linha, &BWLinhaDeVideo::Arrastando, this, [this, destino](int, int y) {
				const int d = destino(y);
				const int em = d < int(todas.size()) ? todas[size_t(d)]->y() - 6
								     : todas.back()->geometry().bottom() + 3;
				ondeSolta->setGeometry(0, std::max(0, em), miolo->width() - 4, 4);
				ondeSolta->show();
				ondeSolta->raise();
				rolagem->ensureVisible(0, y, 0, 60);
			});
			connect(
				linha, &BWLinhaDeVideo::Solta, this,
				[this, destino](int de, int y) {
					ondeSolta->hide();
					int d = destino(y);
					d = d > de ? d - 1 : d;
					BWVideos *motor = BWVideos::Motor();
					if (motor && d != de) {
						escolhido = d;
						motor->MoverPara(de, d);
					}
				},
				Qt::QueuedConnection);
			todas.push_back(linha);
		}
	}
	vazia->setVisible(lista.isEmpty());
	for (int i = 0; i < lista.size(); i++) {
		todas[size_t(i)]->Definir(lista.at(i), TextoDaRegra(i), m->Existe(i));
	}
	AcertarRegras();
	const QString arquivo = escolhido >= 0 ? lista.at(escolhido) : QString();
	if (arquivo != conferindo) {
		AbrirConferencia();
	}
	Atualizar();
}

void BWVideosTela::Escolher(int indice)
{
	if (escolhido == indice) {
		return;
	}
	escolhido = indice;
	if (indice >= 0 && indice < int(todas.size())) {
		rolagem->ensureWidgetVisible(todas[size_t(indice)], 0, 8);
	}
	AcertarRegras();
	AbrirConferencia();
	Atualizar();
}

void BWVideosTela::AcertarRegras()
{
	BWVideos *m = BWVideos::Motor();
	if (!m) {
		return;
	}
	const bool temLista = !m->Lista().isEmpty();
	if (escolhido < 0) {
		regraSoDele = false;
	}
	todos->setChecked(!regraSoDele);
	soEste->setChecked(regraSoDele);
	soEste->setEnabled(escolhido >= 0);
	const QString nome = escolhido >= 0 ? QFileInfo(m->Lista().value(escolhido)).completeBaseName() : QString();
	const QString texto =
		nome.isEmpty() ? T("Só este")
			       : T("Só este: %1").arg(soEste->fontMetrics().elidedText(nome, Qt::ElideRight, 220));
	if (soEste->text() != texto) {
		soEste->setText(texto);
	}
	for (int g = 0; g < 3; g++) {
		const int valor = m->Regra(regraSoDele ? escolhido : -1, BWVideos::Qual(g));
		for (QAbstractButton *b : grupos[g]->buttons()) {
			b->setEnabled(temLista);
			b->setChecked(grupos[g]->id(b) == valor);
		}
	}
	const int noFim = m->Repetir() ? 2 : (m->FimPreto() ? 1 : 0);
	for (int i = 0; i < int(fim.size()); i++) {
		fim[size_t(i)]->setEnabled(temLista && !regraSoDele);
		fim[size_t(i)]->setChecked(i == noFim);
	}
}

void BWVideosTela::Atualizar()
{
	BWVideos *m = BWVideos::Motor();
	if (!m) {
		return;
	}
	const QStringList lista = m->Lista();
	const int atual = m->Atual();
	const bool noAr = m->NoAr() && !lista.isEmpty();
	const int marcado = m->Proximo_();
	const enum obs_media_state situacao = m->Estado();
	const auto nomeDe = [&](int i) {
		return i >= 0 && i < lista.size() ? QFileInfo(lista.at(i)).completeBaseName() : QString();
	};

	Trocar(doAr, "noAr", noAr);
	Trocar(selo, "noAr", noAr);
	Escrever(selo, noAr ? T("NO AR") : T("FORA DO AR"));
	Escrever(nomeDoAr, lista.isEmpty() ? T("Nenhum vídeo na lista")
					   : (noAr ? nomeDe(atual) : T("Pronto: %1").arg(nomeDe(atual))));
	QString segue;
	if (noAr) {
		const int acabar = m->Regra(atual, BWVideos::AoAcabar_);
		const int seguinte = marcado >= 0 ? marcado
						  : (atual + 1 < lista.size() ? atual + 1 : (m->Repetir() ? 0 : -1));
		if (m->Esperando()) {
			segue = T("Parado no primeiro quadro, esperando o seu toque");
		} else if (acabar == BWVideos::IrParaOProximo && seguinte >= 0) {
			segue = T("Depois: %1").arg(nomeDe(seguinte)); /* a regra dele já está na linha da lista */
		} else if (acabar == BWVideos::IrParaOProximo) {
			segue = m->FimPreto() ? T("É o último: depois, tela preta")
					      : T("É o último: segura o último quadro");
		} else {
			segue = T("Depois: %1").arg(T(kAcabar[acabar]).toLower());
		}
	} else if (!lista.isEmpty()) {
		segue = T("Entra ao cortar para Vídeos");
	}
	Escrever(depois, segue);
	const int64_t total = m->DuracaoMs();
	const int64_t resta = total - m->TempoMs();
	const bool contando = noAr && total > 0 &&
			      (situacao == OBS_MEDIA_STATE_PLAYING || situacao == OBS_MEDIA_STATE_PAUSED);
	Escrever(falta, contando ? Relogio(resta + 500) : QString());
	falta->setAccessibleName(contando ? T("Faltam %1").arg(falta->text()) : QString());
	const QString cor = contando && resta <= 10000 ? "color: #FF8A8F;" : QString();
	if (falta->styleSheet() != cor) {
		falta->setStyleSheet(cor);
	}
	const QString palavra = situacao == OBS_MEDIA_STATE_PLAYING ? T("Pausar") : T("Tocar");
	if (tocarNoAr->text() != palavra) {
		tocarNoAr->setText(palavra);
	}
	tocarNoAr->setAccessibleName(situacao == OBS_MEDIA_STATE_PLAYING ? T("Pausar o vídeo no ar")
									 : T("Tocar o vídeo no ar"));
	Trocar(tocarNoAr, "espera", m->Esperando());
	tocarNoAr->setVisible(noAr);
	proximo->setEnabled(lista.size() > 1);

	for (int i = 0; i < int(todas.size()) && i < lista.size(); i++) {
		todas[size_t(i)]->Marcar(i == escolhido, noAr && i == atual, noAr ? i == marcado : false);
	}
	pronto->setEnabled(escolhido >= 0 && escolhido != (marcado >= 0 ? marcado : atual));
	subir->setEnabled(escolhido > 0);
	descer->setEnabled(escolhido >= 0 && escolhido + 1 < lista.size());
	tirar->setEnabled(escolhido >= 0);

	/* conferência */
	const enum obs_media_state dela = particular ? obs_source_media_get_state(particular) : OBS_MEDIA_STATE_NONE;
	const int64_t dur = particular ? obs_source_media_get_duration(particular) : 0;
	const int64_t vai =
		particular ? std::clamp<int64_t>(obs_source_media_get_time(particular), 0, std::max<int64_t>(0, dur))
			   : 0;
	if (tocandoConferencia && dela == OBS_MEDIA_STATE_ENDED) {
		tocandoConferencia = false;
		MandarSom();
	}
	const QString doBotao = tocandoConferencia ? T("Pausar") : T("Tocar");
	if (tocar->text() != doBotao) {
		tocar->setText(doBotao);
	}
	tocar->setAccessibleName(tocandoConferencia ? T("Pausar a conferência") : T("Tocar a conferência"));
	tocar->setEnabled(particular != nullptr);
	trilho->setEnabled(dur > 0);
	Escrever(tempo, QString("%1 / %2").arg(Relogio(vai), Relogio(dur)));
	if (!mexendoNoTrilho) {
		const QSignalBlocker presos(trilho);
		trilho->setValue(dur > 0 ? int(vai * 1000 / dur) : 0);
	}
}

/* ----- conferência: cópia particular do vídeo, fora do evento ----- */

void BWVideosTela::AbrirConferencia()
{
	FecharConferencia();
	BWVideos *m = BWVideos::Motor();
	if (!m || escolhido < 0 || escolhido >= m->Lista().size()) {
		return;
	}
	conferindo = m->Lista().at(escolhido);
	if (!m->Existe(escolhido)) {
		return;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "is_local_file", true);
	obs_data_set_string(ajustes, "local_file", conferindo.toUtf8().constData());
	obs_data_set_bool(ajustes, "looping", false);
	obs_data_set_bool(ajustes, "restart_on_activate", false);
	obs_data_set_bool(ajustes, "clear_on_media_end", false);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	OBSSourceAutoRelease nova = obs_source_create_private("ffmpeg_source", "bw-conferencia", ajustes);
	if (!nova) {
		return;
	}
	/* nem as chaves de mistura nem o monitor do programa: o som dela só existe para a escuta */
	obs_source_set_audio_mixers(nova, 0);
	obs_source_set_monitoring_type(nova, OBS_MONITORING_TYPE_NONE);
	particular = nova.Get();
	quadro->DefinirFonteDona(particular);
	MandarSom();
	const quint64 vez = ++vezDaConferencia;
	/* abre tocando (é o jeito de ela ter imagem): para no primeiro quadro, ainda muda */
	QTimer::singleShot(260, this, [this, vez]() {
		if (vez == vezDaConferencia && particular && !tocandoConferencia) {
			obs_source_media_play_pause(particular, true);
			QTimer::singleShot(80, this, [this, vez]() {
				if (vez == vezDaConferencia && particular && !tocandoConferencia) {
					obs_source_media_set_time(particular, 0);
				}
			});
		}
	});
}

void BWVideosTela::FecharConferencia()
{
	vezDaConferencia++;
	tocandoConferencia = false;
	conferindo.clear();
	BWSaidas::DefinirEscuta(nullptr, -1, 0.0f);
	if (quadro) {
		quadro->DefinirFonteDona(nullptr);
	}
	particular = nullptr;
}

void BWVideosTela::TocarConferencia()
{
	if (!particular) {
		return;
	}
	const enum obs_media_state situacao = obs_source_media_get_state(particular);
	if (tocandoConferencia) {
		tocandoConferencia = false;
		MandarSom();
		obs_source_media_play_pause(particular, true);
	} else {
		tocandoConferencia = true;
		MandarSom();
		if (situacao == OBS_MEDIA_STATE_PAUSED || situacao == OBS_MEDIA_STATE_PLAYING) {
			obs_source_media_play_pause(particular, false);
		} else {
			obs_source_media_restart(particular);
		}
	}
	Atualizar();
}

void BWVideosTela::MandarSom()
{
	BWSaidas::DefinirEscuta(particular, tocandoConferencia ? escutaEm : -1, float(volume->value()) / 100.0f);
}

void BWVideosTela::PedirEscuta(int onde)
{
	tempoDoPedido->stop();
	if (onde == BWRotas::Sala && escutaEm != onde && pedindoEm != onde) {
		pedindoEm = onde;
		tempoDoPedido->start();
		AcertarEscuta();
		Dizer(T("O OUT PA SOM é a caixa de som do público. Toque de novo em 5 segundos para ouvir a conferência lá."));
		return;
	}
	pedindoEm = -1;
	escutaEm = onde;
	MandarSom();
	AcertarEscuta();
	Dizer(onde < 0 ? T("Conferência muda.") : T("Conferência tocando em %1.").arg(T(BWRotas::Nome(onde))));
	blog(LOG_INFO, "[BW videos] escuta da conferencia: %d", onde);
}

void BWVideosTela::AcertarEscuta()
{
	BWSaidas *motor = BWSaidas::Motor();
	const std::vector<BWSaidas::Aparelho> aparelhos = BWSaidas::Aparelhos();
	bool algum = false;
	for (QPushButton *b : saidas) {
		const int onde = b->property("onde").toInt();
		if (onde >= 0) {
			const std::string id = motor ? motor->AparelhoDa(onde) : std::string();
			QString nome;
			for (const auto &a : aparelhos) {
				if (a.id == id) {
					nome = QString::fromStdString(a.nome);
				}
			}
			algum = algum || !id.empty();
			b->setEnabled(!id.empty());
			const bool pergunta = pedindoEm == onde;
			b->setText(pergunta ? T("Tocar no PA?") : T(BWRotas::Nome(onde)));
			b->setToolTip(id.empty() ? T("Sem aparelho escolhido em Rotas de áudio") : nome);
			b->setAccessibleName(pergunta ? T("Confirmar: ouvir a conferência no OUT PA SOM")
						      : T("Ouvir a conferência em %1").arg(T(BWRotas::Nome(onde))));
			if (b->objectName() != (pergunta ? "vdPergunta" : "vdSaida")) {
				b->setObjectName(pergunta ? "vdPergunta" : "vdSaida");
				b->style()->unpolish(b);
				b->style()->polish(b);
			}
		} else {
			b->setAccessibleName(T("Conferência muda"));
		}
		b->setChecked(onde == escutaEm && pedindoEm != onde);
	}
	semAparelho->setVisible(!algum);
}

/* ----- arquivos ----- */

void BWVideosTela::Por(const QStringList &arquivos)
{
	QStringList bons;
	int fora = 0;
	for (const QString &arquivo : arquivos) {
		if (BWMidia::TipoDoArquivo(arquivo) == BWMidia::Video) {
			bons << arquivo;
		} else {
			fora++;
		}
	}
	BWVideos *m = BWVideos::Motor();
	if (m && !bons.isEmpty()) {
		const int antes = int(m->Lista().size());
		m->Adicionar(bons);
		escolhido = antes;
		Refazer();
		if (escolhido < int(todas.size())) {
			rolagem->ensureWidgetVisible(todas[size_t(escolhido)]);
		}
	}
	QString texto = bons.size() == 1 ? T("1 vídeo na lista.") : T("%1 vídeos na lista.").arg(bons.size());
	if (fora) {
		texto += " " + (fora == 1 ? T("1 arquivo ficou de fora: aqui só entram vídeos.")
					  : T("%1 arquivos ficaram de fora: aqui só entram vídeos.").arg(fora));
	}
	Dizer(texto);
}

/* sem travar o programa: a mesa continua funcionando por trás */
void BWVideosTela::EscolherArquivos()
{
	QFileDialog *janela = new QFileDialog(window(), T("Escolher vídeos"),
					      BWArquivos::UltimaPasta("midia", QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)));
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFiles);
	janela->setNameFilters({T("Vídeos (%1)").arg(T(kFilme)), T("Todos os arquivos (*)")});
	janela->setModal(false);
	connect(janela, &QFileDialog::filesSelected, this, [this](const QStringList &arquivos) {
		BWArquivos::Lembrar("midia", arquivos.value(0));
		Por(arquivos);
	});
	janela->show();
}

void BWVideosTela::dragEnterEvent(QDragEnterEvent *evento)
{
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile()) {
			evento->acceptProposedAction();
			return;
		}
	}
}

void BWVideosTela::dropEvent(QDropEvent *evento)
{
	QStringList arquivos;
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile()) {
			arquivos << url.toLocalFile();
		}
	}
	evento->acceptProposedAction();
	Por(arquivos);
}
