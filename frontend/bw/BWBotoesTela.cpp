/******************************************************************************
    BW Estúdio ao vivo: a janela dos botões personalizados (ver BWBotoesTela.hpp).
******************************************************************************/
#include "BWBotoesTela.hpp"
#include "BWArquivos.hpp"
#include "BWBotoes.hpp"
#include "BWMidia.hpp"
#include "BWPecasDeSom.hpp"
#include "BWVideosTela.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}
const char *const kCores[] = {"#3A404D", "#B7791F", "#A08410", "#2F7D4F", "#0F766E", "#1D6FA5", "#6B46C1", "#B83263", "#C2410C", "#A61B2B"};
const char *const kFundos[] = {"Como está", "Tirar o preto", "Tirar o verde"};
const char *const kLugares[] = {"Tela inteira", "No centro", "Em cima, à esquerda", "Em cima, à direita", "Embaixo, à esquerda", "Embaixo, à direita"};

/* o arquivo escolhido tem fundo preto ou verde? Olha os quatro cantos do quadro da capa. */
int FundoProvavel(const QString &arquivo)
{
	const QString fim = QFileInfo(arquivo).suffix().toLower();
	if (BWMidia::TipoDoArquivo(arquivo) != BWMidia::Video || fim == "webm" || fim == "mov") {
		return BWPersonalizado::ComoEsta; /* webm e mov costumam vir com transparência própria */
	}
	const QImage capa = BWCapas::Motor()->Pedir(arquivo, BWMidia::Video).imagem;
	if (capa.isNull()) {
		return -1;
	}
	int pretos = 0, verdes = 0;
	for (int c = 0; c < 4; c++) {
		const QColor p = capa.pixelColor(c % 2 ? capa.width() - 4 : 3, c / 2 ? capa.height() - 4 : 3);
		pretos += p.red() < 28 && p.green() < 28 && p.blue() < 28;
		verdes += p.green() > 90 && p.green() > p.red() * 3 / 2 && p.green() > p.blue() * 3 / 2;
	}
	return verdes >= 3 ? BWPersonalizado::TirarVerde : (pretos >= 3 ? BWPersonalizado::TirarPreto : BWPersonalizado::ComoEsta);
}
} // namespace

/* ----- um botão da grade ----- */

BWTecla::BWTecla(int qual_, QWidget *pai) : QWidget(pai), qual(qual_)
{
	setMinimumSize(120, 84);
	setFixedHeight(92);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::TabFocus);
	setAcceptDrops(true);
}

void BWTecla::Definir(const BWPersonalizado &b, const QString &atalho_, bool falta_)
{
	vazio = b.Vazio();
	falta = falta_;
	nome = !b.nome.isEmpty() ? b.nome : (vazio ? T("Vazio") : T("Botão %1").arg(qual + 1));
	atalho = atalho_;
	cor = QColor(b.cor);
	oQue = b.som.isEmpty() ? (b.imagem.isEmpty() ? QString() : T("imagem")) : (b.imagem.isEmpty() ? T("som") : T("som e imagem"));
	setAccessibleName(T("Botão %1: %2%3%4").arg(qual + 1).arg(nome, oQue.isEmpty() ? QString() : "; " + oQue, atalho.isEmpty() ? QString() : "; " + T("atalho ") + atalho));
	setToolTip(falta ? T("O arquivo não está neste computador") : QString());
	update();
}

void BWTecla::Situacao(bool tocando_, double andamento_, bool escolhida_)
{
	if (tocando != tocando_ || escolhida != escolhida_ || std::abs(andamento - andamento_) > 0.004) {
		tocando = tocando_;
		andamento = andamento_;
		escolhida = escolhida_;
		update();
	}
}

void BWTecla::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
	QColor fundo = vazio ? QColor("#0B0E15") : cor;
	if (apertada || tocando) {
		fundo = fundo.lighter(125);
	}
	QPen borda(escolhida ? QColor("#3FD0E0") : (tocando ? QColor("#F5F1EA") : QColor("#4A5060")), escolhida || tocando ? 3 : 1);
	if (vazio && !escolhida) {
		borda.setStyle(Qt::DashLine);
	}
	if (hasFocus() && !escolhida) {
		borda.setColor(QColor("#3FD0E0"));
	}
	p.setPen(borda);
	p.setBrush(fundo);
	p.drawRoundedRect(r, 8, 8);
	const QRectF dentro = r.adjusted(10, 8, -10, -9);
	QFont f = font();
	f.setPixelSize(15);
	f.setBold(true);
	p.setFont(f);
	p.setPen(vazio ? QColor("#8A90A0") : QColor("#FFFFFF"));
	p.drawText(dentro.adjusted(0, 0, 0, -20), int(Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap), nome);
	f.setPixelSize(12);
	f.setBold(false);
	p.setFont(f);
	p.setPen(falta ? QColor("#FFD0D0") : QColor(255, 255, 255, vazio ? 120 : 215));
	const double larguraDoAtalho = atalho.isEmpty() ? 0 : QFontMetricsF(f).horizontalAdvance(atalho) + 14;
	p.drawText(dentro.adjusted(0, 0, -larguraDoAtalho, 0), int(Qt::AlignLeft | Qt::AlignBottom), falta ? T("não achei o arquivo") : oQue);
	if (!atalho.isEmpty()) {
		const QRectF caixinha(dentro.right() - larguraDoAtalho, dentro.bottom() - 18, larguraDoAtalho, 18);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 120));
		p.drawRoundedRect(caixinha, 4, 4);
		p.setPen(QColor("#FFFFFF"));
		p.drawText(caixinha, Qt::AlignCenter, atalho);
	}
	if (tocando && andamento >= 0) {
		p.setPen(Qt::NoPen);
		p.setBrush(QColor("#F5F1EA"));
		p.drawRoundedRect(QRectF(r.left() + 5, r.bottom() - 6, (r.width() - 10) * andamento, 3), 1.5, 1.5);
	}
}

void BWTecla::mousePressEvent(QMouseEvent *evento)
{
	if (evento->button() != Qt::LeftButton) {
		return;
	}
	apertada = true;
	arrastando = false;
	pegouEm = evento->position().toPoint();
	update();
	if (!podeArrastar) {
		emit Tocada(qual); /* no toque, e não ao soltar: risada tem hora certa */
	}
}

void BWTecla::mouseMoveEvent(QMouseEvent *evento)
{
	if (apertada && podeArrastar && (evento->position().toPoint() - pegouEm).manhattanLength() > 14) {
		arrastando = true;
		setCursor(Qt::ClosedHandCursor);
	}
}

void BWTecla::mouseReleaseEvent(QMouseEvent *evento)
{
	if (evento->button() != Qt::LeftButton) {
		return;
	}
	const bool eraArraste = arrastando;
	apertada = arrastando = false;
	setCursor(Qt::PointingHandCursor);
	update();
	if (podeArrastar) {
		if (eraArraste) {
			emit Solta(qual, mapToParent(evento->position().toPoint()));
		} else {
			emit Tocada(qual);
		}
	}
}

void BWTecla::keyPressEvent(QKeyEvent *evento)
{
	if (!evento->isAutoRepeat() && (evento->key() == Qt::Key_Space || evento->key() == Qt::Key_Return || evento->key() == Qt::Key_Enter)) {
		emit Tocada(qual);
		return;
	}
	QWidget::keyPressEvent(evento);
}

void BWTecla::dragEnterEvent(QDragEnterEvent *evento)
{
	if (evento->mimeData()->hasUrls()) {
		evento->acceptProposedAction();
	}
}

void BWTecla::dropEvent(QDropEvent *evento)
{
	QStringList arquivos;
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile()) {
			arquivos << url.toLocalFile();
		}
	}
	evento->acceptProposedAction();
	emit Arquivos(qual, arquivos);
}

/* ----- a tecla do atalho ----- */

BWPegaTecla::BWPegaTecla(QWidget *pai) : QWidget(pai)
{
	QHBoxLayout *linha = new QHBoxLayout(this);
	linha->setContentsMargins(0, 0, 0, 0);
	linha->setSpacing(6);
	botao = new QPushButton(this);
	botao->setObjectName("vdOpcao");
	botao->setCheckable(true);
	botao->setAccessibleName(T("Atalho do botão"));
	botao->installEventFilter(this);
	apagar = new QPushButton(T("Sem atalho"), this);
	apagar->setObjectName("vdOpcao");
	linha->addWidget(botao, 1);
	linha->addWidget(apagar);
	connect(botao, &QPushButton::clicked, this, [this]() { Esperar(!esperando); });
	connect(apagar, &QPushButton::clicked, this, [this]() {
		Esperar(false);
		emit Pegou({0, OBS_KEY_NONE});
	});
}

void BWPegaTecla::Mostrar(const QString &atalho)
{
	atual = atalho;
	Esperar(false);
}

void BWPegaTecla::Esperar(bool sim)
{
	esperando = sim;
	botao->setChecked(sim);
	botao->setText(sim ? T("Aperte a tecla agora…") : (atual.isEmpty() ? T("Escolher tecla") : atual));
	apagar->setEnabled(!atual.isEmpty());
	if (sim) {
		botao->setFocus();
	}
}

bool BWPegaTecla::eventFilter(QObject *alvo, QEvent *evento)
{
	if (alvo != botao || !esperando) {
		return QWidget::eventFilter(alvo, evento);
	}
	if (evento->type() == QEvent::FocusOut) {
		Esperar(false);
		return false;
	}
	if (evento->type() == QEvent::ShortcutOverride) {
		evento->accept();
		return true;
	}
	if (evento->type() == QEvent::KeyRelease) {
		return true;
	}
	if (evento->type() != QEvent::KeyPress) {
		return QWidget::eventFilter(alvo, evento);
	}
	QKeyEvent *t = static_cast<QKeyEvent *>(evento);
	switch (t->key()) {
	case Qt::Key_Shift:
	case Qt::Key_Control:
	case Qt::Key_Alt:
	case Qt::Key_AltGr:
	case Qt::Key_Meta:
		return true; /* falta a tecla de verdade */
	case Qt::Key_Escape:
		Esperar(false);
		return true;
	default:
		break;
	}
	obs_key_combination_t teclas = {0, obs_key_from_virtual_key(int(t->nativeVirtualKey()))};
	if (teclas.key == OBS_KEY_NONE) {
		return true;
	}
	if (t->modifiers() & Qt::ShiftModifier) {
		teclas.modifiers |= INTERACT_SHIFT_KEY;
	}
	if (t->modifiers() & Qt::ControlModifier) {
		teclas.modifiers |= INTERACT_CONTROL_KEY;
	}
	if (t->modifiers() & Qt::AltModifier) {
		teclas.modifiers |= INTERACT_ALT_KEY;
	}
	Esperar(false);
	emit Pegou(teclas);
	return true;
}

/* ----- a janela ----- */

BWBotoesTela::BWBotoesTela(QWidget *pai) : QWidget(pai)
{
	setObjectName("bwBotoesTela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWFolhaDaLista("bwBotoesTela") +
		      "#bwBotoesTela QPushButton#vdSaiEm:checked { background: #FFB547; border-color: #FFB547; color: #06080D; }"
		      "#bwBotoesTela QLineEdit, #bwBotoesTela QComboBox, #bwBotoesTela QSpinBox { height: 32px; min-height: 32px; max-height: 32px; margin: 0;"
		      " border: 1px solid #4A5060; border-radius: 6px; background: #06080D; color: #F5F1EA; padding: 0 8px; font-size: 13px; }"
		      "#bwBotoesTela QComboBox QAbstractItemView { background: #11141B; color: #F5F1EA; selection-background-color: #FFB547;"
		      " selection-color: #06080D; }"
		      "#bwBotoesTela QCheckBox { font-size: 13px; spacing: 8px; }");
	BWBotoes *m = BWBotoes::Motor();
	const auto botao = [this](const char *texto, const char *classe) {
		QPushButton *b = new QPushButton(T(texto), this);
		b->setObjectName(classe);
		b->setCursor(Qt::PointingHandCursor);
		b->setFocusPolicy(Qt::TabFocus);
		return b;
	};
	const auto rotulo = [this](const char *texto, const char *classe) {
		QLabel *l = new QLabel(T(texto), this);
		l->setObjectName(classe);
		return l;
	};

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(20, 14, 20, 14);
	coluna->setSpacing(12);
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(8);
	topo->addWidget(rotulo("Botões", "vdTitulo"));
	topo->addStretch(1);
	pararTudo = botao("Parar tudo", "vdOpcao");
	mais = botao("Mais um botão", "vdOpcao");
	personalizar = botao("Personalizar", "vdEscopo");
	personalizar->setCheckable(true);
	for (QPushButton *b : {pararTudo, mais, personalizar}) {
		topo->addWidget(b);
	}
	coluna->addLayout(topo);
	connect(pararTudo, &QPushButton::clicked, m, &BWBotoes::PararTudo);
	connect(personalizar, &QPushButton::clicked, this, &BWBotoesTela::Personalizar);
	connect(mais, &QPushButton::clicked, this, [this, m]() {
		if (m->Acrescentar()) {
			Escolher(m->Total() - 1);
			rolagem->ensureWidgetVisible(teclas.back());
		} else {
			Dizer(T("O limite é de %1 botões.").arg(BWBotoes::MAXIMO));
		}
	});

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(16);
	coluna->addLayout(corpo, 1);
	rolagem = new QScrollArea(this);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	miolo = new QWidget(rolagem);
	miolo->setObjectName("vdMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 4, 0);
	grade->setSpacing(8);
	rolagem->setWidget(miolo);
	corpo->addWidget(rolagem, 1);

	/* ----- o que o botão escolhido faz ----- */
	QScrollArea *rolagemDoLado = new QScrollArea(this);
	lado = rolagemDoLado;
	rolagemDoLado->setFrameShape(QFrame::NoFrame);
	rolagemDoLado->setWidgetResizable(true);
	rolagemDoLado->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagemDoLado->setFixedWidth(440);
	QWidget *noLado = new QWidget(rolagemDoLado);
	noLado->setObjectName("vdMiolo");
	QVBoxLayout *ficha = new QVBoxLayout(noLado);
	ficha->setContentsMargins(0, 0, 6, 0);
	ficha->setSpacing(10);
	rolagemDoLado->setWidget(noLado);
	corpo->addWidget(lado);

	QWidget *caixa = new QWidget(noLado);
	caixa->setObjectName("vdCaixa");
	caixa->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *campos = new QVBoxLayout(caixa);
	campos->setContentsMargins(14, 12, 14, 12);
	campos->setSpacing(8);
	ficha->addWidget(caixa);
	const auto linha = [&](const char *texto, std::initializer_list<QWidget *> pecas) {
		QWidget *w = new QWidget(caixa);
		QHBoxLayout *h = new QHBoxLayout(w);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(6);
		QLabel *l = rotulo(texto, "vdApoio");
		l->setFixedWidth(78);
		h->addWidget(l);
		bool primeira = true;
		for (QWidget *p : pecas) {
			h->addWidget(p, primeira ? 1 : 0);
			primeira = false;
		}
		campos->addWidget(w);
		return w;
	};
	titulo = rotulo("", "vdSecao");
	campos->addWidget(titulo);
	nome = new QLineEdit(this);
	nome->setMaxLength(40);
	nome->setAccessibleName(T("Nome do botão"));
	linha("Nome", {nome});
	QWidget *paleta = new QWidget(this);
	QHBoxLayout *naPaleta = new QHBoxLayout(paleta);
	naPaleta->setContentsMargins(0, 0, 0, 0);
	naPaleta->setSpacing(5);
	for (const char *c : kCores) {
		QPushButton *b = new QPushButton(paleta);
		b->setCheckable(true);
		b->setAccessibleName(T("Cor %1").arg(int(cores.size()) + 1));
		b->setProperty("cor", QString(c));
		b->setStyleSheet(QString("QPushButton { background: %1; border: 2px solid %1; border-radius: 6px; padding: 0; min-width: 24px; max-width: 24px;"
					 " height: 24px; min-height: 24px; max-height: 24px; } QPushButton:checked { background: %1; border-color: #F5F1EA; }")
					 .arg(c));
		connect(b, &QPushButton::clicked, this, [this, c]() { Guardar([c](BWPersonalizado &x) { x.cor = c; }); });
		naPaleta->addWidget(b);
		cores.push_back(b);
	}
	naPaleta->addStretch(1);
	linha("Cor", {paleta});
	atalho = new BWPegaTecla(this);
	linha("Atalho", {atalho});
	const auto escolha = [this](const char *acessivel) {
		QComboBox *c = new QComboBox(this);
		c->setAccessibleName(T(acessivel));
		c->setMinimumContentsLength(10);
		c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		return c;
	};
	som = escolha("Som do botão");
	imagem = escolha("Imagem do botão");
	QPushButton *abrirSom = botao("Abrir…", "vdOpcao"), *abrirImagem = botao("Abrir…", "vdOpcao");
	abrirSom->setAccessibleName(T("Escolher o som no computador"));
	abrirImagem->setAccessibleName(T("Escolher a imagem ou o vídeo no computador"));
	linha("Som", {som, abrirSom});
	volume = new QSlider(Qt::Horizontal, this);
	volume->setRange(0, 100);
	volume->setAccessibleName(T("Volume deste botão"));
	linha("Volume", {volume});
	linha("Imagem", {imagem, abrirImagem});
	fundo = escolha("Fundo da imagem");
	for (const char *f : kFundos) {
		fundo->addItem(T(f));
	}
	lugar = escolha("Onde a imagem aparece");
	for (const char *l : kLugares) {
		lugar->addItem(T(l));
	}
	linhaDaImagem = linha("Fundo", {fundo});
	QWidget *linhaDoLugar = linha("Onde", {lugar});
	tamanho = new QSlider(Qt::Horizontal, this);
	tamanho->setRange(5, 100);
	tamanho->setAccessibleName(T("Tamanho da imagem"));
	linhaDoTamanho = linha("Tamanho", {tamanho});
	segundos = new QSpinBox(this);
	segundos->setRange(1, 600);
	segundos->setSuffix(T(" s na tela"));
	segundos->setAccessibleName(T("Segundos na tela"));
	linhaDosSegundos = linha("Fica", {segundos});
	repetir = new QCheckBox(T("Repetir até eu tocar de novo"), this);
	recomecar = new QCheckBox(T("Tocar de novo recomeça, em vez de parar"), this);
	campos->addWidget(repetir);
	campos->addWidget(recomecar);
	QPushButton *esvaziar = botao("Esvaziar este botão", "vdOpcao");
	campos->addWidget(esvaziar, 0, Qt::AlignLeft);

	connect(nome, &QLineEdit::textEdited, this, [this](const QString &t) { Guardar([t](BWPersonalizado &x) { x.nome = t.trimmed(); }); });
	connect(atalho, &BWPegaTecla::Pegou, this, [this, m](obs_key_combination_t t) {
		const int de = m->DefinirAtalho(escolhido, t);
		if (de >= 0) {
			Dizer(T("Essa tecla já é do botão %1. Escolha outra.").arg(de + 1));
		} else if (t.key == OBS_KEY_NONE) {
			Dizer(T("Botão sem atalho."));
		} else {
			Dizer(T("Atalho guardado. Ele vale mesmo com outro programa na frente."));
		}
		MostrarBotao();
	});
	const auto doCombo = [this](QComboBox *c, bool eSom) {
		connect(c, &QComboBox::activated, this, [this, c, eSom]() {
			const QString qual = c->currentData().toString();
			Guardar([=](BWPersonalizado &x) {
				(eSom ? x.som : x.imagem) = qual;
				if (!eSom) {
					x.fundo = BWPersonalizado::ComoEsta;
				}
				if (x.nome.isEmpty() && !qual.isEmpty()) {
					x.nome = c->currentText();
				}
			});
		});
	};
	doCombo(som, true);
	doCombo(imagem, false);
	connect(abrirSom, &QPushButton::clicked, this, [this]() { EscolherArquivo(true); });
	connect(abrirImagem, &QPushButton::clicked, this, [this]() { EscolherArquivo(false); });
	connect(volume, &QSlider::valueChanged, this, [this](int v) { Guardar([v](BWPersonalizado &x) { x.volume = v; }); });
	connect(tamanho, &QSlider::valueChanged, this, [this](int v) { Guardar([v](BWPersonalizado &x) { x.tamanho = v; }); });
	connect(segundos, &QSpinBox::valueChanged, this, [this](int v) { Guardar([v](BWPersonalizado &x) { x.segundos = v; }); });
	connect(fundo, &QComboBox::activated, this, [this](int v) { Guardar([v](BWPersonalizado &x) { x.fundo = v; }); });
	connect(lugar, &QComboBox::activated, this, [this](int v) { Guardar([v](BWPersonalizado &x) { x.lugar = v; }); });
	connect(repetir, &QCheckBox::clicked, this, [this](bool v) { Guardar([v](BWPersonalizado &x) { x.repetir = v; }); });
	connect(recomecar, &QCheckBox::clicked, this, [this](bool v) { Guardar([v](BWPersonalizado &x) { x.recomecar = v; }); });
	connect(esvaziar, &QPushButton::clicked, this, [this, m]() {
		m->DefinirAtalho(escolhido, {0, OBS_KEY_NONE});
		m->Mudar(escolhido, BWPersonalizado());
		MostrarBotao();
	});
	conferir = new BWConferir(true, noLado);
	connect(conferir, &BWConferir::Recado, this, &BWBotoesTela::Dizer);
	ficha->addWidget(conferir);
	saiEm = new BWSaiEm([m]() { return m->Fonte(); }, noLado);
	ficha->addWidget(saiEm);
	ficha->addStretch(1);
	linhaDoLugar->setProperty("daImagem", true);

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
	relogio->setInterval(60);
	connect(relogio, &QTimer::timeout, this, &BWBotoesTela::Atualizar);
	connect(m, &BWBotoes::Mudou, this, [this]() {
		if (isVisible()) {
			Refazer();
		}
	});
	connect(m, &BWBotoes::Aviso, this, &BWBotoesTela::Dizer);
	lado->hide();
	mais->hide();
	hide();
}

void BWBotoesTela::Abrir()
{
	BWBotoes::Motor()->Preparar();
	show();
	raise();
	Dizer(T("Toque para tocar; toque de novo para parar. Em Personalizar você muda o som, a imagem e o atalho."));
	conferir->AcertarSaidas();
	Refazer();
	MostrarBotao();
	relogio->start();
}

void BWBotoesTela::Fechar()
{
	relogio->stop();
	conferir->Fechar();
	hide();
}

void BWBotoesTela::Dizer(const QString &texto)
{
	recado->setText(texto);
}

void BWBotoesTela::Personalizar(bool sim)
{
	editando = sim;
	personalizar->setChecked(sim);
	lado->setVisible(sim);
	mais->setVisible(sim);
	if (!sim) {
		conferir->Fechar();
	}
	updateGeometry();
	emit MudouTamanho();
	Dizer(sim ? T("Toque num botão para mudar o que ele faz. Arraste um sobre o outro para trocar de lugar.")
		  : T("Toque para tocar; toque de novo para parar."));
	Refazer();
	MostrarBotao();
}

void BWBotoesTela::Refazer()
{
	BWBotoes *m = BWBotoes::Motor();
	while (int(teclas.size()) < m->Total()) {
		BWTecla *t = new BWTecla(int(teclas.size()), miolo);
		connect(t, &BWTecla::Tocada, this, [this, m](int qual) {
			if (editando || m->Ler(qual).Vazio()) {
				if (!editando) {
					Personalizar(true);
				}
				Escolher(qual);
				return;
			}
			m->Tocar(qual);
			if (m->Tocando(qual) && !m->Ler(qual).som.isEmpty() && saiEm->SoGravaETransmite()) {
				Dizer(T("O som não sai em nenhuma caixa daqui. Para o público ouvir, ligue OUT PA SOM em Personalizar, Sai em."));
			}
		});
		connect(t, &BWTecla::Solta, this, [this, m](int de, const QPoint &onde) {
			for (int i = 0; i < int(teclas.size()); i++) {
				if (i != de && teclas[size_t(i)]->geometry().contains(onde)) {
					escolhido = i;
					m->Trocar(de, i);
					MostrarBotao();
					return;
				}
			}
		}, Qt::QueuedConnection);
		connect(t, &BWTecla::Arquivos, this, [this](int qual, const QStringList &arquivos) {
			if (!editando) {
				Personalizar(true);
			}
			Escolher(qual);
			for (const QString &a : arquivos) {
				PorArquivo(qual, a);
			}
		});
		teclas.push_back(t);
		colunas = 0;
	}
	for (int i = 0; i < int(teclas.size()); i++) {
		const BWPersonalizado &b = m->Ler(i);
		const bool falta = (!b.som.isEmpty() && BWBotoes::Arquivo(b.som).isEmpty()) || (!b.imagem.isEmpty() && BWBotoes::Arquivo(b.imagem).isEmpty());
		teclas[size_t(i)]->Definir(b, m->Atalho(i), falta);
		teclas[size_t(i)]->podeArrastar = editando;
	}
	Arrumar();
	saiEm->Acertar();
	Atualizar();
}

void BWBotoesTela::Arrumar()
{
	const int cabem = std::clamp(rolagem->viewport()->width() / 158, 2, 8);
	if (cabem == colunas) {
		return;
	}
	for (BWTecla *t : teclas) {
		grade->removeWidget(t);
	}
	for (int c = 0; c < 8; c++) {
		grade->setColumnStretch(c, c < cabem ? 1 : 0);
	}
	for (int r = 0; r < 17; r++) {
		grade->setRowStretch(r, 0);
	}
	colunas = cabem;
	for (int i = 0; i < int(teclas.size()); i++) {
		grade->addWidget(teclas[size_t(i)], i / cabem, i % cabem);
		teclas[size_t(i)]->show();
	}
	grade->setRowStretch(int(teclas.size() - 1) / cabem + 1, 1);
}

void BWBotoesTela::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	QTimer::singleShot(0, this, [this]() { Arrumar(); });
}

void BWBotoesTela::Atualizar()
{
	BWBotoes *m = BWBotoes::Motor();
	bool algum = false;
	for (int i = 0; i < int(teclas.size()) && i < m->Total(); i++) {
		const bool toca = m->Tocando(i);
		algum = algum || toca;
		teclas[size_t(i)]->Situacao(toca, toca ? m->Andamento(i) : -1, editando && i == escolhido);
	}
	pararTudo->setEnabled(algum);
}

void BWBotoesTela::Escolher(int qual)
{
	escolhido = qual;
	MostrarBotao();
	Atualizar();
}

void BWBotoesTela::Guardar(std::function<void(BWPersonalizado &)> mudar)
{
	if (acertando) {
		return;
	}
	BWPersonalizado b = BWBotoes::Motor()->Ler(escolhido);
	mudar(b);
	BWBotoes::Motor()->Mudar(escolhido, b);
	MostrarBotao();
}

void BWBotoesTela::MostrarBotao()
{
	BWBotoes *m = BWBotoes::Motor();
	escolhido = std::clamp(escolhido, 0, m->Total() - 1);
	const BWPersonalizado b = m->Ler(escolhido);
	acertando = true;
	titulo->setText(T("Botão %1").arg(escolhido + 1));
	if (nome->text().trimmed() != b.nome) {
		nome->setText(b.nome);
	}
	for (QPushButton *c : cores) {
		c->setChecked(c->property("cor").toString() == b.cor);
	}
	atalho->Mostrar(m->Atalho(escolhido));
	for (bool eSom : {true, false}) {
		QComboBox *c = eSom ? som : imagem;
		const QString agora = eSom ? b.som : b.imagem;
		c->clear();
		c->addItem(eSom ? T("Sem som") : T("Sem imagem"), QString());
		for (const auto &p : BWBotoes::Prontos(eSom)) {
			c->addItem(p.first, p.second);
		}
		if (c->findData(agora) < 0) {
			c->addItem(BWBotoes::NomeDoArquivo(agora), agora);
		}
		c->setCurrentIndex(c->findData(agora));
		c->setToolTip(agora.startsWith("bw:") ? QString() : agora);
	}
	volume->setValue(b.volume);
	fundo->setCurrentIndex(b.fundo);
	lugar->setCurrentIndex(b.lugar);
	tamanho->setValue(b.tamanho);
	segundos->setValue(b.segundos);
	repetir->setChecked(b.repetir);
	recomecar->setChecked(b.recomecar);
	const bool temImagem = !b.imagem.isEmpty();
	const QString arquivo = BWBotoes::Arquivo(b.imagem);
	linhaDaImagem->setVisible(temImagem);
	lugar->parentWidget()->setVisible(temImagem);
	linhaDoTamanho->setVisible(temImagem && b.lugar != BWPersonalizado::TelaInteira);
	linhaDosSegundos->setVisible(temImagem && !b.repetir && BWMidia::TipoDoArquivo(arquivo) == BWMidia::Imagem);
	acertando = false;

	const QString retrato = QString("%1|%2|%3").arg(b.som, b.imagem).arg(b.fundo);
	if (retrato != conferindo) {
		conferindo = retrato;
		/* confere a imagem quando há uma; senão, o som */
		conferir->Por(b.Vazio() ? T("Botão vazio") : BWBotoes::NomeDoArquivo(temImagem ? b.imagem : b.som),
			      b.Vazio() ? std::function<OBSSource()>() : [b, temImagem]() {
				      const QString som = BWBotoes::Arquivo(b.som);
				      return temImagem ? BWBotoes::Abrir(b, false) : (som.isEmpty() ? OBSSource() : BWVozes::Tocadora(som, false, false));
			      }, temImagem);
	}
}

void BWBotoesTela::PorArquivo(int qual, const QString &arquivo)
{
	const BWMidia::Tipo tipo = BWMidia::TipoDoArquivo(arquivo);
	if (tipo == BWMidia::Nenhum) {
		Dizer(T("Aqui entram sons, vídeos e imagens."));
		return;
	}
	BWPersonalizado b = BWBotoes::Motor()->Ler(qual);
	if (tipo == BWMidia::Audio) {
		b.som = arquivo;
	} else {
		b.imagem = arquivo;
		const int provavel = FundoProvavel(arquivo);
		b.fundo = std::max(0, provavel);
		if (provavel < 0) {
			/* o quadro da capa ainda está sendo tirado: decide quando ele chegar */
			QObject *vez = new QObject(this);
			connect(BWCapas::Motor(), &BWCapas::Pronta, vez, [this, vez, qual, arquivo](const QString &caminho) {
				if (caminho != arquivo) {
					return;
				}
				vez->deleteLater();
				BWPersonalizado agora = BWBotoes::Motor()->Ler(qual);
				const int f = FundoProvavel(arquivo);
				if (agora.imagem == arquivo && f > 0) {
					agora.fundo = f;
					BWBotoes::Motor()->Mudar(qual, agora);
					MostrarBotao();
					Dizer(f == BWPersonalizado::TirarPreto ? T("Este vídeo tem fundo preto: já deixei em Tirar o preto.")
								       : T("Este vídeo tem fundo verde: já deixei em Tirar o verde."));
				}
			});
		}
	}
	if (b.nome.isEmpty()) {
		b.nome = QFileInfo(arquivo).completeBaseName().left(40);
	}
	BWBotoes::Motor()->Mudar(qual, b);
	MostrarBotao();
	Dizer(T("%1 entrou no botão %2.").arg(QFileInfo(arquivo).fileName()).arg(qual + 1));
}

/* sem travar o programa: a mesa continua funcionando por trás */
void BWBotoesTela::EscolherArquivo(bool eSom)
{
	const char *chave = eSom ? "botoes-som" : "botoes-imagem";
	QFileDialog *janela = new QFileDialog(window(), eSom ? T("Escolher o som") : T("Escolher a imagem ou o vídeo"),
					      BWArquivos::UltimaPasta(chave, QStandardPaths::writableLocation(eSom ? QStandardPaths::MusicLocation : QStandardPaths::MoviesLocation)));
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFile);
	janela->setNameFilters({eSom ? T("Sons (*.mp3 *.wav *.m4a *.aac *.ogg *.flac *.wma *.opus *.aif *.aiff)")
				     : T("Vídeos e imagens (*.webm *.mov *.mp4 *.mkv *.avi *.m4v *.png *.jpg *.jpeg *.gif *.webp *.bmp)"),
				T("Todos os arquivos (*)")});
	janela->setModal(false);
	const int qual = escolhido;
	connect(janela, &QFileDialog::fileSelected, this, [this, chave, qual](const QString &arquivo) {
		BWArquivos::Lembrar(chave, arquivo);
		PorArquivo(qual, arquivo);
	});
	janela->show();
}
