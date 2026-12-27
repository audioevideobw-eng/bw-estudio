/******************************************************************************
    BW Estúdio ao vivo: a janela solta das telas de trabalho (ver BWJanela.hpp).
******************************************************************************/
#include "BWJanela.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QCloseEvent>
#include <QKeyEvent>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

BWJanela::BWJanela(const QByteArray &chave_, const QString &titulo, QWidget *painel_, QWidget *dona)
	: QWidget(dona, Qt::Window | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
				Qt::WindowMaximizeButtonHint | Qt::WindowCloseButtonHint),
	  chave("Janela." + chave_),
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
	setMinimumSize(420, 260);
}

/* na primeira vez: embaixo da tela da mesa, para a PRÉVIA e o NO AR continuarem à vista */
void BWJanela::PrimeiroLugar()
{
	const QWidget *mesa = parentWidget() ? parentWidget()->window() : nullptr;
	QScreen *tela = mesa ? mesa->screen() : screen();
	const QRect livre = tela ? tela->availableGeometry() : QRect(0, 0, 1366, 728);
	const QSize pede = painel->minimumSizeHint().expandedTo(painel->sizeHint()).expandedTo(QSize(900, 480));
	const int l = std::min(std::max(pede.width() + 40, livre.width() * 7 / 10), livre.width() - 20);
	const int a = std::min(std::max(pede.height(), livre.height() * 6 / 10), livre.height() - 60);
	resize(l, a);
	move(livre.left() + (livre.width() - l) / 2, livre.bottom() - a - 12);
}

void BWJanela::Mostrar()
{
	if (!posta) {
		posta = true;
		config_t *config = obs_frontend_get_user_config();
		const char *guardado = config ? config_get_string(config, "BWEstudio", chave.constData()) : nullptr;
		/* restoreGeometry já traz para a tela que existe a janela de um monitor que foi desligado */
		if (!guardado || !*guardado || !restoreGeometry(QByteArray::fromBase64(guardado))) {
			PrimeiroLugar();
		}
	}
	if (isMinimized()) {
		showNormal();
	}
	show();
	raise();
	activateWindow();
}

void BWJanela::Esconder()
{
	if (isHidden()) {
		return;
	}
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
