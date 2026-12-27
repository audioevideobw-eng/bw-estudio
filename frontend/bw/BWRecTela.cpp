/******************************************************************************
    BW Estúdio ao vivo: tela REC (B4). Veja BWRecTela.hpp.
******************************************************************************/
#include "BWRecTela.hpp"

#include <obs-frontend-api.h>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kEstilo = R"(
#bwRecTela { background: #06080D; }
#bwRecTela QLabel#rcTitulo { font-size: 24px; font-weight: 600; }
#bwRecTela QLabel#rcApoio { color: #B4B8C2; font-size: 13px; }
#bwRecTela QLabel#rcNome { font-size: 14px; font-weight: 600; }
#bwRecTela QLabel#rcCabe { color: #7FE0B0; font-size: 34px; font-weight: 700; }
#bwRecTela QLabel#rcCabe[pouco="true"] { color: #FFB547; }
#bwRecTela #rcCaixa { background: #11141B; border-radius: 6px; }
#bwRecTela QLabel#rcRecado { background: #11141B; border-radius: 6px; padding: 12px 16px; font-size: 14px; font-weight: 500; }
#bwRecTela QLineEdit {
	background: #06080D; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px; font-size: 14px;
	height: 38px; min-height: 38px; max-height: 38px;
}
#bwRecTela QLineEdit:focus { border-color: #3FD0E0; }
#bwRecTela QPushButton {
	margin: 0; background: transparent; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px;
	height: 36px; min-height: 36px; max-height: 36px; font-size: 13px; font-weight: 600;
}
#bwRecTela QPushButton:checked { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwRecTela QPushButton[apagado="true"] { color: #8A909C; border-color: #262B36; }
#bwRecTela QPushButton:disabled { color: #6A7080; border-color: #2A2F3A; }
#bwRecTela QPushButton:checked:disabled { background: #B4B8C2; color: #06080D; border-color: #B4B8C2; }
#bwRecTela QPushButton:focus { border-color: #3FD0E0; }
#bwRecTela QPushButton#rcVoltar, #bwRecTela QPushButton#rcGravar { height: 40px; min-height: 40px; max-height: 40px; padding: 0 18px; }
#bwRecTela QPushButton#rcGravar { background: #C4262E; color: #FFFFFF; border-color: #C4262E; font-weight: 700; }
#bwRecTela QPushButton#rcPronta {
	border: 2px solid #4A5060; height: 80px; min-height: 80px; max-height: 80px; padding: 0;
}
#bwRecTela QPushButton#rcPronta:checked { background: #FFB547; border-color: #FFB547; }
#bwRecTela QPushButton#rcPronta:focus { border-color: #3FD0E0; }
#bwRecTela QLabel#rcProntaNome { font-size: 17px; font-weight: 700; }
#bwRecTela QLabel#rcProntaPara { font-size: 12px; }
#bwRecTela QLabel[escuro="true"] { color: #06080D; }
)";

const char *const kProntas[4][2] = {
	{"Maior qualidade", "Para editar depois. Som sem compressão, arquivo grande."},
	{"Média", "Evento do dia a dia. Abre em tudo, qualidade alta."},
	{"Leve", "Muitas horas ou enviar rápido. Arquivo pequeno."},
	{"Do meu jeito", "Suas escolhas aqui embaixo, salvas com nome."},
};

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

QString Numero(double v, int casas)
{
	return QString::number(v, 'f', casas).replace('.', ',');
}

QString Tempo(double minutos)
{
	const qint64 m = qint64(std::min(minutos, 599940.0));
	return m >= 60 ? T("%1 h %2 min").arg(m / 60).arg(m % 60, 2, 10, QChar('0')) : T("%1 min").arg(m);
}
} // namespace

BWRecTela::BWRecTela(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwRecTela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstilo);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(12);

	const auto botao = [](const QString &texto, const char *nomeDele, QWidget *pai) {
		QPushButton *b = new QPushButton(texto, pai);
		b->setObjectName(nomeDele);
		b->setCursor(Qt::PointingHandCursor);
		b->setFocusPolicy(Qt::TabFocus);
		return b;
	};
	const auto rotulo = [](const QString &texto, const char *nomeDele, QWidget *pai) {
		QLabel *l = new QLabel(texto, pai);
		l->setObjectName(nomeDele);
		return l;
	};
	const auto caixa = [this]() {
		QWidget *c = new QWidget(this);
		c->setObjectName("rcCaixa");
		c->setAttribute(Qt::WA_StyledBackground, true);
		return c;
	};

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(12);
	topo->addWidget(rotulo(T("REC: gravação"), "rcTitulo", this));
	topo->addWidget(rotulo(T("O que está apagado não combina com as outras escolhas"), "rcApoio", this));
	topo->addStretch(1);
	gravar = botao(T("GRAVAR"), "rcGravar", this);
	QPushButton *voltar = botao(T("Voltar para a mesa"), "rcVoltar", this);
	connect(gravar, &QPushButton::clicked, this, [this]() { emit Gravar(); });
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	topo->addWidget(gravar);
	topo->addWidget(voltar);
	coluna->addLayout(topo);

	QHBoxLayout *cartoes = new QHBoxLayout();
	cartoes->setSpacing(10);
	for (int i = 0; i < 4; i++) {
		QPushButton *b = botao(QString(), "rcPronta", this);
		b->setCheckable(true);
		b->setAccessibleName(T(kProntas[i][0]) + ". " + T(kProntas[i][1]));
		QVBoxLayout *dentro = new QVBoxLayout(b);
		dentro->setContentsMargins(14, 8, 14, 8);
		dentro->setSpacing(3);
		QLabel *para = rotulo(T(kProntas[i][1]), "rcProntaPara", b);
		para->setWordWrap(true);
		dentro->addWidget(rotulo(T(kProntas[i][0]), "rcProntaNome", b));
		dentro->addWidget(para, 1, Qt::AlignTop);
		for (QLabel *l : b->findChildren<QLabel *>()) {
			l->setAttribute(Qt::WA_TransparentForMouseEvents, true);
		}
		connect(b, &QPushButton::clicked, this, [this, i]() {
			if (i == BWRec::DoMeuJeito) {
				Acertar();
				Dizer(T("Mude o que quiser embaixo. Para usar de novo em outro evento, dê um nome e toque em Guardar."));
				return;
			}
			Usar(BWRec::Receita(BWRec::Pronta(i)), T(kProntas[i][0]) + ": " + T(kProntas[i][1]));
		});
		prontas[i] = b;
		cartoes->addWidget(b, 1);
	}
	coluna->addLayout(cartoes);

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(16);
	coluna->addLayout(corpo, 1);

	/* ----- esquerda: os detalhes ----- */
	QWidget *detalhes = caixa();
	QGridLayout *tabela = new QGridLayout(detalhes);
	tabela->setContentsMargins(16, 10, 16, 10);
	tabela->setHorizontalSpacing(12);
	tabela->setVerticalSpacing(6);
	tabela->setColumnStretch(1, 1);
	corpo->addWidget(detalhes, 1);

	const auto o = [](const QString &nomeDela, std::function<void(BWReceita &)> por, std::function<bool(const BWReceita &)> esta,
			  bool conserta = false) {
		Opcao x;
		x.nome = nomeDela;
		x.por = std::move(por);
		x.esta = std::move(esta);
		x.conserta = conserta;
		return x;
	};

	std::vector<Opcao> lista;
	for (const char *r : {"mov", "mp4", "mkv"}) {
		const QString id = r;
		lista.push_back(o(id.toUpper(), [id](BWReceita &x) { x.recipiente = id; }, [id](const BWReceita &x) { return x.recipiente == id; }, true));
	}
	Linha(tabela, "Arquivo", lista);

	lista.clear();
	for (const BWRec::Codificador &c : BWRec::Codificadores()) {
		const QString id = c.id;
		lista.push_back(o(c.nome, [id](BWReceita &x) { x.video = id; }, [id](const BWReceita &x) { return x.video == id; }, true));
	}
	Linha(tabela, "Vídeo", lista);

	lista.clear();
	obs_video_info v = {};
	const int alturaDoPrograma = obs_get_video_info(&v) ? int(v.output_height) : 1080;
	lista.push_back(o(T("Igual ao programa (%1p)").arg(alturaDoPrograma), [](BWReceita &x) { x.altura = 0; },
			  [](const BWReceita &x) { return x.altura == 0; }));
	for (int a : {1080, 720}) {
		if (a < alturaDoPrograma) {
			lista.push_back(o(QString("%1p").arg(a), [a](BWReceita &x) { x.altura = a; },
					  [a](const BWReceita &x) { return x.altura == a; }));
		}
	}
	Linha(tabela, "Tamanho", lista);

	lista.clear();
	for (const char *q : {"30", "60", "29.97", "59.94", "25", "50", "24"}) {
		const QString id = q;
		lista.push_back(o(QString(id).replace('.', ','), [id](BWReceita &x) { x.quadros = id; },
				  [id](const BWReceita &x) { return x.quadros == id; }));
	}
	Linha(tabela, "Quadros por segundo", lista);

	lista.clear();
	for (int b : {8, 10}) {
		lista.push_back(o(T("%1 bits").arg(b), [b](BWReceita &x) { x.bits = b; }, [b](const BWReceita &x) { return x.bits == b; }));
	}
	Linha(tabela, "Cor", lista);

	lista.clear();
	const char *const qualidades[] = {"Muito alta", "Alta", "Boa", "Escolher a taxa"};
	for (int q = 0; q < 4; q++) {
		lista.push_back(o(T(qualidades[q]), [q](BWReceita &x) { x.qualidade = q; }, [q](const BWReceita &x) { return x.qualidade == q; }));
	}
	Linha(tabela, "Qualidade", lista);

	lista.clear();
	for (int t : {10, 20, 30, 50, 80, 120}) {
		lista.push_back(o(T("%1 Mb/s").arg(t), [t](BWReceita &x) { x.taxaMbps = t; }, [t](const BWReceita &x) { return x.taxaMbps == t; }));
	}
	Linha(tabela, "Taxa", lista);

	lista.clear();
	const struct {
		const char *nome, *codec;
		int kbps;
	} sons[] = {{"AAC 320", "aac", 320},          {"AAC 192", "aac", 192},          {"PCM 24 bits", "pcm_s24le", 0}, {"PCM 32 float", "pcm_f32le", 0},
		    {"PCM 16 bits", "pcm_s16le", 0}, {"FLAC", "flac", 0},              {"ALAC", "alac", 0},             {"Opus", "opus", 320}};
	for (const auto &s : sons) {
		const QString codec = s.codec;
		const int kbps = s.kbps;
		lista.push_back(o(T(s.nome),
				  [codec, kbps](BWReceita &x) {
					  x.som = codec;
					  x.somKbps = kbps ? kbps : x.somKbps;
				  },
				  [codec, kbps](const BWReceita &x) { return x.som == codec && (codec != "aac" || x.somKbps == kbps); }));
	}
	Linha(tabela, "Som", lista);

	lista.clear();
	for (int t : {0, 1}) {
		lista.push_back(o(t ? T("REC e Transmissão, em duas trilhas") : T("Só o som do REC"), [t](BWReceita &x) { x.comTransmissao = t; },
				  [t](const BWReceita &x) { return x.comTransmissao == bool(t); }));
	}
	Linha(tabela, "Trilhas de som", lista);

	lista.clear();
	const struct {
		const char *nome;
		int min, mb;
	} cortes[] = {{"Não", 0, 0}, {"A cada 30 min", 30, 0}, {"A cada 1 hora", 60, 0}, {"A cada 4 GB", 0, 4000}};
	for (const auto &c : cortes) {
		const int min = c.min, mb = c.mb;
		lista.push_back(o(T(c.nome),
				  [min, mb](BWReceita &x) {
					  x.dividirMin = min;
					  x.dividirMB = mb;
				  },
				  [min, mb](const BWReceita &x) { return x.dividirMin == min && x.dividirMB == mb; }));
	}
	Linha(tabela, "Dividir o arquivo", lista);

	/* ----- direita ----- */
	QWidget *lado = new QWidget(this);
	lado->setFixedWidth(400);
	QVBoxLayout *direita = new QVBoxLayout(lado);
	direita->setContentsMargins(0, 0, 0, 0);
	direita->setSpacing(10);
	corpo->addWidget(lado);

	QWidget *onde = caixa();
	QVBoxLayout *cx = new QVBoxLayout(onde);
	cx->setContentsMargins(14, 12, 14, 12);
	cx->setSpacing(7);
	cx->addWidget(rotulo(T("Nome do arquivo (a data e a hora entram sozinhas)"), "rcNome", onde));
	nome = new QLineEdit(onde);
	nome->setMaxLength(80);
	nome->setPlaceholderText(T("Nome do evento"));
	nome->setAccessibleName(T("Nome do arquivo"));
	connect(nome, &QLineEdit::editingFinished, this, [this]() {
		BWRec *m = BWRec::Motor();
		if (m && nome->text().simplified() != m->Nome()) {
			m->DefinirNome(nome->text());
			nome->setText(m->Nome());
			Dizer(m->Nome().isEmpty() ? T("O arquivo sai só com a data e a hora.") : T("A próxima gravação sai com o nome %1, data e hora.").arg(m->Nome()));
		}
	});
	cx->addWidget(nome);
	const auto pedaco = [&](const char *titulo, QLabel *&texto, QPushButton *&mudar, const char *acao, const char *dito) {
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		QVBoxLayout *t = new QVBoxLayout();
		t->setSpacing(1);
		t->addWidget(rotulo(T(titulo), "rcNome", onde));
		texto = rotulo(QString(), "rcApoio", onde);
		texto->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		t->addWidget(texto);
		l->addLayout(t, 1);
		mudar = botao(T(acao), "rcMudar", onde);
		mudar->setAccessibleName(T(dito));
		l->addWidget(mudar);
		cx->addLayout(l);
		return l;
	};
	pedaco("Onde salvar", pasta, mudarPasta, "Mudar", "Mudar a pasta da gravação");
	QHBoxLayout *linhaDaCopia = pedaco("Cópia em outro disco", copia, mudarCopia, "Escolher", "Escolher o disco da cópia");
	semCopia = botao(T("Sem cópia"), "rcMudar", onde);
	linhaDaCopia->addWidget(semCopia);
	connect(mudarPasta, &QPushButton::clicked, this, [this]() { EscolherPasta(false); });
	connect(mudarCopia, &QPushButton::clicked, this, [this]() { EscolherPasta(true); });
	connect(semCopia, &QPushButton::clicked, this, [this]() {
		QString erro;
		Dizer(BWRec::Motor()->DefinirPastaDaCopia(QString(), erro) ? T("Grava só no disco principal.") : erro);
		Relogio();
	});
	direita->addWidget(onde);

	QWidget *disco = caixa();
	cx = new QVBoxLayout(disco);
	cx->setContentsMargins(14, 12, 14, 12);
	cx->setSpacing(3);
	cabeTitulo = rotulo(T("Cabe neste disco"), "rcApoio", disco);
	cabe = rotulo(QString(), "rcCabe", disco);
	gasto = rotulo(QString(), "rcNome", disco);
	nota = rotulo(QString(), "rcApoio", disco);
	nota->setWordWrap(true);
	for (QLabel *l : {cabeTitulo, cabe, gasto, nota}) {
		cx->addWidget(l);
	}
	direita->addWidget(disco);

	QWidget *meus = caixa();
	cx = new QVBoxLayout(meus);
	cx->setContentsMargins(14, 12, 14, 12);
	cx->setSpacing(7);
	cx->addWidget(rotulo(T("Meus jeitos guardados"), "rcNome", meus));
	caixaDosJeitos = new QWidget(meus);
	jeitos = new QHBoxLayout(caixaDosJeitos);
	jeitos->setContentsMargins(0, 0, 0, 0);
	jeitos->setSpacing(6);
	cx->addWidget(caixaDosJeitos);
	QHBoxLayout *guardarLinha = new QHBoxLayout();
	guardarLinha->setSpacing(6);
	nomeDoJeito = new QLineEdit(meus);
	nomeDoJeito->setMaxLength(24);
	nomeDoJeito->setPlaceholderText(T("Nome para as escolhas de agora"));
	nomeDoJeito->setAccessibleName(T("Nome para guardar as escolhas de agora"));
	QPushButton *guardar = botao(T("Guardar"), "rcMudar", meus);
	const auto guardarAgora = [this]() {
		const QString qual = nomeDoJeito->text().simplified();
		if (qual.isEmpty()) {
			Dizer(T("Dê um nome para guardar estas escolhas."));
			nomeDoJeito->setFocus();
			return;
		}
		if (BWRec::Motor()->Guardadas().size() >= 3 && !BWRec::Motor()->Guardadas().contains(qual)) {
			Dizer(T("Já tem três guardados. Apague um para guardar outro."));
			return;
		}
		BWRec::Motor()->Guardar(qual, receita);
		nomeDoJeito->clear();
		Guardadas();
		Acertar();
		Dizer(T("Guardado: %1. Vale para qualquer evento neste computador.").arg(qual));
	};
	connect(guardar, &QPushButton::clicked, this, guardarAgora);
	connect(nomeDoJeito, &QLineEdit::returnPressed, this, guardarAgora);
	guardarLinha->addWidget(nomeDoJeito, 1);
	guardarLinha->addWidget(guardar);
	cx->addLayout(guardarLinha);
	direita->addWidget(meus);
	direita->addStretch(1);

	recado = rotulo(QString(), "rcRecado", this);
	recado->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	coluna->addWidget(recado);

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, &BWRecTela::Relogio);
	if (BWRec *m = BWRec::Motor()) {
		connect(m, &BWRec::Aviso, this, &BWRecTela::Dizer);
		connect(m, &BWRec::Mudou, this, [this]() {
			if (isVisible()) {
				receita = BWRec::Motor()->Atual();
				Acertar();
				Relogio();
			}
		});
	}
}

void BWRecTela::Linha(QGridLayout *tabela, const char *nomeDela, std::vector<Opcao> opcoes)
{
	QWidget *dono = tabela->parentWidget();
	QLabel *titulo = new QLabel(T(nomeDela), dono);
	titulo->setObjectName("rcNome");
	titulo->setMinimumWidth(150);
	QWidget *fila = new QWidget(dono);
	QHBoxLayout *l = new QHBoxLayout(fila);
	l->setContentsMargins(0, 0, 0, 0);
	l->setSpacing(6);
	for (Opcao &x : opcoes) {
		x.botao = new QPushButton(x.nome, fila);
		x.botao->setObjectName("rcOpcao");
		x.botao->setCheckable(true);
		x.botao->setCursor(Qt::PointingHandCursor);
		x.botao->setFocusPolicy(Qt::TabFocus);
		x.nome = T(nomeDela) + ": " + x.nome;
		x.botao->setAccessibleName(x.nome);
		l->addWidget(x.botao);
		const size_t qual = todas.size();
		todas.push_back(x);
		connect(x.botao, &QPushButton::clicked, this, [this, qual]() { Tocar(todas[qual]); });
	}
	l->addStretch(1);
	if (!strcmp(nomeDela, "Taxa")) {
		linhaDaTaxa = fila;
		nomeDaTaxa = titulo;
		tabelaDosDetalhes = tabela;
		linhaDaTaxaNaTabela = linhas;
	}
	tabela->addWidget(titulo, linhas, 0);
	tabela->addWidget(fila, linhas, 1);
	tabela->setRowStretch(linhas, 1);
	linhas++;
}

/* o Arquivo ou o Vídeo mudou e alguma outra escolha deixou de caber: põe a mais próxima e conta o que trocou */
QString BWRecTela::Consertar(BWReceita &r)
{
	QStringList trocou;
	if (r.bits == 10 && !BWRec::Qual(r.video).dezBits) {
		r.bits = 8;
		trocou << T("cor em 8 bits");
	}
	if (!BWRec::Combina(r)) {
		for (const char *s : {"pcm_s24le", "alac", "aac"}) {
			BWReceita t = r;
			t.som = s;
			/* de PCM só cai em outro sem perda se o arquivo aceitar; senão AAC */
			if ((r.som == "aac" || r.som == "opus") && QString(s) != "aac") {
				continue;
			}
			if (BWRec::Combina(t)) {
				trocou << (t.som == "aac" ? T("som em AAC") : t.som == "alac" ? T("som em ALAC") : T("som em PCM 24 bits"));
				r = t;
				break;
			}
		}
	}
	return trocou.join(T(" e "));
}

void BWRecTela::Tocar(const Opcao &x)
{
	BWReceita nova = receita;
	x.por(nova);
	QString trocou, motivo;
	if (!BWRec::Combina(nova, &motivo)) {
		if (x.conserta) {
			trocou = Consertar(nova);
		}
		if (!BWRec::Combina(nova, &motivo)) {
			Acertar();
			Dizer(motivo);
			return;
		}
	}
	QString dito = x.nome + ".";
	if (!trocou.isEmpty()) {
		dito += T(" Para combinar, mudou também: %1.").arg(trocou);
	}
	if (BWRec::Qual(nova.video).familia == "svt" && nova.video != receita.video) {
		dito += T(" Pesa muito no processador durante um evento.");
	}
	Usar(nova, dito);
}

void BWRecTela::Usar(const BWReceita &r, const QString &dito)
{
	BWRec *m = BWRec::Motor();
	QString erro;
	const bool foi = m && m->Aplicar(r, erro);
	if (m) {
		receita = m->Atual();
	}
	Acertar();
	Relogio();
	Dizer(foi ? dito : erro);
}

void BWRecTela::Acertar()
{
	BWRec *m = BWRec::Motor();
	if (!m) {
		return;
	}
	const bool tem = m->TemReceita();
	ocupado = BWRec::Ocupado();
	int qual = tem ? int(BWRec::DoMeuJeito) : -1;
	for (int i = 0; tem && i < 3; i++) {
		/* quadros por segundo são do evento, não da receita pronta */
		BWReceita p = BWRec::Receita(BWRec::Pronta(i));
		p.quadros = receita.quadros;
		if (p == receita) {
			qual = i;
		}
	}
	for (int i = 0; i < 4; i++) {
		prontas[i]->setChecked(qual == i);
		prontas[i]->setEnabled(!ocupado);
		for (QLabel *l : prontas[i]->findChildren<QLabel *>()) {
			Trocar(l, "escuro", qual == i);
		}
	}
	for (Opcao &x : todas) {
		BWReceita t = receita;
		x.por(t);
		x.botao->setChecked(tem && x.esta(receita));
		x.botao->setEnabled(!ocupado);
		QString motivo;
		const bool cabeAqui = x.conserta || BWRec::Combina(t, &motivo);
		Trocar(x.botao, "apagado", !cabeAqui);
		x.botao->setToolTip(motivo);
	}
	const bool pelaTaxa = receita.qualidade == BWReceita::PelaTaxa;
	linhaDaTaxa->setVisible(pelaTaxa);
	nomeDaTaxa->setVisible(pelaTaxa);
	tabelaDosDetalhes->setRowStretch(linhaDaTaxaNaTabela, pelaTaxa ? 1 : 0);
	mudarPasta->setEnabled(!ocupado);
	mudarCopia->setEnabled(!ocupado);
	semCopia->setEnabled(!ocupado);
	caixaDosJeitos->setEnabled(!ocupado);
}

void BWRecTela::Relogio()
{
	BWRec *m = BWRec::Motor();
	if (!m) {
		return;
	}
	if (ocupado != BWRec::Ocupado()) {
		Acertar();
	}
	const QString principal = m->Pasta(), segunda = m->PastaDaCopia();
	const auto livre = [](const QString &onde) {
		const QStorageInfo d(onde);
		return d.isValid() ? double(d.bytesAvailable()) : -1.0;
	};
	const double noPrimeiro = livre(principal), noSegundo = segunda.isEmpty() ? -1.0 : livre(segunda);
	const auto dizerPasta = [](QLabel *l, const QString &onde, double sobra) {
		const QString texto = sobra >= 0 ? T("%1 GB livres em %2").arg(Numero(sobra / 1e9, 0), QDir::toNativeSeparators(onde))
						 : T("Disco desligado: %1").arg(QDir::toNativeSeparators(onde));
		Escrever(l, l->fontMetrics().elidedText(texto, Qt::ElideMiddle, std::max(80, l->width())));
		l->setToolTip(QDir::toNativeSeparators(onde));
	};
	dizerPasta(pasta, principal, noPrimeiro);
	if (segunda.isEmpty()) {
		Escrever(copia, T("Desligada"));
	} else {
		dizerPasta(copia, segunda, noSegundo);
	}
	semCopia->setVisible(!segunda.isEmpty());

	const BWRec::Agora a = m->Ler();
	bool medida = false;
	double taxa = m->Taxa(receita, &medida);
	const bool real = a.gravando && a.ms > 10000 && a.bytes > 0;
	if (real) {
		taxa = a.bytes * 8.0 / 1e6 / (a.ms / 1000.0);
	}
	double sobra = noPrimeiro;
	if (noSegundo >= 0) {
		sobra = std::min(sobra, noSegundo);
	}
	const double minutos = sobra > 0 && taxa > 0.05 ? sobra * 8.0 / 1e6 / taxa / 60.0 : 0.0;
	Escrever(cabeTitulo, a.gravando ? T("Ainda cabe") : (noSegundo >= 0 ? T("Cabe no disco mais cheio dos dois") : T("Cabe neste disco")));
	Escrever(cabe, Tempo(minutos));
	Trocar(cabe, "pouco", minutos < 120.0);
	Escrever(gasto, T("%1 GB por hora").arg(Numero(taxa * 3600.0 / 8.0 / 1000.0, 1)));
	QString texto;
	if (a.gravando) {
		const qint64 s = a.ms / 1000;
		texto = T("Gravando há %1:%2:%3, arquivo com %4 GB.")
				.arg(s / 3600)
				.arg(s / 60 % 60, 2, 10, QChar('0'))
				.arg(s % 60, 2, 10, QChar('0'))
				.arg(Numero(a.bytes / 1e9, 2));
		if (!segunda.isEmpty()) {
			texto += a.copiando ? T(" Cópia gravando junto.") : T(" A cópia não está gravando.");
		}
	} else if (receita.qualidade == BWReceita::PelaTaxa) {
		texto = T("A taxa é fixa: a conta é esta mesmo.");
	} else {
		texto = medida ? T("Pela última gravação com estas escolhas. Muito movimento gasta mais.")
			       : T("Estimativa. Depois da primeira gravação, a conta sai do arquivo de verdade.");
	}
	Escrever(nota, texto);
	const QString doBotao = a.gravando ? T("PARAR DE GRAVAR") : T("GRAVAR");
	if (gravar->text() != doBotao) {
		gravar->setText(doBotao);
	}
}

void BWRecTela::Guardadas()
{
	while (QLayoutItem *i = jeitos->takeAt(0)) {
		if (i->widget()) {
			i->widget()->hide();
			i->widget()->deleteLater();
		}
		delete i;
	}
	const QJsonObject g = BWRec::Motor() ? BWRec::Motor()->Guardadas() : QJsonObject();
	for (auto it = g.begin(); it != g.end(); ++it) {
		const QString qual = it.key();
		const BWReceita r = BWReceita::De(it.value().toObject());
		QPushButton *usar = new QPushButton(qual, caixaDosJeitos);
		usar->setAccessibleName(T("Usar %1").arg(qual));
		usar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		QPushButton *apagar = new QPushButton(T("×"), caixaDosJeitos);
		apagar->setAccessibleName(T("Apagar %1").arg(qual));
		apagar->setToolTip(apagar->accessibleName());
		apagar->setStyleSheet("padding: 0; min-width: 30px; max-width: 30px;");
		connect(usar, &QPushButton::clicked, this, [this, r, qual]() { Usar(r, T("%1: em uso.").arg(qual)); });
		connect(apagar, &QPushButton::clicked, this, [this, r, qual]() {
			BWRec::Motor()->Apagar(qual);
			Guardadas();
			Dizer(T("%1 apagado da lista. A gravação continua como está.").arg(qual));
		});
		jeitos->addWidget(usar, 1);
		jeitos->addWidget(apagar);
	}
	caixaDosJeitos->setVisible(!g.isEmpty());
}

void BWRecTela::EscolherPasta(bool daCopia)
{
	BWRec *m = BWRec::Motor();
	QFileDialog *janela = new QFileDialog(this, daCopia ? T("Pasta da cópia, em outro disco") : T("Pasta da gravação"),
					      daCopia && !m->PastaDaCopia().isEmpty() ? m->PastaDaCopia() : m->Pasta());
	janela->setAttribute(Qt::WA_DeleteOnClose, true);
	janela->setFileMode(QFileDialog::Directory);
	janela->setOption(QFileDialog::ShowDirsOnly, true);
	connect(janela, &QFileDialog::fileSelected, this, [this, m, daCopia](const QString &onde) {
		QString erro;
		const bool foi = daCopia ? m->DefinirPastaDaCopia(onde, erro) : m->DefinirPasta(onde, erro);
		QString dito = daCopia ? T("Grava o mesmo arquivo nas duas pastas. Se um disco falhar, o outro continua.") : T("Pasta da gravação trocada.");
		if (foi && daCopia && QStorageInfo(onde).rootPath() == QStorageInfo(m->Pasta()).rootPath()) {
			dito = T("Atenção: a cópia está no mesmo disco. Se ele falhar, as duas se perdem.");
		}
		Dizer(foi ? dito : erro);
		Relogio();
	});
	janela->open();
}

void BWRecTela::Abrir()
{
	show();
	raise();
	BWRec *m = BWRec::Motor();
	if (!m) {
		return;
	}
	receita = m->Atual();
	nome->setText(m->Nome());
	Guardadas();
	Acertar();
	Relogio();
	QTimer::singleShot(0, this, &BWRecTela::Relogio); /* com a largura final, o caminho da pasta corta no lugar certo */
	Dizer(BWRec::Ocupado()  ? T("Gravando ou transmitindo: dá para ver, mas só muda depois de parar.")
	      : m->TemReceita() ? T("Cada toque já vale para a próxima gravação.")
				: T("A gravação ainda está no ajuste que veio com o programa. Toque em Média para começar."));
	relogio->start();
}

void BWRecTela::Fechar()
{
	relogio->stop();
	hide();
}

void BWRecTela::Dizer(const QString &texto)
{
	Escrever(recado, texto);
}
