#include "BWGC.hpp"
#include "BWCamadas.hpp"
#include "BWMesa.hpp"
#include "BWMidia.hpp"
#include "BWOverlay.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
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

/* o tema define a altura de todo botão: aqui vão as três medidas escritas (armadilha achada pelo líder, 03h32) */
const char *const kEstilo = R"(
QWidget#bwGC { background: #06080D; }
#bwGC QLabel#bwGCTitulo { font-size: 24px; font-weight: 700; color: #F5F1EA; }
#bwGC QLabel#bwGCNota { color: #B4B8C2; font-size: 13px; }
#bwGC QLabel#bwGCParte { font-size: 15px; font-weight: 700; color: #F5F1EA; padding-top: 6px; }
#bwGC QWidget#bwGCPainel { background: #0E1118; border-radius: 10px; }
#bwGC QScrollArea, #bwGC QWidget#bwGCMiolo { background: transparent; border: none; }
#bwGC QPushButton { margin: 0; height: 38px; min-height: 38px; max-height: 38px; padding: 0 12px; border: 1px solid #3A404D;
	border-radius: 6px; background: #0B0E15; color: #F5F1EA; font-weight: 600; }
#bwGC QPushButton:checked { color: #0B0D12; background: #F3EEE6; border-color: #F3EEE6; }
#bwGC QPushButton#bwGCForte { color: #0B0D12; background: #FFB547; border-color: #FFB547; }
#bwGC QPushButton#bwGCModelo:checked { color: #0B0D12; background: #FFB547; border-color: #FFB547; }
#bwGC QPushButton#bwGCNumero { height: 76px; min-height: 76px; max-height: 76px; text-align: left; padding: 6px 12px; font-size: 13px; }
#bwGC QPushButton#bwGCNumero[noAr="true"] { background: #C4262E; border-color: #C4262E; color: #FFFFFF; }
#bwGC QPushButton#bwGCNumero[escolhido="true"] { border: 2px solid #FFB547; }
#bwGC QPushButton#bwGCPessoa { height: 52px; min-height: 52px; max-height: 52px; text-align: left; padding: 4px 12px; }
#bwGC QLineEdit { height: 36px; border: 1px solid #3A404D; border-radius: 6px; background: #06080D; color: #F5F1EA; padding: 0 10px; }
)";
} // namespace

BWGC::BWGC(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwGC");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(QString::fromUtf8(kEstilo));

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(28, 18, 28, 16);
	coluna->setSpacing(12);

	/* ---- em cima */
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(10);
	QLabel *titulo = new QLabel(T("GC: nomes e artes por cima"), this);
	titulo->setObjectName("bwGCTitulo");
	topo->addWidget(titulo);
	QLabel *dica = new QLabel(T("Aperte o número: entra. Aperte de novo: sai."), this);
	dica->setObjectName("bwGCNota");
	topo->addWidget(dica);
	topo->addStretch(1);
	QPushButton *trazer = new QPushButton(T("Trazer lista de nomes"), this);
	trazer->setToolTip(T("Copie na planilha as colunas Nome e Cargo e toque aqui: uma pessoa por linha."));
	connect(trazer, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		const QString colado = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
		const int quantas = camadas ? camadas->TrazerLista(colado) : 0;
		recado->setText(quantas > 0 ? T("%1 pessoas trazidas da lista copiada.").arg(quantas)
					    : T("Não achei nomes na área de transferência. Copie as colunas Nome e Cargo da planilha e toque de novo."));
		Atualizar();
	});
	topo->addWidget(trazer);
	QPushButton *tirarTudo = new QPushButton(T("Tirar tudo do ar"), this);
	tirarTudo->setObjectName("bwGCForte");
	connect(tirarTudo, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (camadas) {
			camadas->PorNome(false);
			camadas->PorLogo(false);
			camadas->PorCrono(false);
		}
		BWOverlay::TirarTodos();
		blog(LOG_INFO, "[BW gc] tirar tudo do ar");
		recado->setText(T("Tudo o que estava por cima saiu do ar."));
		Atualizar();
	});
	topo->addWidget(tirarTudo);
	QPushButton *voltar = new QPushButton(T("Voltar para a mesa"), this);
	connect(voltar, &QPushButton::clicked, this, [this]() {
		if (aoVoltar) {
			aoVoltar();
		}
	});
	topo->addWidget(voltar);
	coluna->addLayout(topo);

	/* ---- os oito números */
	QHBoxLayout *linhaDosNumeros = new QHBoxLayout();
	linhaDosNumeros->setSpacing(8);
	for (int n = 1; n <= 8; n++) {
		QPushButton *botao = new QPushButton(this);
		botao->setObjectName("bwGCNumero");
		botao->setFocusPolicy(Qt::NoFocus);
		botao->setCursor(Qt::PointingHandCursor);
		botao->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		connect(botao, &QPushButton::clicked, this, [this, n]() {
			escolhido = n;
			if (aoTocarNumero) {
				aoTocarNumero(n);
			}
			Atualizar();
		});
		linhaDosNumeros->addWidget(botao, 1);
		numeros[n - 1] = botao;
	}
	coluna->addLayout(linhaDosNumeros);

	/* ---- três colunas: pessoas, como vai ficar, modelo */
	QHBoxLayout *meio = new QHBoxLayout();
	meio->setSpacing(16);

	QWidget *painelPessoas = new QWidget(this);
	painelPessoas->setObjectName("bwGCPainel");
	painelPessoas->setAttribute(Qt::WA_StyledBackground, true);
	painelPessoas->setFixedWidth(418);
	QVBoxLayout *colunaP = new QVBoxLayout(painelPessoas);
	colunaP->setContentsMargins(14, 12, 14, 14);
	colunaP->setSpacing(8);
	QLabel *tituloP = new QLabel(T("Pessoas"), painelPessoas);
	tituloP->setObjectName("bwGCParte");
	colunaP->addWidget(tituloP);
	QScrollArea *rolagem = new QScrollArea(painelPessoas);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagem->setAccessibleName(T("Pessoas do evento"));
	caixaDasPessoas = new QWidget(rolagem);
	caixaDasPessoas->setObjectName("bwGCMiolo");
	colunaDasPessoas = new QVBoxLayout(caixaDasPessoas);
	colunaDasPessoas->setContentsMargins(0, 0, 4, 0);
	colunaDasPessoas->setSpacing(8);
	colunaDasPessoas->addStretch(1);
	rolagem->setWidget(caixaDasPessoas);
	colunaP->addWidget(rolagem, 1);
	QLabel *rotuloNome = new QLabel(T("Nome"), painelPessoas);
	rotuloNome->setObjectName("bwGCNota");
	colunaP->addWidget(rotuloNome);
	campoNome = new QLineEdit(painelPessoas);
	campoNome->setAccessibleName(T("Nome da pessoa"));
	campoNome->setMaxLength(80);
	colunaP->addWidget(campoNome);
	QLabel *rotuloCargo = new QLabel(T("Cargo"), painelPessoas);
	rotuloCargo->setObjectName("bwGCNota");
	colunaP->addWidget(rotuloCargo);
	campoCargo = new QLineEdit(painelPessoas);
	campoCargo->setAccessibleName(T("Cargo da pessoa"));
	campoCargo->setMaxLength(80);
	colunaP->addWidget(campoCargo);
	QHBoxLayout *linhaAdicionar = new QHBoxLayout();
	linhaAdicionar->setSpacing(8);
	QPushButton *adicionar = new QPushButton(T("Adicionar pessoa"), painelPessoas);
	const auto adiciona = [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (!camadas || campoNome->text().trimmed().isEmpty()) {
			recado->setText(T("Escreva o nome antes de adicionar."));
			return;
		}
		camadas->Adicionar(campoNome->text(), campoCargo->text());
		camadas->Escolher(int(camadas->Pessoas().size()) - 1);
		campoNome->clear();
		campoCargo->clear();
		campoNome->setFocus();
		Atualizar();
	};
	connect(adicionar, &QPushButton::clicked, this, adiciona);
	connect(campoCargo, &QLineEdit::returnPressed, this, adiciona);
	linhaAdicionar->addWidget(adicionar);
	QPushButton *tirarPessoa = new QPushButton(T("Tirar da lista"), painelPessoas);
	tirarPessoa->setToolTip(T("Tira da lista a pessoa escolhida. Se o nome dela está no ar, tire do ar antes."));
	connect(tirarPessoa, &QPushButton::clicked, this, [this]() {
		BWCamadas *camadas = BWCamadas::Motor();
		if (camadas && camadas->Atual() >= 0) {
			if (camadas->NomeNoAr()) {
				recado->setText(T("Esse nome está no ar. Tire do ar antes de tirar da lista."));
				return;
			}
			camadas->Tirar(camadas->Atual());
			Atualizar();
		}
	});
	linhaAdicionar->addWidget(tirarPessoa);
	linhaAdicionar->addStretch(1);
	colunaP->addLayout(linhaAdicionar);
	meio->addWidget(painelPessoas);

	QVBoxLayout *colunaDoMeio = new QVBoxLayout();
	colunaDoMeio->setSpacing(8);
	QLabel *comoFica = new QLabel(T("COMO VAI FICAR"), this);
	comoFica->setStyleSheet("background: #3FD0E0; color: #06080D; font-size: 12px; font-weight: 700; padding: 3px 10px;");
	colunaDoMeio->addWidget(comoFica, 0, Qt::AlignLeft);
	previa = new BWVideo(BWVideo::Tipo::Miniatura, this);
	previa->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	previa->setMinimumSize(320, 180);
	previa->setAccessibleName(T("Como o GC vai ficar"));
	colunaDoMeio->addWidget(previa, 1);
	QLabel *teclado = new QLabel(T("Teclado: Shift + número põe e tira o GC. O número sozinho continua escolhendo a câmera."), this);
	teclado->setObjectName("bwGCNota");
	teclado->setWordWrap(true);
	colunaDoMeio->addWidget(teclado);
	meio->addLayout(colunaDoMeio, 1);

	QWidget *painelModelo = new QWidget(this);
	painelModelo->setObjectName("bwGCPainel");
	painelModelo->setAttribute(Qt::WA_StyledBackground, true);
	painelModelo->setFixedWidth(358);
	QVBoxLayout *colunaM = new QVBoxLayout(painelModelo);
	colunaM->setContentsMargins(14, 12, 14, 14);
	colunaM->setSpacing(8);
	const auto parte = [painelModelo, colunaM](const char *texto) {
		QLabel *rotulo = new QLabel(QString::fromUtf8(texto), painelModelo);
		rotulo->setObjectName("bwGCParte");
		colunaM->addWidget(rotulo);
	};
	parte("Modelo");
	{
		QHBoxLayout *linha = new QHBoxLayout();
		linha->setSpacing(6);
		const char *const nomes[2] = {"Barra", "Faixa inteira"};
		for (int i = 0; i < 2; i++) {
			modelos[i] = new QPushButton(T(nomes[i]), painelModelo);
			modelos[i]->setObjectName("bwGCModelo");
			modelos[i]->setCheckable(true);
			modelos[i]->setAccessibleName(T("Modelo: %1").arg(T(nomes[i])));
			connect(modelos[i], &QPushButton::clicked, this, [this, i]() {
				if (BWCamadas *camadas = BWCamadas::Motor()) {
					camadas->DefinirModelo(i);
				}
				Atualizar();
			});
			linha->addWidget(modelos[i], 1);
		}
		colunaM->addLayout(linha);
	}
	parte("Entrada e saída");
	{
		QHBoxLayout *linha = new QHBoxLayout();
		linha->setSpacing(6);
		const char *const nomes[3] = {"Deslizar", "Fusão", "Seco"};
		for (int i = 0; i < 3; i++) {
			entradas[i] = new QPushButton(T(nomes[i]), painelModelo);
			entradas[i]->setCheckable(true);
			entradas[i]->setAccessibleName(T("Entrada e saída: %1").arg(T(nomes[i])));
			connect(entradas[i], &QPushButton::clicked, this, [this, i]() {
				if (BWCamadas *camadas = BWCamadas::Motor()) {
					camadas->DefinirEntrada(i);
				}
				Atualizar();
			});
			linha->addWidget(entradas[i]);
		}
		linha->addStretch(1);
		colunaM->addLayout(linha);
	}
	parte("Tempo no ar");
	{
		QHBoxLayout *linha = new QHBoxLayout();
		linha->setSpacing(6);
		const char *const nomes[4] = {"Até eu tirar", "8 segundos", "15 segundos", "30 segundos"};
		const int segundos[4] = {0, 8, 15, 30};
		for (int i = 0; i < 4; i++) {
			tempos[i] = new QPushButton(T(nomes[i]), painelModelo);
			tempos[i]->setCheckable(true);
			tempos[i]->setProperty("segundos", segundos[i]);
			tempos[i]->setAccessibleName(T("Tempo no ar: %1").arg(T(nomes[i])));
			const int quanto = segundos[i];
			connect(tempos[i], &QPushButton::clicked, this, [this, quanto]() {
				if (BWCamadas *camadas = BWCamadas::Motor()) {
					camadas->DefinirTempoNoAr(quanto);
				}
				Atualizar();
			});
			if (i == 2) {
				colunaM->addLayout(linha);
				linha = new QHBoxLayout();
				linha->setSpacing(6);
			}
			linha->addWidget(tempos[i]);
		}
		linha->addStretch(1);
		colunaM->addLayout(linha);
	}
	colunaM->addStretch(1);
	QPushButton *arte = new QPushButton(T("Usar minha arte (PNG ou vídeo)"), painelModelo);
	arte->setToolTip(T("Escolha um arquivo. Ele entra na mesa como fonte e ganha um número livre, de 3 a 8."));
	connect(arte, &QPushButton::clicked, this, [this]() { UsarArte(); });
	colunaM->addWidget(arte);
	guardar = new QPushButton(painelModelo);
	guardar->setObjectName("bwGCForte");
	guardar->setToolTip(T("Põe ou tira do ar o número escolhido."));
	connect(guardar, &QPushButton::clicked, this, [this]() {
		if (aoTocarNumero) {
			aoTocarNumero(escolhido);
		}
		Atualizar();
	});
	colunaM->addWidget(guardar);
	meio->addWidget(painelModelo);
	coluna->addLayout(meio, 1);

	recado = new QLabel(T("O GC entra por cima de tudo, sem mexer na câmera que está no ar."), this);
	recado->setObjectName("bwGCNota");
	recado->setStyleSheet("background: #0E1118; border-radius: 8px; padding: 12px 16px; color: #F5F1EA; font-size: 14px;");
	coluna->addWidget(recado);

	relogio = new QTimer(this);
	relogio->setInterval(300);
	connect(relogio, &QTimer::timeout, this, [this]() { Atualizar(); });
}

BWGC::~BWGC()
{
	Fechar();
}

void BWGC::Abrir()
{
	aberta = true;
	retratoDasPessoas.clear();
	MontarPrevia();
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
	if (previa) {
		previa->DefinirFonteDona(nullptr);
	}
	moldura = nullptr;
	blog(LOG_INFO, "[BW gc] tela fechada");
}

/* "Como vai ficar": a cena que está no ar, com o nome por cima. É uma cena particular, só desta tela. */
void BWGC::MontarPrevia()
{
	BWCamadas *camadas = BWCamadas::Motor();
	OBSSceneAutoRelease quadro = obs_scene_create_private("BW gc: como vai ficar");
	moldura = quadro.Get();
	if (!moldura) {
		return;
	}
	OBSSourceAutoRelease noAr = obs_frontend_get_current_scene();
	noArDaPrevia = OBSGetWeakRef(noAr);
	if (noAr) {
		obs_scene_add(moldura, noAr);
	}
	OBSSource doNome = camadas ? camadas->CenaDoNome() : OBSSource();
	if (doNome) {
		obs_scene_add(moldura, doNome);
	}
	previa->DefinirFonteDona(obs_scene_get_source(moldura));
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
				item->widget()->deleteLater();
			}
			delete item;
		}
		for (int i = 0; i < pessoas.size(); i++) {
			const BWCamadas::Pessoa &p = pessoas.at(i);
			QPushButton *botao = new QPushButton(caixaDasPessoas);
			botao->setObjectName("bwGCPessoa");
			botao->setCheckable(true);
			botao->setFocusPolicy(Qt::NoFocus);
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
		const QString nome = T("Pessoa %1: %2%3").arg(i + 1).arg(pessoas.at(i).nome, i == atual ? T(" (escolhida)") : QString());
		if (botao->isChecked() != (i == atual)) {
			botao->setChecked(i == atual);
		}
		if (botao->accessibleName() != nome) {
			botao->setAccessibleName(nome);
		}
	}
}

void BWGC::Atualizar()
{
	if (!aberta) {
		return;
	}
	BWCamadas *camadas = BWCamadas::Motor();
	RefazerPessoas();
	{
		OBSSourceAutoRelease agora = obs_frontend_get_current_scene();
		OBSSource antes = OBSGetStrongRef(noArDaPrevia);
		if (agora.Get() != antes.Get()) {
			MontarPrevia();
		}
	}

	for (int n = 1; n <= 8; n++) {
		QString rotulo;
		bool noAr = false, vazio = false;
		if (n == 1) {
			const int atual = camadas ? camadas->Atual() : -1;
			rotulo = (camadas && atual >= 0 && atual < camadas->Pessoas().size()) ? T("Nome: %1").arg(camadas->Pessoas().at(atual).nome)
											      : T("Nome: ninguém escolhido");
			noAr = camadas && camadas->NomeNoAr();
		} else if (n == 2) {
			rotulo = (camadas && !camadas->Logo().isEmpty()) ? T("Logo") : T("Logo: sem arquivo");
			noAr = camadas && (camadas->LogoNoAr() || camadas->CronoNoAr());
		} else {
			OBSSource fonte = BWOverlay::FonteDo(n);
			vazio = !fonte;
			rotulo = fonte ? QT_UTF8(obs_source_get_name(fonte)) : T("Vazio");
			noAr = fonte && BWOverlay::NoAr(n);
		}
		const QString estado = noAr ? T("NO AR") : (vazio ? QString() : T("pronto"));
		const QString texto = QString("%1        %2\n%3").arg(n).arg(estado, rotulo);
		QPushButton *botao = numeros[n - 1];
		if (botao->text() != texto) {
			botao->setText(texto);
			botao->setAccessibleName(T("GC %1: %2; %3").arg(n).arg(rotulo, noAr ? T("NO AR") : (vazio ? T("vazio") : T("pronto"))));
		}
		const bool eEscolhido = n == escolhido;
		if (botao->property("noAr").toBool() != noAr || botao->property("escolhido").toBool() != eEscolhido ||
		    !botao->property("noAr").isValid()) {
			botao->setProperty("noAr", noAr);
			botao->setProperty("escolhido", eEscolhido);
			botao->style()->unpolish(botao);
			botao->style()->polish(botao);
		}
	}
	if (camadas) {
		for (int i = 0; i < 2; i++) {
			modelos[i]->setChecked(camadas->Modelo() == i);
		}
		for (int i = 0; i < 3; i++) {
			entradas[i]->setChecked(camadas->Entrada() == i);
		}
		for (int i = 0; i < 4; i++) {
			tempos[i]->setChecked(camadas->TempoNoAr() == tempos[i]->property("segundos").toInt());
		}
	}
	bool noArEscolhido = false;
	if (escolhido == 1) {
		noArEscolhido = camadas && camadas->NomeNoAr();
	} else if (escolhido == 2) {
		noArEscolhido = camadas && (camadas->LogoNoAr() || camadas->CronoNoAr());
	} else {
		noArEscolhido = BWOverlay::NoAr(escolhido);
	}
	const QString doBotao = noArEscolhido ? T("Tirar do ar o número %1").arg(escolhido) : T("Pôr no ar o número %1").arg(escolhido);
	if (guardar->text() != doBotao) {
		guardar->setText(doBotao);
	}
}

/* Arte do operador: o arquivo entra na mesa como fonte (igual a soltar o arquivo na mesa) e ganha um número livre de
 * 3 a 8. Assim a arte aparece na mesa, na barra OVERLAY e aqui, com o mesmo estado. */
void BWGC::UsarArte()
{
	const QString caminho = QFileDialog::getOpenFileName(window(), T("Escolher a arte"), QString(),
							     T("Imagens e vídeos (*.png *.jpg *.jpeg *.webp *.gif *.mp4 *.mov *.mkv *.webm)"));
	if (caminho.isEmpty()) {
		return;
	}
	int livre = 0;
	if (escolhido >= BWOverlay::PRIMEIRO_LIVRE && !BWOverlay::FonteDo(escolhido)) {
		livre = escolhido;
	}
	for (int n = BWOverlay::PRIMEIRO_LIVRE; n <= BWOverlay::ULTIMO && !livre; n++) {
		if (!BWOverlay::FonteDo(n)) {
			livre = n;
		}
	}
	if (!livre) {
		recado->setText(T("Os números de 3 a 8 já têm dono. Tire o número de uma fonte, na mesa, e tente de novo."));
		return;
	}
	QString erro;
	OBSSource nova = BWMidia::Criar(caminho, &erro);
	if (!nova) {
		recado->setText(erro.isEmpty() ? T("Não consegui abrir esse arquivo.") : erro);
		return;
	}
	QString porque;
	if (!BWOverlay::Definir(nova, livre, &porque)) {
		recado->setText(porque.isEmpty() ? T("Não consegui dar um número a essa arte.") : porque);
		return;
	}
	escolhido = livre;
	blog(LOG_INFO, "[BW gc] arte do operador entrou na mesa com o numero %d", livre);
	recado->setText(T("A arte entrou na mesa com o número %1. Nada foi para o ar.").arg(livre));
	Atualizar();
}
