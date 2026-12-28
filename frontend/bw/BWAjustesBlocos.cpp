/******************************************************************************
    BW Estúdio ao vivo: o painel Ajustes da mesa (ver BWAjustesBlocos.hpp).
******************************************************************************/
#include "BWAjustesBlocos.hpp"

#include <util/base.h>

#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

namespace {
const char *const kNomes[BWAjustesBlocos::TotalDeBlocos] = {"Imagem", "Criar listas", "Botões", "Rotas de áudio", "Rotas de vídeo", "Evento"};
const char *const kFrases[BWAjustesBlocos::TotalDeBlocos] = {"O que aparece e como", "O que toca em sequência", "Efeitos num toque ou numa tecla", "Que som vai para cada saída", "Que imagem vai para cada saída",
							     "Guardar, levar e controlar"};
} // namespace

BWAjustesBlocos::BWAjustesBlocos(QWidget *mesa) : QFrame(mesa, Qt::Popup | Qt::FramelessWindowHint)
{
	setObjectName("bwAjustesBlocos");
	setAttribute(Qt::WA_StyledBackground, true);
	setWindowTitle(QString::fromUtf8("Ajustes"));
	setAccessibleName(QString::fromUtf8("Painel Ajustes"));
	setStyleSheet("#bwAjustesBlocos { background: #0B0E15; border: 1px solid #4A5060; }"
		      "#bwAjustesBlocos #bwBloco { background: #11141B; border: 1px solid #2A2F3A; border-radius: 8px; }"
		      "#bwAjustesBlocos #bwBlocoNome { color: #F5F1EA; font-size: 14px; font-weight: 700; }"
		      "#bwAjustesBlocos #bwBlocoFrase { color: #9AA3B2; font-size: 12px; }"
		      "#bwAjustesBlocos QPushButton { margin: 0; padding: 0 10px; min-height: 34px; max-height: 34px; border: 1px solid #4A5060; border-radius: 6px;"
		      " background: #06080D; color: #F5F1EA; font-size: 13px; font-weight: 600; }"
		      "#bwAjustesBlocos QPushButton:hover { border-color: #FFB547; }"
		      "#bwAjustesBlocos QPushButton[principal=\"true\"] { border-color: #FFB547; color: #FFB547; }");
	/* seis blocos em duas fileiras de três: cabe em qualquer tela */
	QGridLayout *linha = new QGridLayout(this);
	linha->setContentsMargins(12, 12, 12, 12);
	linha->setSpacing(10);
	for (int b = 0; b < TotalDeBlocos; b++) {
		QFrame *bloco = new QFrame(this);
		bloco->setObjectName("bwBloco");
		bloco->setAccessibleName(QString::fromUtf8("Bloco: ") + QString::fromUtf8(kNomes[b]));
		QVBoxLayout *coluna = new QVBoxLayout(bloco);
		coluna->setContentsMargins(12, 10, 12, 12);
		coluna->setSpacing(3);
		QLabel *nome = new QLabel(QString::fromUtf8(kNomes[b]), bloco);
		nome->setObjectName("bwBlocoNome");
		QLabel *frase = new QLabel(QString::fromUtf8(kFrases[b]), bloco);
		frase->setObjectName("bwBlocoFrase");
		coluna->addWidget(nome);
		coluna->addWidget(frase);
		coluna->addSpacing(6);
		grades[b] = new QGridLayout();
		grades[b]->setSpacing(6);
		coluna->addLayout(grades[b]);
		coluna->addStretch(1);
		linha->addWidget(bloco, b / 3, b % 3);
		linha->setColumnStretch(b % 3, 1);
	}
	hide();
}

void BWAjustesBlocos::Por(Bloco bloco, QPushButton *botao, bool principal)
{
	botao->setParent(grades[bloco]->parentWidget());
	botao->setProperty("principal", principal);
	botao->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	/* o bloco Imagem tem o dobro de botões: duas colunas */
	const int colunas = bloco == Imagem ? 2 : 1;
	grades[bloco]->addWidget(botao, quantos[bloco] / colunas, quantos[bloco] % colunas);
	quantos[bloco]++;
	botao->show();
	connect(botao, &QPushButton::clicked, this, [this]() { hide(); });
}

void BWAjustesBlocos::hideEvent(QHideEvent *evento)
{
	fechouEm = QDateTime::currentMSecsSinceEpoch();
	QFrame::hideEvent(evento);
}

void BWAjustesBlocos::AbrirEm(QWidget *botao)
{
	/* tocar em Ajustes com o painel aberto: o próprio toque já o fechou, e ele não deve abrir de novo */
	if (QDateTime::currentMSecsSinceEpoch() - fechouEm < 250) {
		return;
	}
	ensurePolished();
	adjustSize();
	QPoint lugar = botao->mapToGlobal(QPoint(0, botao->height() + 6));
	if (QScreen *tela = botao->screen()) {
		const QRect util = tela->availableGeometry();
		lugar.setX(std::clamp(lugar.x(), util.left() + 4, std::max(util.left() + 4, util.right() - width() - 4)));
		lugar.setY(std::clamp(lugar.y(), util.top() + 4, std::max(util.top() + 4, util.bottom() - height() - 4)));
	}
	move(lugar);
	show();
	blog(LOG_INFO, "[BW mesa] painel Ajustes aberto (%d x %d)", width(), height());
}

