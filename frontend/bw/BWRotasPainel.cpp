/******************************************************************************
    BW Estúdio ao vivo: painel Rotas de som. Veja BWRotasPainel.hpp.
******************************************************************************/
#include "BWRotasPainel.hpp"
#include "BWMesa.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"

#include <qt-wrappers.hpp>

#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const int kPrimeiraLinhaDeSom = 3;
const int kLarguraDaChave = 104;
/* as colunas com aparelho são mais largas: o nome do aparelho precisa caber para ser lido */
const int kLarguraComAparelho = 176;

const char *const kEstilo = R"(
QDialog#bwRotas { background: #11141B; }
#bwRotas QLabel#bwRotasTitulo { font-size: 16px; font-weight: 600; }
#bwRotas QLabel#bwRotasNota { color: #B4B8C2; font-size: 13px; }
#bwRotas QLabel#bwRotasCabeca { font-size: 14px; font-weight: 600; }
#bwRotas QLabel#bwRotasEstado { color: #B4B8C2; font-size: 12px; }
#bwRotas QLabel#bwRotasNome { font-size: 13px; font-weight: 500; }
#bwRotas QScrollArea, #bwRotas QWidget#bwRotasMiolo { background: transparent; border: none; }
)";
} // namespace

BWRotasPainel::BWRotasPainel(QWidget *parent) : QDialog(parent)
{
	setObjectName("bwRotas");
	setWindowTitle(T("Rotas de som"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setStyleSheet(QString::fromUtf8(kEstilo));
	setMinimumSize(1080, 440);
	resize(1120, 560);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(18, 16, 18, 16);
	coluna->setSpacing(10);

	QLabel *titulo = new QLabel(T("Rotas de som"), this);
	titulo->setObjectName("bwRotasTitulo");
	coluna->addWidget(titulo);

	QLabel *nota = new QLabel(
		T("Cada som liga ou desliga em cada saída. Mudar um não mexe nos outros. Fica salvo com o evento."), this);
	nota->setObjectName("bwRotasNota");
	nota->setWordWrap(true);
	coluna->addWidget(nota);

	/* o risco, em texto curto e sempre à vista */
	QLabel *risco = new QLabel(
		T("Microfonia: microfone e mesa não voltam para a Sala. Se a fonte não é microfone (o notebook do "
		  "palestrante, por exemplo), toque em Microfonia duas vezes para liberar. Daria eco: quem está na "
		  "reunião ouviria a própria voz; não se libera."),
		this);
	risco->setObjectName("bwRotasNota");
	risco->setWordWrap(true);
	coluna->addWidget(risco);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	QWidget *miolo = new QWidget(rolagem);
	miolo->setObjectName("bwRotasMiolo");
	rolagem->setWidget(miolo);
	coluna->addWidget(rolagem, 1);

	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 4, 0, 4);
	grade->setHorizontalSpacing(10);
	grade->setVerticalSpacing(8);
	grade->setColumnStretch(0, 1);

	QLabel *som = new QLabel(T("Som"), miolo);
	som->setObjectName("bwRotasCabeca");
	grade->addWidget(som, 0, 0);

	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		const QString nome = T(BWRotas::Nome(mistura));

		QLabel *cabeca = new QLabel(nome, miolo);
		cabeca->setObjectName("bwRotasCabeca");
		cabeca->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
		const int largura = BWSaidas::TemSaida(mistura) ? kLarguraComAparelho : kLarguraDaChave;
		cabeca->setFixedWidth(largura);
		grade->addWidget(cabeca, 0, mistura + 1, Qt::AlignHCenter);

		if (BWSaidas::TemSaida(mistura)) {
			QComboBox *caixa = new QComboBox(miolo);
			caixa->setFixedWidth(kLarguraComAparelho);
			caixa->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
			/* a lista aberta mostra o nome inteiro, mesmo que a caixa fechada corte */
			caixa->view()->setMinimumWidth(360);
			caixa->setAccessibleName(T("Aparelho de %1").arg(nome));
			caixa->setToolTip(T("Aparelho de som em que a saída %1 toca").arg(nome));
			connect(caixa, &QComboBox::activated, this, [this, caixa, mistura](int indice) {
				BWSaidas *saidas = BWSaidas::Motor();
				if (saidas && indice >= 0) {
					saidas->DefinirAparelho(mistura, caixa->itemData(indice).toString().toStdString());
					AcertarSaidas();
				}
			});
			aparelhos[mistura] = caixa;
			grade->addWidget(caixa, 1, mistura + 1, Qt::AlignHCenter);

			estados[mistura] = new QLabel(miolo);
			estados[mistura]->setObjectName("bwRotasEstado");
			estados[mistura]->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
			estados[mistura]->setFixedWidth(kLarguraComAparelho);
			estados[mistura]->setWordWrap(true);
			grade->addWidget(estados[mistura], 2, mistura + 1, Qt::AlignHCenter);
		} else if (!BWRotas::Envia(mistura)) {
			/* a coluna não finge que envia: diz por onde o som chega de verdade */
			QLabel *aviso = new QLabel(T(BWRotas::Aviso(mistura)), miolo);
			aviso->setObjectName("bwRotasEstado");
			aviso->setAccessibleName(T("%1: %2").arg(nome, T(BWRotas::Aviso(mistura))));
			aviso->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
			aviso->setFixedWidth(kLarguraDaChave);
			aviso->setWordWrap(true);
			grade->addWidget(aviso, 1, mistura + 1, 2, 1, Qt::AlignHCenter | Qt::AlignTop);
		}
	}

	vazio = new QLabel(T("Nenhuma fonte com som neste evento."), miolo);
	vazio->setObjectName("bwRotasNota");
	grade->addWidget(vazio, kPrimeiraLinhaDeSom, 0, 1, BWRotas::TotalDeMisturas + 1);
	grade->setRowStretch(1000, 1);

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, &BWRotasPainel::Atualizar);

	if (BWRotas *motor = BWRotas::Motor()) {
		connect(motor, &BWRotas::Mudou, this, [this]() {
			if (isVisible()) {
				Atualizar();
			}
		});
	}
}

void BWRotasPainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	EncherAparelhos(true);
	Atualizar();
	relogio->start();
	blog(LOG_INFO, "[BW rotas] painel aberto");
}

void BWRotasPainel::hideEvent(QHideEvent *evento)
{
	relogio->stop();
	QDialog::hideEvent(evento);
}

void BWRotasPainel::Atualizar()
{
	BWRotas *motor = BWRotas::Motor();
	if (!motor) {
		return;
	}

	const std::vector<OBSSource> lista = motor->Fontes();
	std::string agora;
	for (const OBSSource &fonte : lista) {
		agora += obs_source_get_uuid(fonte);
		agora += '\n';
	}
	if (agora != retrato) {
		retrato = agora;
		Refazer(lista);
	}

	AcertarChaves();
	AcertarSaidas();

	/* a lista de aparelhos é conferida a cada 3 s, e só é refeita se mudou e nenhuma caixa está aberta */
	if (++voltas % 3 == 0) {
		EncherAparelhos(false);
	}
}

void BWRotasPainel::Refazer(const std::vector<OBSSource> &lista)
{
	for (Linha &linha : linhas) {
		delete linha.quadro; /* leva o nome e o botão de travar de novo */
		for (BWBotao *chave : linha.chaves) {
			delete chave;
		}
	}
	linhas.clear();

	QWidget *miolo = grade->parentWidget();
	int fila = kPrimeiraLinhaDeSom;

	for (const OBSSource &fonte : lista) {
		Linha linha;
		linha.fonte = OBSGetWeakRef(fonte);

		linha.quadro = new QWidget(miolo);
		linha.quadro->setMinimumHeight(36);
		QHBoxLayout *deitado = new QHBoxLayout(linha.quadro);
		deitado->setContentsMargins(0, 0, 0, 0);
		deitado->setSpacing(8);
		linha.nome = new QLabel(linha.quadro);
		linha.nome->setObjectName("bwRotasNome");
		deitado->addWidget(linha.nome, 1);
		/* só aparece na fonte que teve a trava da Sala liberada: um toque trava de novo */
		linha.travar = new BWBotao(T("Travar a Sala"), false, linha.quadro);
		linha.travar->setFixedSize(112, 28);
		linha.travar->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0xB4, 0xB8, 0xC2), 12);
		linha.travar->setVisible(false);
		{
			OBSWeakSource fraca = linha.fonte;
			connect(linha.travar, &QAbstractButton::clicked, this, [this, fraca]() {
				BWRotas *motor = BWRotas::Motor();
				OBSSource alvo = OBSGetStrongRef(fraca);
				if (motor && alvo) {
					motor->Liberar(alvo, false);
					AcertarChaves();
				}
			});
		}
		deitado->addWidget(linha.travar);
		grade->addWidget(linha.quadro, fila, 0);

		for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
			BWBotao *chave = new BWBotao(QString(), false, miolo);
			chave->setFixedSize(kLarguraDaChave, 34);
			OBSWeakSource fraca = linha.fonte;
			connect(chave, &QAbstractButton::clicked, this, [this, fraca, mistura]() {
				BWRotas *motor = BWRotas::Motor();
				OBSSource alvo = OBSGetStrongRef(fraca);
				if (!motor || !alvo) {
					return;
				}
				if (BWRotas::Trava(alvo, mistura)) {
					/* trava que se libera: o primeiro toque pergunta por 5 s, o segundo libera */
					if (!BWRotas::PodeLiberar(alvo, mistura)) {
						return;
					}
					const qint64 agora = QDateTime::currentMSecsSinceEpoch();
					if (pedindo == fraca && agora < pedindoAte) {
						pedindo = OBSWeakSource();
						motor->Liberar(alvo, true);
					} else {
						pedindo = fraca;
						pedindoAte = agora + 5000;
						QTimer::singleShot(5100, this, [this]() { AcertarChaves(); });
					}
					AcertarChaves();
					return;
				}
				motor->Ligar(alvo, mistura, !motor->Ligada(alvo, mistura));
				AcertarChaves();
			});
			linha.chaves[mistura] = chave;
			grade->addWidget(chave, fila, mistura + 1, Qt::AlignHCenter);
		}

		linhas.push_back(linha);
		fila++;
	}

	vazio->setVisible(linhas.empty());
}

void BWRotasPainel::AcertarChaves()
{
	BWRotas *motor = BWRotas::Motor();
	if (!motor) {
		return;
	}

	for (Linha &linha : linhas) {
		OBSSource fonte = OBSGetStrongRef(linha.fonte);
		if (!fonte) {
			continue;
		}

		const QString nome = QString::fromUtf8(obs_source_get_name(fonte));
		if (linha.nome->text() != nome) {
			linha.nome->setText(nome);
		}

		const bool liberada = BWRotas::Liberada(fonte);
		if (linha.travar->isHidden() == liberada) {
			linha.travar->setVisible(liberada);
			linha.travar->setAccessibleName(T("Travar %1 na Sala de novo").arg(nome));
			linha.travar->setToolTip(T("A Sala volta a ficar travada para %1").arg(nome));
		}

		const qint64 agora = QDateTime::currentMSecsSinceEpoch();
		for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
			BWBotao *chave = linha.chaves[mistura];
			const QString saida = T(BWRotas::Nome(mistura));
			const char *trava = BWRotas::Trava(fonte, mistura);
			const bool libera = trava && BWRotas::PodeLiberar(fonte, mistura);
			const bool perguntando = libera && pedindo == linha.fonte && agora < pedindoAte;
			const bool ligada = !trava && motor->Ligada(fonte, mistura);

			/* As palavras do desenho aprovado: "Envia" e "Não"; a trava diz o motivo ("Microfonia", "Daria eco").
			 * Palavra escrita E cor: claro cheio envia, escuro não, apagado travado, âmbar na pergunta. */
			const QString texto = perguntando ? T("Liberar mesmo?")
							  : (trava ? (mistura == BWRotas::Sala ? T("Microfonia") : T("Daria eco"))
								   : (ligada ? T("Envia") : T("Não")));
			const QString estado = perguntando ? T("travada, liberar mesmo?")
							   : (trava ? (libera ? T("travada, toque para liberar") : T("travada"))
								    : (ligada ? T("ligada") : T("desligada")));
			const QString nomeDaChave = T("%1 em %2: %3").arg(nome, saida, estado);
			if (chave->text() == texto && chave->accessibleName() == nomeDaChave) {
				continue;
			}

			chave->setText(texto);
			chave->setEnabled(!trava || libera);
			chave->setCursor((trava && !libera) ? Qt::ForbiddenCursor : Qt::PointingHandCursor);
			chave->setToolTip(trava ? T(trava) : QString());
			chave->setAccessibleName(nomeDaChave);
			if (perguntando) {
				chave->DefinirCores(QColor(0x2B, 0x21, 0x10), QColor(0xFF, 0xB5, 0x47), QColor(0xFF, 0xB5, 0x47), 12);
			} else if (trava) {
				chave->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x2A, 0x2F, 0x3A), QColor(0x6B, 0x72, 0x80), 13);
			} else if (ligada) {
				chave->DefinirCores(QColor(0xF3, 0xEE, 0xE6), QColor(0xF3, 0xEE, 0xE6), QColor(0x0B, 0x0D, 0x12), 13);
			} else {
				chave->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0xB4, 0xB8, 0xC2), 13);
			}
		}
	}
}

void BWRotasPainel::AcertarSaidas()
{
	BWSaidas *saidas = BWSaidas::Motor();
	if (!saidas) {
		return;
	}

	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		if (!estados[mistura]) {
			continue;
		}

		QString texto;
		switch (saidas->EstadoDa(mistura)) {
		case BWSaidas::Tocando: {
			const int atraso = saidas->AtrasoMs(mistura);
			texto = atraso > 0 ? T("tocando · %1 ms").arg(atraso) : T("tocando");
			break;
		}
		case BWSaidas::Procurando:
			texto = T("procurando o aparelho");
			break;
		default:
			texto = T("sem aparelho");
			break;
		}

		if (estados[mistura]->text() != texto) {
			estados[mistura]->setText(texto);
			estados[mistura]->setAccessibleName(T("%1: %2").arg(T(BWRotas::Nome(mistura)), texto));
		}
	}
}

void BWRotasPainel::EncherAparelhos(bool forcar)
{
	BWSaidas *saidas = BWSaidas::Motor();
	if (!saidas) {
		return;
	}

	const std::vector<BWSaidas::Aparelho> lista = BWSaidas::Aparelhos();
	std::string agora;
	for (const BWSaidas::Aparelho &aparelho : lista) {
		agora += aparelho.id;
		agora += '\n';
	}
	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		if (aparelhos[mistura]) {
			agora += saidas->AparelhoDa(mistura);
			agora += '\n';
			/* com uma caixa aberta, não mexe: a lista sumiria debaixo do dedo */
			if (!forcar && aparelhos[mistura]->view() && aparelhos[mistura]->view()->isVisible()) {
				return;
			}
		}
	}
	if (!forcar && agora == retratoDosAparelhos) {
		return;
	}
	retratoDosAparelhos = agora;

	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		QComboBox *caixa = aparelhos[mistura];
		if (!caixa) {
			continue;
		}

		const QString escolhido = QString::fromStdString(saidas->AparelhoDa(mistura));
		QSignalBlocker quieto(caixa);
		caixa->clear();
		caixa->addItem(T("Sem aparelho"), QString());
		for (const BWSaidas::Aparelho &aparelho : lista) {
			caixa->addItem(QString::fromStdString(aparelho.nome), QString::fromStdString(aparelho.id));
		}

		int indice = caixa->findData(escolhido);
		if (indice < 0) {
			/* o aparelho escolhido não está ligado agora: continua escolhido, e a saída volta quando ele voltar */
			caixa->addItem(T("Aparelho escolhido (fora do ar)"), escolhido);
			indice = caixa->count() - 1;
		}
		caixa->setCurrentIndex(indice);
		caixa->setToolTip(T("Aparelho de som da saída %1: %2").arg(T(BWRotas::Nome(mistura)), caixa->currentText()));
	}
}
