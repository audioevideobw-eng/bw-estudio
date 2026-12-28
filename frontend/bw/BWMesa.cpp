/******************************************************************************
    BW Estúdio ao vivo: a mesa (tela do operador com os formatos).
    Criado em 25/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
    Desenho aprovado: docs/estudio-bw/desenho (repositório da plataforma).
******************************************************************************/
#include "BWMesa.hpp"
#include "BWTelaPreta.hpp"
#include "BWTocador.hpp"
#include "BWSessao.hpp"
#include "BWGC.hpp"
#include "BWJanela.hpp"
#include "BWMedidor.hpp"
#include "BWOverlay.hpp"
#include "BWFontes.hpp"
#include "BWAjustar.hpp"
#include "BWRotas.hpp"
#include "BWRotasPainel.hpp"
#include "BWSaidas.hpp"
#include "BWSom.hpp"
#include "BWCamadas.hpp"
#include "BWCena.hpp"
#include "BWCenaPainel.hpp"
#include "BWProjeto.hpp"
#include "BWControle.hpp"
#include "BWPip.hpp"
#include "BWVideos.hpp"
#include "BWRec.hpp"
#include "BWRecTela.hpp"
#include "BWTelas.hpp"
#include "BWTelasTela.hpp"
#include "BWVideosTela.hpp"
#include "BWMusicas.hpp"
#include "BWMusicasTela.hpp"
#include "BWBotoes.hpp"
#include "BWBotoesTela.hpp"
#include "BWVinheta.hpp"
#include "BWFila.hpp"
#include "BWArquivos.hpp"
#include "BWMultRec.hpp"
#include "BWCapaAjustada.hpp"
#include "BWAjustesBlocos.hpp"
#include "BWOverlayTela.hpp"
#include "BWMistura.hpp"
#include "BWReuniao.hpp"
#include "BWAjustes.hpp"
#include "BWRotasDeVideo.hpp"

#include <bw/bw-marca.hpp>
#include <widgets/OBSQTDisplay.hpp>

#include <qt-wrappers.hpp>
#include <media-io/video-io.h>
#include <util/config-file.h>
#include <util/util.hpp>

#include <QAction>
#include <QBoxLayout>
#include <QDateTime>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QDockWidget>
#include <QDrag>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMimeData>
#include <QProcess>
#include <QUrl>
#include <QEvent>
#include <QFont>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <functional>
#include <QSlider>
#include <QShortcut>
#include <QStackedLayout>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QToolBar>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
/* medidas da mesa nova (28/12): faixa do corte mais baixa, para as telas de cima ficarem maiores */
const int kFaixa = 48;  /* a faixa do corte e do overlay */
const int kDivisoria = 22;
const int kNumero = 36; /* os botões de 1 a 8 do overlay */
const int kCorte = 40;  /* CORTAR, FUSÃO, MOVER, TELA PRETA */
const int kLarguraDasTiras = 2 * BWMedidorDeMistura::kLargura + 6; /* MASTER e REC */

/* Cores e medidas do desenho aprovado (entregas/2.1) */
const char *const kEstilo = R"(
#bwMesa { background: #06080D; }
#bwMesa QWidget { font-family: 'Inter', 'Open Sans', 'Segoe UI', Arial, sans-serif; }
#bwMesa QLabel { color: #F5F1EA; background: transparent; }
#bwMesa #bwNome { font-family: 'Michroma', 'Inter', sans-serif; font-size: 14px; font-weight: 400; letter-spacing: 2px; }
#bwMesa #bwColecao, #bwMesa #bwEstado { color: #9AA3B2; font-size: 13px; }
#bwMesa #bwEstado[alerta="true"] { color: #FFB547; font-weight: 700; }
#bwMesa QPushButton {
	background: #11141B; color: #F5F1EA; border: 1px solid #2A2F3A; border-radius: 6px;
	padding: 8px 14px; font-size: 13px; font-weight: 600; min-height: 18px;
}
#bwMesa QPushButton:hover { border-color: #5B6478; }
#bwMesa #bwFila > QPushButton { margin: 0; padding: 0 14px; min-height: 36px; max-height: 36px; }
#bwMesa QPushButton#bwFormato { background: #11141B; border: none; border-radius: 6px; padding: 9px 14px; }
#bwMesa QPushButton#bwFormato:checked { background: #F5F1EA; color: #06080D; }
#bwMesa QPushButton#bwGravar[ativo="true"], #bwMesa QPushButton#bwMultRec[ativo="true"] { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwMesa QPushButton#bwTransmitir[ativo="true"] { background: #C4262E; color: #FFFFFF; border-color: #C4262E; }
#bwMesa QPushButton#bwCortar {
	background: #FFB547; color: #06080D; border: none; border-radius: 8px; font-size: 20px; font-weight: 800;
	min-height: 20px; max-height: 4000px;
}
#bwMesa QPushButton#bwCortar:pressed { background: #E09A30; }
#bwMesa QPushButton#bwFusao {
	background: #06080D; color: #FFB547; border: 1px solid #FFB547; border-radius: 8px; font-size: 15px;
	font-weight: 700; min-height: 18px; max-height: 4000px;
}
#bwMesa QPushButton#bwPainelBotao { background: #06080D; color: #B4B8C2; border: 1px solid #4A5060; }
#bwMesa QPushButton#bwPainelBotao:checked { color: #CFF5E2; border-color: #7FE0B0; }
#bwMesa #bwPainel { background: #11141B; border-radius: 6px; }
#bwMesa #bwPainelTitulo { font-size: 16px; font-weight: 600; }
#bwMesa #bwPainelVazio { color: #B4B8C2; font-size: 13px; }
#bwMesa #bwSomNome { font-size: 13px; font-weight: 500; }
#bwMesa QPushButton#bwSomBotao {
	background: #11141B; border: 1px solid #4A5060; padding: 0; font-size: 13px;
	min-height: 38px; max-height: 38px; min-width: 74px; max-width: 74px;
}
#bwMesa QPushButton#bwSomBotao[mudo="false"] { background: #123325; color: #CFF5E2; border-color: #7FE0B0; }
#bwMesa QPushButton#bwSomBotao[mudo="true"] { background: #06080D; color: #B4B8C2; border-color: #4A5060; }
#bwMesa #bwAdicionar { background: #06080D; }
#bwMesa #bwTitulo { font-size: 28px; font-weight: 600; }
#bwMesa #bwDica { color: #B4B8C2; font-size: 16px; }
#bwMesa #bwRecado { color: #FFB547; font-size: 15px; font-weight: 700; }
#bwMesa QPushButton#bwVoltar { background: #06080D; border: 1px solid #4A5060; padding: 12px 20px; font-size: 15px; }
#bwMesa QPushButton#bwTipo {
	background: #11141B; border: none; text-align: left; padding: 0 20px; font-size: 16px;
	min-height: 56px; max-height: 56px; min-width: 220px; max-width: 220px;
}
#bwMesa QPushButton#bwTipo:checked { background: #FFB547; color: #06080D; }
#bwMesa QPushButton#bwEscolher { background: #06080D; color: #FFB547; border: 1px solid #FFB547; padding: 12px 18px; font-size: 15px; }
#bwMesa #bwRolagem, #bwMesa #bwMiolo { background: #06080D; }
#bwMesa #bwCartao { background: #11141B; border-radius: 6px; }
#bwMesa #bwCartaoNome { font-size: 15px; font-weight: 600; }
#bwMesa #bwCartaoDetalhe { color: #B4B8C2; font-size: 13px; }
#bwMesa QPushButton#bwCartaoBotao {
	background: #11141B; color: #FFB547; border: 1px solid #FFB547; padding: 0; font-size: 15px; font-weight: 700;
	min-height: 44px; max-height: 44px; min-width: 110px; max-width: 110px;
}
#bwMesa QPushButton#bwCartaoBotao[naMesa="true"] { background: #FFB547; color: #06080D; }
#bwMesa QPushButton#bwCartaoBotao[tirar="true"] { background: #C4262E; color: #FFFFFF; border-color: #C4262E; }
#bwMesa QLineEdit#bwRenomear {
	background: #06080D; color: #F5F1EA; border: 1px solid #FFB547; border-radius: 4px;
	padding: 0 6px; font-size: 14px; font-weight: 600;
}
#bwMesa #bwPergunta { color: #FFB547; font-size: 12px; font-weight: 700; }
#bwMesa QPushButton#bwSim { background: #C4262E; color: #FFFFFF; border-color: #C4262E; }
#bwMesa #bwAviso {
	background: #11141B; border-radius: 8px; padding: 16px; font-size: 17px; font-weight: 600;
}
#bwMesa #bwAlerta { background: #11141B; border: 1px solid #FFB547; border-radius: 6px; }
#bwMesa #bwAlerta QLabel { color: #FFB547; font-size: 14px; font-weight: 700; }
#bwMesa #bwVideo { background: #11141B; border: 2px solid #2A2F3A; }
#bwMesa #bwVideo[estado="ar"] { border-color: #C4262E; }
#bwMesa #bwVideo[estado="previa"] { border-color: #7FE0B0; }
#bwMesa #bwVideo[selecionada="true"] { border-style: dashed; border-color: #FFB547; }
#bwMesa #bwVideo[selecionada="true"][estado="ar"] { border-style: dashed; border-color: #C4262E; }
#bwMesa #bwVideo[selecionada="true"][estado="previa"] { border-style: dashed; border-color: #7FE0B0; }
#bwMesa #bwFaixa { background: #11141B; }
#bwMesa #bwFaixa[estado="ar"] { background: #C4262E; }
#bwMesa #bwFaixa[estado="previa"] { background: #7FE0B0; }
#bwMesa #bwFaixa QLabel { font-size: 13px; font-weight: 700; color: #F5F1EA; }
#bwMesa #bwFaixa[estado="previa"] QLabel { color: #06080D; }
)";

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

void Repintar(QWidget *w)
{
	w->style()->unpolish(w);
	w->style()->polish(w);
	w->update();
}

bool DefinirTransicao(const char *id)
{
	bool achou = false;
	obs_frontend_source_list lista = {};
	obs_frontend_get_transitions(&lista);

	for (size_t i = 0; i < lista.sources.num; i++) {
		obs_source_t *t = lista.sources.array[i];
		const char *tid = obs_source_get_unversioned_id(t);

		if (tid && strcmp(tid, id) == 0) {
			obs_frontend_set_current_transition(t);
			achou = true;
			break;
		}
	}

	obs_frontend_source_list_free(&lista);
	return achou;
}

/* 3.12c (desenho MesaNova): a divisória entre as telas de cima e as fontes. Arrasta-se com o mouse (ou o dedo);
 * com o foco nela, as setas para cima e para baixo fazem o mesmo. */
class BWDivisoriaDaMesa : public QWidget {
public:
	/* emPe: a divisória é vertical e muda larguras */
	BWDivisoriaDaMesa(QWidget *pai, std::function<void(int)> aoMover_, bool emPe_ = false)
		: QWidget(pai), aoMover(std::move(aoMover_)), emPe(emPe_)
	{
		if (emPe) {
			setFixedWidth(14);
		} else {
			setFixedHeight(14);
		}
		setCursor(emPe ? Qt::SizeHorCursor : Qt::SizeVerCursor);
		setFocusPolicy(Qt::TabFocus);
		const QString dica = QString::fromUtf8(emPe ? "arraste para mudar a largura das telas" : "arraste para mudar a altura das telas");
		setAccessibleName(QString::fromUtf8("Divisória: ") + dica);
		setToolTip(dica.left(1).toUpper() + dica.mid(1));
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter pintor(this);
		const QColor pega = hasFocus() ? QColor(0x3F, 0xD0, 0xE0) : QColor(0x8A, 0x90, 0xA0);
		if (emPe) {
			pintor.fillRect(width() / 2 - 1, 0, 2, height(), QColor(0x4A, 0x50, 0x60));
			pintor.fillRect(width() / 2 - 2, height() / 2 - 30, 4, 60, pega);
			return;
		}
		pintor.fillRect(0, height() / 2 - 1, width(), 2, QColor(0x4A, 0x50, 0x60));
		pintor.fillRect(width() / 2 - 30, height() / 2 - 2, 60, 4, pega);
	}
	int Onde(QMouseEvent *evento) const
	{
		const QPoint ponto = evento->globalPosition().toPoint();
		return emPe ? ponto.x() : ponto.y();
	}
	void mousePressEvent(QMouseEvent *evento) override { ultimoY = Onde(evento); }
	void mouseMoveEvent(QMouseEvent *evento) override
	{
		const int y = Onde(evento);
		if (y != ultimoY && aoMover) {
			aoMover(y - ultimoY);
			ultimoY = y;
		}
	}
	void keyPressEvent(QKeyEvent *evento) override
	{
		if (evento->key() == (emPe ? Qt::Key_Left : Qt::Key_Up) && aoMover) {
			aoMover(-20);
		} else if (evento->key() == (emPe ? Qt::Key_Right : Qt::Key_Down) && aoMover) {
			aoMover(20);
		} else {
			QWidget::keyPressEvent(evento);
		}
	}

private:
	std::function<void(int)> aoMover;
	int ultimoY = 0;
	bool emPe = false;
};

QString Duracao(qint64 inicio)
{
	qint64 s = std::max<qint64>(0, QDateTime::currentSecsSinceEpoch() - inicio);
	return QString("%1:%2:%3")
		.arg(s / 3600, 2, 10, QChar('0'))
		.arg((s / 60) % 60, 2, 10, QChar('0'))
		.arg(s % 60, 2, 10, QChar('0'));
}

} // namespace

/* ------------------------------------------------------------------------- */

BWVideo::BWVideo(Tipo tipo_, QWidget *parent) : QFrame(parent), tipo(tipo_)
{
	setObjectName("bwVideo");

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(2, 2, 2, 2);
	coluna->setSpacing(0);

	faixa = new QWidget(this);
	faixa->setObjectName("bwFaixa");
	faixa->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout *linha = new QHBoxLayout(faixa);
	linha->setContentsMargins(10, 5, 10, 5);
	linha->setSpacing(8);

	esquerda = new QLabel(faixa);
	direita = new QLabel(faixa);
	esquerda->setObjectName(tipo == Tipo::NoAr ? "bwNoArPalavra" : (tipo == Tipo::Previa ? "bwPreviaPalavra" : "bwFonteNumero"));
	direita->setObjectName(tipo == Tipo::NoAr ? "bwNoArNome" : (tipo == Tipo::Previa ? "bwPreviaNome" : "bwFonteNome"));
	linha->addWidget(esquerda);
	if (tipo == Tipo::Fonte) {
		linha->addWidget(direita, 1);
		/* D2: no canto da faixa, a duração, o "faltam" e o sinal de repetir da mídia */
		canto = new QLabel(faixa);
		canto->setObjectName("bwFonteCanto");
		canto->setStyleSheet("color: #B8BEC9; font-size: 12px;");
		canto->hide();
		linha->addWidget(canto);
	} else {
		linha->addStretch(1);
		/* D2: "Entra a partir de 0:35" */
		meio = new QLabel(faixa);
		meio->setObjectName("bwRecadoDoMeio");
		meio->setStyleSheet("color: #06080D; font-size: 13px; font-weight: 700;");
		meio->hide();
		linha->addWidget(meio);
		linha->addStretch(1);
		linha->addWidget(direita);
	}

	tela = new OBSQTDisplay(this);
	tela->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	tela->setMinimumSize(16, 9);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	setMinimumSize(48, 48);
	if (tipo == Tipo::Fonte) {
		/* a largura do quadro vem do formato, nunca do tamanho do nome */
		direita->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		direita->setMinimumWidth(0);
	}
	tela->SetDisplayBackgroundColor(QColor(6, 8, 13));
	tela->installEventFilter(this);

	/* 3.12b: nos quadros de fonte e na PRÉVIA a imagem divide o lugar com a capa (mídia parada, arquivo sumido) */
	QWidget *imagem = tela;
	if (tipo == Tipo::Fonte || tipo == Tipo::Previa) {
		QWidget *miolo = new QWidget(this);
		miolo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
		miolo->setMinimumSize(16, 9);
		pilhaDaImagem = new QStackedLayout(miolo);
		pilhaDaImagem->setContentsMargins(0, 0, 0, 0);
		capa = new BWCapa(miolo);
		capa->installEventFilter(this);
		pilhaDaImagem->addWidget(tela);
		pilhaDaImagem->addWidget(capa);
		if (tipo == Tipo::Fonte) {
			/* D6: pergunta de excluir fonte que está no ar, em cima do próprio quadro */
			painelNoAr = new QWidget(miolo);
			painelNoAr->setObjectName("bwPerguntaNoAr");
			painelNoAr->setAttribute(Qt::WA_StyledBackground, true);
			painelNoAr->setStyleSheet(
				"#bwPerguntaNoAr { background: #1a0d10; }"
				"#bwPerguntaNoAr QLabel { color: #ff5a5a; font-weight: 700; font-size: 11px; }"
				"#bwPerguntaNoAr QPushButton { font-size: 11px; padding: 0 4px; border-radius: 4px; min-height: 0; }"
				"#bwPerguntaTirar { background: #d92c2c; color: #ffffff; border: 0; font-weight: 700; }"
				"#bwPerguntaCancelar { background: #232a36; color: #e6e9ef; border: 1px solid #3a4352; }");
			QVBoxLayout *colunaNoAr = new QVBoxLayout(painelNoAr);
			colunaNoAr->setContentsMargins(4, 2, 4, 2);
			colunaNoAr->setSpacing(2);
			QLabel *aviso = new QLabel(QString::fromUtf8("Está no ar"), painelNoAr);
			aviso->setAlignment(Qt::AlignCenter);
			avisoNoAr = aviso;
			QPushButton *tirar = new QPushButton(QString::fromUtf8("Tirar do ar e excluir"), painelNoAr);
			tirar->setObjectName("bwPerguntaTirar");
			QPushButton *cancelar = new QPushButton(QString::fromUtf8("Cancelar"), painelNoAr);
			cancelar->setObjectName("bwPerguntaCancelar");
			for (QPushButton *botao : {tirar, cancelar}) {
				botao->setFocusPolicy(Qt::NoFocus); /* Enter não confirma sozinho */
				botao->setAutoDefault(false);
				botao->setDefault(false);
				botao->setMinimumWidth(0);
				botao->setFixedHeight(22);
				botao->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
				botao->setCursor(Qt::PointingHandCursor);
			}
			colunaNoAr->addStretch(1);
			colunaNoAr->addWidget(aviso);
			colunaNoAr->addWidget(tirar);
			colunaNoAr->addWidget(cancelar);
			colunaNoAr->addStretch(1);
			connect(tirar, &QPushButton::clicked, this, &BWVideo::TirarDoArEExcluir);
			connect(cancelar, &QPushButton::clicked, this, &BWVideo::CancelarNoAr);
			pilhaDaImagem->addWidget(painelNoAr);
		}
		pilhaDaImagem->setCurrentWidget(tela);
		imagem = miolo;
	}

	if (tipo == Tipo::Miniatura) {
		coluna->setContentsMargins(0, 0, 0, 0);
		coluna->addWidget(imagem, 1);
		faixa->hide();
		setObjectName("bwMiniatura");
	} else if (tipo == Tipo::Fonte) {
		coluna->addWidget(imagem, 1);
		linhaDaMidia = new BWLinhaDaMidia(this);
		coluna->addWidget(linhaDaMidia);
		coluna->addWidget(faixa);
		/* 3.12c (desenho MesaNova): os números de 1 a 8 embaixo de cada fonte. Tocar marca o número para
		 * a fonte; tocar no marcado desmarca. Nada daqui vai para o ar: isso é na faixa OVERLAY (dono, 27/12). */
		linhaDosNumeros = new QWidget(this);
		QHBoxLayout *linhaN = new QHBoxLayout(linhaDosNumeros);
		linhaN->setContentsMargins(5, 0, 5, 5);
		linhaN->setSpacing(2);
		for (int n = 1; n <= 8; n++) {
			QPushButton *botao = new QPushButton(QString::number(n), linhaDosNumeros);
			botao->setFixedHeight(26);
			botao->setMinimumWidth(0);
			botao->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			botao->setFocusPolicy(Qt::NoFocus);
			botao->setCursor(Qt::PointingHandCursor);
			connect(botao, &QPushButton::clicked, this, [this, n]() { emit NumeroTocado(n); });
			linhaN->addWidget(botao, 1);
			numeros[n - 1] = botao;
		}
		coluna->addWidget(linhaDosNumeros);
		PintarNumeros(0, false);
		/* imagem de pelo menos uns 90 pontos de altura, mais o nome e os números */
		setMinimumSize(48, 156);
		setCursor(Qt::PointingHandCursor);
		setAcceptDrops(true);
	} else {
		coluna->addWidget(faixa);
		coluna->addWidget(imagem, 1);
	}

	auto ligar = [this](OBSQTDisplay *janela) {
		obs_display_add_draw_callback(janela->GetDisplay(), BWVideo::Desenhar, this);
		obs_display_set_enabled(janela->GetDisplay(), imagemLigada && !pausado && !capaNaTela);
	};
	connect(tela, &OBSQTDisplay::DisplayCreated, this, ligar);

	DefinirEstado(tipo == Tipo::NoAr ? "ar" : (tipo == Tipo::Previa ? "previa" : ""));
}

BWVideo::~BWVideo()
{
	obs_display_remove_draw_callback(tela->GetDisplay(), BWVideo::Desenhar, this);
	DefinirFonte(nullptr);
}

OBSSource BWVideo::Fonte()
{
	std::lock_guard<std::mutex> guarda(trava);
	return OBSGetStrongRef(fonte);
}

void BWVideo::DefinirFonte(obs_source_t *nova)
{
	OBSSource antiga = Fonte();
	obs_source_t *ponteiroAntigo = antiga;

	if (ponteiroAntigo == nova) {
		return;
	}

	/* "mostrando" mantém a fonte viva (câmera aberta, vídeo andando) enquanto aparece na mesa */
	if (nova) {
		obs_source_inc_showing(nova);
	}

	{
		std::lock_guard<std::mutex> guarda(trava);
		fonte = nova ? OBSGetWeakRef(nova) : OBSWeakSource();
	}

	if (ponteiroAntigo) {
		obs_source_dec_showing(ponteiroAntigo);
	}
}

void BWVideo::DefinirFonteDona(obs_source_t *nova)
{
	OBSSource antiga = dona;
	DefinirFonte(nova);
	dona = nova;
}

void BWVideo::DefinirTextos(const QString &textoEsquerda, const QString &textoDireita)
{
	if (esquerda->text() != textoEsquerda) {
		esquerda->setText(textoEsquerda);
	}
	if (direita->text() != textoDireita) {
		direita->setText(textoDireita);
	}
}

void BWVideo::DefinirEstado(const char *estado)
{
	const QString novo = QString::fromLatin1(estado);

	if (property("estado").toString() == novo && property("estado").isValid()) {
		return;
	}

	setProperty("estado", novo);
	faixa->setProperty("estado", novo);
	Repintar(this);
	Repintar(faixa);
	Repintar(esquerda);
	Repintar(direita);
}

bool BWVideo::TemTela() const
{
	return tela->GetDisplay() != nullptr;
}

QSize BWVideo::TamanhoDaTela() const
{
	return tela->size();
}

/* A tela de vídeo não nasceu (a janela ainda não estava exposta quando ela tentou): esconder e mostrar de novo
 * faz o programa tentar outra vez. Não mexe na fonte nem no que está no ar. */
void BWVideo::RefazerTela()
{
	tela->hide();
	tela->show();
	tela->update();
	AcertarTela();
}

void BWVideo::AcertarTela()
{
	if (tela->GetDisplay()) {
		obs_display_set_enabled(tela->GetDisplay(), imagemLigada && !pausado && !capaNaTela);
	}
}

void BWVideo::LigarImagem(bool ligar)
{
	imagemLigada = ligar;
	AcertarTela();
}

void BWVideo::Pausar(bool pausar)
{
	pausado = pausar;
	AcertarTela();
}

/* Com a capa na frente a imagem viva deste quadro não é desenhada (menos trabalho para a placa de vídeo). */
void BWVideo::MostrarCapa(bool mostrar)
{
	if (!capa || !pilhaDaImagem || mostrar == capaNaTela) {
		return;
	}
	capaNaTela = mostrar;
	if (perguntando) {
		return; /* a pergunta do D6 está na frente; ao fechar, volta para a capa ou para a imagem */
	}
	if (mostrar) {
		AcertarTela();
		pilhaDaImagem->setCurrentWidget(capa);
	} else {
		pilhaDaImagem->setCurrentWidget(tela);
		AcertarTela();
	}
}

bool BWVideo::UltimoToque(double &x, double &y) const
{
	x = toqueX;
	y = toqueY;
	return toqueX >= 0.0 && toqueY >= 0.0;
}

void BWVideo::PorEmbaixo(QWidget *barra)
{
	if (QBoxLayout *coluna = qobject_cast<QBoxLayout *>(layout())) {
		barra->setParent(this);
		coluna->addWidget(barra);
	}
}

/* o que o quadro gasta de altura fora da imagem: borda, faixa do nome e as barras que estão à vista */
int BWVideo::AlturaForaDaImagem() const
{
	const QBoxLayout *coluna = qobject_cast<const QBoxLayout *>(layout());
	int soma = 4;
	for (int i = 0; coluna && i < coluna->count(); i++) {
		const QWidget *peca = coluna->itemAt(i)->widget();
		if (peca && coluna->stretch(i) == 0 && !peca->isHidden()) {
			soma += std::max(peca->minimumHeight(), peca->sizeHint().height());
		}
	}
	return soma;
}

void BWVideo::DefinirRecadoDoMeio(const QString &texto)
{
	if (!meio || (meio->text() == texto && meio->isVisible() == !texto.isEmpty())) {
		return;
	}
	meio->setText(texto);
	meio->setVisible(!texto.isEmpty());
}

void BWVideo::DefinirProgresso(double parte)
{
	if (linhaDaMidia) {
		linhaDaMidia->Definir(parte);
	}
}

void BWVideo::DefinirCanto(const QString &texto, bool alerta)
{
	if (!canto) {
		return;
	}
	if (canto->text() != texto) {
		canto->setText(texto);
	}
	if (canto->isVisible() == texto.isEmpty()) {
		canto->setVisible(!texto.isEmpty());
	}
	/* a faixa do quadro muda de cor com o estado (vermelha no ar, verde na prévia): o texto do canto acompanha, para
	 * continuar legível. Nos últimos 10 s no ar fica em negrito. */
	const QString estado = property("estado").toString();
	const QString cor = estado == "ar" ? "#FFFFFF" : (estado == "previa" ? "#06080D" : "#B8BEC9");
	const QString pintura = QString("color: %1; font-size: 12px; font-weight: %2;").arg(cor, QString(alerta ? "800" : "600"));
	if (pintura != cantoPintado) {
		cantoPintado = pintura;
		canto->setStyleSheet(pintura);
	}
}

void BWVideo::PerguntarNoAr(bool mostrar, const QString &texto)
{
	if (avisoNoAr && mostrar) {
		/* uma fonte: "Está no ar". Várias marcadas: a mesa diz quantas, e a resposta vale para o conjunto. */
		avisoNoAr->setText(texto.isEmpty() ? QString::fromUtf8("Está no ar") : texto);
	}
	if (!painelNoAr || !pilhaDaImagem || mostrar == perguntando) {
		return;
	}
	perguntando = mostrar;
	if (mostrar) {
		pilhaDaImagem->setCurrentWidget(painelNoAr);
	} else {
		pilhaDaImagem->setCurrentWidget(capaNaTela && capa ? static_cast<QWidget *>(capa) : static_cast<QWidget *>(tela));
		AcertarTela();
	}
}

void BWVideo::Selecionar(bool sim)
{
	if (property("selecionada").toBool() == sim && property("selecionada").isValid()) {
		return;
	}
	setProperty("selecionada", sim);
	Repintar(this);
}

void BWVideo::PermitirArrastar(bool permitir, int indiceNaMesa)
{
	arrastavel = permitir;
	indice = indiceNaMesa;
}

void BWVideo::PintarNumeros(int meu, bool noAr)
{
	/* cores do desenho: livre = fio cinza; escolhido = âmbar; no ar = vermelho cheio */
	static const char *const livre =
		"QPushButton { padding: 0; border: 1px solid #4A5060; border-radius: 4px; background: transparent; color: #B4B8C2; font-size: 13px; font-weight: 700; }";
	static const char *const escolhido =
		"QPushButton { padding: 0; border: 2px solid #FFB547; border-radius: 4px; background: transparent; color: #FFB547; font-size: 13px; font-weight: 700; }";
	static const char *const ar =
		"QPushButton { padding: 0; border: 1px solid #C4262E; border-radius: 4px; background: #C4262E; color: #FFFFFF; font-size: 13px; font-weight: 700; }";
	for (int n = 1; n <= 8; n++) {
		QPushButton *botao = numeros[n - 1];
		if (!botao) {
			continue;
		}
		const bool eMeu = n == meu;
		botao->setStyleSheet(eMeu ? (noAr ? ar : escolhido) : livre);
		botao->setAccessibleName(eMeu ? (noAr ? QString::fromUtf8("Overlay %1: este input está NO AR por cima").arg(n)
						      : QString::fromUtf8("Overlay %1: escolhido para este input; toque para desmarcar").arg(n))
					      : QString::fromUtf8("Overlay %1").arg(n));
	}
}

void BWVideo::Descrever(const QString &texto)
{
	if (accessibleName() != texto) {
		setAccessibleName(texto);
	}
}

/* Toque, arrasto e botão direito, venham da imagem viva, da capa ou da moldura.
 * Devolve true quando o evento já foi tratado aqui. */
bool BWVideo::Rato(QEvent *evento)
{
	if (evento->type() == QEvent::ContextMenu) {
		emit MenuPedido(static_cast<QContextMenuEvent *>(evento)->globalPos());
		return true;
	}

	QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
	switch (evento->type()) {
	case QEvent::MouseButtonPress:
		if (rato->button() != Qt::LeftButton) {
			return false;
		}
		{
			/* D4 (conta-gotas): guarda onde foi o toque dentro da imagem (a imagem cabe inteira no quadro, com faixas) */
			toqueX = toqueY = -1.0;
			OBSSource origem = Fonte();
			const double lf = origem ? double(obs_source_get_width(origem)) : 0.0;
			const double af = origem ? double(obs_source_get_height(origem)) : 0.0;
			const double lt = double(tela->width()), at = double(tela->height());
			if (lf > 0 && af > 0 && lt > 0 && at > 0) {
				const double escala = std::min(lt / lf, at / af);
				const double x0 = (lt - lf * escala) / 2.0, y0 = (at - af * escala) / 2.0;
				const double px = (rato->position().x() - x0) / (lf * escala);
				const double py = (rato->position().y() - y0) / (af * escala);
				if (px >= 0.0 && px <= 1.0 && py >= 0.0 && py <= 1.0) {
					toqueX = px;
					toqueY = py;
				}
			}
		}
		if (!arrastavel) {
			emit Tocado();
			return true; /* tratado: solto, o mesmo clique chegava de novo pela moldura e valia por dois */
		}
		apertado = true;
		pontoDoToque = rato->globalPosition().toPoint();
		return false;
	case QEvent::MouseMove:
		if (apertado && arrastavel && (rato->buttons() & Qt::LeftButton) &&
		    (rato->globalPosition().toPoint() - pontoDoToque).manhattanLength() >= QApplication::startDragDistance() * 2) {
			apertado = false;
			QDrag *arrasto = new QDrag(this);
			QMimeData *dados = new QMimeData();
			dados->setData("application/x-bw-fonte", QByteArray::number(indice));
			arrasto->setMimeData(dados);
			arrasto->exec(Qt::MoveAction);
			return true;
		}
		return false;
	case QEvent::MouseButtonRelease:
		if (rato->button() == Qt::LeftButton && apertado) {
			apertado = false;
			emit Tocado();
		}
		return false;
	default:
		return false;
	}
}

bool BWVideo::eventFilter(QObject *alvo, QEvent *evento)
{
	if (alvo == tela || (capa && alvo == capa)) {
		switch (evento->type()) {
		case QEvent::MouseButtonPress:
		case QEvent::MouseMove:
		case QEvent::MouseButtonRelease:
		case QEvent::ContextMenu:
			if (Rato(evento)) {
				return true;
			}
			break;
		case QEvent::MouseButtonDblClick:
			if (!arrastavel) {
				emit Tocado();
				return true;
			}
			break;
		default:
			break;
		}
	}

	if (caixaNome && alvo == caixaNome) {
		if (evento->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(evento)->key() == Qt::Key_Escape) {
			TerminarRenomear(false);
			return true;
		}
		/* clicou fora sem dar Enter: o nome antigo fica */
		if (evento->type() == QEvent::FocusOut) {
			TerminarRenomear(false);
		}
	}

	return QFrame::eventFilter(alvo, evento);
}

void BWVideo::mousePressEvent(QMouseEvent *evento)
{
	Rato(evento);
	QFrame::mousePressEvent(evento);
}

void BWVideo::mouseMoveEvent(QMouseEvent *evento)
{
	if (!Rato(evento)) {
		QFrame::mouseMoveEvent(evento);
	}
}

void BWVideo::mouseReleaseEvent(QMouseEvent *evento)
{
	Rato(evento);
	QFrame::mouseReleaseEvent(evento);
}

void BWVideo::contextMenuEvent(QContextMenuEvent *evento)
{
	Rato(evento);
	evento->accept();
}

/* outro quadro de fonte arrastado para cima deste: a mesa muda a ordem. Arquivo do Windows passa direto para a mesa. */
void BWVideo::dragEnterEvent(QDragEnterEvent *evento)
{
	if (tipo == Tipo::Fonte && evento->mimeData()->hasFormat("application/x-bw-fonte")) {
		evento->acceptProposedAction();
	} else {
		evento->ignore();
	}
}

void BWVideo::dropEvent(QDropEvent *evento)
{
	if (tipo == Tipo::Fonte && evento->mimeData()->hasFormat("application/x-bw-fonte")) {
		evento->acceptProposedAction();
		emit Solta(evento->mimeData()->data("application/x-bw-fonte").toInt());
	} else {
		evento->ignore();
	}
}

void BWVideo::Renomear()
{
	if (tipo == Tipo::Fonte && podeRenomear && !caixaNome) {
		ComecarRenomear();
	}
}

void BWVideo::PermitirRenomear(bool permitir)
{
	podeRenomear = permitir;
	if (!permitir) {
		TerminarRenomear(false);
	}
}

/* Dois cliques no NOME da fonte abrem a caixa para trocar o nome. No resto do quadro, nada muda. */
void BWVideo::mouseDoubleClickEvent(QMouseEvent *evento)
{
	if (tipo == Tipo::Fonte && podeRenomear && !caixaNome) {
		const QPoint naFaixa = faixa->mapFrom(this, evento->pos());
		if (direita->geometry().contains(naFaixa)) {
			ComecarRenomear();
			return;
		}
	}

	if (!arrastavel) {
		emit Tocado();
	}
}

void BWVideo::ComecarRenomear()
{
	OBSSource atual = Fonte();
	if (!atual) {
		return;
	}

	caixaNome = new QLineEdit(QT_UTF8(obs_source_get_name(atual)), faixa);
	caixaNome->setObjectName("bwRenomear");
	caixaNome->setAccessibleName(QString::fromUtf8("Novo nome do input"));
	caixaNome->setMaxLength(60);
	caixaNome->setGeometry(direita->geometry());
	caixaNome->installEventFilter(this);
	connect(caixaNome, &QLineEdit::returnPressed, this, [this]() { TerminarRenomear(true); });
	caixaNome->show();
	caixaNome->selectAll();
	caixaNome->setFocus(Qt::MouseFocusReason);

	emit Renomeando(true);
}

void BWVideo::TerminarRenomear(bool guardar)
{
	if (!caixaNome) {
		return;
	}

	QLineEdit *caixa = caixaNome;
	caixaNome = nullptr;
	const QString novo = caixa->text().trimmed();
	caixa->removeEventFilter(this);
	caixa->hide();
	caixa->deleteLater();
	emit Renomeando(false);

	OBSSource atual = Fonte();
	if (!guardar || !atual || novo.isEmpty() || novo == QT_UTF8(obs_source_get_name(atual))) {
		return;
	}

	/* cenas e fontes dividem os nomes no programa: nome repetido não entra */
	OBSSourceAutoRelease repetida = obs_get_source_by_name(QT_TO_UTF8(novo));
	if (repetida) {
		emit Recado(QString::fromUtf8("Já existe um input chamado %1. O nome não mudou.").arg(novo));
		return;
	}

	blog(LOG_INFO, "[BW mesa] fonte renomeada: '%s' -> '%s'", obs_source_get_name(atual), QT_TO_UTF8(novo));
	obs_source_set_name(atual, QT_TO_UTF8(novo));
	direita->setText(novo);
	direita->setToolTip(novo);
	emit Renomeada();
}

/* Roda na thread de vídeo. Mostra o quadro inteiro, sem cortar borda. */
void BWVideo::Desenhar(void *dados, uint32_t cx, uint32_t cy)
{
	BWVideo *video = static_cast<BWVideo *>(dados);
	video->desenhos.fetch_add(1);
	OBSSource origem;
	uint32_t largura = 0;
	uint32_t altura = 0;

	if (video->tipo == Tipo::NoAr) {
		struct obs_video_info ovi;
		if (!obs_get_video_info(&ovi)) {
			return;
		}
		largura = ovi.base_width;
		altura = ovi.base_height;
	} else {
		origem = video->Fonte();
		if (!origem) {
			return;
		}
		largura = obs_source_get_width(origem);
		altura = obs_source_get_height(origem);
	}

	if (!largura || !altura || !cx || !cy) {
		return;
	}

	const float escala = std::min(float(cx) / float(largura), float(cy) / float(altura));
	const int novaLargura = std::max(1, int(float(largura) * escala));
	const int novaAltura = std::max(1, int(float(altura) * escala));
	const int x = (int(cx) - novaLargura) / 2;
	const int y = (int(cy) - novaAltura) / 2;

	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport(x, y, novaLargura, novaAltura);
	gs_ortho(0.0f, float(largura), 0.0f, float(altura), -100.0f, 100.0f);

	if (origem) {
		obs_source_video_render(origem);
	} else {
		obs_render_main_texture();
	}

	gs_viewport_pop();
	gs_projection_pop();
}

/* ------------------------------------------------------------------------- */

BWBotao::BWBotao(const QString &texto, bool cheio_, QWidget *parent) : QAbstractButton(parent), cheio(cheio_)
{
	setText(texto);
	setAccessibleName(texto);
	setCursor(Qt::PointingHandCursor);
	/* sem foco de teclado: Enter e as teclas 1 a 8 são da mesa, não do botão */
	setFocusPolicy(Qt::NoFocus);
}

QSize BWBotao::sizeHint() const
{
	return QSize(120, cheio ? 56 : 44);
}

void BWBotao::DefinirCores(const QColor &fundo, const QColor &borda, const QColor &texto, int tamanhoDaLetra)
{
	coresProprias = true;
	corFundo = fundo;
	corBorda = borda;
	corTexto = texto;
	tamanhoLetra = tamanhoDaLetra;
	update();
}

/* Cores do desenho aprovado: âmbar cheio na ação principal, contorno âmbar na segunda */
void BWBotao::paintEvent(QPaintEvent *)
{
	QPainter pintor(this);
	pintor.setRenderHint(QPainter::Antialiasing, true);

	const QRectF quadro = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	const QColor ambar = isDown() ? QColor(0xE0, 0x9A, 0x30) : QColor(0xFF, 0xB5, 0x47);
	const QColor fundo(0x06, 0x08, 0x0D);

	if (coresProprias) {
		pintor.setPen(QPen(corBorda, 1.0));
		pintor.setBrush(isDown() ? corFundo.lighter(130) : corFundo);
		pintor.drawRoundedRect(quadro, 6.0, 6.0);

		QFont letraPropria("Inter");
		letraPropria.setPixelSize(tamanhoLetra);
		letraPropria.setWeight(QFont::DemiBold);
		pintor.setFont(letraPropria);
		pintor.setPen(corTexto);
		pintor.drawText(rect(), Qt::AlignCenter, text());
		return;
	}

	if (cheio) {
		pintor.setPen(Qt::NoPen);
		pintor.setBrush(ambar);
	} else {
		pintor.setPen(QPen(ambar, 1.0));
		pintor.setBrush(isDown() ? QColor(0x1B, 0x1F, 0x29) : fundo);
	}
	pintor.drawRoundedRect(quadro, 6.0, 6.0);

	QFont letra("Inter");
	letra.setPixelSize(cheio ? 20 : 15);
	letra.setWeight(QFont::Bold);
	/* botão estreito ou texto comprido ("VOLTAR IMAGEM"): a letra diminui até caber inteira */
	while (letra.pixelSize() > 10 && QFontMetrics(letra).horizontalAdvance(text()) > width() - 12) {
		letra.setPixelSize(letra.pixelSize() - 1);
	}
	pintor.setFont(letra);
	pintor.setPen(cheio ? fundo : ambar);
	pintor.drawText(rect(), Qt::AlignCenter, text());
}

/* ------------------------------------------------------------------------- */

void BWMesa::Instalar(QMainWindow *janela)
{
	QWidget *central = janela ? janela->centralWidget() : nullptr;
	QBoxLayout *coluna = central ? qobject_cast<QBoxLayout *>(central->layout()) : nullptr;

	if (!coluna) {
		blog(LOG_WARNING, "[BW mesa] janela principal diferente do esperado; a mesa fica desligada");
		return;
	}

	BWMesa *mesa = new BWMesa(janela);
	coluna->insertWidget(0, mesa, 1);
	mesa->hide();
}

/* MEDIDA DE BANCADA (27/12): quanto cada peça da janela pede de tamanho mínimo. Só roda com ControleDeBancada=true
 * e só escreve no registro: é a régua para a mesa caber em 1280 x 680 livres. Não muda nada na tela. */
static void BWMedirMinimos(QWidget *raiz, const char *quando)
{
	config_t *ajustes = obs_frontend_get_user_config(); /* vem vazio depois que o programa corta a ligação: conferir sempre */
	if (!raiz || !ajustes || !config_get_bool(ajustes, "BWEstudio", "ControleDeBancada")) {
		return;
	}
	QWidget *janela = raiz->window();
	const QSize pede = janela->minimumSizeHint().expandedTo(janela->minimumSize());
	blog(LOG_INFO, "[BW medida] %s: a janela pede no minimo %d x %d e esta com %d x %d", quando, pede.width(), pede.height(),
	     janela->width(), janela->height());
	std::function<void(QWidget *, int)> desce = [&](QWidget *peca, int fundo) {
		if (!peca->isVisible() || fundo > 7) {
			return;
		}
		const QSize minimo = peca->minimumSizeHint().expandedTo(peca->minimumSize());
		if (minimo.width() >= 160 || minimo.height() >= 120) {
			QString nome = peca->accessibleName();
			if (nome.isEmpty()) {
				nome = peca->objectName();
			}
			if (QAbstractButton *botao = qobject_cast<QAbstractButton *>(peca); botao && nome.isEmpty()) {
				nome = botao->text();
			}
			if (QLabel *rotulo = qobject_cast<QLabel *>(peca); rotulo && nome.isEmpty()) {
				nome = rotulo->text().left(30);
			}
			blog(LOG_INFO, "[BW medida] %s: %*s%s '%s' pede %d x %d (esta com %d x %d)", quando, fundo * 2, "",
			     peca->metaObject()->className(), nome.left(40).toUtf8().constData(), minimo.width(), minimo.height(), peca->width(),
			     peca->height());
		}
		for (QObject *filho : peca->children()) {
			if (QWidget *w = qobject_cast<QWidget *>(filho)) {
				desce(w, fundo + 1);
			}
		}
	};
	desce(raiz, 0);
}

BWMesa::BWMesa(QMainWindow *janela_) : QWidget(janela_->centralWidget()), janela(janela_)
{
	setObjectName("bwMesa");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstilo);
	setFocusPolicy(Qt::StrongFocus);

	/* as telas de trabalho abrem em janelas soltas (BWJanela): a mesa nunca sai da frente do operador */
	QVBoxLayout *inteira = new QVBoxLayout(this);
	inteira->setContentsMargins(0, 0, 0, 0);
	conteudo = new QWidget(this);
	inteira->addWidget(conteudo);

	QVBoxLayout *coluna = new QVBoxLayout(conteudo);
	coluna->setContentsMargins(16, 10, 16, 14);
	coluna->setSpacing(10);

	/* ----- linha de cima (dono, 28/12 09h41): Input, formato, Som e Ajustes à esquerda; GRAVAR, MULT REC e TRANSMITIR no
	 * canto direito, na mesma linha. O resto das telas mora no painel Ajustes, em blocos. ----- */
	fila = new BWFila(this);
	blocos = new BWAjustesBlocos(this);

	QLabel *nome = new QLabel(T("BW ESTÚDIO"), this);
	nome->setObjectName("bwNome");
	colecao = new QLabel(this);
	colecao->setObjectName("bwColecao");

	/* Montar cenas fica num menu: na linha principal o dono tocou sem querer e não achou a volta (3.12a) */
	QPushButton *mais = new QPushButton(T("Mais"), this);
	mais->setToolTip(T("Outras telas do programa"));
	QMenu *menuMais = new QMenu(mais);
	/* D3 (líder, 27/12 01h20): a tela de montagem do OBS sai do alcance do dono. "Mais > Montar cenas" e o F9 só
	 * existem na bancada de provas (ControleDeBancada=true); quem monta cena usa a tela nossa (3.13b). */
	const bool deBancada = config_get_bool(obs_frontend_get_user_config(), "BWEstudio", "ControleDeBancada");
	if (deBancada) {
		QAction *montar = menuMais->addAction(T("Montar cenas"));
		montar->setToolTip(T("Abre a tela de montagem. Lá, o botão Voltar para a mesa (ou F9) traz de volta."));
		connect(montar, &QAction::triggered, this, [this]() { MostrarMesa(false); });
	}
	mais->setMenu(menuMais);
	mais->setVisible(!menuMais->isEmpty());
	blog(LOG_INFO, "[BW mesa] tela de montagem do OBS: %s", deBancada ? "ao alcance (bancada de provas)" : "fora do alcance");

	QPushButton *maisFonte = new QPushButton(T("+ Input"), this);
	maisFonte->setAccessibleName(T("Adicionar input"));
	maisFonte->setToolTip(T("Câmeras e placas, tela e janelas, vídeos e imagens"));
	connect(maisFonte, &QPushButton::clicked, this, [this]() { MostrarAdicionarFonte(); });

	QPushButton *botaoCena = new QPushButton(T("Montar cena"), this);
	botaoCena->setToolTip(T("Junta câmeras, tela, Libras, logo e fundo numa cena só. Nada vai para o ar enquanto monta."));
	connect(botaoCena, &QPushButton::clicked, this, [this]() { MostrarMontarCena(); });

	QPushButton *botaoProjeto = new QPushButton(T("Projeto"), this);
	botaoProjeto->setToolTip(T("Leva o evento inteiro para outro computador, num arquivo só"));
	connect(botaoProjeto, &QPushButton::clicked, this, &BWMesa::MostrarProjeto);
	/* a cópia em outro disco avisa aqui, mesmo com a tela REC nunca aberta */
	if (BWRec *motorDoRec = BWRec::Instalar(static_cast<QMainWindow *>(obs_frontend_get_main_window()))) {
		connect(motorDoRec, &BWRec::Aviso, this, &BWMesa::Avisar);
	}
	QPushButton *botaoRec = new QPushButton(T("REC: pasta e formato"), this);
	botaoRec->setObjectName("bwPainelBotao");
	botaoRec->setToolTip(T("Qualidade, formato, nome e pasta da gravação"));
	botaoRec->setAccessibleName(T("Ajustes da gravação"));
	connect(botaoRec, &QPushButton::clicked, this, &BWMesa::MostrarRec);
	QPushButton *botaoTelas = new QPushButton(T("Saídas"), this);
	botaoTelas->setObjectName("bwPainelBotao");
	botaoTelas->setToolTip(T("O que aparece no telão, no palco e em cada tela ligada no computador"));
	botaoTelas->setAccessibleName(T("Saídas de vídeo"));
	connect(botaoTelas, &QPushButton::clicked, this, &BWMesa::MostrarTelas);
	/* cabo solto avisa na mesa, mesmo com a tela Saídas fechada */
	if (BWTelas *motorDasTelas = BWTelas::Instalar(static_cast<QMainWindow *>(obs_frontend_get_main_window()))) {
		connect(motorDasTelas, &BWTelas::Aviso, this, &BWMesa::Avisar);
	}

	QPushButton *ajustes = new QPushButton(T("Ajustes"), this);
	ajustes->setToolTip(T("Imagem, rotas de áudio, rotas de vídeo e evento"));
	connect(ajustes, &QPushButton::clicked, this, [this, ajustes]() { blocos->AbrirEm(ajustes); });
	QPushButton *botaoPrograma = new QPushButton(T("Programa"), this);
	botaoPrograma->setToolTip(T("Transmissão, som, atalhos e computador"));
	botaoPrograma->setAccessibleName(T("Ajustes do programa"));
	connect(botaoPrograma, &QPushButton::clicked, this, &BWMesa::MostrarAjustes);

	quadros = new QLabel(this);
	disco = new QLabel(this);
	rede = new QLabel(this);
	for (QLabel *estado : {quadros, disco, rede}) {
		estado->setObjectName("bwEstado");
		estado->setTextFormat(Qt::RichText);
	}

	gravar = new QPushButton(this);
	gravar->setObjectName("bwGravar");
	transmitir = new QPushButton(this);
	transmitir->setObjectName("bwTransmitir");
	/* números que mudam ficam com largura fixa (recurso "tnum" da Inter): o texto não dança */
	for (QWidget *numero : {static_cast<QWidget *>(quadros), static_cast<QWidget *>(disco), static_cast<QWidget *>(rede),
				static_cast<QWidget *>(gravar), static_cast<QWidget *>(transmitir)}) {
		QFont letra = numero->font();
		letra.setFeature("tnum", 1);
		numero->setFont(letra);
	}
	connect(gravar, &QPushButton::clicked, this, &BWMesa::AlternarGravacao);
	connect(transmitir, &QPushButton::clicked, this, &BWMesa::AlternarTransmissao);

	fila->PorNome(nome, colecao);
	fila->PorNaEsquerda(maisFonte);

	/* ----- formatos ----- */
	const char *const nomes[TotalDeFormatos] = {"Lado a lado", "Programa grande", "Mosaico", "Corte direto"};
	for (int i = 0; i < TotalDeFormatos; i++) {
		QPushButton *botao = new QPushButton(T(nomes[i]), this);
		botao->setObjectName("bwFormato");
		botao->setCheckable(true);
		botao->setAutoExclusive(true);
		connect(botao, &QPushButton::clicked, this, [this, i]() { DefinirFormato(Formato(i)); });
		botoesFormato[i] = botao;
		botao->hide(); /* quem aparece é o menu, com o nome do formato escolhido */
	}
	botaoFormato = new QPushButton(this);
	botaoFormato->setToolTip(T("Como a mesa se arruma na sua tela. Não muda nada no ar."));
	{
		QMenu *menu = new QMenu(botaoFormato);
		botaoFormato->setMenu(menu);
		connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
			menu->clear();
			for (QPushButton *alvo : botoesFormato) {
				QAction *item = menu->addAction(alvo->text());
				item->setCheckable(true);
				item->setChecked(alvo->isChecked());
				connect(item, &QAction::triggered, alvo, [alvo]() { alvo->click(); });
			}
		});
		for (QPushButton *botao : botoesFormato) {
			connect(botao, &QPushButton::toggled, this, [this, botao](bool marcado) {
				if (marcado) {
					botaoFormato->setText(botao->text());
					botaoFormato->setAccessibleName(T("Menu: Formato, ") + botao->text());
				}
			});
		}
	}
	fila->PorNaEsquerda(botaoFormato);
	/* painéis que ligam e desligam em qualquer formato (na primeira versão: Som) */
	botaoSom = new QPushButton(T("Som"), this);
	botaoSom->setObjectName("bwPainelBotao");
	botaoSom->setCheckable(true);
	botaoSom->setToolTip(T("Mostra ou esconde o som de cada input. O MASTER e o REC ficam sempre à vista."));
	connect(botaoSom, &QPushButton::clicked, this, [this](bool marcado) { LigarPainelSom(marcado); });
	fila->PorNaEsquerda(botaoSom);
	fila->PorNaEsquerda(ajustes);
	fila->PorNaEsquerda(mais);
	/* Som e rotas: uma tela dentro da janela da mesa (a tabela não cabe ao lado das imagens) */
	botaoRotas = new QPushButton(T("Abrir rotas"), this);
	botaoRotas->setAccessibleName(T("Rotas de áudio"));
	botaoRotas->setObjectName("bwPainelBotao");
	botaoRotas->setToolTip(T("Abre as rotas de som: que som vai para cada saída"));
	connect(botaoRotas, &QPushButton::clicked, this, [this]() {
		MostrarRotas();
	});
	/* noite de 28/12: o que entra no arquivo da gravação, e o bloco da reunião (Zoom, Teams, Meet) */
	QPushButton *botaoMistura = new QPushButton(T("Som da gravação"), this);
	botaoMistura->setObjectName("bwPainelBotao");
	botaoMistura->setAccessibleName(T("Som da gravação"));
	botaoMistura->setToolTip(T("Escolhe quais sons entram no arquivo da gravação"));
	connect(botaoMistura, &QPushButton::clicked, this, [this]() { BWMistura::Abrir(this); });
	QPushButton *botaoReuniao = new QPushButton(T("Reunião"), this);
	botaoReuniao->setObjectName("bwPainelBotao");
	botaoReuniao->setToolTip(T("Zoom, Teams e Meet: ouvir o remoto no fone e liberar para o PA"));
	connect(botaoReuniao, &QPushButton::clicked, this, &BWMesa::MostrarReuniao);
	/* o remoto falando no PA não pode ficar escondido dentro de Ajustes: botão vermelho na linha de cima */
	QPushButton *remotoNoPa = new QPushButton(T("REUNIÃO NO PA"), this);
	remotoNoPa->setToolTip(T("O som da reunião está saindo no PA. Toque para abrir a Reunião."));
	remotoNoPa->setStyleSheet("QPushButton { background: #C4262E; color: #FFFFFF; border-color: #C4262E; font-weight: 700; }");
	remotoNoPa->hide();
	connect(remotoNoPa, &QPushButton::clicked, this, &BWMesa::MostrarReuniao);
	fila->PorNaEsquerda(remotoNoPa);
	QTimer::singleShot(0, this, [this, botaoReuniao, remotoNoPa]() {
		if (!BWReuniao::Motor()) {
			return;
		}
		/* remoto no PA: o botão da mesa fica vermelho, mesmo com a janela da reunião fechada */
		const auto acertar = [this, botaoReuniao, remotoNoPa]() {
			const bool noPa = BWReuniao::Liberada();
			botaoReuniao->setText(noPa ? T("Reunião NO PA") : T("Reunião"));
			botaoReuniao->setStyleSheet(noPa ? "QPushButton { background: #C4262E; color: #FFFFFF; border-color: #C4262E; }" : "");
			remotoNoPa->setVisible(noPa);
			fila->Arrumar();
		};
		connect(BWReuniao::Motor(), &BWReuniao::Mudou, this, acertar);
		acertar();
	});
	/* Ajustar imagem: corte, zoom, cor e recorte de fundo da fonte que está na prévia */
	botaoAjustar = new QPushButton(T("Ajustar imagem"), this);
	botaoAjustar->setObjectName("bwPainelBotao");
	botaoAjustar->setToolTip(T("Corte, zoom, cor e recorte de fundo. Só vai para o ar em Aplicar no ar."));
	connect(botaoAjustar, &QPushButton::clicked, this, [this]() {
		OBSSourceAutoRelease naPrevia = obs_frontend_get_current_preview_scene();
		MostrarAjustar(naPrevia);
	});
	/* Vídeos: a lista que toca pela fonte Vídeos da mesa */
	botaoVideos = new QPushButton(T("Lista de vídeos"), this);
	botaoVideos->setAccessibleName(T("Vídeos"));
	botaoVideos->setObjectName("bwPainelBotao");
	botaoVideos->setToolTip(T("Abre a lista de vídeos"));
	connect(botaoVideos, &QPushButton::clicked, this, &BWMesa::MostrarVideos);
	QPushButton *botaoRotasDeVideo = new QPushButton(T("Abrir rotas"), this);
	botaoRotasDeVideo->setAccessibleName(T("Rotas de vídeo"));
	botaoRotasDeVideo->setObjectName("bwPainelBotao");
	botaoRotasDeVideo->setToolTip(T("Que imagem vai em cada saída: HDMI, placa e dock, e o externo (transmissão)"));
	connect(botaoRotasDeVideo, &QPushButton::clicked, this, &BWMesa::MostrarRotasDeVideo);
	/* PIP: uma fonte pequena por cima do que está no ar */
	botaoPip = new QPushButton(T("PIP"), this);
	botaoPip->setObjectName("bwPainelBotao");
	botaoPip->setToolTip(T("Imagem pequena de outro input por cima do que está no ar"));
	connect(botaoPip, &QPushButton::clicked, this, &BWMesa::MostrarPip);
	/* 3.16: GC, a tela dos oito números (nomes e artes por cima) */
	QPushButton *botaoGC = new QPushButton(T("GC"), this);
	botaoGC->setObjectName("bwPainelBotao");
	botaoGC->setToolTip(T("Nomes, cargos e logo por cima da imagem"));
	connect(botaoGC, &QPushButton::clicked, this, [this]() { MostrarGC(); });
	QPushButton *botaoCronometro = new QPushButton(T("Cronômetro"), this);
	botaoCronometro->setObjectName("bwPainelBotao");
	botaoCronometro->setToolTip(T("Contagem regressiva por cima da imagem"));
	connect(botaoCronometro, &QPushButton::clicked, this, &BWMesa::MostrarCronometro);
	/* Vinheta: vídeo curto que passa por cima na troca da prévia para o ar */
	botaoVinheta = new QPushButton(T("Vinheta"), this);
	botaoVinheta->setObjectName("bwPainelBotao");
	botaoVinheta->setToolTip(T("Troca o preview pelo que está no ar com uma vinheta animada"));
	connect(botaoVinheta, &QPushButton::clicked, this, [this]() {
		if (!vinheta) {
			vinheta = new BWVinhetaPainel(window());
		}
		vinheta->show();
		vinheta->raise();
		vinheta->activateWindow();
	});
	/* Controle remoto: Stream Deck e outros programas deste computador, com senha */
	botaoControle = new QPushButton(T("Controle remoto"), this);
	botaoControle->setAccessibleName(T("Controle remoto"));
	botaoControle->setObjectName("bwPainelBotao");
	botaoControle->setToolTip(T("Stream Deck e atalhos: desligado ou só neste PC, com senha"));
	connect(botaoControle, &QPushButton::clicked, this, [this]() {
		if (!controle) {
			controle = new BWControlePainel(window());
		}
		controle->show();
		controle->raise();
		controle->activateWindow();
	});
	/* o painel Ajustes, em blocos (dono, 28/12) */
	for (QPushButton *botao : {botaoAjustar, botaoCena, botaoPip, botaoGC, botaoCronometro, botaoVinheta}) {
		blocos->Por(BWAjustesBlocos::Imagem, botao);
	}
	/* as listas e os botões (dono, 28/12 16h51) */
	QPushButton *botaoMusicas = new QPushButton(T("Lista de áudio"), this);
	botaoMusicas->setObjectName("bwPainelBotao");
	botaoMusicas->setToolTip(T("As músicas do intervalo, que tocam sozinhas uma depois da outra"));
	connect(botaoMusicas, &QPushButton::clicked, this, &BWMesa::MostrarMusicas);
	QPushButton *botaoBotoes = new QPushButton(T("Abrir botões"), this);
	botaoBotoes->setObjectName("bwPainelBotao");
	botaoBotoes->setToolTip(T("Risada, efeito de som ou vídeo por cima da imagem, cada um no seu botão e na sua tecla"));
	connect(botaoBotoes, &QPushButton::clicked, this, &BWMesa::MostrarBotoes);
	blocos->Por(BWAjustesBlocos::CriarListas, botaoVideos);
	blocos->Por(BWAjustesBlocos::CriarListas, botaoMusicas);
	blocos->Por(BWAjustesBlocos::Botoes, botaoBotoes, true);
	blocos->Por(BWAjustesBlocos::RotasDeAudio, botaoRotas, true);
	blocos->Por(BWAjustesBlocos::RotasDeAudio, botaoMistura);
	blocos->Por(BWAjustesBlocos::RotasDeAudio, botaoReuniao);
	blocos->Por(BWAjustesBlocos::RotasDeVideo, botaoRotasDeVideo, true);
	blocos->Por(BWAjustesBlocos::RotasDeVideo, botaoTelas);
	blocos->Por(BWAjustesBlocos::RotasDeVideo, botaoRec);
	blocos->Por(BWAjustesBlocos::Evento, botaoProjeto);
	blocos->Por(BWAjustesBlocos::Evento, botaoControle);
	blocos->Por(BWAjustesBlocos::Evento, botaoPrograma);
	for (QLabel *estado : {quadros, disco, rede}) {
		fila->PorNoMeio(estado);
	}
	rede->setProperty("quer", false);
	/* MULT REC (dono, 28/12 08h44): botão próprio, entre o GRAVAR e o TRANSMITIR. Liga e desliga num toque, sem perguntar:
	 * é para pegar um momento. Botão direito abre a escolha dos inputs. */
	multRec = new QPushButton(T("MULT REC"), this);
	multRec->setObjectName("bwMultRec");
	multRec->setAccessibleName(T("MULT REC: desligado"));
	multRec->setToolTip(T("Grava os inputs marcados, um arquivo para cada. Botão direito: escolher os inputs."));
	{
		QFont letra = multRec->font();
		letra.setFeature("tnum", 1);
		multRec->setFont(letra);
	}
	if (BWMultRec *motor = BWMultRec::Motor()) {
		connect(multRec, &QPushButton::clicked, this, [this, motor]() {
			if (motor->Ligado()) {
				motor->Desligar();
			} else if (motor->Marcados() == 0) {
				BWMultRecTela::Abrir(this); /* nada escolhido ainda: mostra a escolha */
			} else {
				QString erro;
				if (!motor->Ligar(erro)) {
					Avisar(erro);
				}
			}
			AcertarMultRec();
		});
		connect(motor, &BWMultRec::Aviso, this, &BWMesa::Avisar);
		connect(motor, &BWMultRec::Mudou, this, &BWMesa::AcertarMultRec);
	}
	multRec->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(multRec, &QPushButton::customContextMenuRequested, this, [this]() { BWMultRecTela::Abrir(this); });
	QPushButton *escolherMult = new QPushButton(T("MULT REC: inputs"), this);
	escolherMult->setToolTip(T("Quais inputs gravar em arquivos separados, e em que pasta"));
	connect(escolherMult, &QPushButton::clicked, this, [this]() { BWMultRecTela::Abrir(this); });
	blocos->Por(BWAjustesBlocos::RotasDeVideo, escolherMult);
	/* tela externa ligada fica à vista, e desliga daqui (dono, 28/12: "como eu retiro esta extensão?") */
	telasLigadas = new QPushButton(this);
	telasLigadas->setObjectName("bwTelasLigadas");
	telasLigadas->setToolTip(T("O que está saindo agora no HDMI, no telão e na câmera virtual. Toque para desligar ou trocar."));
	telasLigadas->setStyleSheet("QPushButton { background: #0F2A2E; color: #7FE3EE; border: 1px solid #3FD0E0; font-weight: 700; }");
	telasLigadas->hide();
	connect(telasLigadas, &QPushButton::clicked, this, &BWMesa::MenuDasTelas);
	fila->PorNaDireita(telasLigadas);
	/* a lista de áudio toca com a janela fechada: a mesa mostra, e o toque abre a janela */
	musicaTocando = new QPushButton(this);
	musicaTocando->setObjectName("bwMusicaTocando");
	musicaTocando->setToolTip(T("A lista de áudio está tocando. Toque para abrir."));
	musicaTocando->setStyleSheet("QPushButton { background: #0F2A1D; color: #8CE0B4; border: 1px solid #2FA36B; font-weight: 700; }");
	musicaTocando->hide();
	connect(musicaTocando, &QPushButton::clicked, this, &BWMesa::MostrarMusicas);
	fila->PorNaDireita(musicaTocando);
	if (BWMusicas *motor = BWMusicas::Motor()) {
		connect(motor, &BWMusicas::Mudou, this, &BWMesa::AcertarMusica);
		connect(motor, &BWMusicas::Aviso, this, [this](const QString &texto) {
			if (!JanelaAberta(JanelaMusicas)) {
				Avisar(texto);
			}
		});
	}
	if (BWTelas::Motor()) {
		connect(BWTelas::Motor(), &BWTelas::Mudou, this, &BWMesa::AcertarTelasLigadas);
	}
	if (BWCameraVirtual::Motor()) {
		connect(BWCameraVirtual::Motor(), &BWCameraVirtual::Mudou, this, &BWMesa::AcertarTelasLigadas);
	}
	BWArquivos::Instalar();
	fila->PorNaDireita(gravar);
	fila->PorNaDireita(multRec);
	fila->PorNaDireita(transmitir);
	/* a fonte Vídeos nasce pelo motor da lista, que é instalado logo depois da mesa: liga o aviso no próximo giro */
	QTimer::singleShot(0, this, [this]() {
		if (BWVideos *motor = BWVideos::Motor()) {
			connect(motor, &BWVideos::Criada, this, [this]() {
				if (mesaVisivel) {
					RefazerFontes();
				}
			});
			/* o vídeo acabou e a regra é voltar: entra com fusão o que estava no ar antes dos vídeos */
			connect(motor, &BWVideos::VoltarPara, this, [this](OBSSource cena) {
				if (!cena || obs_source_removed(cena)) {
					return;
				}
				if (!DefinirTransicao("fade_transition")) {
					DefinirTransicao("cut_transition");
				}
				obs_frontend_set_current_scene(cena);
				blog(LOG_INFO, "[BW mesa] fim do video: volta para '%s'", obs_source_get_name(cena));
			});
			connect(motor, &BWVideos::Aviso, this, [this](const QString &texto) { Avisar(texto); });
		}
		if (BWCamadas *motorDasCamadas = BWCamadas::Motor()) {
			connect(motorDasCamadas, &BWCamadas::Aviso, this, [this](const QString &texto) { Avisar(texto); });
		}
		if (BWOverlay::Sinais()) {
			connect(BWOverlay::Sinais(), &BWOverlaySinais::Mudou, this, &BWMesa::AcertarOverlay);
		}
		if (BWVinheta *motorDaVinheta = BWVinheta::Motor()) {
			connect(motorDaVinheta, &BWVinheta::Aviso, this, [this](const QString &texto) { Avisar(texto); });
		}
	});

	barraConfirma = new QWidget(this);
	QHBoxLayout *linhaConfirma = new QHBoxLayout(barraConfirma);
	linhaConfirma->setContentsMargins(0, 0, 0, 0);
	linhaConfirma->setSpacing(8);
	textoConfirma = new QLabel(barraConfirma);
	textoConfirma->setObjectName("bwPergunta");
	/* o aviso usa o espaço que sobrar e nunca alarga a janela (um aviso comprido empurrava a janela para fora da
	 * tela: foto da prova 52030868690). O texto inteiro fica na dica. */
	textoConfirma->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	textoConfirma->setMinimumWidth(0);
	botaoSim = new QPushButton(barraConfirma);
	botaoSim->setObjectName("bwSim");
	botaoNao = new QPushButton(T("Agora não"), barraConfirma);
	botaoNao->setObjectName("bwNao");
	linhaConfirma->addWidget(textoConfirma, 1);
	linhaConfirma->addWidget(botaoSim);
	linhaConfirma->addWidget(botaoNao);
	barraConfirma->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	textoConfirma->setAlignment(Qt::AlignLeft | Qt::AlignVCenter); /* se não couber, corta o fim, não o começo */
	/* 28/12: o aviso rápido tem lugar reservado no fim da fila, com até duas linhas; pergunta que precisa de resposta
	 * não passa mais por aqui: toma a fila inteira (BWFila::Perguntar) */
	textoConfirma->setWordWrap(true);
	fila->PorAviso(barraConfirma);
	barraConfirma->hide();

	tempoDeVolta = new QTimer(this);
	tempoDeVolta->setTimerType(Qt::PreciseTimer);
	connect(tempoDeVolta, &QTimer::timeout, this, &BWMesa::VoltarUmQuadro);

	/* o formato escolhido é guardado no disco um pouco depois, fora da hora da troca */
	tempoDeGuardar = new QTimer(this);
	tempoDeGuardar->setSingleShot(true);
	tempoDeGuardar->setInterval(2000);
	connect(tempoDeGuardar, &QTimer::timeout, this, []() {
		config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
	});

	/* 3.12b: arquivo solto do Windows em qualquer lugar da mesa vira fonte NOVA (nunca camada de cena que já existe) */
	setAcceptDrops(true);
	connect(BWCapas::Motor(), &BWCapas::Pronta, this, [this](const QString &) {
		if (mesaVisivel) {
			AcertarCapas();
		}
	});

	BWCapaAjustada::aoFicarPronta = [this]() {
		if (mesaVisivel && !fechando) {
			AcertarCapas();
		}
	};

	tempoConfirma = new QTimer(this);
	tempoConfirma->setSingleShot(true);
	tempoConfirma->setInterval(5000);
	connect(tempoConfirma, &QTimer::timeout, this, &BWMesa::FecharConfirmacao);
	connect(botaoNao, &QPushButton::clicked, this, &BWMesa::FecharConfirmacao);
	connect(botaoSim, &QPushButton::clicked, this, [this]() {
		std::function<void()> acao = acaoConfirma;
		FecharConfirmacao();
		if (acao) {
			acao();
		}
	});

	coluna->addWidget(fila);

	/* ----- alertas que ficam: nenhuma saída de som com aparelho, microfone aberto (3.12a) ----- */
	auto fazAlerta = [this, coluna](const char *nomeDoObjeto, const QString &textoDoBotao, QLabel *&texto, QPushButton *&abrir,
					QPushButton *&entendi) {
		QWidget *faixa = new QWidget(this);
		faixa->setObjectName("bwAlerta");
		faixa->setAccessibleName(T(nomeDoObjeto));
		faixa->setAttribute(Qt::WA_StyledBackground, true);
		QHBoxLayout *linha = new QHBoxLayout(faixa);
		linha->setContentsMargins(12, 4, 6, 4);
		linha->setSpacing(10);
		texto = new QLabel(faixa);
		abrir = new QPushButton(textoDoBotao, faixa);
		abrir->setObjectName("bwPainelBotao");
		entendi = new QPushButton(T("Entendi"), faixa);
		entendi->setObjectName("bwPainelBotao");
		linha->addWidget(texto);
		linha->addStretch(1);
		linha->addWidget(abrir);
		linha->addWidget(entendi);
		coluna->addWidget(faixa);
		faixa->hide();
		return faixa;
	};
	resumoDosAvisos = new QPushButton(this);
	resumoDosAvisos->setObjectName("bwResumoDosAvisos");
	resumoDosAvisos->setFocusPolicy(Qt::NoFocus);
	resumoDosAvisos->setCursor(Qt::PointingHandCursor);
	resumoDosAvisos->setStyleSheet("#bwResumoDosAvisos { text-align: left; padding: 4px 12px; margin: 0; border: 1px solid #FFB547;"
				       " border-radius: 8px; background: #14110A; color: #FFB547; font-weight: 700; }");
	connect(resumoDosAvisos, &QPushButton::clicked, this, [this]() {
		avisosAbertos = !avisosAbertos;
		blog(LOG_INFO, "[BW mesa] avisos juntos: %s", avisosAbertos ? "abertos pelo operador" : "fechados pelo operador");
		JuntarAvisos();
	});
	coluna->addWidget(resumoDosAvisos);
	resumoDosAvisos->hide();
	QPushButton *abrirRotas = nullptr, *entendiSaida = nullptr, *abrirSom = nullptr, *entendiMic = nullptr;
	alertaSaida = fazAlerta("Aviso das saídas de som", T("Abrir as Rotas de áudio"), textoAlertaSaida, abrirRotas, entendiSaida);
	textoAlertaSaida->setText(T("Nenhuma saída de som tem aparelho: você não vai ouvir nada por aqui."));
	entendiSaida->setAccessibleName(T("Entendi o aviso das saídas"));
	connect(abrirRotas, &QPushButton::clicked, botaoRotas, &QPushButton::click);
	connect(entendiSaida, &QPushButton::clicked, this, [this]() {
		vistoSemSaida = true;
		AcertarAlertas();
	});
	alertaMic = fazAlerta("Aviso de microfone aberto", T("Abrir o Som"), textoAlertaMic, abrirSom, entendiMic);
	entendiMic->setAccessibleName(T("Entendi o aviso do microfone"));
	connect(abrirSom, &QPushButton::clicked, this, [this]() { LigarPainelSom(true); });
	connect(entendiMic, &QPushButton::clicked, this, [this]() {
		vistoMic = micsAbertos;
		AcertarAlertas();
	});
	/* A1: janela de programa sem som e sem nenhuma outra fonte trazendo o som daquele programa (a que trazia saiu,
	 * ou a janela foi criada antes do conserto). Avisa, com o botão de ligar. Não liga sozinho. */
	QPushButton *ligarJanela = nullptr, *entendiJanela = nullptr;
	alertaJanela = fazAlerta("Aviso de janela sem som", T("Ligar som"), textoAlertaJanela, ligarJanela, entendiJanela);
	ligarJanela->setAccessibleName(T("Ligar o som do programa da janela"));
	entendiJanela->setAccessibleName(T("Entendi o aviso da janela sem som"));
	connect(ligarJanela, &QPushButton::clicked, this, [this]() {
		OBSSourceAutoRelease alvo = obs_get_source_by_name(QT_TO_UTF8(janelaSemSom));
		if (alvo) {
			OBSDataAutoRelease novo = obs_data_create();
			obs_data_set_bool(novo, "capture_audio", true);
			obs_source_update(alvo, novo);
			blog(LOG_INFO, "[BW mesa] '%s': som do programa LIGADO pelo aviso da mesa", obs_source_get_name(alvo));
		}
		AcertarAlertas();
	});
	connect(entendiJanela, &QPushButton::clicked, this, [this]() {
		vistoJanela = janelaSemSom;
		AcertarAlertas();
	});

	/* D7: alarme do REC (a gravação está sem som, ou estourando), mesmo com o painel Som fechado */
	QPushButton *abrirSomDoRec = nullptr, *entendiRec = nullptr;
	alertaRec = fazAlerta("Aviso do REC", T("Abrir o Som"), textoAlertaRec, abrirSomDoRec, entendiRec);
	entendiRec->setAccessibleName(T("Entendi o aviso do REC"));
	connect(abrirSomDoRec, &QPushButton::clicked, this, [this]() { LigarPainelSom(true); });
	connect(entendiRec, &QPushButton::clicked, this, [this]() {
		alertaRec->setProperty("quer", false);
		JuntarAvisos();
	});
	BWMedidorDeMistura::aoAlarmeDoRec = [this](int estado, const QString &texto) {
		if (!alertaRec) {
			return;
		}
		textoAlertaRec->setText(estado == 1 ? T("A gravação está sem som. Confira em Som o que o REC grava.") : texto);
		alertaRec->setProperty("quer", estado != 0);
		JuntarAvisos();
		blog(LOG_INFO, "[BW mesa] aviso do REC: %s", estado ? "na tela" : "fora da tela");
	};

	/* disco: com a gravação rodando, avisa quando o que resta dá para menos de 1 hora no ritmo em que está gravando */
	QPushButton *abrirPasta = nullptr, *entendiDisco = nullptr;
	alertaDisco = fazAlerta("Aviso de disco", T("Abrir o REC"), textoAlertaDisco, abrirPasta, entendiDisco);
	entendiDisco->setAccessibleName(T("Entendi o aviso do disco"));
	connect(abrirPasta, &QPushButton::clicked, this, &BWMesa::MostrarRec);
	connect(entendiDisco, &QPushButton::clicked, this, [this]() {
		vistoDisco = true;
		alertaDisco->setProperty("quer", false);
		JuntarAvisos();
	});
	QTimer::singleShot(0, this, [this]() {
		if (BWSaidas *saidas = BWSaidas::Motor()) {
			connect(saidas, &BWSaidas::Aviso, this, [this](const QString &texto) { Avisar(texto); });
			connect(saidas, &BWSaidas::Mudou, this, [this]() {
				vistoSemSaida = false;
				AcertarAlertas();
			});
		}
	});

	/* ----- área dos quadros ----- */
	area = new QWidget(this);
	/* Três formatos são postos à mão e deixam a grade vazia. Sem isto, com o painel Som desligado, a área ficava com altura
	 * zero e a barra do OVERLAY ia para o meio da tela (gravação do dono, 27/12 17h20). */
	area->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	area->setMinimumSize(1, 1);
	grade = new QGridLayout(area);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setSpacing(12);

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setContentsMargins(0, 0, 0, 0);
	corpo->setSpacing(12);
	corpo->addWidget(area, 1);

	QVBoxLayout *lateral = new QVBoxLayout();
	lateral->setContentsMargins(0, 0, 0, 0);
	lateral->setSpacing(12);
	/* MASTER e REC: sempre à vista, em pé, no canto direito, na altura dos inputs (dono, 28/12 09h43). Ligados até o
	 * programa fechar: o alarme do REC vale em qualquer formato. */
	tirasDeSom = new QWidget(area);
	tirasDeSom->setAccessibleName(T("MASTER e REC"));
	{
		QHBoxLayout *linhaT = new QHBoxLayout(tirasDeSom);
		linhaT->setContentsMargins(0, 0, 0, 0);
		linhaT->setSpacing(6);
		BWMedidorDeMistura *doMaster = new BWMedidorDeMistura(T("MASTER"), BWRotas::Transmissao, false, tirasDeSom);
		BWMedidorDeMistura *doRec = new BWMedidorDeMistura(T("REC"), BWRotas::Gravacao, true, tirasDeSom);
		linhaT->addWidget(doMaster);
		linhaT->addWidget(doRec);
		doMaster->Ligar(true);
		doRec->Ligar(true);
	}
	tirasDeSom->setFixedWidth(kLarguraDasTiras);
	tirasDeSom->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
	som = new BWSom(this);
	som->setFixedWidth(284);
	som->hide();
	lateral->addWidget(som, 1); /* o painel ocupa a altura que houver; as linhas rolam dentro dele */
	{
		config_t *ajustes = obs_frontend_get_user_config();
		config_set_default_int(ajustes, "BWEstudio", "MesaTamanhoDosQuadros", 210);
		/* 0 = automático: as telas de cima no maior tamanho que a janela permite (dono, 28/12). Arrastar a divisória fixa. */
		alturaDasTelas = std::clamp(int(config_get_int(ajustes, "BWEstudio", "MesaTelasDeCima")), 0, 1200);
		tamanhoDosQuadros = std::clamp(int(config_get_int(ajustes, "BWEstudio", "MesaTamanhoDosQuadros")), 150, 300);
		QLabel *rotuloTamanho = new QLabel(T("Tamanho dos quadros"), this);
		rotuloTamanho->setStyleSheet("font-size: 13px; color: #B4B8C2;");
		tamanho = new QSlider(Qt::Horizontal, this);
		tamanho->setRange(150, 300);
		tamanho->setValue(tamanhoDosQuadros);
		tamanho->setAccessibleName(T("Tamanho dos quadros"));
		tamanho->setFixedWidth(284);
		connect(tamanho, &QSlider::valueChanged, this, [this](int valor) {
			tamanhoDosQuadros = valor;
			config_set_int(obs_frontend_get_user_config(), "BWEstudio", "MesaTamanhoDosQuadros", valor);
			Arrumar();
		});
		/* líder, 01h50: o Tamanho dos quadros mora na linha da divisória e funciona com o Som fechado */
		tamanho->setFixedWidth(150);
		tamanho->setFocusPolicy(Qt::NoFocus);
		rotuloTamanho->setStyleSheet("font-size: 12px; color: #B4B8C2;");
		suporteDoTamanho = new QWidget(this);
		suporteDoTamanho->setObjectName("bwSuporteDoTamanho");
		suporteDoTamanho->setAttribute(Qt::WA_StyledBackground, true);
		suporteDoTamanho->setStyleSheet("#bwSuporteDoTamanho { background: #06080D; }");
		QHBoxLayout *linhaDoTamanho = new QHBoxLayout(suporteDoTamanho);
		linhaDoTamanho->setContentsMargins(10, 0, 0, 0);
		linhaDoTamanho->setSpacing(8);
		linhaDoTamanho->addWidget(rotuloTamanho);
		linhaDoTamanho->addWidget(tamanho);
		suporteDoTamanho->setFixedHeight(22);
		suporteDoTamanho->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		rotuloDoTamanho = rotuloTamanho;
	}
	corpo->addLayout(lateral);
	coluna->addLayout(corpo, 1);

	/* ----- 3.12c: barra OVERLAY (desenho MesaNova): os 8 números com o nome da fonte de cada um -----
	 * Fica numa linha própria acima do corpo até a mesa inteira passar para o desenho novo (lá ela vai ao lado
	 * do CORTAR). O que cada número põe por cima é escolha do operador (Configurar overlay). */
	barraDoOverlay = new QWidget(this);
	barraDoOverlay->setAccessibleName(T("Barra OVERLAY"));
	barraDoOverlay->setObjectName("bwBarraDoOverlay");
	{
		/* sem arrumador automático: ele descia os quadros e cortava a borda de baixo. Quem põe no lugar é ArrumarOverlay. */
		/* o rótulo é o botão de configurar: diz de quem é a faixa e abre "Configurar overlay" */
		rotuloDoOverlay = new QPushButton(T("OVERLAY ⚙"), barraDoOverlay);
		rotuloDoOverlay->setFocusPolicy(Qt::NoFocus);
		rotuloDoOverlay->setCursor(Qt::PointingHandCursor);
		rotuloDoOverlay->setToolTip(T("Configurar overlay: o que cada número põe por cima, como entra e quanto tempo fica"));
		rotuloDoOverlay->setAccessibleName(T("Configurar overlay"));
		rotuloDoOverlay->setStyleSheet("QPushButton { font-size: 12px; font-weight: 700; color: #B4B8C2; background: transparent; "
					       "border: none; margin: 0; padding: 0 2px; min-height: 20px; max-height: 20px; text-align: left; }"
					       "QPushButton:hover { color: #FFB547; }");
		connect(rotuloDoOverlay, &QPushButton::clicked, this, [this]() { MostrarOverlay(0); });
		for (int n = 1; n <= 8; n++) {
			QPushButton *botao = new QPushButton(barraDoOverlay);
			botao->setFocusPolicy(Qt::NoFocus);
			connect(botao, &QPushButton::clicked, this, [this, n]() { TocarBarraDoOverlay(n); });
			botao->setContextMenuPolicy(Qt::CustomContextMenu);
			connect(botao, &QPushButton::customContextMenuRequested, this, [this, n]() { MostrarOverlay(n); });
			botoesDoOverlay[n - 1] = botao;
		}
	}
	barraDoOverlay->setFixedHeight(kFaixa - 2);
	barraDoOverlay->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	barraDoOverlay->installEventFilter(this);
	suporteDaBarra = new QWidget(this);
	{
		QHBoxLayout *linhaS = new QHBoxLayout(suporteDaBarra);
		linhaS->setContentsMargins(0, 0, 0, 0);
		linhaS->addWidget(barraDoOverlay, 1);
	}
	coluna->insertWidget(coluna->count() - 1, suporteDaBarra);

	adicionar = new BWAdicionarFonte(this);
	Soltar(JanelaAdicionar, "adicionar", T("Adicionar input"), adicionar);
	connect(adicionar, &BWAdicionarFonte::Voltar, this, [this]() { FecharJanela(JanelaAdicionar); });
	/* o programa avisa da cena nova ANTES de a tela Adicionar fonte guardar a ordem nela: refaz depois também */
	connect(adicionar, &BWAdicionarFonte::Mudou, this, [this]() {
		if (mesaVisivel) {
			RefazerFontes();
		}
	});

	previa = new BWVideo(BWVideo::Tipo::Previa, area);
	noAr = new BWVideo(BWVideo::Tipo::NoAr, area);
	previa->setAccessibleName(T("Quadro do PREVIEW"));
	noAr->setAccessibleName(T("Quadro NO AR"));

	/* D2 (desenho BarraMidia): barra de 44 embaixo da imagem, na PRÉVIA e no NO AR, só quando a fonte é vídeo ou som */
	BWTocador::Registrar();
	barraPrevia = new BWBarraMidia(false, previa);
	barraDoAr = new BWBarraMidia(true, previa);
	previa->PorEmbaixo(barraPrevia);
	previa->PorEmbaixo(barraDoAr);
	barraDoAr->hide();
	barraPrevia->hide();
	barraPrevia->aoTocar = [this]() { BWTocador::TocarPausar(CenaDoControle()); AcertarMidia(); };
	barraPrevia->aoInicio = [this]() {
		if (ensaio) {
			BWTocador::IrPara(CenaDoControle(), 0); /* fica no primeiro quadro, à vista */
		} else {
			BWTocador::Inicio(CenaDaPrevia());
		}
		AcertarMidia();
	};
	/* tocar na imagem da PRÉVIA também toca e pausa (o dono tentou no triângulo da capa, 27/12) */
	connect(previa, &BWVideo::Tocado, this, [this]() {
		OBSSource cena = CenaDoControle();
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (mesaVisivel && e.midia && !e.noAr) { /* clique na imagem nunca mexe no ar */
			BWTocador::TocarPausar(cena);
			AcertarMidia();
		}
	});
	barraPrevia->aoRepetir = [this](bool sim) { BWTocador::Repetir(CenaDaPrevia(), sim); AcertarMidia(); };
	barraPrevia->aoIr = [this](double parte) {
		OBSSource cena = CenaDoControle();
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (e.midia && e.durMs > 0) {
			BWTocador::IrPara(cena, qint64(parte * double(e.durMs)));
		}
	};
	/* a mídia que está no ar (programa, overlay ou lista de vídeos) se comanda daqui também, pela barra vermelha
	 * embaixo da PRÉVIA (dono, 27/12 15h22); o quadro NO AR só mostra o tempo */
	barraDoAr->aoTocar = [this]() { BWTocador::TocarPausar(CenaComMidiaNoAr()); AcertarMidia(); };
	barraDoAr->aoInicio = [this]() { BWTocador::Inicio(CenaComMidiaNoAr()); AcertarMidia(); };
	barraDoAr->aoRepetir = [this](bool sim) { BWTocador::Repetir(CenaComMidiaNoAr(), sim); AcertarMidia(); };
	barraDoAr->aoIr = [this](double parte) {
		OBSSource cena = CenaComMidiaNoAr();
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (e.midia && e.durMs > 0) {
			BWTocador::IrPara(cena, qint64(parte * double(e.durMs)));
		}
	};
	tempoDaMidia = new QTimer(this);
	tempoDaMidia->setInterval(250);
	connect(tempoDaMidia, &QTimer::timeout, this, &BWMesa::AcertarMidia);
	tempoDaMidia->start();

	quadroBotoes = new QWidget(area);
	linhaBotoes = new QBoxLayout(QBoxLayout::TopToBottom, quadroBotoes);
	linhaBotoes->setContentsMargins(0, 0, 0, 0);
	linhaBotoes->setSpacing(10);
	/* o quadro dos botões segue o formato; a altura de cada botão é acertada em AcertarBotoes */
	linhaBotoes->setSizeConstraint(QLayout::SetNoConstraint);
	quadroBotoes->setMinimumSize(0, 0);
	quadroBotoes->installEventFilter(this);

	cortar = new BWBotao(T("CORTAR"), true, quadroBotoes);
	cortar->setObjectName("bwCortar");
	cortar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	cortar->setMinimumSize(60, 32);
	cortar->setToolTip(T("Põe o PREVIEW no ar, com corte seco (Enter)"));
	fusao = new BWBotao(T("FUSÃO"), false, quadroBotoes);
	fusao->setObjectName("bwFusao");
	fusao->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	fusao->setMinimumSize(40, 32);
	fusao->setToolTip(T("Põe o PREVIEW no ar, com fusão"));
	/* MOVER (3.12c, desenho MesaNova): a fonte que está nas duas cenas desliza e muda de tamanho até o lugar novo;
	 * a que só está numa delas entra ou sai em fusão. Motor: Move Transition (Exeldro, GPL v2), em plugins/. */
	mover = new BWBotao(T("MOVER"), false, quadroBotoes);
	mover->setObjectName("bwFusao");
	mover->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	mover->setMinimumSize(40, 32);
	mover->setToolTip(T("Põe o PREVIEW no ar movendo o que está nas duas cenas até o lugar novo"));
	connect(mover, &QPushButton::clicked, this, [this]() { Cortar("move_transition"); });

	/* TELA PRETA (3.12c, desenho MesaNova): apaga a imagem do Master, o som continua; apertar de novo volta */
	telaPreta = new BWBotao(T("TELA PRETA"), false, quadroBotoes);
	telaPreta->setObjectName("bwTelaPreta");
	telaPreta->setCheckable(true);
	telaPreta->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	telaPreta->setMinimumSize(40, 32);
	telaPreta->setToolTip(T("Apaga a imagem do Master. O som continua. Aperte de novo para voltar."));
	telaPreta->setAccessibleName(T("TELA PRETA: desligada"));
	connect(telaPreta, &QPushButton::clicked, this, [this]() {
		const bool ligou = BWTelaPreta::Alternar();
		Avisar(ligou ? T("TELA PRETA: a imagem do Master está apagada. O som continua.") : T("A imagem voltou."));
	});
	BWTelaPreta::aoMudar = [this](bool ligada, bool) {
		if (fechando) {
			return;
		}
		telaPreta->setChecked(ligada);
		telaPreta->setText(ligada ? T("VOLTAR IMAGEM") : T("TELA PRETA"));
		telaPreta->setAccessibleName(ligada ? T("TELA PRETA: LIGADA, a imagem está apagada") : T("TELA PRETA: desligada"));
		telaPreta->setStyleSheet(ligada ? "background: #C4262E; color: #FFFFFF; border: 1px solid #C4262E; font-weight: 700;" : "");
		noAr->DefinirTextos(ligada ? T("NO AR  ·  TELA PRETA LIGADA") : T("NO AR"), ultimoNoAr);
	};
	connect(cortar, &QPushButton::clicked, this, [this]() { Cortar("cut_transition"); });
	connect(fusao, &QPushButton::clicked, this, [this]() { Cortar("fade_transition"); });

	avisoDireto = new QLabel(T("Corte direto: tocar num input já põe no ar, sem passar pelo preview."), area);
	avisoDireto->setObjectName("bwAviso");
	avisoDireto->setAttribute(Qt::WA_StyledBackground, true);
	avisoDireto->setWordWrap(true);
	avisoDireto->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
	avisoDireto->setStyleSheet("padding: 4px 12px; font-size: 13px;");
	avisoDireto->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	avisoDireto->setMinimumSize(0, 0);
	quadroBotoes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

	quadroFontes = new QWidget(area);
	gradeFontes = new QGridLayout(quadroFontes);
	gradeFontes->setContentsMargins(0, 0, 0, 0);
	gradeFontes->setSpacing(12);
	quadroFontes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	/* 3.12c (desenho MesaNova): as fontes rolam. Com os números de overlay embaixo de cada quadro, espremer todos
	 * na altura que sobra deixava a imagem com meia dúzia de pontos (foto da prova 52026533642). Cada quadro tem
	 * uma altura mínima e, quando não cabem, a grade rola. */
	rolagemFontes = new QScrollArea(area);
	rolagemFontes->setObjectName("bwRolagemFontes");
	rolagemFontes->setAccessibleName(T("Inputs da mesa")); /* leitor de tela e provas: a área que rola */
	rolagemFontes->setWidgetResizable(true);
	rolagemFontes->setFrameShape(QFrame::NoFrame);
	rolagemFontes->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	/* sempre à vista: se a barra de rolagem aparecesse e sumisse, a largura da grade mudaria e as colunas ficariam
	 * sendo refeitas sem parar */
	rolagemFontes->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
	rolagemFontes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	rolagemFontes->setStyleSheet("QScrollArea#bwRolagemFontes { background: transparent; } QScrollArea#bwRolagemFontes > QWidget > QWidget { background: transparent; }");
	/* a altura da grade vem dos quadros (mínimo de cada um): com "Ignored" na vertical a rolagem tratava o mínimo
	 * como zero e os quadros ficavam uns por cima dos outros (foto da prova 52028990248) */
	quadroFontes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
	rolagemFontes->setWidget(quadroFontes);
	rolagemFontes->viewport()->installEventFilter(this);
	area->installEventFilter(this);

	/* desenho MesaNova: faixa de 48 de altura embaixo das telas, com CORTAR, FUSÃO, MOVER, TELA PRETA e a barra OVERLAY */
	faixaDoCorte = new QWidget(area);
	faixaDoCorte->setAccessibleName(T("Faixa do corte"));
	faixaDoCorte->setFixedHeight(kFaixa);
	faixaDoCorte->installEventFilter(this); /* quem põe as peças no lugar é ArrumarFaixa */
	divisoria = new BWDivisoriaDaMesa(area, [this](int quanto) { MudarAlturaDasTelas(quanto); });
	divisoriaDeitada = new BWDivisoriaDaMesa(area, [this](int quanto) { MudarMedida(true, quanto); });
	divisoriaEmPe = new BWDivisoriaDaMesa(area, [this](int quanto) { MudarMedida(false, quanto); }, true);
	divisoriaDeitada->hide();
	divisoriaEmPe->hide();

	/* ----- teclas: 1 a 8 escolhem, Enter corta ----- */
	for (int i = 0; i < 8; i++) {
		QShortcut *tecla = new QShortcut(QKeySequence(Qt::Key_1 + i), this);
		tecla->setAutoRepeat(false);
		atalhos.push_back(tecla);
		connect(tecla, &QShortcut::activated, this, [this, i]() { TocarFonte(i); });
	}
	for (Qt::Key tecla : {Qt::Key_Return, Qt::Key_Enter}) {
		QShortcut *atalho = new QShortcut(QKeySequence(tecla), this);
		/* tecla segurada não pode cortar várias vezes: a imagem ficaria piscando no público */
		atalho->setAutoRepeat(false);
		atalhos.push_back(atalho);
		connect(atalho, &QShortcut::activated, this, [this]() { Cortar("cut_transition"); });
	}

	/* ----- menu Visualizar ----- */
	if (QMenu *visualizar = janela->findChild<QMenu *>("viewMenu")) {
		acaoMesa = visualizar->addAction(T("Mesa BW (formatos)"));
		acaoMesa->setCheckable(true);
		if (config_get_bool(obs_frontend_get_user_config(), "BWEstudio", "ControleDeBancada")) {
			acaoMesa->setShortcut(QKeySequence(Qt::Key_F9)); /* fora da bancada o F9 não leva à montagem do OBS */
		}
		/* o menu some na mesa; presa também na janela, a tecla F9 continua valendo */
		janela->addAction(acaoMesa);
		connect(acaoMesa, &QAction::triggered, this, [this](bool marcado) { MostrarMesa(marcado); });
	}

	/* ----- na tela de montagem: botão grande e sempre à vista para voltar (3.12a) ----- */
	barraVoltar = new QToolBar(T("Voltar para a mesa"), janela);
	barraVoltar->setObjectName("bwBarraVoltar");
	barraVoltar->setMovable(false);
	barraVoltar->setFloatable(false);
	barraVoltar->toggleViewAction()->setVisible(false);
	barraVoltar->setContextMenuPolicy(Qt::PreventContextMenu);
	barraVoltar->setStyleSheet("QToolBar#bwBarraVoltar { background: #06080D; border: 0; padding: 6px 10px; spacing: 12px; }"
				   "QToolBar#bwBarraVoltar QLabel { color: #B4B8C2; font-size: 14px; }"
				   "QPushButton#bwVoltar { background: #FFB547; color: #06080D; border: 0; border-radius: 6px;"
				   " font-size: 17px; font-weight: 800; min-height: 44px; padding: 0 28px; }"
				   "QPushButton#bwVoltar:hover { background: #FFC56B; }");
	QPushButton *voltar = new QPushButton(T("Voltar para a mesa"), barraVoltar);
	voltar->setObjectName("bwVoltar");
	voltar->setToolTip(T("Volta para a mesa de corte (F9)"));
	connect(voltar, &QPushButton::clicked, this, [this]() { MostrarMesa(true); });
	barraVoltar->addWidget(voltar);
	barraVoltar->addWidget(new QLabel(T("Você está na tela de montagem. O que está no ar não muda ao voltar."), barraVoltar));
	janela->addToolBar(Qt::TopToolBarArea, barraVoltar);
	barraVoltar->hide();

	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, &BWMesa::AtualizarEstado);

	config_t *config = obs_frontend_get_user_config();
	int guardado = int(config_get_int(config, "BWEstudio", "Formato"));
	formato = (guardado >= 0 && guardado < TotalDeFormatos) ? Formato(guardado) : LadoALado;
	botoesFormato[formato]->setChecked(true);
	/* nome novo: o painel antigo, com o MASTER e o REC, abria ligado; o novo só tem o som de cada input e abre desligado */
	painelSom = config_get_bool(config, "BWEstudio", "PainelSomDosInputs");
	botaoSom->setChecked(painelSom);
	Arrumar();
	AtualizarEstado();

	obs_frontend_add_event_callback(BWMesa::Evento, this);
}

BWMesa::~BWMesa()
{
	obs_frontend_remove_event_callback(BWMesa::Evento, this);
	BWMedidorDeMistura::aoAlarmeDoRec = nullptr;
	BWTelaPreta::aoMudar = nullptr;
	BWCapaAjustada::aoFicarPronta = nullptr;
	LimparFontes();
}

/* O programa vai fechar. As telas que ficam no lugar da mesa seguram imagem e som ao vivo (miniaturas de janelas,
 * câmeras e telas, rascunhos, medidores) e nenhuma delas ouve o aviso de fechamento: a tela aberta ficava com tudo
 * na mão até ser destruída, quando a ligação com o programa já tinha sido cortada. Aqui cada uma solta o que tem,
 * ANTES de o programa apagar as fontes, e nenhum relógio delas volta a andar. */
void BWMesa::SoltarTelas()
{
	for (QTimer *t : findChildren<QTimer *>()) {
		t->stop();
	}
	if (adicionar) {
		adicionar->Fechar();
	}
	if (montarCena) {
		montarCena->Fechar();
	}
	if (ajustar) {
		ajustar->Fechar();
	}
	if (gc) {
		gc->Fechar();
	}
	if (rotas) {
		rotas->Fechar();
	}
	if (videos) {
		videos->Fechar();
	}
	if (musicas) {
		musicas->Fechar();
	}
	if (botoes) {
		botoes->Fechar();
	}
	if (telas) {
		telas->Fechar();
	}
	if (rec) {
		rec->Fechar();
	}
	for (BWJanela *solta : soltas) {
		if (solta) {
			solta->Esconder();
		}
	}
	BWCapaAjustada::Soltar();
	BWSessao::Fechar();
	blog(LOG_INFO, "[BW mesa] fechando: telas soltas");
}

void BWMesa::Evento(enum obs_frontend_event evento, void *dados)
{
	static_cast<BWMesa *>(dados)->AoEvento(evento);
}

void BWMesa::AoEvento(enum obs_frontend_event evento)
{
	switch (evento) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING: {
		carregado = true;
		semContarAte = QDateTime::currentSecsSinceEpoch() + 10;
		EsconderForaDaPrimeiraVersao();
		/* o programa abre SEMPRE na mesa (3.12a): quem fechou na tela de montagem não fica preso nela */
		MostrarMesa(true);
		/* janela solta maior que a tela: a barra do Windows cobria os botões do MASTER e do REC */
		QTimer::singleShot(400, this, [this]() {
			QScreen *tela = janela->screen();
			if (!tela || janela->isMaximized() || janela->isFullScreen()) {
				return;
			}
			const QRect livre = tela->availableGeometry(), fora = janela->frameGeometry();
			const QSize borda = fora.size() - janela->size();
			if (fora.bottom() > livre.bottom() || fora.right() > livre.right() || fora.top() < livre.top()) {
				const QSize cabe(std::min(janela->width(), livre.width() - borda.width()), std::min(janela->height(), livre.height() - borda.height()));
				janela->resize(cabe);
				janela->move(std::clamp(fora.x(), livre.left(), std::max(livre.left(), livre.right() - cabe.width() - borda.width())),
					     std::clamp(fora.y(), livre.top(), std::max(livre.top(), livre.bottom() - cabe.height() - borda.height())));
				blog(LOG_INFO, "[BW mesa] a janela passava da tela: agora %d x %d", janela->width(), janela->height());
			}
		});
		break;
	}
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		/* trocar de coleção engasga como abrir o programa: os 10 s seguintes não contam */
		semContarAte = QDateTime::currentSecsSinceEpoch() + 10;
		amostras.clear();
		[[fallthrough]];
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		if (mesaVisivel) {
			RefazerFontes();
		}
		/* uma fonte entrou ou saiu com a janela aberta: ela acerta a lista e não segura a que saiu */
		if (JanelaAberta(JanelaAdicionar)) {
			adicionar->MesaMudou();
		}
		if (JanelaAberta(JanelaCena)) {
			montarCena->MesaMudou();
		}
		if (JanelaAberta(JanelaAjustar)) {
			ajustar->MesaMudou();
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		if (evento != OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP && !fechando) {
			fechando = true;
			SoltarTelas();
		} else if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
			/* o evento está sendo trocado: as janelas mostram fontes que vão deixar de existir */
			FecharJanelas();
		}
		/* soltar todas as fontes antes de o programa trocar de coleção ou fechar */
		LimparFontes();
		SoltarEnsaio();
		previa->DefinirFonte(nullptr);
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		BWTelaPreta::EntrouOutra();
		if (mesaVisivel) {
			MarcarFontes();
		}
		break;
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		if (mesaVisivel) {
			MarcarFontes();
		}
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		inicioGravacao = QDateTime::currentSecsSinceEpoch();
		AtualizarEstado();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		inicioTransmissao = QDateTime::currentSecsSinceEpoch();
		AtualizarEstado();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		AtualizarEstado();
		break;
	default:
		break;
	}
}

/* Liga ou desliga a mesa. Só mexe em quem aparece na tela do operador. */
void BWMesa::MostrarMesa(bool mostrar)
{
	if (!janela || mostrar == mesaVisivel) {
		return;
	}

	QWidget *central = janela->centralWidget();
	QWidget *editor = central->findChild<QWidget *>("canvasEditor", Qt::FindDirectChildrenOnly);

	if (mostrar) {
		if (!obs_frontend_preview_program_mode_active()) {
			obs_frontend_set_preview_program_mode(true);
		}

		escondidos.clear();
		QList<QWidget *> alvos;
		if (editor) {
			alvos.append(editor);
		}
		if (QWidget *contexto = central->findChild<QWidget *>("contextContainer", Qt::FindDirectChildrenOnly)) {
			alvos.append(contexto);
		}
		for (QDockWidget *painel : janela->findChildren<QDockWidget *>()) {
			if (!painel->isFloating()) {
				alvos.append(painel);
			}
		}
		for (QWidget *alvo : alvos) {
			escondidos.emplace_back(QPointer<QWidget>(alvo), !alvo->isHidden());
			alvo->hide();
		}

		mesaVisivel = true;
		QTimer::singleShot(8000, this, [this]() { BWMedirMinimos(this, "mesa"); });
		show();
		som->setVisible(painelSom);
		som->Ligar(painelSom);
		RefazerFontes();
		relogio->start();
		setFocus();
	} else {
		FecharJanelas();
		mesaVisivel = false;
		relogio->stop();
		som->Ligar(false);
		hide();
		LimparFontes();
		SoltarEnsaio();
		previa->DefinirFonte(nullptr);

		for (auto &par : escondidos) {
			if (par.first && par.second) {
				par.first->show();
			}
		}
		escondidos.clear();
	}

	/* as telas da montagem não precisam ser desenhadas enquanto a mesa está na frente, e vice-versa */
	if (editor) {
		for (OBSQTDisplay *tela : editor->findChildren<OBSQTDisplay *>()) {
			if (tela->GetDisplay()) {
				obs_display_set_enabled(tela->GetDisplay(), !mostrar);
			}
		}
	}
	previa->LigarImagem(mostrar);
	noAr->LigarImagem(mostrar);

	/* na mesa o menu de cima some (ficam Montar cenas e Ajustes); na montagem ele volta */
	if (QMenuBar *menu = janela->menuBar()) {
		menu->setVisible(!mostrar);
	}
	if (!mostrar) {
		FecharConfirmacao();
	}

	if (acaoMesa) {
		acaoMesa->setChecked(mostrar);
	}
	if (barraVoltar) {
		barraVoltar->setVisible(!mostrar);
	}
	if (mostrar) {
		AcertarAlertas();
	}

	blog(LOG_INFO, "[BW mesa] %s", mostrar ? "mesa na tela" : "tela de montagem");
}

/* ---- janelas soltas (pedido do dono, 27/12) --------------------------------
 * Cada tela de trabalho abre na sua janela, com tamanho livre, e pode ir para outro monitor. A mesa continua viva:
 * imagem, cortes e teclas valem com qualquer uma aberta. */
void BWMesa::Soltar(Qual qual, const char *chave, const QString &titulo, QWidget *painel)
{
	BWJanela *solta = new BWJanela(chave, titulo, painel, this);
	solta->aoFechar = [this, qual]() { FecharJanela(qual); };
	solta->aoTeclar = [this](QKeyEvent *evento, bool agir) { return TeclaDoOverlay(evento, agir); };
	soltas[qual] = solta;
}

/* devolve se ela acabou de abrir; já aberta, só vem para a frente */
bool BWMesa::AbrirJanela(Qual qual)
{
	BWJanela *solta = soltas[qual];
	if (!solta || !mesaVisivel || fechando) {
		return false;
	}
	const bool estava = solta->Aberta();
	solta->Mostrar();
	return !estava;
}

bool BWMesa::JanelaAberta(Qual qual) const
{
	return soltas[qual] && soltas[qual]->Aberta();
}

void BWMesa::FecharJanela(Qual qual)
{
	if (!JanelaAberta(qual)) {
		return;
	}
	switch (qual) {
	case JanelaAdicionar:
		adicionar->Fechar();
		break;
	case JanelaVideos:
		videos->Fechar();
		break;
	case JanelaMusicas:
		musicas->Fechar();
		break;
	case JanelaBotoes:
		botoes->Fechar();
		break;
	case JanelaRec:
		rec->Fechar();
		break;
	case JanelaTelas:
		telas->Fechar();
		break;
	case JanelaProjeto:
		if (!projeto->Fechar()) {
			return; /* no meio de uma cópia: a própria tela diz por quê */
		}
		break;
	case JanelaCena:
		montarCena->Fechar();
		break;
	case JanelaAjustar:
		ajustar->Fechar();
		break;
	case JanelaRotas:
		rotas->Fechar();
		break;
	case JanelaGC:
		gc->Fechar();
		break;
	case JanelaCronometro:
		cronometro->Fechar();
		break;
	case JanelaPip:
		pip->Fechar();
		break;
	case JanelaOverlay:
		configOverlay->Fechar();
		break;
	default:
		break;
	}
	soltas[qual]->Esconder();
	blog(LOG_INFO, "[BW mesa] janela fechada: %s", soltas[qual]->windowTitle().toUtf8().constData());
	if (mesaVisivel && !fechando) {
		window()->activateWindow();
		setFocus();
	}
}

void BWMesa::FecharJanelas()
{
	for (int i = 0; i < TotalDeJanelas; i++) {
		FecharJanela(Qual(i));
	}
}

void BWMesa::MostrarAdicionarFonte()
{
	if (AbrirJanela(JanelaAdicionar)) {
		adicionar->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Adicionar fonte");
	}
}

void BWMesa::MostrarVideos()
{
	if (!videos) {
		videos = new BWVideosTela(this);
		Soltar(JanelaVideos, "videos", T("Vídeos"), videos);
		connect(videos, &BWVideosTela::Voltar, this, [this]() { FecharJanela(JanelaVideos); });
	}
	if (AbrirJanela(JanelaVideos)) {
		videos->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Videos");
	}
}

void BWMesa::MostrarMusicas()
{
	if (!musicas) {
		musicas = new BWMusicasTela(this);
		Soltar(JanelaMusicas, "musicas", T("Lista de áudio"), musicas);
		connect(musicas, &BWMusicasTela::Voltar, this, [this]() { FecharJanela(JanelaMusicas); });
	}
	if (AbrirJanela(JanelaMusicas)) {
		musicas->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Lista de audio");
	}
}

void BWMesa::MostrarBotoes()
{
	if (!botoes) {
		botoes = new BWBotoesTela(this);
		Soltar(JanelaBotoes, "botoes", T("Botões"), botoes);
		connect(botoes, &BWBotoesTela::MudouTamanho, this, [this]() { soltas[JanelaBotoes]->Ajustar(); });
	}
	if (AbrirJanela(JanelaBotoes)) {
		botoes->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Botoes");
	}
}

void BWMesa::AcertarMusica()
{
	BWMusicas *m = BWMusicas::Motor();
	if (!m || !musicaTocando || fechando) {
		return;
	}
	const bool toca = m->Tocando();
	const QString nome = toca ? QFileInfo(m->Lista().value(m->Atual())).completeBaseName() : QString();
	musicaTocando->setText(T("\xE2\x99\xAA %1").arg(musicaTocando->fontMetrics().elidedText(nome, Qt::ElideRight, 130)));
	musicaTocando->setAccessibleName(T("Música tocando: %1").arg(nome));
	musicaTocando->setVisible(toca);
	fila->Arrumar();
}

void BWMesa::MostrarRec()
{
	if (!rec) {
		rec = new BWRecTela(this);
		Soltar(JanelaRec, "rec", T("REC"), rec);
		connect(rec, &BWRecTela::Voltar, this, [this]() { FecharJanela(JanelaRec); });
		/* começar, começa daqui mesmo; parar volta para a mesa, onde fica a pergunta */
		connect(rec, &BWRecTela::Gravar, this, [this]() {
			if (obs_frontend_recording_active()) {
				FecharJanela(JanelaRec);
			}
			AlternarGravacao();
		});
	}
	if (AbrirJanela(JanelaRec)) {
		rec->Abrir();
		blog(LOG_INFO, "[BW mesa] tela REC");
	}
}

void BWMesa::MostrarTelas()
{
	if (!telas) {
		telas = new BWTelasTela(this);
		Soltar(JanelaTelas, "saidas", T("Saídas de vídeo"), telas);
		connect(telas, &BWTelasTela::Voltar, this, [this]() { FecharJanela(JanelaTelas); });
	}
	if (AbrirJanela(JanelaTelas)) {
		telas->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Saidas de video");
	}
}

void BWMesa::MostrarProjeto()
{
	if (!projeto) {
		projeto = new BWProjetoPainel(this);
		Soltar(JanelaProjeto, "projeto", T("Projeto"), projeto);
		connect(projeto, &BWProjetoPainel::Voltar, this, [this]() { FecharJanela(JanelaProjeto); });
		connect(projeto, &BWProjetoPainel::Mudou, this, [this](const QString &recado) { Avisar(recado); });
	}
	if (AbrirJanela(JanelaProjeto)) {
		projeto->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Projeto");
	}
}

/* 3.13b: com uma cena, é para editar aquela */
void BWMesa::MostrarMontarCena(obs_source_t *cena)
{
	if (!montarCena) {
		montarCena = new BWCenaPainel(this);
		Soltar(JanelaCena, "cena", T("Montar cena"), montarCena);
		connect(montarCena, &BWCenaPainel::Voltar, this, [this]() { FecharJanela(JanelaCena); });
		connect(montarCena, &BWCenaPainel::Mudou, this, [this](const QString &recado) {
			RefazerFontes();
			Avisar(recado);
		});
	}
	if (AbrirJanela(JanelaCena)) {
		montarCena->Abrir(cena);
		blog(LOG_INFO, "[BW mesa] tela Montar cena");
	} else if (cena && JanelaAberta(JanelaCena)) {
		montarCena->TrocarPara(cena);
	}
}

/* D4: Ajustar imagem (e o chroma-key) */
void BWMesa::MostrarAjustar(obs_source_t *cena)
{
	if (!ajustar) {
		ajustar = new BWAjustar(this);
		ajustar->aoVoltar = [this]() { FecharJanela(JanelaAjustar); };
		ajustar->aoPendente = [this](const QString &nome, std::function<void()> aplicar) {
			if (!fechando) {
				PedirConfirmacao(T("%1 está no ar com ajustes que o público não viu.").arg(nome.left(28)), T("Aplicar no ar"), std::move(aplicar));
			}
		};
		Soltar(JanelaAjustar, "ajustar", T("Ajustar imagem"), ajustar);
	}
	if (AbrirJanela(JanelaAjustar)) {
		ajustar->Abrir(cena);
		blog(LOG_INFO, "[BW mesa] tela Ajustar imagem");
	} else if (cena && JanelaAberta(JanelaAjustar)) {
		ajustar->TrocarPara(cena);
	}
}

/* 3.14: Som e rotas */
void BWMesa::MostrarRotas()
{
	if (!rotas) {
		rotas = new BWRotasPainel(this);
		rotas->aoVoltar = [this]() { FecharJanela(JanelaRotas); };
		connect(rotas, &BWRotasPainel::PedirReuniao, this, &BWMesa::MostrarReuniao);
		Soltar(JanelaRotas, "rotas", T("Rotas de áudio"), rotas);
	}
	if (AbrirJanela(JanelaRotas)) {
		rotas->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Som e rotas");
		QTimer::singleShot(1500, this, [this]() { BWMedirMinimos(rotas, "Som e rotas"); });
	}
}

/* 3.16, refeito em 28/12: nomes, cargos e logo */
void BWMesa::MostrarGC()
{
	if (!gc) {
		gc = new BWGC(this);
		gc->aoConfigurarOverlay = [this]() { MostrarOverlay(0); };
		Soltar(JanelaGC, "gc2", T("GC: nomes e logo"), gc);
	}
	if (AbrirJanela(JanelaGC)) {
		gc->Abrir();
		blog(LOG_INFO, "[BW mesa] tela GC");
		QTimer::singleShot(1500, this, [this]() { BWMedirMinimos(gc, "GC"); });
	}
}

void BWMesa::MostrarCronometro()
{
	if (!cronometro) {
		cronometro = new BWCronometro(this);
		Soltar(JanelaCronometro, "cronometro", T("Cronômetro"), cronometro);
	}
	if (AbrirJanela(JanelaCronometro)) {
		cronometro->Abrir();
		blog(LOG_INFO, "[BW mesa] tela Cronometro");
	}
}

void BWMesa::MostrarPip()
{
	if (!pip) {
		pip = new BWPipPainel(this);
		Soltar(JanelaPip, "pip", T("PIP"), pip);
	}
	if (AbrirJanela(JanelaPip)) {
		pip->Abrir();
		blog(LOG_INFO, "[BW mesa] tela PIP");
	}
}

void BWMesa::MostrarReuniao()
{
	if (!soltas[JanelaReuniao]) {
		Soltar(JanelaReuniao, "reuniao", T("Reunião"), new BWReuniaoTela(this));
	}
	if (AbrirJanela(JanelaReuniao)) {
		blog(LOG_INFO, "[BW mesa] tela Reuniao");
	}
}

void BWMesa::MostrarRotasDeVideo()
{
	if (!soltas[JanelaRotasDeVideo]) {
		BWRotasDeVideo *tela = new BWRotasDeVideo(this);
		connect(tela, &BWRotasDeVideo::Aviso, this, [this](const QString &texto) { Avisar(texto); });
		connect(tela, &BWRotasDeVideo::PedirSaidas, this, &BWMesa::MostrarTelas);
		connect(tela, &BWRotasDeVideo::PedirRec, this, &BWMesa::MostrarRec);
		Soltar(JanelaRotasDeVideo, "rotasdevideo", T("Rotas de vídeo"), tela);
	}
	if (AbrirJanela(JanelaRotasDeVideo)) {
		blog(LOG_INFO, "[BW mesa] tela Rotas de video");
	}
}

/* os Ajustes no nosso desenho; a janela de configurações do motor fica atrás de "Avançado" */
void BWMesa::MostrarAjustes()
{
	if (!ajustesNossos) {
		ajustesNossos = new BWAjustes(this);
		connect(ajustesNossos, &BWAjustes::PedirRec, this, &BWMesa::MostrarRec);
		connect(ajustesNossos, &BWAjustes::Aviso, this, [this](const QString &texto) { Avisar(texto); });
		Soltar(JanelaAjustes, "ajustes", T("Ajustes"), ajustesNossos);
	}
	if (AbrirJanela(JanelaAjustes)) {
		ajustesNossos->Carregar();
		blog(LOG_INFO, "[BW mesa] tela Ajustes");
	}
}

/* Configurar overlay; numero = o que abre escolhido (0 = o de antes) */
void BWMesa::MostrarOverlay(int numero)
{
	if (!configOverlay) {
		configOverlay = new BWOverlayTela(this);
		configOverlay->aoEditar = [this](int tipo) {
			if (tipo == BWOverlay::Crono) {
				MostrarCronometro();
			} else if (tipo == BWOverlay::Pip) {
				MostrarPip();
			} else {
				MostrarGC();
				gc->MostrarLogo(tipo == BWOverlay::Logo);
			}
		};
		Soltar(JanelaOverlay, "overlay", T("Configurar overlay"), configOverlay);
	}
	if (AbrirJanela(JanelaOverlay)) {
		configOverlay->Abrir();
	}
	if (numero) {
		configOverlay->Escolher(numero);
	}
}

void BWMesa::LigarPainelSom(bool ligar)
{
	painelSom = ligar;
	botaoSom->setChecked(ligar);
	som->setVisible(ligar && mesaVisivel);
	som->Ligar(ligar && mesaVisivel);

	config_t *config = obs_frontend_get_user_config();
	config_set_bool(config, "BWEstudio", "PainelSomDosInputs", ligar);
	config_save_safe(config, "tmp", nullptr);

	blog(LOG_INFO, "[BW mesa] painel Som %s", ligar ? "ligado" : "desligado");
}

void BWMesa::DefinirFormato(Formato novo)
{
	if (novo < 0 || novo >= TotalDeFormatos) {
		return;
	}

	const int anterior = int(formato);
	config_t *config = obs_frontend_get_user_config();

	/* Trocar de formato muda o tamanho de todos os quadros. Se todos forem refeitos no mesmo quadro de vídeo,
	 * o desenho atrasa (medido no PC do dono em 25/12/2026: 18 quadros em 36 trocas). Por isso os quadros param
	 * de ser desenhados, a tela é arrumada e eles voltam um por vez, um a cada quadro de vídeo.
	 * O que está no ar não passa por aqui. "TrocaDeUmaVez=true" no arquivo de configuração volta ao jeito antigo,
	 * só para medir a diferença. */
	const bool aosPoucos = mesaVisivel && !config_get_bool(config, "BWEstudio", "TrocaDeUmaVez");

	if (aosPoucos) {
		tempoDeVolta->stop();
		filaDeVolta.clear();
		noAr->Pausar(true);
		previa->Pausar(true);
		for (BWVideo *video : fontes) {
			video->Pausar(true);
		}
	}

	formato = novo;
	botoesFormato[formato]->setChecked(true);
	for (BWVideo *video : fontes) {
		video->PermitirRenomear(formato != CorteDireto);
	}
	area->setUpdatesEnabled(false);
	Arrumar();
	area->setUpdatesEnabled(true);
	MarcarFontes();

	if (aosPoucos) {
		/* NO AR volta primeiro, depois a PRÉVIA, depois as fontes na ordem dos números */
		filaDeVolta.push_back(noAr);
		if (formato != CorteDireto) {
			filaDeVolta.push_back(previa);
		} else {
			previa->Pausar(false);
		}
		for (BWVideo *video : fontes) {
			filaDeVolta.push_back(video);
		}
		quadrosNaFila = int(filaDeVolta.size());
		const int quadroMs = int((obs_get_frame_interval_ns() + 999999ULL) / 1000000ULL);
		tempoDeVolta->start(std::clamp(quadroMs + 2, 12, 60));
	}

	config_set_int(config, "BWEstudio", "Formato", int(formato));
	tempoDeGuardar->start();

	blog(LOG_INFO, "[BW mesa] formato %d", int(formato));
	MedirTroca(anterior, int(formato));
}

/* Um quadro por batida do relógio: assim só um quadro é refeito por quadro de vídeo */
void BWMesa::VoltarUmQuadro()
{
	while (!filaDeVolta.empty()) {
		QPointer<BWVideo> video = filaDeVolta.front();
		filaDeVolta.pop_front();
		if (video) {
			video->Pausar(false);
			break;
		}
	}

	if (filaDeVolta.empty()) {
		tempoDeVolta->stop();
		blog(LOG_INFO, "[BW mesa] quadros de volta depois da troca: %d", quadrosNaFila);
	}
}

/* Conta, no registro, os quadros que atrasaram no segundo seguinte a cada troca de formato */
void BWMesa::MedirTroca(int de, int para)
{
	const int numero = ++trocasDeFormato;
	const uint32_t desenhados = obs_get_total_frames();
	const uint32_t atrasados = obs_get_lagged_frames();
	video_t *video = obs_get_video();
	const uint32_t pulados = video ? video_output_get_skipped_frames(video) : 0;
	const bool deUmaVez = config_get_bool(obs_frontend_get_user_config(), "BWEstudio", "TrocaDeUmaVez");

	QTimer::singleShot(1000, this, [numero, de, para, desenhados, atrasados, pulados, deUmaVez]() {
		video_t *saida = obs_get_video();
		const uint32_t puladosAgora = saida ? video_output_get_skipped_frames(saida) : 0;
		blog(LOG_INFO,
		     "[BW mesa] troca de formato n. %d (%d -> %d, %s): %u quadros atrasados no desenho e %u pulados "
		     "na codificacao, em %u quadros (1 s depois da troca)",
		     numero, de, para, deUmaVez ? "de uma vez" : "aos poucos", obs_get_lagged_frames() - atrasados,
		     puladosAgora - pulados, obs_get_total_frames() - desenhados);
	});
}

/* Só muda a posição dos quadros na tela do operador */
void BWMesa::Arrumar()
{
	while (QLayoutItem *item = grade->takeAt(0)) {
		delete item;
	}
	while (QLayoutItem *item = gradeFontes->takeAt(0)) {
		delete item;
	}
	for (int i = 0; i < 8; i++) {
		grade->setColumnStretch(i, 0);
		grade->setRowStretch(i, 0);
		gradeFontes->setRowStretch(i, 0);
	}
	for (int i = 0; i < 16; i++) { /* até 12 colunas: a que sobrava de outro formato espremia os quadros */
		gradeFontes->setColumnStretch(i, 0);
	}

	int colunas = 4;
	bool comPrevia = true;

	/* volta ao estado comum; o Lado a lado (desenho MesaNova) põe as medidas dele logo abaixo */
	arrumando = true;
	const bool noDesenho = formato == LadoALado;
	for (BWVideo *tela : {previa, noAr}) {
		tela->setMinimumHeight(48);
		tela->setMaximumHeight(QWIDGETSIZE_MAX);
	}
	quadroBotoes->setMinimumSize(0, 0);
	quadroBotoes->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
	quadroBotoes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	/* a barra OVERLAY e os botões saem dos dois lugares onde podem estar; cada formato os põe no lugar dele.
	 * (Sem tirar a barra do suporte de cima, dois arrumadores mandavam nela e ela caía por cima dos botões:
	 * foto da prova 52040260331.) */
	suporteDaBarra->layout()->removeWidget(barraDoOverlay);
	if (suporteDoTamanho) {
		suporteDaBarra->layout()->removeWidget(suporteDoTamanho);
	}
	for (int i = 0; i < 8; i++) {
		grade->setRowMinimumHeight(i, 0);
		gradeFontes->setRowMinimumHeight(i, 0);
	}
	for (int i = 8; i < 64; i++) {
		gradeFontes->setRowMinimumHeight(i, 0);
		gradeFontes->setRowStretch(i, 0);
	}
	faixaDoCorte->setVisible(noDesenho);
	divisoria->setVisible(noDesenho);
	divisoriaDeitada->setVisible(formato == ProgramaGrande || formato == Mosaico);
	divisoriaEmPe->setVisible(formato == ProgramaGrande || formato == CorteDireto);
	/* O NO AR é tela limpa, sem barra nem tempo (dono, 27/12 16h26). A barra que comanda o que está no ar fica na PRÉVIA no
	 * Lado a lado; nos outros formatos a PRÉVIA é pequena, ou não existe, e ela ganha lugar próprio (ArrumarLivre). */
	if (noDesenho && barraDoAr->parentWidget() != previa) {
		barraDoAr->hide();
		previa->PorEmbaixo(barraDoAr);
	} else if (!noDesenho && barraDoAr->parentWidget() != area) {
		barraDoAr->hide();
		barraDoAr->setParent(area);
	}
	suporteDaBarra->setVisible(!noDesenho);
	if (!noDesenho) {
		for (int n = 4; n < 8; n++) { /* no Lado a lado o 5 a 8 moram ao lado do FUSÃO (ArrumarFaixa) */
			if (botoesDoOverlay[n]->parentWidget() != barraDoOverlay) {
				botoesDoOverlay[n]->setParent(barraDoOverlay);
				botoesDoOverlay[n]->show();
			}
		}
		static_cast<QHBoxLayout *>(suporteDaBarra->layout())->addWidget(barraDoOverlay, 1);
		if (suporteDoTamanho) {
			suporteDaBarra->layout()->addWidget(suporteDoTamanho);
		}
	}

	/* Regra dos quatro formatos (líder, 26/12 22h40): nenhum quadro de fonte com menos de 150 de largura, todos da mesma
	 * largura, e o que não couber ROLA. As colunas saem da largura que a grade tem neste formato e do "Tamanho dos
	 * quadros"; quando a largura muda (troca de formato, janela, painel Som), a mesa se arruma de novo. */
	int larguraDaGrade = rolagemFontes->viewport()->width();
	if (larguraDaGrade < 150) {
		larguraDaGrade = std::max(150, formato == ProgramaGrande ? area->width() * 240 / 1000 - 10 : (formato == CorteDireto ? area->width() * 360 / 1000 - 24 : area->width() - 20 - (kLarguraDasTiras + 12)));
	}
	larguraUsadaNaGrade = larguraDaGrade;
	int colunasQueCabem = std::clamp((larguraDaGrade + 4) / (tamanhoDosQuadros + 12), 1, 12);
	int larguraDoQuadro = std::max(150, (larguraDaGrade - (colunasQueCabem - 1) * 12 - 8) / colunasQueCabem);
	int umaFileira = larguraDoQuadro * 9 / 16 + 30 + 31 + 6;
	/* Tela baixa (1366 x 768): no Lado a lado, com as telas de cima no mínimo (160), uma
	 * fileira de fontes tem de caber INTEIRA. Se não cabe no tamanho pedido, os quadros encolhem (nunca abaixo de 150). */
	const int minimoDasTelas = 160; /* líder, 01h50: imagem da PRÉVIA com menos que isso é pouco */
	if (formato == LadoALado) {
		const int sobra = area->height() - kFaixa - kDivisoria - 3 * 12 - 4 - minimoDasTelas;
		while (umaFileira > sobra && (larguraDaGrade - colunasQueCabem * 12 - 8) / (colunasQueCabem + 1) >= 150 && colunasQueCabem < 12) {
			colunasQueCabem++;
			larguraDoQuadro = std::max(150, (larguraDaGrade - (colunasQueCabem - 1) * 12 - 8) / colunasQueCabem);
			umaFileira = larguraDoQuadro * 9 / 16 + 30 + 31 + 6;
		}
	}

	switch (formato) {
	case ProgramaGrande:
	case Mosaico:
	case CorteDireto:
		/* estes três são postos à mão, com divisórias (ArrumarLivre): o NO AR fica sempre em 16 por 9 */
		comPrevia = formato != CorteDireto;
		linhaBotoes->setDirection(QBoxLayout::LeftToRight);
		if (quadroBotoes->parentWidget() != area) {
			quadroBotoes->setParent(area);
		}
		ArrumarLivre();
		break;
	case LadoALado:
	default:
	{
		/* desenho MesaNova: PRÉVIA e NO AR lado a lado com a altura da divisória; embaixo, a faixa do corte com a
		 * barra OVERLAY; a divisória; e as fontes rolando, com a largura do "Tamanho dos quadros" */
		linhaBotoes->setDirection(QBoxLayout::LeftToRight);
		/* primeiro as fontes: quantas colunas cabem e que altura tem uma fileira. As telas de cima ficam com a
		 * altura da divisória, mas nunca tanto que não sobre uma fileira de fontes INTEIRA à vista. */
		alturaDaAreaUsada = area->height();
		const int tetoDasTelas = std::max(minimoDasTelas, area->height() - kFaixa - kDivisoria - 3 * 12 - umaFileira - 4);
		const int cheia = (area->width() - 12) / 2 * 9 / 16 + 30; /* a imagem em 16 por 9 mais o nome */
		const int altura = std::clamp(alturaDasTelas > 0 ? alturaDasTelas : cheia, minimoDasTelas, tetoDasTelas);
		previa->setFixedHeight(altura);
		noAr->setFixedHeight(altura);
		/* pedido do dono (27/12 15h06): OVERLAY à esquerda; CORTAR e FUSÃO juntos no centro, na divisa entre a PRÉVIA
		 * e o NO AR; MOVER e TELA PRETA no canto direito */
		quadroBotoes->setParent(faixaDoCorte);
		barraDoOverlay->setParent(faixaDoCorte);
		barraDoOverlay->show();
		ArrumarFaixa();
		grade->addWidget(previa, 0, 0);
		grade->addWidget(noAr, 0, 1);
		grade->addWidget(faixaDoCorte, 1, 0, 1, 2);
		grade->addWidget(divisoria, 2, 0, 1, 2);
		if (suporteDoTamanho) {
			/* na mesma linha da divisória, encostado à direita, por cima dela */
			grade->addWidget(suporteDoTamanho, 2, 1, Qt::AlignRight | Qt::AlignVCenter);
			suporteDoTamanho->raise();
		}
		QHBoxLayout *linhaDosInputs = new QHBoxLayout();
		linhaDosInputs->setSpacing(10);
		linhaDosInputs->addWidget(rolagemFontes, 1);
		linhaDosInputs->addWidget(tirasDeSom);
		grade->addLayout(linhaDosInputs, 3, 0, 1, 2);
		grade->setColumnStretch(0, 1);
		grade->setColumnStretch(1, 1);
		grade->setRowStretch(3, 1);
		/* as alturas vão escritas na grade: ela não lê a altura fixa de um quadro que "ignora" o tamanho pedido */
		grade->setRowMinimumHeight(0, altura);
		grade->setRowMinimumHeight(1, kFaixa);
		grade->setRowMinimumHeight(2, kDivisoria);
		break;
	}
	}

	colunas = colunasQueCabem;
	previa->setVisible(comPrevia);
	quadroBotoes->setVisible(comPrevia);
	avisoDireto->setVisible(!comPrevia);

	for (size_t i = 0; i < fontes.size(); i++) {
		gradeFontes->addWidget(fontes[i], int(i) / colunas, int(i) % colunas);
	}
	AcertarBotoes();
	ArrumarOverlay();

	const int linhas = std::max(1, (int(fontes.size()) + colunas - 1) / colunas);
	for (int c = 0; c < colunas; c++) {
		gradeFontes->setColumnStretch(c, 1);
	}
	/* cada quadro: imagem em 16 por 9 na largura da coluna, mais o nome (30) e os números (31); as linhas não esticam, e
	 * o que não couber rola. Vale para os quatro formatos. */
	for (BWVideo *video : fontes) {
		video->setFixedHeight(umaFileira);
	}
	for (int l = 0; l < linhas; l++) {
		gradeFontes->setRowMinimumHeight(l, umaFileira);
	}
	gradeFontes->setRowStretch(linhas, 1);
	quadroFontes->setMinimumHeight(linhas * umaFileira + (linhas - 1) * 12);
	arrumando = false;
	/* o formato novo mudou a largura da grade durante a própria arrumação: as colunas saíram da largura de antes
	 * (Mosaico com um quadro só, esticado; Corte direto com cinco espremidos). Refaz uma vez, no próximo giro. */
	QTimer::singleShot(0, this, [this]() {
		if (!arrumando && std::abs(rolagemFontes->viewport()->width() - larguraUsadaNaGrade) >= 6 && refeitas < 3) {
			refeitas++;
			Arrumar();
		} else {
			refeitas = 0;
		}
	});
}

/* Programa grande, Mosaico e Corte direto. As medidas são partes de mil da área, guardadas por formato.
 *   Programa grande: fontes à esquerda | NO AR em cima | PRÉVIA e botões embaixo.
 *   Mosaico:         fontes em cima | PRÉVIA, botões e NO AR embaixo.
 *   Corte direto:    NO AR à esquerda | fontes à direita. */
void BWMesa::ArrumarLivre()
{
	const int L = area->width(), A = area->height();
	if (formato == LadoALado || L < 300 || A < 200) {
		return;
	}
	const int d = 14;
	const auto parte = [this](const char *nome, int deFabrica) {
		config_t *config = obs_frontend_get_user_config();
		config_set_default_int(config, "BWEstudio", nome, deFabrica);
		return std::clamp(int(config_get_int(config, "BWEstudio", nome)), 50, 950);
	};
	/* põe o quadro com a imagem em 16 por 9, do maior tamanho que cabe em l x a, no meio desse lugar */
	enum Encosto { NaEsquerda, NoMeio, NaDireita };
	const auto por169 = [](BWVideo *video, int x, int y, int l, int a, Encosto onde, int larguraMinima = 0) {
		const int fora = video->AlturaForaDaImagem();
		int largura = l, altura = (l - 4) * 9 / 16 + fora;
		if (altura > a) {
			altura = a;
			largura = std::min(l, std::max({48, larguraMinima, (a - fora) * 16 / 9 + 4}));
		}
		/* de uma vez só: posto num lugar e depois noutro, o quadro deixava um rastro no lugar de antes */
		video->setGeometry(onde == NoMeio ? x + (l - largura) / 2 : (onde == NaDireita ? x + l - largura : x), y, largura, altura);
		return QSize(largura, altura);
	};
	const bool comBarra = !barraDoAr->isHidden();
	const int daBarra = 44;
	/* a fileira de baixo: PRÉVIA, botões (com a barra do que está no ar embaixo deles) e, no Mosaico, o NO AR */
	const auto embaixo = [&](int x, int y, int l, int a, bool comNoAr) {
		const int botoes = std::min(comNoAr ? 330 : 420, l * 2 / 5);
		const int cada = comNoAr ? (l - botoes - 24) / 2 : l - botoes - 12;
		/* largura para a barra de mídia da PRÉVIA ser usada; a imagem, se preciso, fica com faixas */
		const QSize da = por169(previa, x, y, std::max(120, cada), a, NaEsquerda, std::min(300, cada));
		int fim = x + l;
		if (comNoAr) {
			/* o NO AR não tem barra: com esse desconto, as duas imagens saem do mesmo tamanho e na mesma linha */
			const int semBarra = std::max(0, previa->AlturaForaDaImagem() - noAr->AlturaForaDaImagem());
			fim -= por169(noAr, x + l - std::max(120, cada), y, std::max(120, cada), a - semBarra, NaDireita).width() + 12;
		}
		const int xb = x + da.width() + 12, lb = std::max(60, fim - xb);
		const int ab = a - (comBarra ? daBarra + 8 : 0);
		quadroBotoes->setGeometry(xb, y, lb, ab);
		if (comBarra) {
			barraDoAr->setGeometry(xb, y + a - daBarra, lb, daBarra);
		}
	};

	if (formato == ProgramaGrande) {
		const int lado = std::clamp(L * parte("MesaProgramaLado", 240) / 1000, 170, std::max(170, L - 420));
		const int baixo = std::clamp(A * parte("MesaProgramaBaixo", 360) / 1000, 150, std::max(150, A - 180));
		const int x = lado + d, l = L - x;
		rolagemFontes->setGeometry(0, 0, lado, A);
		/* aqui os inputs ocupam o lado inteiro: MASTER e REC ficam no canto direito, embaixo */
		tirasDeSom->setGeometry(L - kLarguraDasTiras, A - baixo, kLarguraDasTiras, baixo);
		divisoriaEmPe->setGeometry(lado, 0, d, A);
		por169(noAr, x, 0, l, A - baixo - d, NoMeio);
		divisoriaDeitada->setGeometry(x, A - baixo - d, l, d);
		embaixo(x, A - baixo, l - kLarguraDasTiras - 12, baixo, false);
	} else if (formato == Mosaico) {
		const int baixo = std::clamp(A * parte("MesaMosaicoBaixo", 380) / 1000, 150, std::max(150, A - 180));
		rolagemFontes->setGeometry(0, 0, L - kLarguraDasTiras - 12, A - baixo - d);
		tirasDeSom->setGeometry(L - kLarguraDasTiras, 0, kLarguraDasTiras, A - baixo - d);
		divisoriaDeitada->setGeometry(0, A - baixo - d, L, d);
		embaixo(0, A - baixo, L, baixo, true);
	} else {
		const int lado = std::clamp(L * parte("MesaDiretoLado", 640) / 1000, 240, std::max(240, L - kLarguraDasTiras - d));
		const int doSom = std::clamp(A * 32 / 100, 160, 260);
		const int doAviso = 40;
		const int reserva = doAviso + 12 + (comBarra ? daBarra + 8 : 0);
		int y = por169(noAr, 0, 0, lado, A - reserva, NoMeio).height() + 8;
		if (comBarra) {
			barraDoAr->setGeometry(0, y, lado, daBarra);
			y += daBarra + 4;
		}
		avisoDireto->setGeometry(0, y + 4, lado, doAviso);
		divisoriaEmPe->setGeometry(lado, 0, d, A);
		rolagemFontes->setGeometry(lado + d, 0, L - lado - d, A - doSom - 12);
		tirasDeSom->setGeometry(L - kLarguraDasTiras, A - doSom, kLarguraDasTiras, doSom);
	}
	AcertarBotoes();
}

void BWMesa::MudarMedida(bool deitada, int quanto)
{
	const char *nome = formato == CorteDireto ? "MesaDiretoLado"
						  : (formato == Mosaico ? "MesaMosaicoBaixo" : (deitada ? "MesaProgramaBaixo" : "MesaProgramaLado"));
	const int total = std::max(1, deitada ? area->height() : area->width());
	/* parte do que está na tela, e não do guardado: no limite, o arrasto de volta responde na hora */
	const int agora = deitada ? area->height() - divisoriaDeitada->y() - divisoriaDeitada->height() : divisoriaEmPe->x();
	const int nova = agora + (deitada ? -quanto : quanto);
	config_set_int(obs_frontend_get_user_config(), "BWEstudio", nome, std::clamp(int(std::lround(nova * 1000.0 / total)), 50, 950));
	ArrumarLivre();
}

void BWMesa::MudarAlturaDasTelas(int quanto)
{
	if (formato != LadoALado) {
		return;
	}
	const int colunasAgora = std::clamp((larguraUsadaNaGrade + 4) / (tamanhoDosQuadros + 12), 1, 12);
	const int umaFileira = std::max(150, (larguraUsadaNaGrade - (colunasAgora - 1) * 12 - 8) / colunasAgora) * 9 / 16 + 30 + 31 + 6;
	const int teto = std::max(160, area->height() - kFaixa - kDivisoria - 3 * 12 - umaFileira - 4);
	const int nova = std::clamp(previa->height() + quanto, 160, teto);
	if (nova == previa->height()) {
		return;
	}
	alturaDasTelas = nova;
	previa->setFixedHeight(nova);
	noAr->setFixedHeight(nova);
	grade->setRowMinimumHeight(0, nova);
	config_set_int(obs_frontend_get_user_config(), "BWEstudio", "MesaTelasDeCima", nova);
}

bool BWMesa::eventFilter(QObject *alvo, QEvent *evento)
{
	if (alvo == quadroBotoes && evento->type() == QEvent::Resize) {
		AcertarBotoes();
	}
	if (alvo == faixaDoCorte && evento->type() == QEvent::Resize && formato == LadoALado) {
		ArrumarFaixa();
	}
	if (alvo == barraDoOverlay && evento->type() == QEvent::Resize) {
		ArrumarOverlay();
	}
	if (alvo == area && evento->type() == QEvent::Resize && formato != LadoALado && !arrumando) {
		ArrumarLivre();
	}
	/* a tela mudou de tamanho (outro monitor, outra resolução): os avisos juntam ou separam de novo */
	if (alvo == area && evento->type() == QEvent::Resize) {
		QTimer::singleShot(0, this, [this]() { JuntarAvisos(); });
	}
	/* a altura da área mudou (janela, avisos que abrem e fecham): a altura das telas de cima depende dela */
	if (alvo == area && evento->type() == QEvent::Resize && formato == LadoALado && !arrumando &&
	    std::abs(area->height() - alturaDaAreaUsada) >= 6) {
		QTimer::singleShot(0, this, [this]() {
			if (!arrumando && formato == LadoALado && std::abs(area->height() - alturaDaAreaUsada) >= 6) {
				Arrumar();
			}
		});
	}
	/* a largura da grade mudou (janela, painel Som): refaz as colunas e a altura dos quadros */
	if (rolagemFontes && alvo == rolagemFontes->viewport() && evento->type() == QEvent::Resize && !arrumando) {
		const int largura = rolagemFontes->viewport()->width();
		if (largura >= 150 && std::abs(largura - larguraUsadaNaGrade) >= 6) {
			QTimer::singleShot(0, this, [this]() {
				if (!arrumando && std::abs(rolagemFontes->viewport()->width() - larguraUsadaNaGrade) >= 6) {
					Arrumar();
				}
			});
		}
	}

	return QWidget::eventFilter(alvo, evento);
}

/* ----- 3.12c: overlay de 1 a 8 ----- */
void BWMesa::TocarNumero(int indiceDaFonte, int numero)
{
	if (indiceDaFonte < 0 || indiceDaFonte >= int(fontes.size())) {
		return;
	}
	OBSSource fonte = fontes[size_t(indiceDaFonte)]->Fonte();
	if (!fonte) {
		return;
	}
	const QString nome = QT_UTF8(obs_source_get_name(fonte));
	if (BWOverlay::Ocupada(numero) && BWOverlay::LerCasa(numero).tipo != BWOverlay::Fonte) {
		Avisar(T("O %1 é de %2. Para trocar, toque em OVERLAY ⚙.").arg(numero).arg(BWOverlay::NomeDaCasa(numero)));
		return;
	}

	/* Pedido do dono (27/12, 22h25): os números embaixo da fonte só MARCAM e DESMARCAM. Quem põe e tira do ar é a faixa
	 * OVERLAY, do lado do CORTAR. Assim um toque a mais aqui nunca muda o que está no ar. */
	QString porque;
	if (BWOverlay::NumeroDa(fonte) != numero) {
		if (BWOverlay::Definir(fonte, numero, &porque)) {
			Avisar(QString::fromUtf8("%1 ficou no overlay %2. Para pôr no ar, toque no %2 da faixa OVERLAY.").arg(nome).arg(numero));
		} else if (!porque.isEmpty()) {
			Avisar(porque);
		}
	} else {
		/* 28/12: tocar de novo ESVAZIAVA o número, e o dono achou que o overlay não salvava. Tirar é pelo botão direito. */
		Avisar(QString::fromUtf8("%1 já está no overlay %2. Para tirar, use o botão direito no %2.").arg(nome).arg(numero));
	}
	AcertarOverlay();
}

void BWMesa::TocarBarraDoOverlay(int numero)
{
	/* número vazio: abre a configuração já nele */
	if (!BWOverlay::Ocupada(numero)) {
		MostrarOverlay(numero);
		return;
	}
	const int tipo = BWOverlay::LerCasa(numero).tipo;
	BWCamadas *camadas = BWCamadas::Motor();
	const bool entrar = !BWOverlay::NoAr(numero);
	bool tratou = true;
	/* pelo motor de cada um: ele confere se tem o que mostrar e avisa o que falta */
	if (tipo == BWOverlay::Nome && camadas) {
		tratou = camadas->PorNome(entrar);
	} else if (tipo == BWOverlay::Logo && camadas) {
		tratou = camadas->PorLogo(entrar);
	} else if (tipo == BWOverlay::Crono && camadas) {
		tratou = camadas->PorCrono(entrar);
	} else if (tipo == BWOverlay::Pip && BWPip::Motor()) {
		tratou = BWPip::Motor()->PorNoAr(entrar);
		if (!tratou) {
			Avisar(T("O PIP está sem input. Escolha em PIP. Nada foi para o ar."));
		}
	} else {
		QString porque;
		BWOverlay::Alternar(numero, &porque);
		if (!porque.isEmpty()) {
			Avisar(porque);
			tratou = false;
		}
	}
	if (tratou) {
		const QString nome = BWOverlay::NomeDaCasa(numero);
		Avisar(BWOverlay::NoAr(numero) ? T("%1 entrou ao vivo, por cima. Número %2.").arg(nome).arg(numero)
					       : T("%1 saiu do ar. Número %2.").arg(nome).arg(numero));
	}
	AcertarOverlay();
}

void BWMesa::AcertarOverlay()
{
	for (BWVideo *video : fontes) {
		OBSSource fonte = video->Fonte();
		const int meu = BWOverlay::NumeroDa(fonte);
		video->PintarNumeros(meu, meu && BWOverlay::NoAr(meu));
	}

	for (int n = 1; n <= 8; n++) {
		QPushButton *botao = botoesDoOverlay[n - 1];
		if (!botao) {
			continue;
		}
		const bool tem = BWOverlay::Ocupada(n), noAr = BWOverlay::NoAr(n);
		const QString nome = tem ? BWOverlay::NomeDaCasa(n) : T("Livre");
		nomesDoOverlay[n - 1] = nome;
		botao->setToolTip(QString::number(n) + ": " + nome);
		botao->setAccessibleName(QString::fromUtf8("Overlay %1: %2; %3").arg(n).arg(nome).arg(noAr ? "NO AR" : (tem ? "fora do ar" : "livre")));
		/* 32 + as duas bordas de 2 = os 36 do botão. A margem vai a zero: a do tema soma em cima e embaixo e cortava a borda
		 * de baixo (foto do dono, 27/12 15h04). */
		botao->setStyleSheet(
			noAr ? "QPushButton { text-align: left; margin: 0; padding: 0 5px; min-height: 32px; max-height: 32px; border: 2px solid #C4262E; border-radius: 6px; background: #C4262E; color: #FFFFFF; font-size: 11px; font-weight: 700; }"
			     : (tem ? "QPushButton { text-align: left; margin: 0; padding: 0 5px; min-height: 32px; max-height: 32px; border: 2px solid #FFB547; border-radius: 6px; background: transparent; color: #F5F1EA; font-size: 11px; font-weight: 700; }"
				    : "QPushButton { text-align: left; margin: 0; padding: 0 5px; min-height: 32px; max-height: 32px; border: 2px solid #4A5060; border-radius: 6px; background: transparent; color: #B4B8C2; font-size: 11px; font-weight: 700; }"));
	}
	ArrumarOverlay();
}

/* A faixa embaixo das telas, no Lado a lado (pedido do dono, 27/12): OVERLAY 1 a 4 | CORTAR e FUSÃO no centro | 5 a 8 |
 * MOVER e TELA PRETA no canto. Os oito quadros têm a mesma largura. */
void BWMesa::ArrumarFaixa()
{
	const int total = faixaDoCorte->width();
	const int inicio = std::max(0, total / 2 - (94 + 6 + 94) / 2);
	const auto cadaUm = [total, inicio](int doCanto) { return (total - inicio - (94 + 6 + 94) - 12 - 12 - doCanto - 3 * 4) / 4; };
	larguraDoMover = 94;
	larguraDaPreta = 116;
	int cada = cadaUm(larguraDoMover + 6 + larguraDaPreta);
	if (cada < 56) { /* tela estreita: os dois do canto cedem espaço */
		larguraDoMover = 72;
		larguraDaPreta = 96;
		cada = cadaUm(larguraDoMover + 6 + larguraDaPreta);
	}
	larguraDoOverlay = cada >= 24 ? std::min(cada, 110) : 0; /* 0: não cabe dividir, os oito ficam à esquerda */
	if (!larguraDoOverlay) {
		larguraDoMover = 94;
		larguraDaPreta = 116;
	}
	for (int n = 4; n < 8; n++) {
		QWidget *casa = larguraDoOverlay ? quadroBotoes : barraDoOverlay;
		if (botoesDoOverlay[n]->parentWidget() != casa) {
			botoesDoOverlay[n]->setParent(casa);
			botoesDoOverlay[n]->show();
		}
	}
	barraDoOverlay->setGeometry(0, 1, std::max(0, inicio - 12), kFaixa - 2);
	quadroBotoes->setGeometry(inicio, 0, total - inicio, kFaixa);
	AcertarBotoes();
	ArrumarOverlay();
}

/* os 8 quadros do OVERLAY: mesma largura, inteiros, e o nome encurtado no que couber (o nome todo fica na dica) */
void BWMesa::ArrumarOverlay()
{
	const int espaco = 4;
	const bool dividido = formato == LadoALado && larguraDoOverlay > 0;
	const int naBarra = dividido ? 4 : 8;
	const auto cada = [&](int comeco) { return (barraDoOverlay->width() - comeco - (naBarra - 1) * espaco) / naBarra; };
	/* sem lugar para a palavra fica só a engrenagem; sem lugar nem para ela, o botão direito num número abre a mesma tela */
	const int inteiro = rotuloDoOverlay->fontMetrics().horizontalAdvance(T("OVERLAY ⚙")) + 14;
	const int minimo = dividido ? larguraDoOverlay : 46;
	const int doRotulo = cada(inteiro) >= minimo ? inteiro : 26;
	const bool comRotulo = cada(doRotulo) >= minimo;
	rotuloDoOverlay->setText(doRotulo == inteiro ? T("OVERLAY ⚙") : T("⚙"));
	rotuloDoOverlay->setVisible(comRotulo);
	/* o tema do Windows não deixa o botão ocupar a altura pedida: centraliza pelo tamanho que ele tem de verdade */
	rotuloDoOverlay->setFixedHeight(20);
	rotuloDoOverlay->setGeometry(0, 0, doRotulo, rotuloDoOverlay->height());
	const int meioDoRotulo = (barraDoOverlay->height() - rotuloDoOverlay->height()) / 2;
	rotuloDoOverlay->move(0, meioDoRotulo);
	const int comeco = comRotulo ? doRotulo : 0;
	const int largura = dividido ? larguraDoOverlay : std::clamp(cada(comeco), 20, 160);
	QFont letra = rotuloDoOverlay->font();
	letra.setPixelSize(11);
	letra.setWeight(QFont::Bold);
	const QFontMetrics medida(letra);
	for (int n = 0; n < 8; n++) {
		QPushButton *botao = botoesDoOverlay[n];
		if (!botao) {
			continue;
		}
		const QString nome = largura >= 40 ? medida.elidedText(nomesDoOverlay[n], Qt::ElideRight, largura - 14) : QString();
		botao->setText(nome.isEmpty() ? QString::number(n + 1) : QString::number(n + 1) + "\n" + nome);
		if (n < naBarra) {
			/* dividido: o 4 encosta no CORTAR, e o 5 encosta no FUSÃO */
			const int x = dividido ? barraDoOverlay->width() - (4 - n) * largura - (3 - n) * espaco : comeco + n * (largura + espaco);
			botao->setGeometry(x, (barraDoOverlay->height() - kNumero) / 2, largura, kNumero);
			if (n == 0 && dividido) {
				rotuloDoOverlay->move(std::max(0, x - doRotulo), meioDoRotulo);
			}
		} else {
			botao->setGeometry(94 + 6 + 94 + 12 + (n - 4) * (largura + espaco), (quadroBotoes->height() - kNumero) / 2, largura, kNumero);
		}
	}
}

/* Como no desenho: os botões ocupam o quadro inteiro. Empilhados, CORTAR fica com o dobro da FUSÃO.
 * A posição é posta à mão (sem layout): as medidas do estilo brigavam com a altura pedida. */
void BWMesa::AcertarBotoes()
{
	if (!cortar || !fusao) {
		return;
	}

	const int largura = quadroBotoes->width();
	const int altura = quadroBotoes->height();
	const int espaco = 10;

	/* quatro botões: CORTAR fica com 2 partes de 5; FUSÃO, MOVER e TELA PRETA com 1 parte cada */
	QWidget *outros[3] = {fusao, mover, telaPreta};
	/* na faixa (ver ArrumarFaixa): CORTAR e FUSÃO no começo do quadro, que é o centro da mesa; MOVER e TELA PRETA no fim */
	if (formato == LadoALado) {
		const int y = std::max(0, (altura - kCorte) / 2);
		cortar->setGeometry(0, y, 94, kCorte);
		fusao->setGeometry(94 + 6, y, 94, kCorte);
		if (telaPreta) {
			telaPreta->setGeometry(largura - larguraDaPreta, y, larguraDaPreta, kCorte);
		}
		if (mover) {
			mover->setGeometry(largura - larguraDaPreta - 6 - larguraDoMover, y, larguraDoMover, kCorte);
		}
		return;
	}
	/* Programa grande e Mosaico: tamanho de botão, e não do espaço que sobrou (esticados, ficavam tortos e um por cima do
	 * outro). Cabendo, uma linha; estreito, duas de dois. */
	{
		const int vao = 8;
		const bool umaLinha = largura >= 72 * 3 + 96 + 3 * vao;
		const int linhas = umaLinha ? 1 : 2;
		const int h = std::clamp((altura - (linhas - 1) * vao) / linhas, 32, umaLinha ? 64 : 56);
		const int y0 = std::max(0, (altura - linhas * h - (linhas - 1) * vao) / 2);
		if (umaLinha) {
			const int total = std::min(largura, 620), x0 = (largura - total) / 2;
			const int parte = (total - 3 * vao) / 9; /* CORTAR 3, os outros 2 */
			cortar->setGeometry(x0, y0, total - 3 * vao - 6 * parte, h);
			int x = x0 + total - 3 * vao - 6 * parte + vao;
			for (QWidget *botao : outros) {
				if (botao) {
					botao->setGeometry(x, y0, 2 * parte, h);
				}
				x += 2 * parte + vao;
			}
		} else {
			const int cada = (largura - vao) / 2;
			QWidget *todos[4] = {cortar, fusao, mover, telaPreta};
			for (int i = 0; i < 4; i++) {
				if (todos[i]) {
					todos[i]->setGeometry((i % 2) * (cada + vao), y0 + (i / 2) * (h + vao), cada, h);
				}
			}
		}
	}
}

void BWMesa::LimparFontes()
{
	tempoDeVolta->stop();
	filaDeVolta.clear();
	noAr->Pausar(false);
	previa->Pausar(false);

	/* se um nome estava sendo escrito, a caixa some junto com o quadro: as teclas voltam */
	for (QShortcut *atalho : atalhos) {
		atalho->setEnabled(true);
	}

	for (BWVideo *video : fontes) {
		gradeFontes->removeWidget(video);
		delete video;
	}
	fontes.clear();
	midias.clear();
}

/* Cada cena do programa é uma fonte da mesa. Até 16 aparecem; as teclas 1 a 8 escolhem as 8 primeiras. */
void BWMesa::RefazerFontes()
{
	LimparFontes();
	if (fechando) {
		return;
	}

	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);

	/* Ordem da mesa: primeiro as cenas da montagem, na ordem delas; depois as que entraram pelo
	 * Adicionar fonte, na ordem em que entraram. Assim uma fonte nova nunca muda o número das outras. */
	std::vector<std::pair<long long, obs_source_t *>> ordenadas;
	for (size_t i = 0; i < lista.sources.num; i++) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(lista.sources.array[i]);
		ordenadas.emplace_back(obs_data_get_int(guardado, "bw_fonte_ordem"), lista.sources.array[i]);
	}
	std::stable_sort(ordenadas.begin(), ordenadas.end(),
			 [](const std::pair<long long, obs_source_t *> &a, const std::pair<long long, obs_source_t *> &b) {
				 return a.first < b.first;
			 });

	ordemAtual.clear();
	for (auto &par : ordenadas) {
		ordemAtual.push_back(OBSGetWeakRef(par.second));
	}

	const size_t total = std::min<size_t>(ordenadas.size(), 16);
	for (size_t i = 0; i < total; i++) {
		obs_source_t *cena = ordenadas[i].second;
		BWVideo *video = new BWVideo(BWVideo::Tipo::Fonte, quadroFontes);
		video->DefinirFonte(cena);
		video->DefinirTextos(QString::number(i + 1), QT_UTF8(obs_source_get_name(cena)));
		video->LigarImagem(mesaVisivel);
		const int indice = int(i);
		midias.push_back(BWMidia::Ler(cena));
		/* fora do Corte direto o toque vale ao soltar o botão: dá para arrastar um quadro sobre o outro */
		video->PermitirArrastar(formato != CorteDireto, indice);
		connect(video, &BWVideo::Tocado, this, [this, indice]() {
			/* Ctrl ou Shift no toque: só marca (para excluir várias de uma vez); não mexe na prévia nem no ar */
			const Qt::KeyboardModifiers teclas = QApplication::keyboardModifiers();
			if (teclas & (Qt::ControlModifier | Qt::ShiftModifier)) {
				MarcarComTecla(indice, bool(teclas & Qt::ShiftModifier));
				return;
			}
			if (!tambemMarcadas.empty()) {
				tambemMarcadas.clear(); /* toque comum desfaz o conjunto, mesmo se for na principal */
				PintarMarcadas();
			}
			if (indice < int(fontes.size())) {
				Selecionar(fontes[size_t(indice)]->Fonte());
			}
			TocarFonte(indice);
		});
		connect(video, &BWVideo::MenuPedido, this, [this, indice](const QPoint &naTela) { AbrirMenuDaFonte(indice, naTela); });
		connect(video, &BWVideo::NumeroTocado, this, [this, indice](int numero) { TocarNumero(indice, numero); });
		connect(video, &BWVideo::TirarDoArEExcluir, this, [this]() { RemoverSelecionada(true); });
		connect(video, &BWVideo::CancelarNoAr, this, [this]() {
			blog(LOG_INFO, "[BW mesa] excluir cancelado: a fonte continua no ar");
			FecharPerguntaNoAr();
		});
		connect(video, &BWVideo::Solta, this, [this, indice](int de) { MudarOrdem(de, indice); });
		/* no Corte direto o primeiro clique já põe no ar: lá não se troca nome */
		video->PermitirRenomear(formato != CorteDireto);
		/* enquanto o nome é escrito, Enter e as teclas 1 a 8 são da caixa de texto, não da mesa */
		connect(video, &BWVideo::Renomeando, this, [this](bool escrevendo) {
			for (QShortcut *atalho : atalhos) {
				atalho->setEnabled(!escrevendo);
			}
		});
		connect(video, &BWVideo::Recado, this, [this](const QString &texto) { Avisar(texto); });
		/* o nome novo aparece na hora também em PRÉVIA e NO AR. Se a fonte renomeada está no ar,
		 * o registro NÃO ganha linha "no ar": nada mudou para o público. */
		connect(video, &BWVideo::Renomeada, this, [this]() {
			OBSSourceAutoRelease cenaNoAr = obs_frontend_get_current_scene();
			ultimoNoAr = cenaNoAr ? QT_UTF8(obs_source_get_name(cenaNoAr)) : QString();
			MarcarFontes();
		});
		fontes.push_back(video);
	}

	if (lista.sources.num > 16) {
		blog(LOG_INFO, "[BW mesa] %d cenas; a mesa mostra as 16 primeiras", int(lista.sources.num));
	}

	obs_frontend_source_list_free(&lista);

	BPtr<char> nomeColecao = obs_frontend_get_current_scene_collection();
	colecao->setText(QT_UTF8(nomeColecao.Get()));

	Arrumar();
	MarcarFontes();
	RolarAteASelecionada();
}

/* Vermelho com a palavra NO AR, verde com a palavra PRÉVIA: nunca só a cor */
void BWMesa::MarcarFontes()
{
	if (fechando) {
		return;
	}
	const bool comPrevia = obs_frontend_preview_program_mode_active() && formato != CorteDireto;

	OBSSourceAutoRelease cenaNoAr = obs_frontend_get_current_scene();
	OBSSourceAutoRelease cenaPrevia = obs_frontend_preview_program_mode_active()
						  ? obs_frontend_get_current_preview_scene()
						  : nullptr;
	obs_source_t *ponteiroAr = cenaNoAr;
	obs_source_t *ponteiroPrevia = comPrevia ? cenaPrevia.Get() : nullptr;

	for (BWVideo *video : fontes) {
		OBSSource origem = video->Fonte();
		obs_source_t *ponteiro = origem;

		if (ponteiro && ponteiro == ponteiroAr) {
			video->DefinirEstado("ar");
		} else if (ponteiro && ponteiro == ponteiroPrevia) {
			video->DefinirEstado("previa");
		} else {
			video->DefinirEstado("");
		}
	}

	const QString nomeNoAr = ponteiroAr ? QT_UTF8(obs_source_get_name(ponteiroAr)) : QString();
	if (nomeNoAr != ultimoNoAr) {
		ultimoNoAr = nomeNoAr;
		blog(LOG_INFO, "[BW mesa] no ar: '%s'", QT_TO_UTF8(nomeNoAr));
	}

	for (BWVideo *video : fontes) {
		OBSSource origem = video->Fonte();
		video->Selecionar(EstaMarcada(origem));
	}
	AcertarEnsaio();
	midiaDaPrevia = (mesaVisivel && ponteiroPrevia) ? BWMidia::Ler(ensaio ? obs_scene_get_source(ensaio) : ponteiroPrevia) : BWMidia::DaCena();
	AcertarCapas();

	noAr->DefinirTextos(BWTelaPreta::Ligada() ? T("NO AR  ·  TELA PRETA LIGADA") : T("NO AR"), nomeNoAr);
	if (!ensaio) {
		previa->DefinirFonte(mesaVisivel ? ponteiroPrevia : nullptr);
	}
	previa->DefinirTextos(T("PREVIEW"), ponteiroPrevia ? QT_UTF8(obs_source_get_name(ponteiroPrevia)) : QString());
	AcertarOverlay();
}

void BWMesa::TocarFonte(int indice)
{
	if (!mesaVisivel || indice < 0 || indice >= int(fontes.size())) {
		return;
	}

	OBSSource origem = fontes[size_t(indice)]->Fonte();
	if (!origem) {
		return;
	}

	if (formato == CorteDireto || !obs_frontend_preview_program_mode_active()) {
		/* corte direto: tocar já põe no ar, sempre com corte seco */
		if (!DefinirTransicao("cut_transition")) {
			blog(LOG_WARNING, "[BW mesa] corte seco nao encontrado; nada foi para o ar");
			Avisar(T("Não achei o corte seco. Nada foi para o ar."));
			return;
		}
		BWTocador::AntesDeEntrar(origem); /* D1: vídeo que já está no ar (acabado ou tocando) recomeça */
		obs_frontend_set_current_scene(origem);
		blog(LOG_INFO, "[BW mesa] no ar por corte direto: '%s'", obs_source_get_name(origem));
	} else {
		obs_frontend_set_current_preview_scene(origem);
	}
	RolarAte(origem); /* escolhida pela tecla do número: a grade rola até ela aparecer */
}

void BWMesa::Cortar(const char *transicao)
{
	if (!mesaVisivel || formato == CorteDireto || !obs_frontend_preview_program_mode_active()) {
		return;
	}

	/* sem achar a transição pedida, não corta com outra calado */
	if (!DefinirTransicao(transicao)) {
		blog(LOG_WARNING, "[BW mesa] transicao '%s' nao encontrada; nada foi para o ar", transicao);
		Avisar(strcmp(transicao, "cut_transition") == 0
			       ? T("Não achei o corte seco. Nada foi para o ar.")
			       : (strcmp(transicao, "move_transition") == 0 ? T("Não achei o MOVER. Nada foi para o ar.")
									      : T("Não achei a fusão. Nada foi para o ar.")));
		return;
	}

	/* D1: o vídeo da prévia que já está no ar (acabado ou tocando) recomeça do início com o corte */
	{
		OBSSourceAutoRelease daPrevia = obs_frontend_get_current_preview_scene();
		const qint64 marca = BWTocador::Ler(CenaDoControle()).entraMs;
		marcadaAntes = OBSGetWeakRef(daPrevia);
		marcaDeAntes = marca;
		BWTocador::AntesDeEntrar(daPrevia, ensaio ? marca : 0);
	}
	obs_frontend_preview_program_trigger_transition();
	blog(LOG_INFO, "[BW mesa] corte pedido (%s)", transicao);
}

/* Confirmação dentro da mesa: não trava o corte, é em português e some sozinha em 5 s sem fazer nada */
/* ------------------------------------------------------------------------- */
/* 3.12b · mídia na mesa                                                     */

namespace {
bool MidiaTocando(const BWMidia::DaCena &midia)
{
	if (!midia.entrada || midia.tipo == BWMidia::Imagem) {
		return false;
	}
	switch (obs_source_media_get_state(midia.entrada)) {
	case OBS_MEDIA_STATE_PLAYING:
	case OBS_MEDIA_STATE_OPENING:
	case OBS_MEDIA_STATE_BUFFERING:
	case OBS_MEDIA_STATE_PAUSED:
		return true;
	default:
		return false;
	}
}

/* devolve true se a capa deve ficar na frente */
bool PorCapa(BWVideo *video, const BWMidia::DaCena &lida, obs_source_t *cena)
{
	if (!video->Capa()) {
		return false;
	}
	BWMidia::DaCena midia = lida;
	/* a lista de Vídeos parada mostrava um quadro preto: mostra a capa do vídeo que vai entrar */
	if (midia.tipo == BWMidia::Nenhum && cena && BWVideos::Motor() && BWVideos::Motor()->Cena().Get() == cena) {
		const QString pronto = BWVideos::Motor()->Lista().value(BWVideos::Motor()->Atual());
		if (!pronto.isEmpty()) {
			midia.tipo = BWMidia::Video;
			midia.caminho = pronto;
			midia.entrada = BWVideos::Motor()->Entrada();
		}
	}
	if (midia.tipo == BWMidia::Nenhum) {
		video->MostrarCapa(false);
		return false;
	}
	BWCapas::Capa capa = BWCapas::Motor()->Pedir(midia.caminho, midia.tipo);
	if (midia.tipo == BWMidia::Video && !capa.imagem.isNull() && !MidiaTocando(midia)) {
		capa.imagem = BWCapaAjustada::De(cena, capa.imagem);
	}
	const bool sumido = capa.pronta && !capa.existe;
	/* imagem parada já aparece viva; vídeo e áudio só têm imagem viva enquanto tocam */
	const bool mostrar = sumido || (midia.tipo != BWMidia::Imagem && !MidiaTocando(midia));
	video->Capa()->Definir(midia.tipo, capa, QFileInfo(midia.caminho).fileName());
	if (video->CapaNaTela() != mostrar) {
		blog(LOG_INFO, "[BW mesa] quadro de '%s': %s (estado da midia: %d; arquivo %s)", obs_source_get_name(midia.entrada),
		     mostrar ? "capa" : "imagem viva", midia.entrada ? int(obs_source_media_get_state(midia.entrada)) : -1,
		     sumido ? "NAO encontrado" : "no lugar");
	}
	video->MostrarCapa(mostrar);
	return mostrar;
}
} // namespace

void BWMesa::AcertarCapas()
{
	if (!mesaVisivel) {
		return;
	}

	OBSSource marcada = OBSGetStrongRef(selecionada);
	for (size_t i = 0; i < fontes.size() && i < midias.size(); i++) {
		const bool comCapa = PorCapa(fontes[i], midias[i], fontes[i]->Fonte());
		OBSSource origem = fontes[i]->Fonte();
		if (!origem) {
			continue;
		}
		const BWMidia::DaCena &m = midias[i];
		QString frase = T("Input %1: %2").arg(i + 1).arg(QT_UTF8(obs_source_get_name(origem)));
		const QString estado = fontes[i]->property("estado").toString();
		frase += estado == "ar" ? T("; NO AR") : (estado == "previa" ? T("; PREVIEW") : T("; livre"));
		if (EstaMarcada(origem)) {
			frase += T("; selecionada");
		}
		if (m.tipo != BWMidia::Nenhum) {
			frase += T("; ") + BWMidia::NomeDoTipo(m.tipo).toLower() + (comCapa ? T("; capa") : T("; imagem viva"));
		}
		fontes[i]->Descrever(frase);
	}
	PorCapa(previa, midiaDaPrevia, CenaDaPrevia());
}

/* Várias fontes marcadas (Ctrl e Shift): "selecionada" continua sendo a principal (F2, Ctrl+D, R e o menu valem para
 * ela); "tambemMarcadas" são as outras. Delete vale para todas. */
bool BWMesa::EstaMarcada(obs_source_t *cena)
{
	if (!cena) {
		return false;
	}
	OBSSource principal = OBSGetStrongRef(selecionada);
	if (principal.Get() == cena) {
		return true;
	}
	for (const OBSWeakSource &fraca : tambemMarcadas) {
		OBSSource outra = OBSGetStrongRef(fraca);
		if (outra.Get() == cena) {
			return true;
		}
	}
	return false;
}

/* todas as marcadas que ainda existem, na ordem da tela */
std::vector<OBSSource> BWMesa::Marcadas()
{
	std::vector<OBSSource> lista;
	for (const OBSWeakSource &fraca : ordemAtual) {
		OBSSource cena = OBSGetStrongRef(fraca);
		if (cena && EstaMarcada(cena)) {
			lista.push_back(cena);
		}
	}
	return lista;
}

void BWMesa::PintarMarcadas()
{
	for (BWVideo *video : fontes) {
		OBSSource origem = video->Fonte();
		video->Selecionar(EstaMarcada(origem));
	}
	AcertarCapas();
}

/* Ctrl + toque: marca ou desmarca só aquela. Shift + toque: marca da principal até ela. Nenhum dos dois mexe na prévia
 * nem no ar (no Corte direto um toque comum corta: marcar não pode cortar). */
void BWMesa::MarcarComTecla(int indice, bool intervalo)
{
	if (!mesaVisivel || indice < 0 || indice >= int(fontes.size())) {
		return;
	}
	OBSSource cena = fontes[size_t(indice)]->Fonte();
	if (!cena) {
		return;
	}
	FecharPerguntaNoAr();
	OBSSource principal = OBSGetStrongRef(selecionada);
	const int daPrincipal = IndiceDaSelecionada();
	if (!principal || daPrincipal < 0) {
		tambemMarcadas.clear();
		selecionada = OBSGetWeakRef(cena);
	} else if (intervalo) {
		tambemMarcadas.clear();
		const int de = std::min(daPrincipal, indice), ate = std::max(daPrincipal, indice);
		for (int i = de; i <= ate; i++) {
			OBSSource outra = fontes[size_t(i)]->Fonte();
			if (outra && outra.Get() != principal.Get()) {
				tambemMarcadas.push_back(OBSGetWeakRef(outra));
			}
		}
	} else if (principal.Get() == cena.Get()) {
		/* desmarcar a principal: outra marcada assume; sem outra, fica sem seleção */
		selecionada = OBSWeakSource();
		while (!tambemMarcadas.empty() && !OBSGetStrongRef(selecionada)) {
			selecionada = tambemMarcadas.front();
			tambemMarcadas.erase(tambemMarcadas.begin());
		}
	} else {
		bool estava = false;
		for (size_t i = 0; i < tambemMarcadas.size(); i++) {
			OBSSource outra = OBSGetStrongRef(tambemMarcadas[i]);
			if (outra.Get() == cena.Get()) {
				tambemMarcadas.erase(tambemMarcadas.begin() + ptrdiff_t(i));
				estava = true;
				break;
			}
		}
		if (!estava) {
			tambemMarcadas.push_back(OBSGetWeakRef(cena));
		}
	}
	PintarMarcadas();
	setFocus();
	const int quantas = int(Marcadas().size());
	blog(LOG_INFO, "[BW mesa] marcadas: %d (%s)", quantas, intervalo ? "Shift" : "Ctrl");
	if (quantas > 1) {
		Avisar(T("%1 inputs marcados. Delete exclui todos; Ctrl+Z desfaz de uma vez.").arg(quantas));
	}
}

void BWMesa::Selecionar(obs_source_t *cena)
{
	OBSSource antes = OBSGetStrongRef(selecionada);
	/* escolher uma das marcadas (botão direito numa delas, por exemplo) só troca a principal; qualquer outra escolha
	 * desfaz o conjunto */
	bool eraDasOutras = false;
	for (size_t i = 0; cena && i < tambemMarcadas.size(); i++) {
		OBSSource outra = OBSGetStrongRef(tambemMarcadas[i]);
		if (outra.Get() == cena) {
			tambemMarcadas[i] = selecionada;
			eraDasOutras = true;
			break;
		}
	}
	if (!eraDasOutras && antes.Get() != cena) {
		tambemMarcadas.clear();
	}
	if (antes.Get() == cena) {
		return;
	}
	FecharPerguntaNoAr(); /* D6: a pergunta era da fonte que estava selecionada */
	selecionada = cena ? OBSGetWeakRef(cena) : OBSWeakSource();
	for (BWVideo *video : fontes) {
		OBSSource origem = video->Fonte();
		video->Selecionar(EstaMarcada(origem));
	}
	blog(LOG_INFO, "[BW mesa] selecionada: '%s'", cena ? obs_source_get_name(cena) : "");
	AcertarCapas();
	setFocus();
	RolarAteASelecionada();
}

/* 3.12c: com a grade rolando, a fonte selecionada (a que acabou de ser solta na mesa, por exemplo) pode nascer fora da
 * vista. Rola até ela, depois que a grade se arrumar. */
void BWMesa::RolarAte(obs_source_t *cena)
{
	OBSWeakSource fraca = OBSGetWeakRef(cena);
	QTimer::singleShot(80, this, [this, fraca]() {
		OBSSource marcada = OBSGetStrongRef(fraca);
		if (!marcada || !rolagemFontes) {
			return;
		}
		for (BWVideo *video : fontes) {
			OBSSource origem = video->Fonte();
			if (origem.Get() == marcada.Get()) {
				rolagemFontes->ensureWidgetVisible(video, 0, 10);
				break;
			}
		}
	});
}

void BWMesa::RolarAteASelecionada()
{
	QTimer::singleShot(80, this, [this]() {
		OBSSource marcada = OBSGetStrongRef(selecionada);
		if (!marcada || !rolagemFontes) {
			return;
		}
		for (BWVideo *video : fontes) {
			OBSSource origem = video->Fonte();
			if (origem.Get() == marcada.Get()) {
				rolagemFontes->ensureWidgetVisible(video, 0, 10);
				break;
			}
		}
	});
}

int BWMesa::IndiceDaSelecionada()
{
	OBSSource marcada = OBSGetStrongRef(selecionada);
	if (!marcada) {
		return -1;
	}
	for (size_t i = 0; i < fontes.size(); i++) {
		OBSSource origem = fontes[i]->Fonte();
		if (origem.Get() == marcada.Get()) {
			return int(i);
		}
	}
	return -1;
}

/* o input tem som e nenhum pedaço dele está ligado na saída HDMI das Rotas de áudio? */
static bool SomVaiParaOHdmi(obs_source_t *cena)
{
	struct Conta {
		int comSom = 0, noHdmi = 0;
	} conta;
	if (obs_scene_t *c = obs_scene_from_source(cena)) {
		obs_scene_enum_items(
			c,
			[](obs_scene_t *, obs_sceneitem_t *peca, void *dados) {
				obs_source_t *f = obs_sceneitem_get_source(peca);
				if (obs_source_get_output_flags(f) & OBS_SOURCE_AUDIO) {
					static_cast<Conta *>(dados)->comSom++;
					static_cast<Conta *>(dados)->noHdmi += (obs_source_get_audio_mixers(f) >> BWRotas::Telao) & 1;
				}
				return true;
			},
			&conta);
	}
	return !conta.comSom || conta.noHdmi;
}

/* Botão direito: só o que se aplica ao tipo. Abrir o menu seleciona a fonte e NUNCA muda o ar nem a prévia. */
void BWMesa::AbrirMenuDaFonte(int indice, const QPoint &naTela)
{
	if (!mesaVisivel || indice < 0 || indice >= int(fontes.size())) {
		return;
	}
	OBSSource cena = fontes[size_t(indice)]->Fonte();
	if (!cena) {
		return;
	}
	Selecionar(cena);

	const BWMidia::DaCena midia = indice < int(midias.size()) ? midias[size_t(indice)] : BWMidia::DaCena();
	const bool comPrevia = obs_frontend_preview_program_mode_active() && formato != CorteDireto;
	const bool temImagem = midia.tipo != BWMidia::Audio;
	const bool temSom = midia.tipo == BWMidia::Video || midia.tipo == BWMidia::Audio || midia.tipo == BWMidia::Nenhum;
	const bool eArquivo = midia.tipo != BWMidia::Nenhum;

	QMenu *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setAccessibleName(T("Menu do input"));
	blog(LOG_INFO, "[BW mesa] menu da fonte aberto: '%s'", obs_source_get_name(cena));

	{
		OBSDataAutoRelease marcas = obs_source_get_private_settings(cena);
		if (strcmp(obs_data_get_string(marcas, "bw_fonte_tipo"), "videos") == 0) {
			connect(menu->addAction(T("Abrir a lista de vídeos")), &QAction::triggered, this, &BWMesa::MostrarVideos);
		}
	}
	if (comPrevia) {
		connect(menu->addAction(T("Pôr no preview")), &QAction::triggered, this, [this, indice]() { TocarFonte(indice); });
	}
	if (BWCena::Montada(cena)) {
		connect(menu->addAction(T("Editar cena")), &QAction::triggered, this, [this, cena]() { MostrarMontarCena(cena); });
	} else if (temImagem) {
		connect(menu->addAction(T("Ajustar imagem")), &QAction::triggered, this, [this, cena]() {
			MostrarAjustar(cena);
		});
	}
	if (temSom) {
		connect(menu->addAction(T("Rotas de áudio")), &QAction::triggered, botaoRotas, &QPushButton::click);
	}
	if (midia.tipo == BWMidia::Video || midia.tipo == BWMidia::Audio) {
		QAction *repetir = menu->addAction(T("Repetir"));
		repetir->setCheckable(true);
		repetir->setChecked(BWMidia::Repete(cena));
		connect(repetir, &QAction::triggered, this, [this, cena](bool marcado) {
			BWMidia::DefinirRepetir(cena, marcado);
			Avisar(marcado ? T("Repetir ligado: ao chegar no fim, volta ao começo.") : T("Repetir desligado: toca uma vez."));
		});
	}
	/* pedido do dono (28/12, 00h43): clicar na fonte e mandar para uma saída, com a lista das que estão ligadas no computador */
	if (temImagem && BWTelas::Motor()) {
		QMenu *mostrarEm = menu->addMenu(T("Mostrar em tela cheia"));
		for (const BWTelas::Saida &s : BWTelas::Motor()->Saidas()) {
			if (!s.tela || s.operador) {
				continue; /* cabo solto; e a tela da mesa nunca é coberta por aqui */
			}
			OBSSource nela = s.ligada && s.tipo == BWImagemDeSaida::Fonte ? BWTelas::Motor()->FonteDa(s) : OBSSource();
			const bool esta = nela && nela.Get() == cena.Get();
			const QString chave = s.chave, nome = s.nome;
			QAction *em = mostrarEm->addAction(T("%1 · %2").arg(s.nome, s.onde) + (esta ? T("  ·  toque para DESLIGAR") : (s.ligada ? T(" (agora: %1)").arg(BWTelas::Motor()->Mostra(s)) : QString())));
			em->setCheckable(true);
			em->setChecked(esta);
			connect(em, &QAction::triggered, this, [this, cena, chave, nome, esta]() {
				BWTelas *telasDoPc = BWTelas::Motor();
				QString erro;
				if (esta) {
					telasDoPc->Ligar(chave, false, erro);
				} else {
					telasDoPc->Escolher(chave, BWImagemDeSaida::Fonte, cena);
					telasDoPc->Ligar(chave, true, erro);
				}
				Avisar(!erro.isEmpty() ? erro
						       : (esta ? T("%1 desligada.").arg(nome)
							       : T("%1 em tela cheia em %2.").arg(QT_UTF8(obs_source_get_name(cena)), nome) +
									 (SomVaiParaOHdmi(cena) ? QString() : T(" O som dele não vai para o HDMI: ligue em Rotas de áudio."))));
			});
		}
		if (mostrarEm->isEmpty()) {
			mostrarEm->addAction(T("Nenhuma outra tela ligada no computador"))->setEnabled(false);
		}
		mostrarEm->addSeparator();
		connect(mostrarEm->addAction(T("Todas as saídas de vídeo")), &QAction::triggered, this, &BWMesa::MostrarTelas);
	}
	menu->addSeparator();
	if (formato != CorteDireto) {
		QAction *renomear = menu->addAction(T("Renomear"));
		renomear->setShortcut(QKeySequence(Qt::Key_F2));
		renomear->setShortcutVisibleInContextMenu(true);
		connect(renomear, &QAction::triggered, this, &BWMesa::RenomearSelecionada);
	}
	if (eArquivo) {
		connect(menu->addAction(T("Trocar arquivo")), &QAction::triggered, this, &BWMesa::TrocarArquivoDaSelecionada);
	}
	QAction *duplicar = menu->addAction(T("Duplicar"));
	duplicar->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
	duplicar->setShortcutVisibleInContextMenu(true);
	connect(duplicar, &QAction::triggered, this, &BWMesa::DuplicarSelecionada);
	if (eArquivo) {
		const QString caminho = midia.caminho;
		connect(menu->addAction(T("Abrir a pasta")), &QAction::triggered, this, [this, caminho]() {
			if (!QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(caminho)})) {
				Avisar(T("Não consegui abrir a pasta."));
			}
		});
	}
	menu->addSeparator();
	QAction *remover = menu->addAction(T("Excluir da mesa"));
	remover->setShortcut(QKeySequence(Qt::Key_Delete));
	remover->setShortcutVisibleInContextMenu(true);
	connect(remover, &QAction::triggered, this, [this]() { RemoverSelecionada(false); });

	menu->popup(naTela);
}

/* Delete. O que está NO AR não sai: avisa e não faz nada. Prévia e PIP pedem confirmação na barra da mesa.
 * Remover da mesa nunca apaga o arquivo do disco. */
/* Quem está no ar de algum jeito: no programa, dentro da cena do programa, como PIP ou como overlay ligado. */
bool BWMesa::FonteNoAr(obs_source_t *cena)
{
	if (!cena) {
		return false;
	}
	OBSSourceAutoRelease cenaNoAr = obs_frontend_get_current_scene();
	if (cena == cenaNoAr.Get()) {
		return true;
	}
	if (cenaNoAr) {
		obs_scene_t *noAr = obs_scene_from_source(cenaNoAr);
		if (noAr && obs_scene_find_source_recursive(noAr, obs_source_get_name(cena))) {
			return true;
		}
		if (BWCena::FariaVolta(cena, cenaNoAr)) {
			return true;
		}
	}
	BWPip *pipDoPrograma = BWPip::Motor();
	if (pipDoPrograma && pipDoPrograma->NoAr() && pipDoPrograma->FonteNoAr() == QT_UTF8(obs_source_get_name(cena))) {
		return true;
	}
	const int numero = BWOverlay::NumeroDa(cena);
	return numero >= BWOverlay::PRIMEIRO_LIVRE && BWOverlay::NoAr(numero);
}

/* Delete com várias marcadas: sai o conjunto e fica UM Desfazer para todas. Se alguma está no ar, a pergunta
 * "Está no ar" abre uma vez só, no quadro da primeira que está no ar, e a resposta vale para todas. */
void BWMesa::RemoverMarcadas(bool confirmado)
{
	std::vector<OBSSource> lista = Marcadas();
	if (lista.size() >= ordemAtual.size()) {
		Avisar(T("Pelo menos um input fica na mesa: desmarque um (Ctrl + toque)."));
		return;
	}
	std::vector<OBSSource> livres, doAr;
	for (const OBSSource &cena : lista) {
		(FonteNoAr(cena) ? doAr : livres).push_back(cena);
	}
	if (!doAr.empty() && !confirmado) {
		FecharPerguntaNoAr();
		const QString texto = doAr.size() == 1 ? T("1 das %1 está no ar").arg(lista.size())
						       : T("%1 das %2 estão no ar").arg(doAr.size()).arg(lista.size());
		for (BWVideo *video : fontes) {
			OBSSource origem = video->Fonte();
			if (origem.Get() == doAr.front().Get()) {
				video->PerguntarNoAr(true, texto);
				quadroPerguntando = video;
				break;
			}
		}
		blog(LOG_INFO, "[BW mesa] excluir varias: %d marcadas, %d NO AR; uma pergunta para o conjunto", int(lista.size()),
		     int(doAr.size()));
		Avisar(T("%1 Tirar do ar e excluir vale para as %2 marcadas; Cancelar não exclui nenhuma.").arg(texto + ".").arg(lista.size()));
		return;
	}
	FecharPerguntaNoAr();

	/* primeiro as que não estão no ar (a prévia vai parar numa fonte que fica); por último as do ar, que saem por corte
	 * para essa prévia ou para a tela preta, do mesmo jeito que uma fonte sozinha */
	std::vector<OBSSource> ordem = livres;
	ordem.insert(ordem.end(), doAr.begin(), doAr.end());
	tambemMarcadas.clear();
	sairamDoConjunto = 0;
	excluindoVarias = true;
	for (const OBSSource &cena : ordem) {
		selecionada = OBSGetWeakRef(cena);
		RemoverSelecionada(true);
	}
	excluindoVarias = false;
	const int sairam = sairamDoConjunto;
	selecionada = OBSWeakSource();
	if (sairam <= 0) {
		return;
	}
	gruposRemovidos.push_back(std::min(sairam, int(removidas.size())));
	blog(LOG_INFO, "[BW mesa] excluidas de uma vez: %d de %d marcadas (%d estavam no ar); um Desfazer para todas", sairam,
	     int(lista.size()), int(doAr.size()));

	acaoConfirma = [this]() { DesfazerRemocao(); };
	const QString texto = sairam == int(lista.size()) ? T("Excluídos: %1 inputs.").arg(sairam)
							  : T("Excluídos: %1 de %2 inputs.").arg(sairam).arg(lista.size());
	textoConfirma->setText(texto);
	textoConfirma->setToolTip(texto + " " + T("Desfazer traz todas de volta. Os arquivos continuam no computador."));
	botaoSim->setText(T("Desfazer"));
	botaoSim->show();
	botaoNao->hide();
	fila->MostrarAviso(true);
	tempoConfirma->start(8000);
}

void BWMesa::RemoverSelecionada(bool confirmado)
{
	OBSSource cena = OBSGetStrongRef(selecionada);
	if (!mesaVisivel) {
		return;
	}
	if (!excluindoVarias && Marcadas().size() > 1) {
		RemoverMarcadas(confirmado);
		return;
	}
	if (!cena || IndiceDaSelecionada() < 0) {
		Avisar(T("Nenhum input selecionado. Toque num input primeiro."));
		return;
	}
	const QString nome = QT_UTF8(obs_source_get_name(cena));
	if (ordemAtual.size() <= 1) {
		Avisar(T("É o único input da mesa: não dá para excluir."));
		return;
	}

	/* D6 (27/12, teste do dono): Delete exclui NA HORA tudo o que não está no ar, inclusive a fonte da PRÉVIA (tocar numa
	 * fonte já a põe na prévia: com a regra antiga todo Delete caía numa pergunta que ninguém via). O que está no ar não
	 * some do público com uma tecla: a pergunta abre em cima do próprio quadro. */
	OBSSourceAutoRelease cenaNoAr = obs_frontend_get_current_scene();
	const bool eDoAr = cena.Get() == cenaNoAr.Get();
	bool dentroDoAr = false; /* usada por dentro da cena que está no ar */
	if (!eDoAr && cenaNoAr) {
		if (obs_scene_t *noAr = obs_scene_from_source(cenaNoAr)) {
			dentroDoAr = obs_scene_find_source_recursive(noAr, obs_source_get_name(cena)) != nullptr;
		}
		/* líder, 01h20: cena montada usa a fonte por espelho (janela), sem tê-la como peça; esta conta olha lá dentro */
		dentroDoAr = dentroDoAr || BWCena::FariaVolta(cena, cenaNoAr);
	}
	BWPip *pipDoPrograma = BWPip::Motor();
	const bool pipNoAr = pipDoPrograma && pipDoPrograma->FonteNoAr() == nome && pipDoPrograma->NoAr();
	const int numero = BWOverlay::NumeroDa(cena);
	const bool overlayNoAr = numero >= BWOverlay::PRIMEIRO_LIVRE && BWOverlay::NoAr(numero);
	const bool noAr = eDoAr || dentroDoAr || pipNoAr || overlayNoAr;

	if (noAr && !confirmado) {
		blog(LOG_INFO, "[BW mesa] excluir: '%s' esta NO AR (%s); pergunta em cima do quadro", QT_TO_UTF8(nome),
		     eDoAr ? "programa" : (dentroDoAr ? "dentro da cena do ar" : (pipNoAr ? "PIP" : "overlay")));
		FecharPerguntaNoAr();
		for (BWVideo *video : fontes) {
			OBSSource origem = video->Fonte();
			if (origem.Get() == cena.Get()) {
				video->PerguntarNoAr(true);
				quadroPerguntando = video;
				break;
			}
		}
		return;
	}
	FecharPerguntaNoAr();

	OBSSourceAutoRelease cenaPrevia = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
										      : nullptr;
	/* a próxima fonte da mesa, na ordem da tela, que não seja a que sai */
	auto proxima = [this, &cena](obs_source_t *evitar) -> OBSSource {
		const int total = (int)ordemAtual.size();
		const int meu = IndiceDaSelecionada();
		for (int passo = 1; passo < total; passo++) {
			OBSSource outra = OBSGetStrongRef(ordemAtual[(size_t)((meu + passo) % total)]);
			if (outra && outra.Get() != cena.Get() && outra.Get() != evitar) {
				return outra;
			}
		}
		return nullptr;
	};

	if (noAr) {
		/* Tirar do ar: overlay e PIP saem; do programa, corta para a PRÉVIA se ela for outra fonte, senão tela preta */
		if (overlayNoAr) {
			BWOverlay::Alternar(numero);
		}
		if (pipNoAr) {
			pipDoPrograma->PorNoAr(false);
		}
		if (eDoAr || dentroDoAr) {
			bool previaServe = cenaPrevia && cenaPrevia.Get() != cena.Get() && cenaPrevia.Get() != cenaNoAr.Get();
			if (previaServe && dentroDoAr) {
				obs_scene_t *daPrevia = obs_scene_from_source(cenaPrevia);
				previaServe = !daPrevia || !obs_scene_find_source_recursive(daPrevia, obs_source_get_name(cena));
			}
			if (previaServe && DefinirTransicao("cut_transition")) {
				BWTocador::AntesDeEntrar(cenaPrevia);
				obs_frontend_set_current_scene(cenaPrevia);
				blog(LOG_INFO, "[BW mesa] excluir: '%s' saiu do ar por corte para a PREVIA '%s'", QT_TO_UTF8(nome),
				     obs_source_get_name(cenaPrevia));
			} else if (eDoAr) {
				BWTelaPreta::LigarSozinha();
				OBSSource outra = proxima(nullptr);
				if (outra) {
					obs_frontend_set_current_scene(outra); /* por baixo da tela preta */
				}
				blog(LOG_INFO, "[BW mesa] excluir: '%s' saiu do ar para a TELA PRETA (nao havia outra na previa)",
				     QT_TO_UTF8(nome));
			} else {
				BWTelaPreta::LigarSozinha();
				blog(LOG_INFO, "[BW mesa] excluir: '%s' estava dentro da cena do ar; TELA PRETA ligada", QT_TO_UTF8(nome));
			}
		}
	}

	/* em quantas outras cenas ela estava (o lugar fica vazio nelas) */
	struct Conta {
		obs_source_t *alvo;
		int cenas;
	} conta = {cena.Get(), 0};
	obs_enum_scenes(
		[](void *dados, obs_source_t *outra) {
			Conta *c = static_cast<Conta *>(dados);
			if (outra == c->alvo) {
				return true;
			}
			obs_scene_t *comoCena = obs_scene_from_source(outra);
			if (comoCena && obs_scene_find_source(comoCena, obs_source_get_name(c->alvo))) {
				c->cenas++;
			}
			return true;
		},
		&conta);

	/* a PRÉVIA não pode ficar apontando para uma fonte que vai sumir: passa para a próxima fonte da mesa */
	cenaPrevia = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene() : nullptr;
	if (cenaPrevia && cenaPrevia.Get() == cena.Get()) {
		OBSSourceAutoRelease agoraNoAr = obs_frontend_get_current_scene();
		OBSSource outra = proxima(agoraNoAr);
		if (!outra) {
			outra = OBSSource(agoraNoAr.Get());
		}
		if (outra) {
			obs_frontend_set_current_preview_scene(outra);
		}
	}

	removidas.push_back(BWMidia::Guardar(cena));
	if (excluindoVarias) {
		sairamDoConjunto++;
	} else {
		gruposRemovidos.push_back(1);
	}
	if (removidas.size() > 20) {
		/* a mais antiga sai do histórico; o grupo dela encolhe junto */
		removidas.erase(removidas.begin());
		if (!gruposRemovidos.empty() && --gruposRemovidos.front() <= 0) {
			gruposRemovidos.erase(gruposRemovidos.begin());
		}
	}
	selecionada = OBSWeakSource();
	blog(LOG_INFO, "[BW mesa] excluida na hora: '%s'%s (usada em %d cena(s))", QT_TO_UTF8(nome), noAr ? ", depois de sair do ar" : "",
	     conta.cenas);
	BWMidia::Remover(cena);
	cena = nullptr;
	RefazerFontes();
	if (excluindoVarias) {
		return; /* a barra "Excluídos: N inputs. Desfazer" é uma só, no fim do conjunto */
	}

	/* "Excluída: Nome. Desfazer" por 8 s, com botão; Ctrl+Z faz o mesmo. O arquivo do computador nunca é apagado. */
	acaoConfirma = [this]() { DesfazerRemocao(); };
	const QString texto = conta.cenas > 0 ? T("Excluída: %1 (estava em %2 cena(s); o lugar ficou vazio).").arg(nome).arg(conta.cenas)
					      : T("Excluída: %1.").arg(nome);
	textoConfirma->setText(texto);
	textoConfirma->setToolTip(texto + " " + T("O arquivo continua no computador."));
	botaoSim->setText(T("Desfazer"));
	botaoSim->show();
	botaoNao->hide();
	fila->MostrarAviso(true);
	tempoConfirma->start(8000);
}

OBSSource BWMesa::CenaDaPrevia()
{
	if (!obs_frontend_preview_program_mode_active()) {
		return nullptr;
	}
	OBSSourceAutoRelease cena = obs_frontend_get_current_preview_scene();
	return OBSSource(cena.Get());
}

OBSSource BWMesa::CenaDoControle()
{
	return ensaio ? OBSSource(obs_scene_get_source(ensaio)) : CenaDaPrevia();
}

void BWMesa::SoltarEnsaio()
{
	if (ensaio) {
		previa->DefinirFonteDona(nullptr);
		ensaio = nullptr;
		ensaioDe = OBSWeakSource();
		assinaturaDoEnsaio.clear();
	}
}

/* O vídeo da PRÉVIA está no ar: ela passa a mostrar uma cópia, parada no começo (ou no ponto marcado), com play próprio.
 * CORTAR recomeça o do ar a partir dali. Saiu do ar, a cópia some e a marca passa para o vídeo de verdade. */
void BWMesa::AcertarEnsaio()
{
	OBSSource cena = (mesaVisivel && !fechando && formato != CorteDireto) ? CenaDaPrevia() : OBSSource();
	const BWTocador::Estado e = BWTocador::Ler(cena);
	const bool quer = e.midia && e.noAr && !e.lista && !e.janela; /* a lista e a janela de outro programa não têm cópia */
	if (!quer && !ensaio) {
		return;
	}
	OBSSource antiga = OBSGetStrongRef(ensaioDe);
	const bool aMesma = cena && antiga.Get() == cena.Get();
	const QString assinatura = quer ? BWTocador::AssinaturaDoEnsaio(cena) : QString();
	if (quer && ensaio && aMesma && assinatura == assinaturaDoEnsaio) {
		return;
	}
	qint64 marca = ensaio && aMesma ? BWTocador::Ler(obs_scene_get_source(ensaio)).entraMs : 0;
	if (!ensaio && quer && OBSGetStrongRef(marcadaAntes).Get() == cena.Get()) {
		marca = marcaDeAntes;
	}
	SoltarEnsaio();
	if (quer) {
		ensaio = BWTocador::CriarEnsaio(cena);
		if (!ensaio) {
			return;
		}
		ensaioDe = OBSGetWeakRef(cena);
		assinaturaDoEnsaio = assinatura;
		obs_source_t *copia = obs_scene_get_source(ensaio);
		previa->DefinirFonteDona(copia);
		BWTocador::IrPara(copia, marca);
		midiaDaPrevia = BWMidia::Ler(copia);
		blog(LOG_INFO, "[BW mesa] '%s' esta no ar: a PREVIA mostra uma copia, com play proprio", obs_source_get_name(cena));
	} else {
		previa->DefinirFonte(cena);
		midiaDaPrevia = cena ? BWMidia::Ler(cena) : BWMidia::DaCena();
		if (aMesma && marca > 0) {
			BWTocador::IrPara(cena, marca);
		}
		blog(LOG_INFO, "[BW mesa] a PREVIA voltou a mostrar a propria fonte");
	}
	AcertarCapas();
}

/* De quem é a barra vermelha da PRÉVIA: do vídeo que está na PRÉVIA, se ele estiver no ar; senão, do que está no programa;
 * senão, do overlay de número mais alto que tenha vídeo ou som. */
OBSSource BWMesa::CenaComMidiaNoAr()
{
	const auto serve = [](obs_source_t *cena) {
		const BWTocador::Estado e = BWTocador::Ler(cena);
		return e.midia && e.noAr;
	};
	OBSSource daPrevia = formato == CorteDireto ? OBSSource() : CenaDaPrevia();
	if (serve(daPrevia)) {
		return daPrevia;
	}
	OBSSourceAutoRelease doPrograma = obs_frontend_get_current_scene();
	if (serve(doPrograma)) {
		return OBSSource(doPrograma.Get());
	}
	for (int n = 8; n >= BWOverlay::PRIMEIRO_LIVRE; n--) {
		if (BWOverlay::NoAr(n)) {
			OBSSource fonte = BWOverlay::FonteDo(n);
			if (serve(fonte)) {
				return fonte;
			}
		}
	}
	return OBSSource();
}

/* D2: a cada 250 ms, as duas barras, o recado da PRÉVIA e a linha de cada quadro de fonte */
void BWMesa::AcertarMidia()
{
	if (!mesaVisivel || !barraPrevia || !barraDoAr) {
		return;
	}
	AcertarEnsaio();
	OBSSource cenaPrevia = formato == CorteDireto ? OBSSource() : CenaDoControle();
	const BWTocador::Estado doAr = BWTocador::Ler(CenaComMidiaNoAr());
	BWTocador::Estado daPrevia = BWTocador::Ler(cenaPrevia);
	if (ensaio) {
		daPrevia.repete = BWTocador::Ler(CenaDaPrevia()).repete; /* o Repetir é do vídeo de verdade */
	}

	bool mudouAltura = false;
	if (barraDoAr->isHidden() == doAr.midia) {
		barraDoAr->setVisible(doAr.midia);
		mudouAltura = true;
		blog(LOG_INFO, "[BW mesa] barra do NO AR dentro da PREVIA: %s", doAr.midia ? "na tela" : "fora da tela");
	}
	if (doAr.midia) {
		barraDoAr->Mostrar(doAr, false);
	}
	/* a lista de vídeos no ar não tem cópia: quem manda nela é a barra vermelha */
	const bool comBarra = daPrevia.midia && !daPrevia.noAr;
	if (barraPrevia->isHidden() == comBarra) {
		barraPrevia->setVisible(comBarra);
		mudouAltura = true;
		blog(LOG_INFO, "[BW mesa] barra de midia da PREVIA: %s", comBarra ? "na tela" : "fora da tela");
	}
	if (comBarra) {
		barraPrevia->Mostrar(daPrevia, false);
	}
	if (mudouAltura && formato != LadoALado) {
		ArrumarLivre(); /* a barra entrou ou saiu: a imagem continua em 16 por 9 */
	}
	previa->DefinirRecadoDoMeio(daPrevia.midia && !daPrevia.noAr && daPrevia.entraMs > 0
					    ? T("Entra a partir de %1").arg(BWTocador::Relogio(daPrevia.entraMs))
					    : QString());

	for (BWVideo *video : fontes) {
		OBSSource origem = video->Fonte();
		const BWTocador::Estado e = BWTocador::Ler(origem);
		if (!e.midia) {
			video->DefinirProgresso(-1.0);
			video->DefinirCanto(QString(), false);
			continue;
		}
		const bool andando = e.tocando || e.pausada;
		video->DefinirProgresso(andando && e.durMs > 0 ? double(e.posMs) / double(e.durMs) : (e.acabou ? 1.0 : 0.0));
		const qint64 faltam = std::max<qint64>(0, e.durMs - e.posMs);
		QString texto = andando && e.durMs > 0 ? T("faltam %1").arg(BWTocador::Relogio(faltam))
						       : (e.durMs > 0 ? BWTocador::Relogio(e.durMs) : QString());
		if (e.repete) {
			texto = QString::fromUtf8("\xE2\x86\xBB ") + texto; /* ↻ repetir ligado */
		}
		video->DefinirCanto(texto, andando && e.noAr && e.durMs > 0 && faltam <= 10000);
	}
}

/* Avisos fixos em tela baixa (líder, 27/12 01h50): em 1366 x 768 os avisos abertos comiam a altura das telas e das
 * fontes. Com 2 ou mais, viram uma linha só, que abre e fecha ao tocar. Em tela alta nada muda. */
void BWMesa::JuntarAvisos()
{
	if (!resumoDosAvisos) {
		return;
	}
	QWidget *todos[5] = {alertaSaida, alertaMic, alertaJanela, alertaDisco, alertaRec};
	int quantos = 0;
	for (QWidget *aviso : todos) {
		if (aviso && aviso->property("quer").toBool()) {
			quantos++;
		}
	}
	const QScreen *tela = screen();
	const bool baixa = tela && tela->availableGeometry().height() < 800;
	const bool juntar = baixa && quantos >= 2;
	if (!juntar) {
		avisosAbertos = false;
	}
	for (QWidget *aviso : todos) {
		if (!aviso) {
			continue;
		}
		const bool mostrar = aviso->property("quer").toBool() && (!juntar || avisosAbertos);
		if (aviso->isHidden() == mostrar) {
			aviso->setVisible(mostrar);
		}
	}
	const QString texto = avisosAbertos ? T("%1 avisos · tocar para fechar").arg(quantos) : T("%1 avisos · tocar para ver").arg(quantos);
	if (resumoDosAvisos->text() != texto) {
		resumoDosAvisos->setText(texto);
		resumoDosAvisos->setAccessibleName(T("Avisos: %1").arg(quantos));
	}
	if (resumoDosAvisos->isHidden() == juntar) {
		resumoDosAvisos->setVisible(juntar);
		blog(LOG_INFO, "[BW mesa] avisos %s (%d avisos, tela %s)", juntar ? "juntos numa linha" : "cada um na sua linha", quantos,
		     baixa ? "baixa" : "alta");
	}
}

void BWMesa::FecharPerguntaNoAr()
{
	if (quadroPerguntando) {
		quadroPerguntando->PerguntarNoAr(false);
	}
	quadroPerguntando = nullptr;
}

void BWMesa::DesfazerRemocao()
{
	if (!mesaVisivel) {
		return;
	}
	if (removidas.empty()) {
		Avisar(T("Nada para desfazer."));
		return;
	}
	/* um Desfazer devolve o que UM Delete tirou: uma fonte, ou o conjunto inteiro marcado */
	int quantas = gruposRemovidos.empty() ? 1 : gruposRemovidos.back();
	if (!gruposRemovidos.empty()) {
		gruposRemovidos.pop_back();
	}
	quantas = std::clamp(quantas, 1, int(removidas.size()));
	OBSSource ultima;
	int voltaram = 0;
	for (int i = 0; i < quantas; i++) {
		OBSData guardado = removidas.back();
		removidas.pop_back();
		OBSSource voltou = BWMidia::Devolver(guardado);
		if (voltou) {
			ultima = voltou;
			voltaram++;
		}
	}
	if (!ultima) {
		Avisar(quantas == 1 ? T("Não deu para desfazer: já existe outro input com esse nome.")
				    : T("Não deu para desfazer: já existem outros inputs com esses nomes."));
		return;
	}
	RefazerFontes();
	Selecionar(ultima);
	blog(LOG_INFO, "[BW mesa] desfazer: %d de %d voltaram para a mesa", voltaram, quantas);
	if (quantas == 1) {
		Avisar(T("%1 voltou para a mesa.").arg(QT_UTF8(obs_source_get_name(ultima))));
	} else if (voltaram == quantas) {
		Avisar(T("%1 inputs voltaram para a mesa. Nada foi para o ar.").arg(voltaram));
	} else {
		Avisar(T("%1 de %2 inputs voltaram para a mesa (os outros têm nome que já existe).").arg(voltaram).arg(quantas));
	}
}

void BWMesa::DuplicarSelecionada()
{
	OBSSource cena = OBSGetStrongRef(selecionada);
	if (!mesaVisivel || !cena || IndiceDaSelecionada() < 0) {
		return;
	}
	QString erro;
	OBSSource nova = BWMidia::Duplicar(cena, &erro);
	if (!nova) {
		Avisar(erro.isEmpty() ? T("Não consegui duplicar o input.") : erro);
		return;
	}
	RefazerFontes();
	Selecionar(nova);
	Avisar(T("%1 criada. Nada foi para o ar.").arg(QT_UTF8(obs_source_get_name(nova))));
}

void BWMesa::RenomearSelecionada()
{
	const int indice = IndiceDaSelecionada();
	if (mesaVisivel && indice >= 0) {
		fontes[size_t(indice)]->Renomear();
	}
}

void BWMesa::TrocarArquivoDaSelecionada()
{
	OBSSource cena = OBSGetStrongRef(selecionada);
	if (!mesaVisivel || !cena) {
		return;
	}
	const BWMidia::DaCena midia = BWMidia::Ler(cena);
	if (midia.tipo == BWMidia::Nenhum) {
		return;
	}
	const QString nome = QT_UTF8(obs_source_get_name(cena));
	OBSSourceAutoRelease cenaNoAr = obs_frontend_get_current_scene();
	if (cena.Get() == cenaNoAr.Get()) {
		Avisar(T("%1 está NO AR: o arquivo não foi trocado. Corte para outro input antes.").arg(nome));
		return;
	}

	/* janela de escolher arquivo SEM travar o programa: a mesa continua funcionando por trás */
	const QString pasta = ultimaPastaDeMidia.isEmpty() ? QFileInfo(midia.caminho).absolutePath() : ultimaPastaDeMidia;
	QFileDialog *janelaDeArquivo = new QFileDialog(window(), T("Trocar o arquivo de %1").arg(nome), pasta);
	janelaDeArquivo->setAttribute(Qt::WA_DeleteOnClose);
	janelaDeArquivo->setFileMode(QFileDialog::ExistingFile);
	janelaDeArquivo->setNameFilters({midia.tipo == BWMidia::Imagem ? T("Imagens (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.tga)")
								      : T("Vídeos e áudios (*.mp4 *.mov *.mkv *.avi *.webm *.ts *.m4v *.mpg *.wmv "
									  "*.mp3 *.wav *.m4a *.aac *.ogg *.flac)"),
					 T("Todos os arquivos (*)")});
	janelaDeArquivo->setModal(false);
	OBSWeakSource fraca = OBSGetWeakRef(cena);
	connect(janelaDeArquivo, &QFileDialog::fileSelected, this, [this, fraca](const QString &arquivo) {
		OBSSource alvo = OBSGetStrongRef(fraca);
		if (arquivo.isEmpty() || !alvo) {
			return;
		}
		ultimaPastaDeMidia = QFileInfo(arquivo).absolutePath();
		OBSSourceAutoRelease noArAgora = obs_frontend_get_current_scene();
		if (alvo.Get() == noArAgora.Get()) {
			Avisar(T("O input entrou NO AR: o arquivo não foi trocado."));
			return;
		}
		if (!BWMidia::TrocarArquivo(alvo, arquivo)) {
			Avisar(T("%1: formato não aceito neste input.").arg(QFileInfo(arquivo).fileName()));
			return;
		}
		RefazerFontes();
		Avisar(T("Arquivo trocado. Nada foi para o ar."));
	});
	janelaDeArquivo->show();
}

/* Arrastar um quadro de fonte sobre outro: a arrastada passa a ocupar o lugar da outra. Só muda a ordem na mesa. */
void BWMesa::MudarOrdem(int de, int para)
{
	if (de == para || de < 0 || para < 0 || de >= int(ordemAtual.size()) || para >= int(ordemAtual.size())) {
		return;
	}
	std::vector<OBSWeakSource> nova = ordemAtual;
	OBSWeakSource movida = nova[size_t(de)];
	nova.erase(nova.begin() + de);
	nova.insert(nova.begin() + para, movida);

	long long lugar = 1;
	for (OBSWeakSource &fraca : nova) {
		OBSSource cena = OBSGetStrongRef(fraca);
		if (cena) {
			OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
			obs_data_set_int(guardado, "bw_fonte_ordem", lugar++);
		}
	}
	OBSSource cenaMovida = OBSGetStrongRef(movida);
	blog(LOG_INFO, "[BW mesa] ordem mudada: '%s' do lugar %d para o lugar %d", cenaMovida ? obs_source_get_name(cenaMovida) : "", de + 1,
	     para + 1);
	RefazerFontes();
}

/* Delete, F2, Ctrl+D e Ctrl+Z são da mesa (e não do programa por baixo). Enquanto um nome é escrito, o foco está
 * na caixa de texto e estas teclas são dela: nem chegam aqui. */
bool BWMesa::TeclaDaMidia(QKeyEvent *evento)
{
	const Qt::KeyboardModifiers mods = evento->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
	if (mods == Qt::NoModifier) {
		return evento->key() == Qt::Key_Delete || evento->key() == Qt::Key_Backspace || evento->key() == Qt::Key_F2 ||
		       evento->key() == Qt::Key_Space || evento->key() == Qt::Key_Home || evento->key() == Qt::Key_R;
	}
	if (mods == Qt::ControlModifier) {
		return evento->key() == Qt::Key_D || evento->key() == Qt::Key_Z;
	}
	if (mods == Qt::ShiftModifier) {
		/* 3.16: Shift + número põe e tira o overlay. Com Shift a tecla "1" chega como "!", então vale a tecla física. */
		const quint32 fisica = evento->nativeVirtualKey();
		return fisica >= 0x31 && fisica <= 0x38;
	}
	return false;
}

bool BWMesa::event(QEvent *evento)
{
	if (evento->type() == QEvent::ShortcutOverride && mesaVisivel &&
	    TeclaDaMidia(static_cast<QKeyEvent *>(evento))) {
		evento->accept();
		return true;
	}
	return QWidget::event(evento);
}

/* 3.16: Shift + número põe e tira o overlay, na mesa e em qualquer janela solta (mas não enquanto se escreve: aí a tecla é da
 * caixa de texto). Com Shift a tecla "1" chega como "!", então vale a tecla física. */
bool BWMesa::TeclaDoOverlay(QKeyEvent *evento, bool agir)
{
	if (!mesaVisivel || evento->isAutoRepeat() ||
	    (evento->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier)) != Qt::ShiftModifier) {
		return false;
	}
	const quint32 fisica = evento->nativeVirtualKey();
	if (fisica < 0x31 || fisica > 0x38) {
		return false;
	}
	if (agir) {
		const int numero = int(fisica - 0x30);
		blog(LOG_INFO, "[BW mesa] Shift + %d: overlay %d", numero, numero);
		TocarBarraDoOverlay(numero);
	}
	return true;
}

void BWMesa::keyPressEvent(QKeyEvent *evento)
{
	if (TeclaDoOverlay(evento, true)) {
		return;
	}
	if (!mesaVisivel || !TeclaDaMidia(evento)) {
		QWidget::keyPressEvent(evento);
		return;
	}
	if (evento->isAutoRepeat()) {
		return;
	}
	switch (evento->key()) {
	case Qt::Key_Delete:
	case Qt::Key_Backspace:
		RemoverSelecionada(false);
		break;
	case Qt::Key_F2:
		RenomearSelecionada();
		break;
	/* D2: Espaço toca e pausa a PRÉVIA (nunca corta); Home volta a prévia ao início; R liga e desliga o Repetir da
	 * fonte selecionada */
	case Qt::Key_Space: {
		OBSSource cena = CenaDoControle();
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (e.midia && !e.noAr) {
			BWTocador::TocarPausar(cena);
		} else if (e.midia) {
			Avisar(T("Espere um instante: o preview deste vídeo está abrindo."));
		}
		AcertarMidia();
		break;
	}
	case Qt::Key_Home: {
		OBSSource cena = CenaDoControle();
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (e.midia && !e.noAr) {
			BWTocador::Inicio(cena);
		}
		AcertarMidia();
		break;
	}
	case Qt::Key_R: {
		OBSSource cena = OBSGetStrongRef(selecionada);
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (e.midia) {
			BWTocador::Repetir(cena, !e.repete);
			Avisar(!e.repete ? T("Repetir ligado: ao chegar no fim, volta ao começo.") : T("Repetir desligado: toca uma vez."));
		}
		AcertarMidia();
		break;
	}
	case Qt::Key_D:
		DuplicarSelecionada();
		break;
	case Qt::Key_Z:
		DesfazerRemocao();
		break;
	default:
		break;
	}
}

void BWMesa::dragEnterEvent(QDragEnterEvent *evento)
{
	if (mesaVisivel && evento->mimeData()->hasUrls()) {
		evento->setDropAction(Qt::CopyAction);
		evento->accept();
	} else {
		evento->ignore();
	}
}

void BWMesa::dragMoveEvent(QDragMoveEvent *evento)
{
	if (mesaVisivel && evento->mimeData()->hasUrls()) {
		evento->setDropAction(Qt::CopyAction);
		evento->accept();
	} else {
		evento->ignore();
	}
}

/* Arquivo solto do Windows: cada um vira uma fonte NOVA. Nenhuma cena que já existe é mexida, nada vai para o ar
 * nem para a prévia. O evento é aceito aqui, então não chega à janela do programa (que poria o arquivo dentro da cena). */
void BWMesa::dropEvent(QDropEvent *evento)
{
	if (!mesaVisivel || !evento->mimeData()->hasUrls()) {
		evento->ignore();
		return;
	}
	evento->setDropAction(Qt::CopyAction);
	evento->accept();

	int novas = 0;
	QStringList recusados;
	OBSSource ultima;
	for (const QUrl &endereco : evento->mimeData()->urls()) {
		const QString caminho = endereco.toLocalFile();
		const QFileInfo info(caminho);
		if (caminho.isEmpty() || !info.isFile() || BWMidia::TipoDoArquivo(caminho) == BWMidia::Nenhum) {
			recusados.append(caminho.isEmpty() ? endereco.toString() : info.fileName());
			continue;
		}
		QString erro;
		OBSSource criada = BWMidia::Criar(caminho, &erro);
		if (criada) {
			novas++;
			ultima = criada;
		} else {
			recusados.append(info.fileName());
		}
	}

	blog(LOG_INFO, "[BW mesa] arquivos soltos na mesa: %d fonte(s) nova(s), %d recusado(s)", novas, int(recusados.size()));
	if (novas > 0) {
		RefazerFontes();
		Selecionar(ultima);
	}

	QString frase;
	if (novas > 0) {
		frase = novas == 1 ? T("1 input novo na mesa. Nada foi para o ar.") : T("%1 inputs novos na mesa. Nada foi para o ar.").arg(novas);
		if (ordemAtual.size() > 16) {
			frase += T(" A mesa mostra as 16 primeiras.");
		}
	}
	if (!recusados.isEmpty()) {
		const QString quais = recusados.size() <= 2 ? recusados.join(", ") : T("%1 e mais %2").arg(recusados.first()).arg(recusados.size() - 1);
		frase += (frase.isEmpty() ? QString() : QString(" ")) + T("Formato não aceito: %1.").arg(quais);
	}
	if (!frase.isEmpty()) {
		Avisar(frase);
	}
}

void BWMesa::PedirConfirmacao(const QString &pergunta, const QString &botao, std::function<void()> acao)
{
	fila->Perguntar(pergunta, botao, std::move(acao));
}

/* Alertas que ficam na mesa até mudar a causa ou o operador tocar em Entendi (vale até fechar o programa).
   Só leitura: não liga, não desliga e não muda nenhum som. */
void BWMesa::AcertarAlertas()
{
	if (!alertaSaida || !mesaVisivel) {
		return;
	}

	bool algumaSaida = false;
	if (BWSaidas *saidas = BWSaidas::Motor()) {
		for (int mistura = 0; mistura < 6; mistura++) {
			if (BWSaidas::TemSaida(mistura) && !saidas->AparelhoDa(mistura).empty()) {
				algumaSaida = true;
			}
		}
	}
	const bool mostraSaida = !algumaSaida && !vistoSemSaida;
	if (alertaSaida->property("quer").toBool() != mostraSaida) {
		alertaSaida->setProperty("quer", mostraSaida);
		JuntarAvisos();
		blog(LOG_INFO, "[BW mesa] aviso de saida de som sem aparelho: %s", mostraSaida ? "na tela" : "fora da tela");
	}

	/* microfones do programa (canais 4 a 6 do OBS): abertos = existem, com aparelho e sem estar mudos */
	QStringList abertos;
	for (uint32_t canal = 3; canal <= 5; canal++) {
		OBSSourceAutoRelease fonte = obs_get_output_source(canal);
		if (!fonte || obs_source_muted(fonte)) {
			continue;
		}
		OBSDataAutoRelease ajustes = obs_source_get_settings(fonte);
		const char *aparelho = obs_data_get_string(ajustes, "device_id");
		if (aparelho && strcmp(aparelho, "disabled") == 0) {
			continue;
		}
		abertos.append(QString::fromUtf8(obs_source_get_name(fonte)));
	}
	micsAbertos = abertos.join(", ");
	if (micsAbertos.isEmpty()) {
		vistoMic.clear();
	}
	const bool mostraMic = !micsAbertos.isEmpty() && micsAbertos != vistoMic;
	if (mostraMic) {
		const QString frase = T("Microfone aberto: %1. O som dele entra na gravação e na transmissão.").arg(micsAbertos);
		if (textoAlertaMic->text() != frase) {
			textoAlertaMic->setText(frase);
		}
	}
	if (alertaMic->property("quer").toBool() != mostraMic) {
		alertaMic->setProperty("quer", mostraMic);
		JuntarAvisos();
		blog(LOG_INFO, "[BW mesa] aviso de microfone aberto: %s", mostraMic ? "na tela" : "fora da tela");
	}

	/* janela de programa muda, sem outra fonte trazendo o som do mesmo programa */
	QString orfa;
	obs_enum_sources(
		[](void *dados, obs_source_t *fonte) {
			QString *achada = static_cast<QString *>(dados);
			const char *tipo = obs_source_get_unversioned_id(fonte);
			if (!tipo || strcmp(tipo, "window_capture") != 0) {
				return true;
			}
			OBSDataAutoRelease ajustes = obs_source_get_settings(fonte);
			if (obs_data_get_bool(ajustes, "capture_audio")) {
				return true;
			}
			const char *janela = obs_data_get_string(ajustes, "window");
			if (janela && *janela && BWAdicionarFonte::SomDoProgramaJaEntraPor(fonte, janela).isEmpty()) {
				*achada = QString::fromUtf8(obs_source_get_name(fonte));
				return false;
			}
			return true;
		},
		&orfa);
	janelaSemSom = orfa;

#ifdef _WIN32
	/* O Chrome (e os programas feitos com ele) para de desenhar quando fica TODO coberto por outra janela, e a imagem dele na mesa
	 * ficava branca até o operador ir lá (dono, 28/12 19h04). Ele só conta como cobertura janela totalmente opaca: com um input de
	 * janela no evento, a mesa fica com 254 de 255, que o olho não percebe. */
	bool temJanela = false;
	obs_enum_sources(
		[](void *dados, obs_source_t *fonte) {
			const char *tipo = obs_source_get_unversioned_id(fonte);
			*static_cast<bool *>(dados) = tipo && strcmp(tipo, "window_capture") == 0;
			return !*static_cast<bool *>(dados);
		},
		&temJanela);
	static int comoEsta = -1;
	if (comoEsta != int(temJanela) && (temJanela || comoEsta >= 0)) {
		comoEsta = int(temJanela);
		window()->setWindowOpacity(temJanela ? 254.4 / 255.0 : 1.0);
		blog(LOG_INFO, "[BW mesa] ha input de janela: a mesa %s", temJanela ? "nao conta mais como cobertura" : "voltou a ser opaca");
	}
#endif
	if (orfa.isEmpty()) {
		vistoJanela.clear();
	}
	const bool mostraJanela = !orfa.isEmpty() && orfa != vistoJanela;
	if (mostraJanela) {
		const QString frase = T("%1 está SEM SOM: nenhum input traz o som desse programa.").arg(orfa);
		if (textoAlertaJanela->text() != frase) {
			textoAlertaJanela->setText(frase);
		}
	}
	if (alertaJanela->property("quer").toBool() != mostraJanela) {
		alertaJanela->setProperty("quer", mostraJanela);
		JuntarAvisos();
		blog(LOG_INFO, "[BW mesa] aviso de janela sem som: %s", mostraJanela ? "na tela" : "fora da tela");
	}
}

void BWMesa::Avisar(const QString &texto)
{
	acaoConfirma = nullptr;
	textoConfirma->setText(texto);
	textoConfirma->setToolTip(texto);
	botaoSim->hide();
	botaoNao->hide();
	fila->MostrarAviso(true);
	tempoConfirma->start(5000);
}

void BWMesa::FecharConfirmacao()
{
	acaoConfirma = nullptr;
	fila->FecharPergunta();
	tempoConfirma->stop();
	fila->MostrarAviso(false);
}

void BWMesa::AlternarGravacao()
{
	if (!obs_frontend_recording_active()) {
		obs_frontend_recording_start();
		return;
	}

	PedirConfirmacao(T("Encerrar a gravação?"), T("Encerrar gravação"), []() { obs_frontend_recording_stop(); });
}

/* Entrar ao vivo e sair do ar: os dois pedem confirmação */
void BWMesa::AlternarTransmissao()
{
	if (!obs_frontend_streaming_active()) {
		PedirConfirmacao(T("Entrar AO VIVO agora?"), T("Entrar ao vivo"), []() { obs_frontend_streaming_start(); });
		return;
	}

	PedirConfirmacao(T("Sair do ar? Quem assiste perde o sinal."), T("Encerrar transmissão"),
			 []() { obs_frontend_streaming_stop(); });
}

/* Lista fechada pelo líder (25/12/2026): some do menu Ferramentas, sem apagar nada do programa */
void BWMesa::EsconderForaDaPrimeiraVersao()
{
	if (!janela) {
		return;
	}

	/* assistente automático e gerenciador de plugins (este, resposta 3 do líder em 25/12, 19h15) */
	for (const char *nome : {"autoConfigure", "actionOpenPluginManager"}) {
		if (QAction *acao = janela->findChild<QAction *>(nome)) {
			acao->setVisible(false);
		}
	}

	/* D3 (27/12, teste do dono): na tela de montagem ele criou uma COLEÇÃO de cenas nova e o programa abriu vazio; a
	 * mídia dele parecia perdida. Até o Projeto (3.18) existir, nada que cria, troca, importa ou apaga coleção fica ao
	 * alcance: o menu "Coleção de cenas" some. O evento continua sendo a coleção que está aberta. */
	if (QMenu *colecoes = janela->findChild<QMenu *>("sceneCollectionMenu")) {
		colecoes->menuAction()->setVisible(false);
		blog(LOG_INFO, "[BW mesa] menu de colecao de cenas escondido");
	}

	obs_module_t *ferramentas = obs_get_module("frontend-tools");
	QMenu *menu = janela->findChild<QMenu *>("menuTools");
	if (!ferramentas || !menu) {
		return;
	}

	QStringList nomes;
	for (const char *chave : {"SceneSwitcher", "Captions", "OutputTimer", "Scripts"}) {
		nomes.append(QT_UTF8(obs_module_get_locale_text(ferramentas, chave)));
	}

	int escondidas = 0;
	for (QAction *acao : menu->actions()) {
		if (nomes.contains(acao->text())) {
			acao->setVisible(false);
			escondidas++;
		}
	}

	blog(LOG_INFO, "[BW mesa] ferramentas fora da primeira versao escondidas: %d", escondidas);

	/* Com o controle remoto dentro do programa (3.8), o menu Ferramentas ficou sem nenhum item. Menu vazio não abre
	 * e deixa a barra de menus "armada" (o clique seguinte só desarma): some da barra. */
	bool sobrou = false;
	for (QAction *acao : menu->actions()) {
		sobrou = sobrou || (acao->isVisible() && !acao->isSeparator());
	}
	if (!sobrou) {
		menu->menuAction()->setVisible(false);
		blog(LOG_INFO, "[BW mesa] menu Ferramentas vazio: escondido");
	}
}

void BWMesa::AcertarTelasLigadas()
{
	if (!telasLigadas || fechando) {
		return;
	}
	QStringList nomes;
	if (BWTelas::Motor()) {
		for (const BWTelas::Saida &s : BWTelas::Motor()->Saidas()) {
			if (s.ligada) {
				nomes << s.nome;
			}
		}
	}
	if (BWCameraVirtual::Motor() && BWCameraVirtual::Motor()->Ligada()) {
		nomes << T("Câmera virtual");
	}
	const QString texto = nomes.isEmpty() ? QString()
					      : (nomes.size() == 1 ? T("%1 LIGADA").arg(nomes.first().left(16).toUpper()) : T("%1 SAÍDAS LIGADAS").arg(nomes.size()));
	if (telasLigadas->text() == texto && telasLigadas->isHidden() == nomes.isEmpty()) {
		return;
	}
	telasLigadas->setText(texto);
	telasLigadas->setAccessibleName(T("Saídas de imagem ligadas: %1").arg(nomes.join(", ")));
	telasLigadas->setVisible(!nomes.isEmpty());
	fila->Arrumar();
}

void BWMesa::MenuDasTelas()
{
	QMenu *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setAccessibleName(T("Saídas de imagem ligadas"));
	if (BWTelas::Motor()) {
		for (const BWTelas::Saida &s : BWTelas::Motor()->Saidas()) {
			if (!s.ligada) {
				continue;
			}
			const QString chave = s.chave, nome = s.nome;
			connect(menu->addAction(T("Desligar %1  (mostra: %2)").arg(nome, BWTelas::Motor()->Mostra(s))), &QAction::triggered, this,
				[this, chave, nome]() {
					QString erro;
					BWTelas::Motor()->Ligar(chave, false, erro);
					Avisar(erro.isEmpty() ? T("%1 desligada.").arg(nome) : erro);
				});
		}
	}
	if (BWCameraVirtual::Motor() && BWCameraVirtual::Motor()->Ligada()) {
		connect(menu->addAction(T("Desligar a câmera virtual")), &QAction::triggered, this, []() {
			QString erro;
			BWCameraVirtual::Motor()->Ligar(false, erro);
		});
	}
	menu->addSeparator();
	connect(menu->addAction(T("Trocar a imagem…")), &QAction::triggered, this, &BWMesa::MostrarRotasDeVideo);
	menu->popup(telasLigadas->mapToGlobal(QPoint(0, telasLigadas->height() + 2)));
}

void BWMesa::AcertarMultRec()
{
	BWMultRec *motor = BWMultRec::Motor();
	if (!motor || !multRec || fechando) {
		return;
	}
	const bool ligado = motor->Ligado();
	const qint64 s = motor->HaQuantoMs() / 1000;
	const QString texto = ligado ? T("MULT %1  %2:%3").arg(motor->Gravando()).arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : T("MULT REC");
	if (multRec->text() != texto) {
		multRec->setText(texto);
	}
	const QString dito = ligado ? T("MULT REC: GRAVANDO %1 input(s)").arg(motor->Gravando()) : T("MULT REC: desligado");
	if (multRec->accessibleName() != dito) {
		multRec->setAccessibleName(dito);
	}
	if (multRec->property("ativo").toBool() != ligado) {
		multRec->setProperty("ativo", ligado);
		Repintar(multRec);
		fila->Arrumar();
	}
}

/* Uma vez por segundo: quadros perdidos, disco, rede e os relógios dos botões */
void BWMesa::AtualizarEstado()
{
	if (fechando) {
		return;
	}
	som->Atualizar();
	for (BWVideo *video : fontes) {
		BWAjustar::AcertarMedidas(video->Fonte());
	}
	AcertarCapas();
	AcertarAlertas();
	JuntarAvisos(); /* a tela pode ter mudado de tamanho */

	/* quadros perdidos: o pior entre desenhar, codificar e enviar, nos ÚLTIMOS 60 SEGUNDOS.
	 * O total desde o início da gravação ou transmissão aparece ao passar o mouse. */
	const bool transmitindo = obs_frontend_streaming_active();
	const bool gravando = obs_frontend_recording_active();

	Amostra agora;
	agora.quando = QDateTime::currentSecsSinceEpoch();
	agora.desenhados = obs_get_total_frames();
	agora.atrasados = obs_get_lagged_frames();

	video_t *video = obs_get_video();
	if (video) {
		agora.codificados = video_output_get_total_frames(video);
		agora.pulados = video_output_get_skipped_frames(video);
	}

	if (transmitindo) {
		OBSOutputAutoRelease saida = obs_frontend_get_streaming_output();
		if (saida) {
			agora.enviados = obs_output_get_total_frames(saida);
			agora.caidos = obs_output_get_frames_dropped(saida);
		}
	}

	/* contador voltou para trás (a saída recomeçou): a janela recomeça junto */
	if (!amostras.empty()) {
		const Amostra &ultima = amostras.back();
		if (agora.desenhados < ultima.desenhados || agora.codificados < ultima.codificados ||
		    agora.enviados < ultima.enviados) {
			amostras.clear();
		}
	}
	/* Os 10 primeiros segundos depois de abrir o programa ou de trocar de coleção não contam:
	 * é perda de arranque, não do evento. A janela de 60 s começa quando esse tempo acaba. */
	const bool arrancando = agora.quando < semContarAte;
	if (arrancando) {
		amostras.clear();
	} else if (estavaArrancando) {
		blog(LOG_INFO, "[BW mesa] quadros perdidos: a conta comeca agora; %u quadros atrasados no arranque ficaram fora",
		     agora.atrasados);
	}
	estavaArrancando = arrancando;
	amostras.push_back(agora);
	while (amostras.size() > 1 && agora.quando - amostras.front().quando > 60) {
		amostras.pop_front();
	}

	auto parte = [](double perdidos, double total) { return total > 0.0 ? 100.0 * perdidos / total : 0.0; };
	auto pior = [&parte](const Amostra &de, const Amostra &ate, double *rede) {
		const double r = parte(double(ate.caidos) - double(de.caidos), double(ate.enviados) - double(de.enviados));
		if (rede) {
			*rede = r;
		}
		return std::max({parte(double(ate.atrasados) - double(de.atrasados),
				       double(ate.desenhados) - double(de.desenhados)),
				 parte(double(ate.pulados) - double(de.pulados),
				       double(ate.codificados) - double(de.codificados)),
				 r});
	};

	double perdaRede = 0.0;
	const double recente = pior(amostras.front(), agora, &perdaRede);

	const bool ativas = gravando || transmitindo;
	if (ativas && !saidasAtivas) {
		inicioSaidas = agora;
	}
	saidasAtivas = ativas;

	const bool alertaQuadros = recente >= 0.1;
	quadros->setText(T("Quadros perdidos <b>%1%</b>").arg(QString::number(recente, 'f', 2).replace('.', ',')));
	if (ativas && agora.desenhados >= inicioSaidas.desenhados && agora.codificados >= inicioSaidas.codificados) {
		const double total = pior(inicioSaidas, agora, nullptr);
		quadros->setToolTip(T("Últimos 60 segundos. Desde o início da gravação ou transmissão: %1%")
					    .arg(QString::number(total, 'f', 2).replace('.', ',')));
	} else if (arrancando) {
		quadros->setToolTip(T("Os 10 primeiros segundos depois de abrir ou de trocar de coleção não contam."));
	} else {
		quadros->setToolTip(T("Últimos 60 segundos. Sem gravação nem transmissão agora."));
	}
	if (quadros->property("alerta").toBool() != alertaQuadros) {
		quadros->setProperty("alerta", alertaQuadros);
		Repintar(quadros);
	}

	/* disco da pasta de gravação */
	BPtr<char> pasta = obs_frontend_get_current_record_output_path();
	QStorageInfo armazenamento(QT_UTF8(pasta.Get()));
	if (armazenamento.isValid() && armazenamento.isReady()) {
		double bytesLivres = double(armazenamento.bytesAvailable());
		/* só para a prova automática: finge um disco quase cheio (a máquina de prova tem disco de sobra) */
		const double deBancada = config_get_double(obs_frontend_get_user_config(), "BWEstudio", "DiscoLivreDeBancadaGB");
		if (deBancada > 0.0) {
			bytesLivres = deBancada * 1024.0 * 1024.0 * 1024.0;
		}
		const double livres = bytesLivres / (1024.0 * 1024.0 * 1024.0);

		/* quanto tempo de gravação ainda cabe, pelo tamanho que está sendo gravado nos últimos 30 s */
		int minutosQueCabem = -1;
		if (gravando) {
			OBSOutputAutoRelease saida = obs_frontend_get_recording_output();
			const qint64 gravados = saida ? qint64(obs_output_get_total_bytes(saida)) : 0;
			const qint64 agoraMs = QDateTime::currentMSecsSinceEpoch();
			if (!ritmoDoDisco.empty() && gravados < ritmoDoDisco.back().second) {
				ritmoDoDisco.clear();
			}
			ritmoDoDisco.emplace_back(agoraMs, gravados);
			while (ritmoDoDisco.size() > 2 && agoraMs - ritmoDoDisco.front().first > 30000) {
				ritmoDoDisco.pop_front();
			}
			const qint64 tempo = agoraMs - ritmoDoDisco.front().first;
			const qint64 tamanho = gravados - ritmoDoDisco.front().second;
			if (tempo >= 10000 && tamanho > 0) {
				const double porSegundo = double(tamanho) * 1000.0 / double(tempo);
				minutosQueCabem = int(bytesLivres / porSegundo / 60.0);
			}
		} else {
			ritmoDoDisco.clear();
			vistoDisco = false;
		}

		const bool poucoTempo = minutosQueCabem >= 0 && minutosQueCabem < 60;
		const bool alertaNoDisco = livres < 10.0 || poucoTempo;
		QString textoDisco = T("Disco <b>%1 GB livres</b>").arg(QString::number(livres, 'f', livres < 10.0 ? 1 : 0).replace('.', ','));
		if (minutosQueCabem >= 0) {
			textoDisco += minutosQueCabem >= 120 ? T(" · cabem %1 h").arg(minutosQueCabem / 60)
							     : T(" · cabem %1 min").arg(minutosQueCabem);
		}
		disco->setText(textoDisco);
		if (disco->property("alerta").toBool() != alertaNoDisco) {
			disco->setProperty("alerta", alertaNoDisco);
			Repintar(disco);
		}
		if (alertaDisco) {
			const bool mostra = poucoTempo && !vistoDisco && mesaVisivel;
			if (mostra) {
				const QString frase =
					T("Disco: neste ritmo cabem só %1 min de gravação. Libere espaço ou troque a pasta.").arg(minutosQueCabem);
				if (textoAlertaDisco->text() != frase) {
					textoAlertaDisco->setText(frase);
				}
			}
			if (alertaDisco->property("quer").toBool() != mostra) {
				alertaDisco->setProperty("quer", mostra);
				JuntarAvisos();
				blog(LOG_INFO, "[BW mesa] aviso de disco (menos de 1 hora de gravacao): %s", mostra ? "na tela" : "fora da tela");
			}
		}
	} else {
		disco->setText(T("Disco <b>não encontrado</b>"));
	}

	/* rede: só aparece transmitindo */
	if (rede->property("quer").toBool() != transmitindo) {
		rede->setProperty("quer", transmitindo);
		fila->Arrumar();
	}
	if (transmitindo) {
		const bool alertaRede = perdaRede >= 0.1;
		rede->setText(alertaRede ? T("Rede <b>perdendo quadros</b>") : T("Rede <b>estável</b>"));
		if (rede->property("alerta").toBool() != alertaRede) {
			rede->setProperty("alerta", alertaRede);
			Repintar(rede);
		}
	}

	AcertarMultRec();
	/* botões */
	if (gravando && !inicioGravacao) {
		inicioGravacao = QDateTime::currentSecsSinceEpoch();
	}
	if (!gravando) {
		inicioGravacao = 0;
	}
	if (transmitindo && !inicioTransmissao) {
		inicioTransmissao = QDateTime::currentSecsSinceEpoch();
	}
	if (!transmitindo) {
		inicioTransmissao = 0;
	}

	gravar->setText(gravando ? T("GRAVANDO %1").arg(Duracao(inicioGravacao)) : T("GRAVAR"));
	transmitir->setText(transmitindo ? T("AO VIVO %1").arg(Duracao(inicioTransmissao)) : T("TRANSMITIR"));

	if (gravar->property("ativo").toBool() != gravando) {
		gravar->setProperty("ativo", gravando);
		Repintar(gravar);
	}
	if (transmitir->property("ativo").toBool() != transmitindo) {
		transmitir->setProperty("ativo", transmitindo);
		Repintar(transmitir);
	}
}

#include "moc_BWMesa.cpp"
