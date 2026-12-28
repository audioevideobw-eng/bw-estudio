/******************************************************************************
    BW Estúdio ao vivo: a janela solta das telas de trabalho (ver BWJanela.hpp).
******************************************************************************/
#include "BWJanela.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QCloseEvent>
#include <QKeyEvent>
#include <QScreen>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
class Punho : public QSplitterHandle {
public:
	using QSplitterHandle::QSplitterHandle;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(width() / 2 - 1, 0, 2, height(), QColor(0x2A, 0x2F, 0x3A));
		p.fillRect(width() / 2 - 2, height() / 2 - 30, 4, 60, underMouse() ? QColor(0xFF, 0xB5, 0x47) : QColor(0x8A, 0x90, 0xA0));
	}
	void enterEvent(QEnterEvent *) override { update(); }
	void leaveEvent(QEvent *) override { update(); }
};
class Divisor : public QSplitter {
public:
	using QSplitter::QSplitter;

protected:
	QSplitterHandle *createHandle() override { return new Punho(orientation(), this); }
};
} // namespace

std::pair<QPushButton *, QPushButton *> BWBotoesDosLados(const QString &esquerda, const QString &direita, QHBoxLayout *topo, QWidget *dono,
							 std::function<void(bool, bool)> aoMudar)
{
	const auto botao = [&](const QString &nome) {
		QPushButton *b = new QPushButton(nome, dono);
		b->setCheckable(true);
		b->setChecked(true);
		b->setFocusPolicy(Qt::NoFocus);
		b->setFixedHeight(36);
		b->setToolTip(QString::fromUtf8("Mostra ou esconde esta parte, para a janela caber num canto"));
		b->setAccessibleName(QString::fromUtf8("Mostrar: ") + nome);
		b->setStyleSheet("QPushButton { background: transparent; color: #8A90A0; border: 1px solid #2A2F3A; border-radius: 6px; "
				 "padding: 0 10px; font-size: 13px; }"
				 "QPushButton:checked { background: #1B1F29; color: #F2F3F6; border-color: #8A90A0; }");
		topo->addWidget(b);
		return b;
	};
	QPushButton *um = botao(esquerda), *outro = botao(direita);
	const auto ligar = [dono, aoMudar](QPushButton *este, QPushButton *aquele, bool daEsquerda) {
		QObject::connect(este, &QPushButton::clicked, dono, [este, aquele, daEsquerda, aoMudar](bool sim) {
			if (!sim && !aquele->isChecked()) {
				aquele->setChecked(true);
			}
			aoMudar(daEsquerda ? este->isChecked() : aquele->isChecked(), daEsquerda ? aquele->isChecked() : este->isChecked());
		});
	};
	ligar(um, outro, true);
	ligar(outro, um, false);
	return {um, outro};
}

QSplitter *BWDivisorDeLados(QWidget *esquerda, QWidget *direita, QWidget *dono)
{
	QSplitter *divisor = new Divisor(Qt::Horizontal, dono);
	divisor->setHandleWidth(16);
	divisor->setChildrenCollapsible(false);
	divisor->addWidget(esquerda);
	divisor->addWidget(direita);
	divisor->handle(1)->setToolTip(QString::fromUtf8("Arraste para mudar a largura dos lados"));
	divisor->handle(1)->setAccessibleName(QString::fromUtf8("Divisória entre os dois lados"));
	return divisor;
}

BWJanela::BWJanela(const QByteArray &chave_, const QString &titulo, QWidget *painel_, QWidget *dona)
	: QWidget(dona, Qt::Window | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
				Qt::WindowMaximizeButtonHint | Qt::WindowCloseButtonHint),
	  chave("Janela2." + chave_),
	  painel(painel_)
{
	setObjectName("bwJanela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet("#bwJanela, #bwJanela > QScrollArea, #bwJanela > QScrollArea > QWidget > QWidget#bwFundoDaJanela "
		      "{ background: #06080D; border: none; }"
		      "#bwJanela QScrollBar:vertical { background: #11141B; width: 10px; margin: 0; }"
		      "#bwJanela QScrollBar:horizontal { background: #11141B; height: 10px; margin: 0; }"
		      "#bwJanela QScrollBar::handle { background: #4A5060; border-radius: 5px; min-height: 28px; min-width: 28px; }"
		      "#bwJanela QScrollBar::add-line, #bwJanela QScrollBar::sub-line { width: 0; height: 0; }"
		      "#bwJanela QScrollBar::add-page, #bwJanela QScrollBar::sub-page { background: transparent; }");
	setWindowTitle(titulo);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	/* menor que o painel, a janela rola em vez de travar o tamanho */
	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setFocusPolicy(Qt::NoFocus);
	rolagem->setWidget(painel);
	coluna->addWidget(rolagem);
	setMinimumSize(320, 260);
}

/* na primeira vez: embaixo da tela da mesa, para a PRÉVIA e o NO AR continuarem à vista */
void BWJanela::PrimeiroLugar()
{
	const QWidget *mesa = parentWidget() ? parentWidget()->window() : nullptr;
	QScreen *tela = mesa ? mesa->screen() : screen();
	const QRect livre = tela ? tela->availableGeometry() : QRect(0, 0, 1366, 728);
	/* as letras do estilo só valem depois de "polir": medir antes dava uma janela estreita, com botão cortado na direita */
	ensurePolished();
	for (QWidget *w : painel->findChildren<QWidget *>()) {
		w->ensurePolished();
	}
	const QSize minimo = painel->minimumSizeHint(), pede = minimo.expandedTo(painel->sizeHint());
	/* o que o painel pede, sem tomar a tela: até 8 décimos dela, ou mais se o mínimo do painel precisar */
	const int l = std::min(std::max(std::clamp(pede.width() + 20, 900, std::max(900, livre.width() * 9 / 10)), minimo.width() + 14),
			       livre.width() - 20);
	const int a = std::min(std::clamp(pede.height(), 480, std::max(480, livre.height() * 8 / 10)), livre.height() - 60);
	resize(l, a);
	move(livre.left() + (livre.width() - l) / 2, livre.bottom() - a - Barra() - 8);
}

/* altura da barra de título do sistema: o lugar da janela conta a barra, o tamanho não conta */
int BWJanela::Barra() const
{
	const int real = frameGeometry().height() - height();
	return real > 0 ? real : style()->pixelMetric(QStyle::PM_TitleBarHeight) + 8;
}

/* aberta pela primeira vez, a janela cresce se alguma parte ainda ficou de fora, sem sair da tela */
void BWJanela::Caber()
{
	if (!aberta || isMaximized() || !screen()) {
		return;
	}
	const QRect livre = screen()->availableGeometry();
	/* o que vale é o que a tela mostra: painel mais largo que a vista = botão cortado na direita */
	QWidget *vista = painel->parentWidget();
	const int falta = vista ? std::max(0, painel->width() - vista->width()) : 0;
	const int l = std::min(std::max(width() + falta, painel->minimumSizeHint().width() + 14), livre.width() - 20);
	const int topo = std::max(livre.top(), std::min(y(), livre.bottom() - height() - Barra() - 8));
	if (l != width()) {
		resize(l, height());
	}
	const int x0 = std::clamp(x(), livre.left(), std::max(livre.left(), livre.right() - l));
	if (x0 != x() || topo != y()) {
		move(x0, topo);
	}
}

void BWJanela::Ajustar()
{
	if (!aberta || isMaximized() || !screen()) {
		return;
	}
	const QRect livre = screen()->availableGeometry();
	const QSize precisa = painel->minimumSizeHint() + QSize(14, 0);
	setMinimumWidth(std::max(320, std::min(precisa.width(), livre.width() - 20)));
	QSize fica = size();
	if (precisa.width() > width() || precisa.height() > height()) {
		antes = size();
		fica = fica.expandedTo(precisa);
	} else if (antes.isValid()) {
		fica = antes;
		antes = QSize();
	}
	fica = fica.boundedTo(QSize(livre.width() - 20, livre.height() - 60));
	resize(fica);
	move(std::clamp(x(), livre.left(), std::max(livre.left(), livre.right() - fica.width())),
	     std::clamp(y(), livre.top(), std::max(livre.top(), livre.bottom() - fica.height() - Barra() - 8)));
}

void BWJanela::Mostrar()
{
	/* nunca mais estreita que o conteúdo: estreitada pelo dono, a Ajustar imagem ficou sem o "Aplicar no ar" (28/12) */
	if (screen()) {
		painel->ensurePolished();
		setMinimumWidth(std::max(320, std::min(painel->minimumSizeHint().width() + 14, screen()->availableGeometry().width() - 20)));
	}
	if (!posta) {
		posta = true;
		config_t *config = obs_frontend_get_user_config();
		const char *guardado = config ? config_get_string(config, "BWEstudio", chave.constData()) : nullptr;
		/* restoreGeometry já traz para a tela que existe a janela de um monitor que foi desligado */
		if (!guardado || !*guardado || !restoreGeometry(QByteArray::fromBase64(guardado))) {
			PrimeiroLugar();
			for (int ms : {0, 200, 900, 1600}) {
				QTimer::singleShot(ms, this, &BWJanela::Caber);
			}
		}
	}
	aberta = true;
	if (isMinimized()) {
		showNormal();
	}
	show();
	raise();
	activateWindow();
}

void BWJanela::Esconder()
{
	if (!aberta) {
		hide();
		return;
	}
	aberta = false;
	if (config_t *config = obs_frontend_get_user_config()) {
		config_set_string(config, "BWEstudio", chave.constData(), saveGeometry().toBase64().constData());
		config_save_safe(config, "tmp", nullptr);
	}
	hide();
}

void BWJanela::closeEvent(QCloseEvent *evento)
{
	/* quem fecha é a mesa: a tela pode ter de soltar câmera e som, ou estar no meio de uma cópia */
	evento->ignore();
	if (aoFechar) {
		aoFechar();
	} else {
		Esconder(); /* sem dono que cuide, o X fecha assim mesmo */
	}
}

bool BWJanela::event(QEvent *evento)
{
	if (evento->type() == QEvent::ShortcutOverride && aoTeclar && aoTeclar(static_cast<QKeyEvent *>(evento), false)) {
		evento->accept();
		return true;
	}
	return QWidget::event(evento);
}

void BWJanela::keyPressEvent(QKeyEvent *evento)
{
	if (!aoTeclar || !aoTeclar(evento, true)) {
		QWidget::keyPressEvent(evento);
	}
}
