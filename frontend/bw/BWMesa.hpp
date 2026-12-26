/******************************************************************************
    BW Estúdio ao vivo: a mesa (tela do operador com os formatos).
    Criado em 25/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    A mesa só usa a API pública (obs-frontend-api e libobs). Ela desenha as
    imagens em telas próprias, então trocar de formato só muda a posição dos
    quadros: nada do que está no ar, gravando ou transmitindo é tocado.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include "BWMidia.hpp"

#include <QAbstractButton>
#include <QColor>
#include <QFrame>
#include <QPointer>
#include <QString>
#include <QWidget>

#include <deque>
#include <functional>
#include <mutex>
#include <vector>

class BWAdicionarFonte;
class BWSom;
class BWRotasPainel;
class BWAjustar;
class BWVideosPainel;
class BWPipPainel;
class BWCamadasPainel;
class BWControlePainel;
class BWVinhetaPainel;
class OBSQTDisplay;
class QAction;
class QContextMenuEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QKeyEvent;
class QBoxLayout;
class QGridLayout;
class QLabel;
class QLineEdit;
class QMainWindow;
class QPushButton;
class QScrollArea;
class QEnterEvent;
class QPaintEvent;
class QShortcut;
class QStackedLayout;
class QTimer;
class QToolBar;

/* Um quadro de vídeo: faixa com palavra e nome + imagem inteira, sem cortar borda */
class BWVideo : public QFrame {
	Q_OBJECT

public:
	enum class Tipo { NoAr, Previa, Fonte, Miniatura };

	explicit BWVideo(Tipo tipo, QWidget *parent = nullptr);
	~BWVideo();

	void DefinirFonte(obs_source_t *fonte);
	/* igual, mas o quadro segura a fonte viva (miniatura de fonte que só existe para ser mostrada) */
	void DefinirFonteDona(obs_source_t *fonte);
	void DefinirTextos(const QString &esquerda, const QString &direita);
	void DefinirEstado(const char *estado);
	void LigarImagem(bool ligar);
	OBSSource Fonte();
	/* dois cliques no nome trocam o nome da fonte (só nos quadros de fonte, e só onde a mesa deixar) */
	void PermitirRenomear(bool permitir);
	/* para de desenhar este quadro por um instante (troca de formato), sem mexer na fonte nem no que está no ar */
	void Pausar(bool pausar);
	/* 3.12b: capa no lugar da imagem (mídia parada ou arquivo sumido); com a capa, a imagem viva nem é desenhada */
	BWCapa *Capa() { return capa; }
	void MostrarCapa(bool mostrar);
	bool CapaNaTela() const { return capaNaTela; }
	/* selecionada é diferente de estar na prévia: contorno próprio */
	void Selecionar(bool sim);
	/* nos quadros de fonte: o toque vale ao soltar o botão, para dar para arrastar um quadro sobre o outro */
	void PermitirArrastar(bool permitir, int indiceNaMesa);
	void Renomear();
	void Descrever(const QString &texto);

signals:
	void Tocado();
	/* a mesa desliga as teclas de corte enquanto o nome está sendo escrito */
	void Renomeando(bool escrevendo);
	void Recado(const QString &texto);
	void Renomeada();
	void MenuPedido(const QPoint &naTela);
	/* outro quadro de fonte foi solto em cima deste */
	void Solta(int deIndice);

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;
	void mouseDoubleClickEvent(QMouseEvent *evento) override;
	void contextMenuEvent(QContextMenuEvent *evento) override;
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	static void Desenhar(void *dados, uint32_t cx, uint32_t cy);
	void ComecarRenomear();
	void TerminarRenomear(bool guardar);

	QLineEdit *caixaNome = nullptr;
	bool podeRenomear = false;

	Tipo tipo;
	OBSQTDisplay *tela = nullptr;
	QLabel *esquerda = nullptr;
	QLabel *direita = nullptr;
	QWidget *faixa = nullptr;

	std::mutex trava;
	OBSWeakSource fonte;
	OBSSource dona;
	bool imagemLigada = true;
	bool pausado = false;

	bool Rato(QEvent *evento);
	void AcertarTela();
	BWCapa *capa = nullptr;
	QStackedLayout *pilhaDaImagem = nullptr;
	bool capaNaTela = false;
	bool arrastavel = false;
	int indice = -1;
	bool apertado = false;
	QPoint pontoDoToque;
};

/* CORTAR e FUSÃO: botão desenhado por nós, para ocupar o quadro inteiro como no desenho.
 * (O tema do programa limita a altura de todo QPushButton; este não passa pelo tema.) */
class BWBotao : public QAbstractButton {
public:
	BWBotao(const QString &texto, bool cheio, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	/* outras cores e letra (botão Aberto/Mudo do painel Som) */
	void DefinirCores(const QColor &fundo, const QColor &borda, const QColor &texto, int tamanhoDaLetra);

protected:
	void paintEvent(QPaintEvent *evento) override;

private:
	bool cheio;
	bool coresProprias = false;
	QColor corFundo;
	QColor corBorda;
	QColor corTexto;
	int tamanhoLetra = 15;
};

/* 3.12c: divisória que se arrasta entre duas áreas da mesa. Dois cliques voltam ao padrão. */
class BWDivisoria : public QWidget {
	Q_OBJECT

public:
	BWDivisoria(Qt::Orientation barra, const QString &nome, QWidget *parent = nullptr);

signals:
	void Arrastada(const QPoint &naTela);
	void Solta();
	void Padrao();

protected:
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;
	void mouseDoubleClickEvent(QMouseEvent *evento) override;
	void enterEvent(QEnterEvent *evento) override;
	void leaveEvent(QEvent *evento) override;
	void paintEvent(QPaintEvent *evento) override;

private:
	Qt::Orientation barra;
	bool arrastando = false;
	bool porCima = false;
};

class BWMesa : public QWidget {
	Q_OBJECT

public:
	enum Formato { LadoALado = 0, ProgramaGrande = 1, Mosaico = 2, CorteDireto = 3, TotalDeFormatos = 4 };

	static void Instalar(QMainWindow *janela);

	explicit BWMesa(QMainWindow *janela);
	~BWMesa();

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;
	bool event(QEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dragMoveEvent(QDragMoveEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private slots:
	void AtualizarEstado();

private:
	static void Evento(enum obs_frontend_event evento, void *dados);
	void AoEvento(enum obs_frontend_event evento);

	void MostrarMesa(bool mostrar);
	void DefinirFormato(Formato novo);
	void Arrumar();
	void RefazerFontes();
	void LimparFontes();
	void MarcarFontes();
	void TocarFonte(int indice);
	void Cortar(const char *transicao);
	void AlternarGravacao();
	void AlternarTransmissao();
	void PedirConfirmacao(const QString &pergunta, const QString &botao, std::function<void()> acao);
	void Avisar(const QString &texto);
	void AcertarAlertas();
	/* 3.12b: mídia na mesa */
	void Selecionar(obs_source_t *cena);
	int IndiceDaSelecionada();
	void AcertarCapas();
	void AbrirMenuDaFonte(int indice, const QPoint &naTela);
	void RemoverSelecionada(bool confirmado);
	void DesfazerRemocao();
	void DuplicarSelecionada();
	void RenomearSelecionada();
	void TrocarArquivoDaSelecionada();
	void MudarOrdem(int de, int para);
	static bool TeclaDaMidia(QKeyEvent *evento);
	/* 3.12c: tamanho das áreas */
	void LerDivisorias();
	void AplicarDivisorias();
	void MoverDivisoria(int qual, const QPoint &naTela);
	void SoltarDivisoria(int qual);
	void DivisoriaPadrao(int qual);
	void ArrumarFontes();
	void MudarTamanhoDosQuadros(int passo);
	void VoltarFontesAosPoucos();
	static double FracaoPadrao(int formato, int qual);
	void FecharConfirmacao();
	void EsconderForaDaPrimeiraVersao();
	void MostrarAdicionarFonte(bool mostrar);
	void LigarPainelSom(bool ligar);
	void AcertarBotoes();
	void VoltarUmQuadro();
	void MedirTroca(int de, int para);

	QPointer<QMainWindow> janela;
	QPointer<QAction> acaoMesa;
	QPointer<QToolBar> barraVoltar;
	QWidget *alertaSaida = nullptr;
	QWidget *alertaMic = nullptr;
	QWidget *alertaDisco = nullptr;
	QLabel *textoAlertaDisco = nullptr;
	bool vistoDisco = false;
	std::deque<std::pair<qint64, qint64>> ritmoDoDisco;
	QLabel *textoAlertaSaida = nullptr;
	QLabel *textoAlertaMic = nullptr;
	bool vistoSemSaida = false;
	QString micsAbertos;
	QString vistoMic;
	bool mesaVisivel = false;
	bool carregado = false;
	Formato formato = LadoALado;

	QLabel *colecao = nullptr;
	QLabel *quadros = nullptr;
	QLabel *disco = nullptr;
	QLabel *rede = nullptr;
	QPushButton *gravar = nullptr;
	QPushButton *transmitir = nullptr;
	QPushButton *botoesFormato[TotalDeFormatos] = {};

	QStackedLayout *pilha = nullptr;
	QWidget *conteudo = nullptr;
	BWAdicionarFonte *adicionar = nullptr;
	bool adicionando = false;
	BWSom *som = nullptr;
	QPushButton *botaoSom = nullptr;
	QPushButton *botaoRotas = nullptr;
	BWRotasPainel *rotas = nullptr;
	QPushButton *botaoAjustar = nullptr;
	BWAjustar *ajustar = nullptr;
	QPushButton *botaoVideos = nullptr;
	QPushButton *botaoPip = nullptr;
	QPushButton *botaoCamadas = nullptr;
	QPushButton *botaoControle = nullptr;
	QPushButton *botaoVinheta = nullptr;
	BWVideosPainel *videos = nullptr;
	BWPipPainel *pip = nullptr;
	BWCamadasPainel *camadas = nullptr;
	BWControlePainel *controle = nullptr;
	BWVinhetaPainel *vinheta = nullptr;
	bool painelSom = true;

	QWidget *area = nullptr;
	QGridLayout *grade = nullptr;
	BWVideo *previa = nullptr;
	BWVideo *noAr = nullptr;
	QWidget *quadroBotoes = nullptr;
	QBoxLayout *linhaBotoes = nullptr;
	BWBotao *cortar = nullptr;
	BWBotao *fusao = nullptr;
	QLabel *avisoDireto = nullptr;
	QWidget *quadroFontes = nullptr;
	QWidget *painelFontes = nullptr;
	QScrollArea *rolagemFontes = nullptr;
	QLabel *textoTamanho = nullptr;
	BWDivisoria *divH = nullptr;
	BWDivisoria *divV = nullptr;
	BWDivisoria *divSom = nullptr;
	/* por formato: [0] a divisória principal, [1] a segunda (só o Programa grande tem) */
	double fracao[TotalDeFormatos][2] = {};
	int tamanhoDosQuadros[TotalDeFormatos] = {};
	int larguraDoSom = 284;
	bool arrastandoDivisoria = false;
	bool divisoriaPendente = false;
	QTimer *tempoDaDivisoria = nullptr;
	uint32_t atrasadosAntesDaDivisoria = 0;
	uint32_t desenhadosAntesDaDivisoria = 0;
	bool arrumandoFontes = false;
	QGridLayout *gradeFontes = nullptr;
	std::vector<BWVideo *> fontes;
	std::vector<BWMidia::DaCena> midias;
	std::vector<OBSWeakSource> ordemAtual;
	OBSWeakSource selecionada;
	std::vector<OBSData> removidas;
	BWMidia::DaCena midiaDaPrevia;
	QString ultimaPastaDeMidia;

	QTimer *relogio = nullptr;
	qint64 inicioGravacao = 0;
	qint64 inicioTransmissao = 0;
	QString ultimoNoAr;
	std::vector<QShortcut *> atalhos;

	/* troca de formato aos poucos: os quadros voltam a ser desenhados um por vez, um a cada quadro de vídeo */
	std::deque<QPointer<BWVideo>> filaDeVolta;
	QTimer *tempoDeVolta = nullptr;
	QTimer *tempoDeGuardar = nullptr;
	int trocasDeFormato = 0;

	/* "Quadros perdidos" não conta os 10 s depois de abrir nem depois de trocar de coleção */
	qint64 semContarAte = 0;
	bool estavaArrancando = false;
	int quadrosNaFila = 0;

	/* confirmação dentro da mesa: não trava o corte e some sozinha em 5 s */
	QWidget *barraConfirma = nullptr;
	QLabel *textoConfirma = nullptr;
	QPushButton *botaoSim = nullptr;
	QPushButton *botaoNao = nullptr;
	QTimer *tempoConfirma = nullptr;
	std::function<void()> acaoConfirma;

	/* quadros perdidos: uma amostra por segundo, janela dos últimos 60 s */
	struct Amostra {
		qint64 quando = 0;
		uint32_t desenhados = 0;
		uint32_t atrasados = 0;
		uint32_t codificados = 0;
		uint32_t pulados = 0;
		int enviados = 0;
		int caidos = 0;
	};
	std::deque<Amostra> amostras;
	Amostra inicioSaidas;
	bool saidasAtivas = false;
	std::vector<std::pair<QPointer<QWidget>, bool>> escondidos;
};
