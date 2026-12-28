/******************************************************************************
    BW Estúdio ao vivo: tela Saídas de vídeo. Veja BWTelasTela.hpp.
******************************************************************************/
#include "BWTelasTela.hpp"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kEstilo = R"(
#bwTelasTela { background: #06080D; }
#bwTelasTela QLabel#tlTitulo { font-size: 24px; font-weight: 600; }
#bwTelasTela QLabel#tlApoio { color: #B4B8C2; font-size: 13px; }
#bwTelasTela QLabel#tlSecao { font-size: 14px; font-weight: 600; }
#bwTelasTela QLabel#tlNome { font-size: 16px; font-weight: 700; }
#bwTelasTela QLabel#tlEscolhida { font-size: 18px; font-weight: 600; }
#bwTelasTela QLabel#tlMostra { font-size: 14px; font-weight: 700; }
#bwTelasTela QLabel#tlMostra[estado="ar"] { color: #FF8A8F; }
#bwTelasTela QLabel#tlMostra[estado="fora"] { color: #B4B8C2; }
#bwTelasTela QLabel#tlMostra[estado="falta"] { color: #FFB547; }
#bwTelasTela QLabel#tlNota { border: 1px solid #262B36; border-radius: 6px; padding: 9px 12px; color: #B4B8C2; font-size: 13px; }
#bwTelasTela QLabel#tlRecado { background: #11141B; border-radius: 6px; padding: 12px 16px; font-size: 14px; font-weight: 500; }
#bwTelasTela #tlCartao { background: #11141B; border: 2px solid #11141B; border-radius: 6px; }
#bwTelasTela #tlCartao[escolhida="true"] { border-color: #FFB547; }
#bwTelasTela #tlCartao:focus { border-color: #3FD0E0; }
#bwTelasTela #tlLado { background: #11141B; border-radius: 6px; }
#bwTelasTela QScrollArea, #bwTelasTela #tlMiolo { background: transparent; border: none; }
#bwTelasTela QLineEdit {
	background: #06080D; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px; font-size: 14px;
	height: 34px; min-height: 34px; max-height: 34px;
}
#bwTelasTela QLineEdit:focus { border-color: #3FD0E0; }
#bwTelasTela QPushButton {
	margin: 0; background: transparent; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px;
	height: 36px; min-height: 36px; max-height: 36px; font-size: 13px; font-weight: 600;
}
#bwTelasTela QPushButton:checked { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwTelasTela QPushButton#tlConteudo:checked, #bwTelasTela QPushButton#tlForte { background: #FFB547; color: #06080D; border-color: #FFB547; }
#bwTelasTela QPushButton:disabled { color: #6A7080; border-color: #2A2F3A; }
#bwTelasTela QPushButton:focus { border-color: #3FD0E0; }
#bwTelasTela QPushButton#tlTopo, #bwTelasTela QPushButton#tlForte { height: 40px; min-height: 40px; max-height: 40px; }
#bwTelasTela QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
#bwTelasTela QScrollBar::handle:vertical { background: #3A404D; border-radius: 4px; min-height: 28px; }
#bwTelasTela QScrollBar::add-line:vertical, #bwTelasTela QScrollBar::sub-line:vertical { height: 0; }
)";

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

QPushButton *Botao(const QString &texto, const char *nome, QWidget *pai, bool marca = false)
{
	QPushButton *b = new QPushButton(texto, pai);
	b->setObjectName(nome);
	b->setCursor(Qt::PointingHandCursor);
	b->setFocusPolicy(Qt::TabFocus);
	b->setCheckable(marca);
	return b;
}

QLabel *Rotulo(const QString &texto, const char *nome, QWidget *pai)
{
	QLabel *l = new QLabel(texto, pai);
	l->setObjectName(nome);
	return l;
}

const char *const kGerais[] = {"Master", "Master sem GC", "Preview", "Tela preta"};
const char *const kModos[] = {"Inteira", "Preencher", "Janela"};
const char *const kDosModos[] = {"Mostra tudo, com faixa preta se a tela tiver outro formato.", "Enche a tela e corta as bordas que sobram.",
				 "Janela solta, para mover e esticar."};
} // namespace

/* ----- o cartão de uma tela ----- */

BWCartaoDeTela::BWCartaoDeTela(const QString &chave_, QWidget *parent) : QWidget(parent), chave(chave_)
{
	setObjectName("tlCartao");
	setAttribute(Qt::WA_StyledBackground, true);
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::PointingHandCursor);
	setMinimumSize(240, 200);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(12, 10, 12, 10);
	coluna->setSpacing(8);
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(8);
	QVBoxLayout *textos = new QVBoxLayout();
	textos->setSpacing(1);
	nome = Rotulo(QString(), "tlNome", this);
	onde = Rotulo(QString(), "tlApoio", this);
	for (QLabel *l : {nome, onde}) {
		l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		textos->addWidget(l);
	}
	topo->addLayout(textos, 1);
	liga = Botao(QString(), "tlLiga", this, true);
	liga->setFixedWidth(100);
	connect(liga, &QPushButton::clicked, this, [this](bool sim) { emit Ligar(chave, sim); });
	topo->addWidget(liga);
	coluna->addLayout(topo);
	imagem = new BWImagemDeSaida(this);
	imagem->setMinimumSize(160, 90);
	imagem->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	coluna->addWidget(imagem, 1);
	mostra = Rotulo(QString(), "tlMostra", this);
	mostra->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	coluna->addWidget(mostra);
}

void BWCartaoDeTela::Acertar(const BWTelas::Saida &s, bool escolhida)
{
	BWTelas *m = BWTelas::Motor();
	const QString titulo = s.nomeada && s.tela ? T("Tela %1: %2").arg(s.numero).arg(s.nome) : s.nome;
	const QString que = m->Mostra(s);
	Escrever(nome, titulo);
	Escrever(onde, s.onde);
	onde->setToolTip(s.onde);
	liga->setChecked(s.ligada);
	liga->setText(s.ligada ? T("Ligada") : T("Desligada"));
	liga->setEnabled(s.tela || s.ligada);
	liga->setAccessibleName(s.ligada ? T("Desligar %1").arg(titulo) : T("Ligar %1").arg(titulo));
	OBSSource fonte = m->FonteDa(s);
	imagem->Definir(s.tipo, fonte, s.modo, s.ligada && s.tela);
	const bool falta = s.ligada && (!s.tela || (s.tipo == BWImagemDeSaida::Fonte && !fonte));
	Escrever(mostra, !s.ligada ? T("Desligada. Vai mostrar: %1").arg(que) : !s.tela ? T("Sem sinal. Mostrava: %1").arg(que) : que);
	Trocar(mostra, "estado", falta ? "falta" : !s.ligada ? "fora" : s.tipo <= BWImagemDeSaida::MasterSemGC ? "ar" : "");
	Trocar(this, "escolhida", escolhida);
	setAccessibleName(T("Escolher %1; %2").arg(titulo, mostra->text()));
}

void BWCartaoDeTela::mousePressEvent(QMouseEvent *evento)
{
	if (evento->button() == Qt::LeftButton) {
		emit Tocado(chave);
	}
}

void BWCartaoDeTela::keyPressEvent(QKeyEvent *evento)
{
	if (evento->key() == Qt::Key_Return || evento->key() == Qt::Key_Enter || evento->key() == Qt::Key_Space) {
		emit Tocado(chave);
		return;
	}
	QWidget::keyPressEvent(evento);
}

/* ----- a tela ----- */

BWTelasTela::BWTelasTela(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwTelasTela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstilo);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(12);

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(12);
	topo->addWidget(Rotulo(T("Saídas de vídeo"), "tlTitulo", this));
	topo->addWidget(Rotulo(T("Cada saída mostra o que você escolher"), "tlApoio", this));
	topo->addStretch(1);
	QPushButton *numeros = Botao(T("Mostrar o número em cada tela"), "tlTopo", this);
	QPushButton *tudo = Botao(T("Tudo no PROGRAMA"), "tlForte", this);
	QPushButton *voltar = Botao(T("Voltar para a mesa"), "tlTopo", this);
	connect(numeros, &QPushButton::clicked, this, [this]() {
		BWTelas::Motor()->MostrarNumeros();
		Dizer(T("Cada tela mostra o número dela por 5 segundos."));
	});
	connect(tudo, &QPushButton::clicked, this, [this]() {
		BWTelas::Motor()->TudoNoMaster();
		Dizer(T("Todas as saídas no PROGRAMA (NO AR)."));
	});
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	for (QPushButton *b : {numeros, tudo, voltar}) {
		topo->addWidget(b);
	}
	coluna->addLayout(topo);

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(16);
	coluna->addLayout(corpo, 1);

	rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	miolo = new QWidget(rolagem);
	miolo->setObjectName("tlMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setSpacing(12);
	rolagem->setWidget(miolo);
	corpo->addWidget(rolagem, 1);
	vazia = Rotulo(T("Nenhuma outra tela ligada neste computador.\n\nLigue o cabo do telão, do palco ou do dock: a tela aparece aqui sozinha.\n"
			 "No Windows, a tela tem de estar em Estender, não em Duplicar."),
		       "tlApoio", this);
	vazia->setAlignment(Qt::AlignCenter);
	vazia->setWordWrap(true);
	corpo->addWidget(vazia, 1);

	/* ----- à direita: a tela escolhida ----- */
	lado = new QWidget(this);
	lado->setObjectName("tlLado");
	lado->setAttribute(Qt::WA_StyledBackground, true);
	lado->setFixedWidth(400);
	corpo->addWidget(lado);
	QVBoxLayout *l = new QVBoxLayout(lado);
	l->setContentsMargins(14, 12, 14, 12);
	l->setSpacing(7);
	QHBoxLayout *doNome = new QHBoxLayout();
	doNome->setSpacing(8);
	titulo = Rotulo(QString(), "tlEscolhida", lado);
	nome = new QLineEdit(lado);
	nome->setMaxLength(24);
	nome->setPlaceholderText(T("Nome: telão, palco, retorno"));
	nome->setAccessibleName(T("Nome da tela escolhida"));
	connect(nome, &QLineEdit::editingFinished, this, [this]() {
		const BWTelas::Saida *s = Escolhida();
		if (s && nome->text().simplified() != (s->nomeada ? s->nome : QString())) {
			BWTelas::Motor()->Renomear(escolhida, nome->text());
			Dizer(T("Nome guardado para esta tela, neste computador."));
		}
	});
	doNome->addWidget(titulo);
	doNome->addWidget(nome, 1);
	l->addLayout(doNome);

	l->addWidget(Rotulo(T("O que aparece"), "tlSecao", lado));
	QGridLayout *g = new QGridLayout();
	g->setSpacing(6);
	for (int i = 0; i < 4; i++) {
		gerais[i] = Botao(T(kGerais[i]), "tlConteudo", lado, true);
		gerais[i]->setAccessibleName(T("Mostrar: %1").arg(T(kGerais[i])));
		connect(gerais[i], &QPushButton::clicked, this, [this, i]() {
			BWTelas::Motor()->Escolher(escolhida, i);
			if (const BWTelas::Saida *s = Escolhida()) {
				Dizer(T("%1 agora mostra: %2. As outras saídas não mudaram.").arg(s->nome, T(kGerais[i])));
			}
			Acertar();
		});
		g->addWidget(gerais[i], i / 2, i % 2);
	}
	gerais[1]->setToolTip(T("O que está no ar, sem os números de overlay de 1 a 8 (nome, logo e artes)"));
	l->addLayout(g);
	QLabel *ou = Rotulo(T("Ou um input fixo, que não segue o corte:"), "tlApoio", lado);
	l->addWidget(ou);
	QScrollArea *rolaFontes = new QScrollArea(lado);
	rolaFontes->setWidgetResizable(true);
	rolaFontes->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolaFontes->setMinimumHeight(84);
	caixaDasFontes = new QWidget(rolaFontes);
	caixaDasFontes->setObjectName("tlMiolo");
	gradeDasFontes = new QGridLayout(caixaDasFontes);
	gradeDasFontes->setContentsMargins(0, 0, 4, 0);
	gradeDasFontes->setSpacing(6);
	rolaFontes->setWidget(caixaDasFontes);
	l->addWidget(rolaFontes, 1);

	const auto fila = [&](const char *tituloDela, QPushButton **botoes, std::initializer_list<const char *> nomes) {
		l->addWidget(Rotulo(T(tituloDela), "tlSecao", lado));
		QHBoxLayout *f = new QHBoxLayout();
		f->setSpacing(6);
		int i = 0;
		for (const char *n : nomes) {
			botoes[i] = Botao(T(n), "tlEscolha", lado, true);
			botoes[i]->setAccessibleName(T(tituloDela) + ": " + T(n));
			f->addWidget(botoes[i++]);
		}
		f->addStretch(1);
		l->addLayout(f);
	};
	fila("Como a tela é ocupada", modos, {kModos[0], kModos[1], kModos[2]});
	fila("Se o cabo soltar", voltas, {"Voltar sozinha", "Esperar meu toque"});
	for (int i = 0; i < 3; i++) {
		modos[i]->setToolTip(T(kDosModos[i]));
		connect(modos[i], &QPushButton::clicked, this, [this, i]() {
			BWTelas::Motor()->DefinirModo(escolhida, i);
			Dizer(T(kModos[i]) + ": " + T(kDosModos[i]));
			Acertar();
		});
	}
	for (int i = 0; i < 2; i++) {
		connect(voltas[i], &QPushButton::clicked, this, [this, i]() {
			BWTelas::Motor()->DefinirVolta(escolhida, i == 0);
			Dizer(i == 0 ? T("Cabo de volta, imagem de volta.") : T("Cabo de volta: a tela espera você tocar em Ligar."));
			Acertar();
		});
	}
	QLabel *nota = Rotulo(T("<b style=\"color:#7FE0B0\">Protegido:</b> a tela cheia nunca abre por cima da mesa. Se o cabo soltar, a imagem não pula para a sua tela."),
			      "tlNota", lado);
	nota->setWordWrap(true);
	l->addWidget(nota);

	recado = Rotulo(QString(), "tlRecado", this);
	recado->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	coluna->addWidget(recado);

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, &BWTelasTela::ListarFontes);
	if (BWTelas *m = BWTelas::Motor()) {
		connect(m, &BWTelas::Mudou, this, [this]() {
			if (isVisible()) {
				Refazer();
			}
		});
		connect(m, &BWTelas::Aviso, this, &BWTelasTela::Dizer);
	}
}

const BWTelas::Saida *BWTelasTela::Escolhida() const
{
	BWTelas *m = BWTelas::Motor();
	const int i = m ? m->Indice(escolhida) : -1;
	return i >= 0 ? &m->Saidas()[size_t(i)] : nullptr;
}

void BWTelasTela::Refazer()
{
	BWTelas *m = BWTelas::Motor();
	if (!m) {
		return;
	}
	QStringList chaves;
	for (const BWTelas::Saida &s : m->Saidas()) {
		if (!s.operador) {
			chaves << s.chave;
		}
	}
	if (!chaves.contains(escolhida)) {
		escolhida = chaves.isEmpty() ? QString() : chaves.first();
		nome->clear();
	}
	const QString novo = chaves.join('\n');
	if (novo != retrato || cartoes.size() != size_t(chaves.size())) {
		retrato = novo;
		for (BWCartaoDeTela *c : cartoes) {
			c->hide();
			c->deleteLater();
		}
		cartoes.clear();
		const int colunas = chaves.size() <= 1 ? 1 : chaves.size() <= 4 ? 2 : 3;
		for (int i = 0; i < 6; i++) {
			grade->setColumnStretch(i, i < colunas ? 1 : 0);
			grade->setRowStretch(i, i * colunas < chaves.size() ? 1 : 0);
		}
		int i = 0;
		for (const QString &chave : chaves) {
			BWCartaoDeTela *c = new BWCartaoDeTela(chave, miolo);
			connect(c, &BWCartaoDeTela::Tocado, this, [this](const QString &qual) {
				escolhida = qual;
				Acertar();
			});
			connect(c, &BWCartaoDeTela::Ligar, this, [this](const QString &qual, bool ligar) {
				escolhida = qual;
				QString erro;
				const bool foi = BWTelas::Motor()->Ligar(qual, ligar, erro);
				const BWTelas::Saida *s = Escolhida();
				Dizer(!foi ? erro : s ? (ligar ? T("%1 ligada: %2.").arg(s->nome, BWTelas::Motor()->Mostra(*s)) : T("%1 desligada.").arg(s->nome)) : QString());
				Acertar();
			});
			grade->addWidget(c, i / colunas, i % colunas);
			cartoes.push_back(c);
			i++;
		}
	}
	vazia->setVisible(chaves.isEmpty());
	rolagem->setVisible(!chaves.isEmpty());
	Acertar();
}

void BWTelasTela::Acertar()
{
	BWTelas *m = BWTelas::Motor();
	for (BWCartaoDeTela *c : cartoes) {
		const int i = m->Indice(c->chave);
		if (i >= 0) {
			c->Acertar(m->Saidas()[size_t(i)], c->chave == escolhida);
		}
	}
	const BWTelas::Saida *s = Escolhida();
	lado->setEnabled(s);
	Escrever(titulo, s ? T("Tela %1").arg(s->numero) : T("Nenhuma tela"));
	if (!nome->hasFocus()) {
		nome->setText(s && s->nomeada ? s->nome : QString());
	}
	for (int i = 0; i < 4; i++) {
		gerais[i]->setChecked(s && s->tipo == i);
	}
	for (int i = 0; i < 3; i++) {
		modos[i]->setChecked(s && s->modo == i);
	}
	voltas[0]->setChecked(s && s->voltaSozinha);
	voltas[1]->setChecked(s && !s->voltaSozinha);
	ListarFontes();
}

void BWTelasTela::ListarFontes()
{
	struct Uma {
		QString uuid, nome;
	};
	std::vector<Uma> lista;
	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	QString novo;
	for (size_t i = 0; i < cenas.sources.num; i++) {
		obs_source_t *f = cenas.sources.array[i];
		lista.push_back({QString::fromUtf8(obs_source_get_uuid(f)), QString::fromUtf8(obs_source_get_name(f))});
		novo += lista.back().uuid + lista.back().nome + "\n";
	}
	obs_frontend_source_list_free(&cenas);
	if (novo != retratoDasFontes) {
		retratoDasFontes = novo;
		for (QPushButton *b : fontes) {
			b->hide();
			b->deleteLater();
		}
		fontes.clear();
		int i = 0;
		for (const Uma &u : lista) {
			QPushButton *b = Botao(u.nome, "tlConteudo", caixaDasFontes, true);
			b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			b->setToolTip(u.nome);
			b->setAccessibleName(T("Mostrar: %1").arg(u.nome));
			b->setProperty("uuid", u.uuid);
			connect(b, &QPushButton::clicked, this, [this, u]() {
				OBSSourceAutoRelease f = obs_get_source_by_uuid(u.uuid.toUtf8().constData());
				if (f) {
					BWTelas::Motor()->Escolher(escolhida, BWImagemDeSaida::Fonte, f);
					if (const BWTelas::Saida *s = Escolhida()) {
						Dizer(T("%1 agora mostra sempre: %2. O corte não muda esta tela.").arg(s->nome, u.nome));
					}
				}
				Acertar();
			});
			gradeDasFontes->addWidget(b, i / 2, i % 2);
			fontes.push_back(b);
			i++;
		}
		for (int r = 0; r < 60; r++) {
			gradeDasFontes->setRowStretch(r, r == (i + 1) / 2 ? 1 : 0);
		}
		gradeDasFontes->setColumnStretch(0, 1);
		gradeDasFontes->setColumnStretch(1, 1);
	}
	const BWTelas::Saida *s = Escolhida();
	OBSSource dela = s ? BWTelas::Motor()->FonteDa(*s) : nullptr;
	const QString uuid = dela ? QString::fromUtf8(obs_source_get_uuid(dela)) : QString();
	for (QPushButton *b : fontes) {
		b->setChecked(!uuid.isEmpty() && b->property("uuid").toString() == uuid);
	}
}

void BWTelasTela::Abrir()
{
	show();
	raise();
	Refazer();
	Dizer(cartoes.empty() ? T("A tela da mesa não entra na lista: ela é só sua.") : T("Toque numa tela para escolher o que ela mostra, e em Desligada para ligar."));
	relogio->start();
}

void BWTelasTela::Fechar()
{
	relogio->stop();
	/* os quadros param de desenhar; as telas ligadas seguem */
	for (BWCartaoDeTela *c : cartoes) {
		c->hide();
		c->deleteLater();
	}
	cartoes.clear();
	retrato.clear();
	hide();
}

void BWTelasTela::Dizer(const QString &texto)
{
	Escrever(recado, texto);
}
