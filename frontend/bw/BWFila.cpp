/******************************************************************************
    BW Estúdio ao vivo: a fila de botões da mesa (ver BWFila.hpp).
******************************************************************************/
#include "BWFila.hpp"

#include <util/base.h>

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QTimer>

#include <algorithm>

namespace {
const int kAltura = 38;
const int kAviso = 280;  /* o que o aviso rápido precisa para caber em duas linhas */
const int kEntre = 2;    /* entre dois botões do mesmo grupo */
const int kEntreGrupos = 12;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

const char *const kNomes[BWFila::TotalDeGrupos] = {"Som", "Imagem", "Mídia", "Saídas", "Controle"};

int LarguraDe(QPushButton *botao)
{
	botao->ensurePolished();
	return botao->sizeHint().width();
}

int LarguraDeTodos(const std::vector<QPushButton *> &botoes)
{
	int soma = 0;
	for (QPushButton *botao : botoes) {
		soma += LarguraDe(botao) + kEntre;
	}
	return soma;
}
} // namespace

BWFila::BWFila(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwFila");
	setFixedHeight(kAltura);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

	menuDosFormatos = NovoMenu(T("Formato"));
	for (int g = 0; g < TotalDeGrupos; g++) {
		menus[g] = NovoMenu(T(kNomes[g]));
	}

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

QPushButton *BWFila::NovoMenu(const QString &nome)
{
	QPushButton *botao = new QPushButton(nome, this);
	botao->setObjectName("bwPainelBotao");
	botao->setAccessibleName(T("Menu: %1").arg(nome));
	botao->setMenu(new QMenu(botao));
	botao->hide();
	return botao;
}

/* o menu é montado na hora de abrir: os nomes e o que está marcado são sempre os de agora */
void BWFila::EncherMenu(QPushButton *botao, const std::vector<QPushButton *> &botoes)
{
	QMenu *menu = botao->menu();
	connect(menu, &QMenu::aboutToShow, this, [menu, botoes]() {
		menu->clear();
		for (QPushButton *alvo : botoes) {
			QAction *item = menu->addAction(alvo->text());
			item->setToolTip(alvo->toolTip());
			item->setCheckable(alvo->isCheckable());
			item->setChecked(alvo->isChecked());
			item->setEnabled(alvo->isEnabled());
			QObject::connect(item, &QAction::triggered, alvo, [alvo]() { alvo->click(); });
		}
	});
}

void BWFila::PorFormatos(const std::vector<QPushButton *> &botoes)
{
	formatos = botoes;
	EncherMenu(menuDosFormatos, formatos);
	for (QPushButton *botao : formatos) {
		botao->setParent(this);
		connect(botao, &QPushButton::toggled, this, [this]() {
			if (aperto > 0) {
				Arrumar(); /* o menu mostra o nome do formato escolhido */
			}
		});
	}
}

void BWFila::Por(Grupo grupo, QPushButton *botao)
{
	botao->setParent(this);
	telas[grupo].push_back(botao);
	disconnect(menus[grupo]->menu(), &QMenu::aboutToShow, this, nullptr);
	EncherMenu(menus[grupo], telas[grupo]);
	if (isVisible()) {
		Arrumar();
	}
}

void BWFila::PorAviso(QWidget *novo)
{
	aviso = novo;
	aviso->setParent(this);
}

void BWFila::Arrumar()
{
	const int total = width();
	const int dosFormatos = LarguraDeTodos(formatos);
	int dasTelas = 0;
	for (int g = 0; g < TotalDeGrupos; g++) {
		if (!telas[g].empty()) {
			dasTelas += kEntreGrupos + LarguraDeTodos(telas[g]);
		}
	}
	for (QPushButton *botao : formatos) {
		if (botao->isChecked()) {
			menuDosFormatos->setText(botao->text());
		}
	}
	/* aperta aos poucos: primeiro os formatos viram um menu; depois um grupo por vez, começando pelo que menos se usa no
	 * meio do evento. Assim o que dá para deixar à mão continua a um toque. */
	const int doMenu = LarguraDe(menuDosFormatos) + kEntre;
	bool fechado[TotalDeGrupos] = {};
	int agora = 0, soma = dosFormatos + dasTelas + kAviso;
	if (soma > total) {
		agora = 1;
		soma += doMenu - dosFormatos;
	}
	for (int g : {int(Controle), int(Saidas), int(Midia), int(Som), int(Imagem)}) {
		if (soma <= total) {
			break;
		}
		if (telas[g].size() > 1) { /* grupo de uma tela só não vira menu: seria um toque a mais à toa */
			fechado[g] = true;
			agora++;
			soma += LarguraDe(menus[g]) + kEntre - LarguraDeTodos(telas[g]);
		}
	}
	if (agora != aperto) {
		aperto = agora;
		blog(LOG_INFO, "[BW mesa] fila de telas em %d pontos: %d menu(s)", total, agora);
	}

	int x = 0;
	const auto por = [&x, this](QPushButton *botao, bool mostra) {
		if (mostra) {
			const int larg = LarguraDe(botao);
			botao->setGeometry(x, 0, larg, height());
			x += larg + kEntre;
		}
		botao->setVisible(mostra);
	};
	for (QPushButton *botao : formatos) {
		por(botao, aperto == 0);
	}
	por(menuDosFormatos, aperto > 0 && !formatos.empty());
	for (int g = 0; g < TotalDeGrupos; g++) {
		if (telas[g].empty()) {
			continue;
		}
		x += kEntreGrupos;
		const bool noMenu = fechado[g];
		for (QPushButton *botao : telas[g]) {
			por(botao, !noMenu);
		}
		por(menus[g], noMenu);
	}
	if (aviso) {
		x += kEntreGrupos;
		aviso->setGeometry(x, 0, std::max(0, total - x), height());
	}
	pergunta->setGeometry(rect());
	if (pergunta->isVisible()) {
		pergunta->raise();
	}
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

void BWFila::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	Arrumar();
}

void BWFila::showEvent(QShowEvent *evento)
{
	QWidget::showEvent(evento);
	Arrumar();
}
