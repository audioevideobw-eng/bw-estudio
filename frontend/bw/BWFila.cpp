/******************************************************************************
    BW Estúdio ao vivo: a linha de cima da mesa (ver BWFila.hpp).
******************************************************************************/
#include "BWFila.hpp"

#include <util/base.h>

#include <QFrame>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

#include <algorithm>

namespace {
const int kAltura = 40;
const int kEntre = 8;
const int kAviso = 260; /* o que o aviso rápido precisa para caber em duas linhas */

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

int LarguraDe(QWidget *peca)
{
	peca->ensurePolished();
	return std::max(peca->sizeHint().width(), peca->minimumWidth());
}

/* o tema do Windows dá a todo botão uma altura máxima menor que a nossa: o arrumador centrava por ela, e o botão descia e
 * saía cortado embaixo. A folha do próprio botão vence a do tema. */
void AcertarAltura(QWidget *peca)
{
	if (QPushButton *botao = qobject_cast<QPushButton *>(peca)) {
		botao->setStyleSheet(botao->styleSheet() + " QPushButton { margin: 0; height: 36px; min-height: 36px; max-height: 36px; }");
	}
}
} // namespace

BWFila::BWFila(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwFila");
	setFixedHeight(kAltura);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	linha = new QHBoxLayout(this);
	linha->setContentsMargins(0, 0, 0, 0);
	linha->setSpacing(kEntre);
	esquerda = new QHBoxLayout();
	meio = new QHBoxLayout();
	direita = new QHBoxLayout();
	for (QHBoxLayout *parte : {esquerda, meio, direita}) {
		parte->setSpacing(kEntre);
	}
	meio->setSpacing(14);
	linha->addLayout(esquerda);
	linha->addLayout(meio, 1);
	linha->addLayout(direita);
	meio->addStretch(1);

	pergunta = new QFrame(this);
	pergunta->setObjectName("bwFilaPergunta");
	pergunta->setAttribute(Qt::WA_StyledBackground, true);
	pergunta->setStyleSheet(
		"#bwFilaPergunta { background: #1A0D10; border: 1px solid #C4262E; border-radius: 6px; }"
		"#bwFilaPergunta QLabel { color: #FFFFFF; font-size: 16px; font-weight: 700; border: none; }"
		"#bwFilaPergunta QPushButton { font-size: 14px; font-weight: 700; padding: 4px 18px; min-height: 20px; margin: 0; }");
	QHBoxLayout *linha = new QHBoxLayout(pergunta);
	linha->setContentsMargins(14, 2, 4, 2);
	linha->setSpacing(10);
	textoDaPergunta = new QLabel(pergunta);
	textoDaPergunta->setObjectName("bwPerguntaTexto");
	botaoSim = new QPushButton(pergunta);
	botaoSim->setObjectName("bwSim");
	botaoNao = new QPushButton(T("Agora não"), pergunta);
	botaoNao->setObjectName("bwNao");
	/* os botões logo depois da frase, e não na outra ponta da tela */
	linha->addWidget(textoDaPergunta);
	linha->addSpacing(8);
	linha->addWidget(botaoSim);
	linha->addWidget(botaoNao);
	linha->addStretch(1);
	pergunta->hide();

	tempo = new QTimer(this);
	tempo->setSingleShot(true);
	tempo->setInterval(8000);
	connect(tempo, &QTimer::timeout, this, &BWFila::FecharPergunta);
	connect(botaoNao, &QPushButton::clicked, this, &BWFila::FecharPergunta);
	connect(botaoSim, &QPushButton::clicked, this, [this]() {
		const std::function<void()> fazer = acao;
		FecharPergunta();
		if (fazer) {
			fazer();
		}
	});
}

void BWFila::PorNome(QWidget *doPrograma, QWidget *doEvento)
{
	programa = doPrograma;
	evento = doEvento;
	esquerda->addWidget(programa);
	esquerda->addWidget(evento);
}

void BWFila::PorNaEsquerda(QWidget *peca)
{
	daEsquerda.push_back(peca);
	AcertarAltura(peca);
	esquerda->addWidget(peca);
}

void BWFila::PorNoMeio(QWidget *peca)
{
	doMeio.push_back(peca);
	meio->addWidget(peca);
}

void BWFila::PorNaDireita(QWidget *peca)
{
	daDireita.push_back(peca);
	AcertarAltura(peca);
	direita->addWidget(peca);
}

void BWFila::PorAviso(QWidget *novo)
{
	aviso = novo;
	meio->insertWidget(0, aviso, 1000);
	aviso->hide();
}

void BWFila::MostrarAviso(bool mostrar)
{
	comAviso = mostrar;
	Arrumar();
}

/* o que cabe: os botões sempre; depois o aviso ou os estados; o nome do programa; o nome do evento */
void BWFila::Arrumar()
{
	if (arrumando || !linha) {
		return;
	}
	arrumando = true;
	int sobra = width();
	for (const auto *grupo : {&daEsquerda, &daDireita}) {
		for (QWidget *peca : *grupo) {
			if (!peca->isHidden()) {
				sobra -= LarguraDe(peca) + kEntre;
			}
		}
	}
	if (aviso) {
		aviso->setVisible(comAviso);
	}
	if (comAviso) {
		sobra -= kAviso;
	}
	/* os estados que o programa quer mostrar levam a marca "quer"; sem lugar, some o último da linha */
	for (QWidget *peca : doMeio) {
		const bool quer = !comAviso && !(peca->property("quer").isValid() && !peca->property("quer").toBool());
		const int pede = LarguraDe(peca) + 14;
		const bool cabe = quer && sobra >= pede;
		peca->setVisible(cabe);
		sobra -= cabe ? pede : 0;
	}
	for (QWidget *nome : {programa, evento}) {
		if (nome) {
			const int pede = LarguraDe(nome) + kEntre;
			const bool cabe = sobra >= pede;
			nome->setVisible(cabe);
			sobra -= cabe ? pede : 0;
		}
	}
	arrumando = false;
}

void BWFila::Perguntar(const QString &frase, const QString &sim, std::function<void()> novaAcao)
{
	acao = std::move(novaAcao);
	textoDaPergunta->setText(frase);
	botaoSim->setText(sim);
	pergunta->setAccessibleName(frase);
	pergunta->setGeometry(rect());
	pergunta->show();
	pergunta->raise();
	tempo->start();
}

void BWFila::FecharPergunta()
{
	acao = nullptr;
	tempo->stop();
	pergunta->hide();
}

bool BWFila::event(QEvent *e)
{
	/* o texto de uma peça mudou de tamanho (GRAVANDO 00:01:02, um estado novo) */
	if (e->type() == QEvent::LayoutRequest && !arrumando) {
		QMetaObject::invokeMethod(this, [this]() { Arrumar(); }, Qt::QueuedConnection);
	}
	return QWidget::event(e);
}

void BWFila::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	pergunta->setGeometry(rect());
	Arrumar();
}

void BWFila::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	Arrumar();
}

