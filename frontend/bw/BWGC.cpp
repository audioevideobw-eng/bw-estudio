/******************************************************************************
    BW Estúdio ao vivo: o GC e o Cronômetro (ver BWGC.hpp).
******************************************************************************/
#include "BWGC.hpp"
#include "BWArraste.hpp"
#include "BWCamadas.hpp"
#include "BWEstilo.hpp"
#include "BWOverlay.hpp"
#include "BWOverlayTela.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

void PorPropriedade(QWidget *w, const char *nome, bool valor)
{
	if (w->property(nome).isValid() && w->property(nome).toBool() == valor) {
		return;
	}
	w->setProperty(nome, valor);
	w->style()->unpolish(w);
	w->style()->polish(w);
}

QLabel *Rotulo(const char *texto, const char *classe, QWidget *pai)
{
	QLabel *r = new QLabel(T(texto), pai);
	r->setObjectName(classe);
	r->setWordWrap(true);
	return r;
}

/* coluna que rola, com o fundo de painel */
QVBoxLayout *Painel(QWidget *painel)
{
	QVBoxLayout *fora = new QVBoxLayout(painel);
	fora->setContentsMargins(12, 8, 6, 8);
	QScrollArea *rolagem = new QScrollArea(painel);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	fora->addWidget(rolagem);
	QWidget *miolo = new QWidget(rolagem);
	miolo->setObjectName("bwMiolo");
	rolagem->setWidget(miolo);
	QVBoxLayout *coluna = new QVBoxLayout(miolo);
	coluna->setContentsMargins(0, 0, 8, 0);
	coluna->setSpacing(8);
	return coluna;
}

QWidget *Lado(QWidget *pai, int largura)
{
	QWidget *lado = new QWidget(pai);
	lado->setObjectName("bwLado");
	lado->setAttribute(Qt::WA_StyledBackground, true);
	lado->setFixedWidth(largura);
	return lado;
}

const int kTipo[3] = {BWOverlay::Nome, BWOverlay::Logo, BWOverlay::Crono};

void LigarEntrada(BWEntradaPainel *painel, int tipo)
{
	QObject::connect(painel, &BWEntradaPainel::Mudou, painel, [tipo](const BWEntrada &e, const BWEntrada &s, int quantos) {
		BWOverlay::AcertarPeca(tipo, e, s, quantos);
	});
}
} // namespace

BWGC::BWGC(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwGC");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWEstilos::Folha("bwGC"));

	QHBoxLayout *tudo = new QHBoxLayout(this);
	tudo->setContentsMargins(16, 14, 16, 14);
	tudo->setSpacing(14);

	/* ---- pessoas */
	QWidget *ladoP = Lado(this, 300);
	QVBoxLayout *colunaP = new QVBoxLayout(ladoP);
	colunaP->setContentsMargins(12, 10, 12, 12);
	colunaP->setSpacing(8);
	colunaP->addWidget(Rotulo("Pessoas", "bwParte", ladoP));
	QScrollArea *rolagem = new QScrollArea(ladoP);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagem->setAccessibleName(T("Pessoas do evento"));
	caixaDasPessoas = new QWidget(rolagem);
	caixaDasPessoas->setObjectName("bwMiolo");
	colunaDasPessoas = new QVBoxLayout(caixaDasPessoas);
	colunaDasPessoas->setContentsMargins(0, 0, 4, 0);
	colunaDasPessoas->setSpacing(6);
	colunaDasPessoas->addStretch(1);
	rolagem->setWidget(caixaDasPessoas);
	colunaP->addWidget(rolagem, 1);
	campoNome = new QLineEdit(ladoP);
	campoNome->setPlaceholderText(T("Nome"));
	campoNome->setAccessibleName(T("Nome da pessoa"));
	campoNome->setMaxLength(80);
	colunaP->addWidget(campoNome);
	campoCargo = new QLineEdit(ladoP);
	campoCargo->setPlaceholderText(T("Cargo (pode ficar vazio)"));
	campoCargo->setAccessibleName(T("Cargo da pessoa"));
	campoCargo->setMaxLength(80);
	colunaP->addWidget(campoCargo);
	const auto adiciona = [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (!camadas || campoNome->text().trimmed().isEmpty()) {
			Dizer(T("Escreva o nome antes de adicionar."));
			return;
		}
		camadas->Adicionar(campoNome->text(), campoCargo->text());
		/* com um nome no ar, pôr mais um na lista não troca o que o público vê */
		if (!camadas->NomeNoAr()) {
			camadas->Escolher(int(camadas->Pessoas().size()) - 1);
		}
		campoNome->clear();
		campoCargo->clear();
		campoNome->setFocus();
	};
	QHBoxLayout *linha1 = new QHBoxLayout(), *linha2 = new QHBoxLayout();
	linha1->setSpacing(6);
	linha2->setSpacing(6);
	QPushButton *adicionar = new QPushButton(T("Adicionar"), ladoP);
	adicionar->setAccessibleName(T("Adicionar pessoa"));
	adicionar->setObjectName("bwForte");
	corrigir = new QPushButton(T("Corrigir"), ladoP);
	corrigir->setToolTip(T("Troca o nome e o cargo da pessoa escolhida pelo que está escrito acima"));
	linha1->addWidget(adicionar, 1);
	linha1->addWidget(corrigir, 1);
	QPushButton *tirarPessoa = new QPushButton(T("Tirar da lista"), ladoP);
	QPushButton *trazer = new QPushButton(T("Colar lista"), ladoP);
	trazer->setAccessibleName(T("Trazer lista de nomes"));
	trazer->setToolTip(T("Copie na planilha as colunas Nome e Cargo e toque aqui: uma pessoa por linha."));
	linha2->addWidget(tirarPessoa, 1);
	linha2->addWidget(trazer, 1);
	colunaP->addLayout(linha1);
	colunaP->addLayout(linha2);
	tudo->addWidget(ladoP);
	connect(adicionar, &QPushButton::clicked, this, adiciona);
	connect(campoCargo, &QLineEdit::returnPressed, this, adiciona);
	connect(campoNome, &QLineEdit::returnPressed, this, adiciona);
	connect(corrigir, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (!camadas || camadas->Atual() < 0) {
			return;
		}
		if (campoNome->text().trimmed().isEmpty()) {
			/* campos vazios: traz a pessoa para corrigir */
			const BWCamadas::Pessoa p = camadas->Pessoas().at(camadas->Atual());
			campoNome->setText(p.nome);
			campoCargo->setText(p.cargo);
			campoNome->setFocus();
			campoNome->selectAll();
			Dizer(T("Corrija acima e toque em Corrigir de novo."));
			return;
		}
		camadas->Corrigir(camadas->Atual(), campoNome->text(), campoCargo->text());
		campoNome->clear();
		campoCargo->clear();
		Dizer(camadas->NomeNoAr() ? T("Corrigido, e já mudou no ar.") : T("Corrigido."));
	});
	connect(tirarPessoa, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (camadas && camadas->Atual() >= 0) {
			if (camadas->NomeNoAr()) {
				Dizer(T("Esse nome está no ar. Tire do ar antes de tirar da lista."));
				return;
			}
			camadas->Tirar(camadas->Atual());
		}
	});
	connect(trazer, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		const QString colado = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
		const int quantas = camadas ? camadas->TrazerLista(colado) : 0;
		Dizer(quantas > 0 ? T("%1 pessoas trazidas da lista copiada.").arg(quantas)
				  : T("Não achei nomes copiados. Copie as colunas Nome e Cargo da planilha e toque de novo."));
	});

	/* ---- como vai ficar */
	QVBoxLayout *meio = new QVBoxLayout();
	meio->setSpacing(10);
	tela = new BWArraste(this);
	meio->addWidget(tela, 1);
	meio->addWidget(Rotulo("Arraste o nome ou o logo para o lugar e puxe pela ponta para mudar o tamanho. Alt solta o ímã.", "bwNota", this));
	recado = Rotulo("", "bwRecado", this);
	meio->addWidget(recado);
	QHBoxLayout *botoes = new QHBoxLayout();
	botoes->setSpacing(8);
	for (int i = 0; i < 2; i++) {
		noAr[i] = new QPushButton(this);
		noAr[i]->setObjectName("bwAoVivo");
		connect(noAr[i], &QPushButton::clicked, this, [this, i]() {
			if (BWCamadas *camadas = BWCamadas::Motor()) {
				i ? camadas->PorLogo(!camadas->LogoNoAr()) : camadas->PorNome(!camadas->NomeNoAr());
			}
		});
		botoes->addWidget(noAr[i], 1);
	}
	aplicar = new QPushButton(T("Aplicar no ar"), this);
	aplicar->setObjectName("bwForte");
	aplicar->setToolTip(T("Com a peça no ar, o que você muda só aparece para o público aqui"));
	descartar = new QPushButton(T("Descartar"), this);
	descartar->setToolTip(T("Volta para o que está no ar"));
	botoes->addWidget(aplicar);
	botoes->addWidget(descartar);
	meio->addLayout(botoes);
	tudo->addLayout(meio, 1);
	connect(aplicar, &QPushButton::clicked, this, []() {
		BWCamadas::Motor()->Aplicar(BWEstilo::Nome);
		BWCamadas::Motor()->Aplicar(BWEstilo::Logo);
	});
	connect(descartar, &QPushButton::clicked, this, []() {
		BWCamadas::Motor()->Descartar(BWEstilo::Nome);
		BWCamadas::Motor()->Descartar(BWEstilo::Logo);
	});

	/* ---- aparência */
	QWidget *ladoE = Lado(this, 384);
	QVBoxLayout *colunaE = new QVBoxLayout(ladoE);
	colunaE->setContentsMargins(6, 6, 6, 6);
	abas = new QTabWidget(ladoE);
	colunaE->addWidget(abas);
	QPushButton *numeros = new QPushButton(T("Números de overlay"), ladoE);
	numeros->setToolTip(T("Escolher em que número o nome e o logo entram"));
	connect(numeros, &QPushButton::clicked, this, [this]() {
		if (aoConfigurarOverlay) {
			aoConfigurarOverlay();
		}
	});
	colunaE->addWidget(numeros);
	tudo->addWidget(ladoE);
	const char *const nomesDasAbas[2] = {"Nome", "Logo"};
	for (int i = 0; i < 2; i++) {
		QWidget *folha = new QWidget(abas);
		QVBoxLayout *coluna = Painel(folha);
		if (i == 1) {
			QHBoxLayout *l = new QHBoxLayout();
			l->setSpacing(6);
			arquivoDoLogo = new QLabel(folha);
			arquivoDoLogo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
			QPushButton *escolher = new QPushButton(T("Escolher logo"), folha);
			escolher->setToolTip(T("Imagem do logo. PNG com fundo transparente fica melhor."));
			l->addWidget(arquivoDoLogo, 1);
			l->addWidget(escolher);
			coluna->addLayout(l);
			connect(escolher, &QPushButton::clicked, this, [this]() {
				BWCamadas *motor = BWCamadas::Motor();
				if (!motor) {
					return;
				}
				const QString de = motor->Logo().isEmpty() ? QString() : QFileInfo(motor->Logo()).absolutePath();
				const QString escolhido =
					QFileDialog::getOpenFileName(window(), T("Escolher o logo"), de,
								     T("Imagens (*.png *.jpg *.jpeg *.bmp *.webp *.svg);;Todos os arquivos (*.*)"));
				if (!escolhido.isEmpty()) {
					motor->DefinirLogo(escolhido);
					if (!motor->TemLogo()) {
						Dizer(T("Não consegui abrir essa imagem."));
					}
				}
			});
		}
		estilos[i] = new BWEstiloPainel(i, folha);
		coluna->addWidget(estilos[i]);
		coluna->addWidget(Rotulo("Como entra e sai", "bwParte", folha));
		entradas[i] = new BWEntradaPainel(folha);
		LigarEntrada(entradas[i], kTipo[i]);
		coluna->addWidget(entradas[i]);
		coluna->addStretch(1);
		abas->addTab(folha, T(nomesDasAbas[i]));
		connect(estilos[i], &BWEstiloPainel::Mudou, this, [i](const BWEstilo &e) {
			if (BWCamadas *camadas = BWCamadas::Motor()) {
				camadas->DefinirEstilo(i, e);
			}
		});
		connect(estilos[i], &BWEstiloPainel::Recado, this, &BWGC::Dizer);
	}
	connect(abas, &QTabWidget::currentChanged, this, &BWGC::Atualizar);
	connect(tela, &BWArraste::Escolheu, this, [this](int qual) { abas->setCurrentIndex(qual); });
	connect(tela, &BWArraste::Mexeu, this, [](int qual, const QRectF &r) {
		if (BWCamadas *camadas = BWCamadas::Motor()) {
			BWEstilo e = camadas->Estilo(qual);
			e.caixa = r;
			camadas->DefinirEstilo(qual, e);
		}
	});
	if (BWCamadas *motor = BWCamadas::Motor()) {
		connect(motor, &BWCamadas::Mudou, this, &BWGC::Atualizar);
		connect(motor, &BWCamadas::Aviso, this, [this](const QString &t) {
			if (aberta) {
				Dizer(t);
			}
		});
	}
	relogio = new QTimer(this);
	relogio->setInterval(500);
	connect(relogio, &QTimer::timeout, this, &BWGC::Atualizar);
}

void BWGC::MostrarLogo(bool logo)
{
	abas->setCurrentIndex(logo ? 1 : 0);
}

int BWGC::Peca() const
{
	return abas->currentIndex() == 1 ? BWEstilo::Logo : BWEstilo::Nome;
}

void BWGC::Dizer(const QString &texto)
{
	recado->setProperty("fixo", texto);
	Atualizar();
	QTimer::singleShot(5000, this, [this, texto]() {
		if (recado->property("fixo").toString() == texto) {
			recado->setProperty("fixo", QString());
			Atualizar();
		}
	});
}

void BWGC::Abrir()
{
	aberta = true;
	retratoDasPessoas.clear();
	Atualizar();
	relogio->start();
	blog(LOG_INFO, "[BW gc] tela aberta");
}

void BWGC::Fechar()
{
	if (!aberta) {
		return;
	}
	aberta = false;
	relogio->stop();
	tela->DefinirImagens({});
	blog(LOG_INFO, "[BW gc] tela fechada");
}

void BWGC::RefazerPessoas()
{
	BWCamadas *camadas = BWCamadas::Motor();
	const QList<BWCamadas::Pessoa> pessoas = camadas ? camadas->Pessoas() : QList<BWCamadas::Pessoa>();
	const int atual = camadas ? camadas->Atual() : -1;
	QString retrato;
	for (const BWCamadas::Pessoa &p : pessoas) {
		retrato += '\n' + p.nome + '\t' + p.cargo;
	}
	/* os botões só são refeitos quando a LISTA muda; trocar a pessoa escolhida só acerta a marca */
	if (retrato != retratoDasPessoas || botoesDasPessoas.size() != pessoas.size()) {
		retratoDasPessoas = retrato;
		botoesDasPessoas.clear();
		while (colunaDasPessoas->count() > 1) {
			QLayoutItem *item = colunaDasPessoas->takeAt(0);
			if (item->widget()) {
				item->widget()->hide();
				item->widget()->deleteLater();
			}
			delete item;
		}
		for (int i = 0; i < pessoas.size(); i++) {
			const BWCamadas::Pessoa &p = pessoas.at(i);
			QPushButton *botao = new QPushButton(caixaDasPessoas);
			botao->setObjectName("bwLinha");
			botao->setCheckable(true);
			botao->setFocusPolicy(Qt::NoFocus);
			botao->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			botao->setText(p.cargo.isEmpty() ? p.nome : p.nome + "\n" + p.cargo);
			connect(botao, &QPushButton::clicked, this, [this, i]() {
				if (BWCamadas *motor = BWCamadas::Motor()) {
					motor->Escolher(i);
				}
				Atualizar();
			});
			colunaDasPessoas->insertWidget(colunaDasPessoas->count() - 1, botao);
			botoesDasPessoas.append(botao);
		}
	}
	for (int i = 0; i < botoesDasPessoas.size() && i < pessoas.size(); i++) {
		QPushButton *botao = botoesDasPessoas.at(i);
		const bool ar = i == atual && camadas->NomeNoAr();
		botao->setChecked(i == atual);
		PorPropriedade(botao, "ar", ar);
		botao->setAccessibleName(
			T("Pessoa %1: %2%3").arg(i + 1).arg(pessoas.at(i).nome, ar ? T(" (NO AR)") : (i == atual ? T(" (escolhida)") : QString())));
	}
}

void BWGC::Atualizar()
{
	BWCamadas *camadas = BWCamadas::Motor();
	if (!aberta || !camadas) {
		return;
	}
	RefazerPessoas();
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	std::vector<BWArraste::Peca> pecas(2);
	std::vector<OBSSource> imagens{OBSSource(doAr.Get())};
	for (int i = 0; i < 2; i++) {
		pecas[size_t(i)].nome = i ? T("Logo") : T("Nome");
		pecas[size_t(i)].caixa = camadas->Estilo(i).caixa;
		pecas[size_t(i)].sempre = i == 1;
		/* o logo sem arquivo só atrapalha quem está arrumando o nome: aparece quando a aba dele está aberta */
		if (i == 0 || camadas->TemLogo() || Peca() == BWEstilo::Logo) {
			imagens.push_back(camadas->ComoVaiFicar(i));
		} else {
			pecas.pop_back();
		}
		if (estilos[i]->Estilo() != camadas->Estilo(i)) {
			estilos[i]->Por(camadas->Estilo(i));
		}
		const BWOverlay::Casa casa = BWOverlay::LerPeca(kTipo[i]);
		entradas[i]->Por(casa.entra, casa.sai, casa.segundos);
		const bool ar = camadas->NoAr(i);
		const int numero = BWOverlay::NumeroDaPeca(kTipo[i]);
		QString texto = i ? (ar ? T("Tirar o logo do ar") : T("Pôr o logo no ar")) : (ar ? T("Tirar o nome do ar") : T("Pôr o nome no ar"));
		if (numero) {
			texto += T("  ·  %1").arg(numero);
		}
		if (noAr[i]->text() != texto) {
			noAr[i]->setText(texto);
		}
		noAr[i]->setToolTip(numero ? T("Entra pelo número %1 da faixa OVERLAY").arg(numero) : QString());
		PorPropriedade(noAr[i], "ar", ar);
	}
	tela->DefinirImagens(imagens);
	tela->DefinirPecas(pecas, Peca());
	noAr[0]->setEnabled(camadas->NomeNoAr() || camadas->Atual() >= 0);
	noAr[1]->setEnabled(camadas->LogoNoAr() || !camadas->Logo().isEmpty());
	corrigir->setEnabled(camadas->Atual() >= 0);
	const QString arq = camadas->Logo().isEmpty() ? T("Nenhum logo escolhido") : QFileInfo(camadas->Logo()).fileName();
	arquivoDoLogo->setText(QFontMetrics(arquivoDoLogo->font()).elidedText(arq, Qt::ElideMiddle, 180));
	arquivoDoLogo->setToolTip(arq);
	const bool pendente = camadas->Pendente(BWEstilo::Nome) || camadas->Pendente(BWEstilo::Logo);
	aplicar->setEnabled(pendente);
	descartar->setEnabled(pendente);
	QStringList no;
	if (camadas->NomeNoAr() && camadas->Atual() >= 0) {
		no << T("nome (%1)").arg(camadas->Pessoas().at(camadas->Atual()).nome);
	}
	if (camadas->LogoNoAr()) {
		no << T("logo");
	}
	QString frase = recado->property("fixo").toString();
	if (frase.isEmpty()) {
		frase = pendente ? T("Mudança pronta, ainda não foi para o ar. Toque em Aplicar no ar.")
				 : (no.isEmpty() ? T("Nada no ar. A telinha mostra como vai ficar.") : T("NO AR: %1").arg(no.join(T(", "))));
	}
	if (recado->text() != frase) {
		recado->setText(frase);
		recado->setAccessibleName(frase);
	}
	PorPropriedade(recado, "ar", !no.isEmpty());
}

/* ------------------------------------------------------------ cronômetro */

BWCronometro::BWCronometro(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwCronometro");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWEstilos::Folha("bwCronometro"));

	QHBoxLayout *tudo = new QHBoxLayout(this);
	tudo->setContentsMargins(16, 14, 16, 14);
	tudo->setSpacing(14);
	QVBoxLayout *meio = new QVBoxLayout();
	meio->setSpacing(10);
	QHBoxLayout *linha = new QHBoxLayout();
	linha->setSpacing(8);
	linha->addWidget(new QLabel(T("Contar"), this));
	minutos = new QSpinBox(this);
	minutos->setAccessibleName(T("Minutos do cronômetro"));
	minutos->setRange(1, 180);
	minutos->setSuffix(T(" min"));
	minutos->setButtonSymbols(QAbstractSpinBox::NoButtons);
	minutos->setFixedWidth(76);
	linha->addWidget(minutos);
	for (int m : {5, 10, 15, 30}) {
		QPushButton *b = new QPushButton(QString::number(m), this);
		b->setAccessibleName(T("%1 minutos").arg(m));
		b->setFixedWidth(40);
		connect(b, &QPushButton::clicked, this, [this, m]() {
			if (minutos->isEnabled()) {
				minutos->setValue(m);
			}
		});
		linha->addWidget(b);
	}
	hora = new QLabel(this);
	hora->setObjectName("bwTituloDaTela");
	hora->setAlignment(Qt::AlignCenter);
	linha->addWidget(hora, 1);
	comecar = new QPushButton(this);
	comecar->setObjectName("bwForte");
	linha->addWidget(comecar);
	QPushButton *zerar = new QPushButton(T("Voltar ao começo"), this);
	comecar->setMinimumWidth(150); /* cabe "Começar a contar" e "Parar a contagem" */
	zerar->setMinimumWidth(140);
	linha->addWidget(zerar);
	meio->addLayout(linha);
	tela = new BWArraste(this);
	meio->addWidget(tela, 1);
	recado = Rotulo("", "bwRecado", this);
	meio->addWidget(recado);
	QHBoxLayout *botoes = new QHBoxLayout();
	botoes->setSpacing(8);
	noAr = new QPushButton(this);
	noAr->setObjectName("bwAoVivo");
	botoes->addWidget(noAr, 1);
	aplicar = new QPushButton(T("Aplicar no ar"), this);
	aplicar->setObjectName("bwForte");
	descartar = new QPushButton(T("Descartar"), this);
	botoes->addWidget(aplicar);
	botoes->addWidget(descartar);
	meio->addLayout(botoes);
	tudo->addLayout(meio, 1);

	QWidget *lado = Lado(this, 366);
	QVBoxLayout *coluna = Painel(lado);
	estilo = new BWEstiloPainel(BWEstilo::Crono, lado);
	coluna->addWidget(estilo);
	coluna->addWidget(Rotulo("Como entra e sai", "bwParte", lado));
	entrada = new BWEntradaPainel(lado);
	LigarEntrada(entrada, BWOverlay::Crono);
	coluna->addWidget(entrada);
	coluna->addStretch(1);
	tudo->addWidget(lado);

	BWCamadas *motor = BWCamadas::Motor();
	if (!motor) {
		return;
	}
	connect(minutos, &QSpinBox::valueChanged, motor, &BWCamadas::DefinirMinutos);
	connect(comecar, &QPushButton::clicked, motor, [motor]() { motor->Contando() ? motor->Parar() : motor->Comecar(); });
	connect(zerar, &QPushButton::clicked, motor, &BWCamadas::Zerar);
	connect(noAr, &QPushButton::clicked, motor, [motor]() { motor->PorCrono(!motor->CronoNoAr()); });
	connect(aplicar, &QPushButton::clicked, motor, [motor]() { motor->Aplicar(BWEstilo::Crono); });
	connect(descartar, &QPushButton::clicked, motor, [motor]() { motor->Descartar(BWEstilo::Crono); });
	connect(estilo, &BWEstiloPainel::Mudou, motor, [motor](const BWEstilo &e) { motor->DefinirEstilo(BWEstilo::Crono, e); });
	connect(tela, &BWArraste::Mexeu, motor, [motor](int, const QRectF &r) {
		BWEstilo e = motor->Estilo(BWEstilo::Crono);
		e.caixa = r;
		motor->DefinirEstilo(BWEstilo::Crono, e);
	});
	connect(motor, &BWCamadas::Mudou, this, &BWCronometro::Atualizar);
	relogio = new QTimer(this);
	relogio->setInterval(500);
	connect(relogio, &QTimer::timeout, this, &BWCronometro::Atualizar);
}

void BWCronometro::Abrir()
{
	aberta = true;
	Atualizar();
	relogio->start();
	blog(LOG_INFO, "[BW cronometro] tela aberta");
}

void BWCronometro::Fechar()
{
	aberta = false;
	relogio->stop();
	tela->DefinirImagens({});
}

void BWCronometro::Atualizar()
{
	BWCamadas *motor = BWCamadas::Motor();
	if (!aberta || !motor) {
		return;
	}
	{
		const QSignalBlocker calado(minutos);
		if (!minutos->hasFocus() || !minutos->isEnabled()) {
			minutos->setValue(motor->Minutos());
		}
		minutos->setEnabled(!motor->Contando());
	}
	hora->setText(motor->Relogio());
	hora->setAccessibleName(T("Cronômetro %1").arg(motor->Relogio()));
	comecar->setText(motor->Contando() ? T("Parar a contagem") : T("Começar a contar"));
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	tela->DefinirImagens({OBSSource(doAr.Get()), motor->ComoVaiFicar(BWEstilo::Crono)});
	BWArraste::Peca peca;
	peca.nome = T("Cronômetro");
	peca.caixa = motor->Estilo(BWEstilo::Crono).caixa;
	tela->DefinirPecas({peca}, 0);
	if (estilo->Estilo() != motor->Estilo(BWEstilo::Crono)) {
		estilo->Por(motor->Estilo(BWEstilo::Crono));
	}
	const BWOverlay::Casa casa = BWOverlay::LerPeca(BWOverlay::Crono);
	entrada->Por(casa.entra, casa.sai, casa.segundos);
	const bool ar = motor->CronoNoAr(), pendente = motor->Pendente(BWEstilo::Crono);
	const int numero = BWOverlay::NumeroDaPeca(BWOverlay::Crono);
	noAr->setText((ar ? T("Tirar o cronômetro do ar") : T("Pôr o cronômetro no ar")) + (numero ? T("  ·  %1").arg(numero) : QString()));
	PorPropriedade(noAr, "ar", ar);
	aplicar->setEnabled(pendente);
	descartar->setEnabled(pendente);
	const QString frase = pendente ? T("Mudança pronta, ainda não foi para o ar. Toque em Aplicar no ar.")
				       : (ar ? T("Cronômetro NO AR.") : T("Fora do ar. Arraste na telinha para o lugar; puxe pela ponta para o tamanho."));
	if (recado->text() != frase) {
		recado->setText(frase);
		recado->setAccessibleName(frase);
	}
	PorPropriedade(recado, "ar", ar);
}
