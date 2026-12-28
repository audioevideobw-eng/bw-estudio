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
#include <QSize>
#include <QString>
#include <QWidget>

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

class BWAdicionarFonte;
class BWCenaPainel;
class BWProjetoPainel;
class BWSom;
class BWRotasPainel;
class BWAjustar;
class BWRecTela;
class BWTelasTela;
class BWVideosTela;
class BWPipPainel;
class BWCronometro;
class BWOverlayTela;
class BWAjustes;
class BWControlePainel;
class BWBarraMidia;
class BWGC;
class BWJanela;
class BWLinhaDaMidia;
class BWVinhetaPainel;
class BWFila;
class BWAjustesBlocos;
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
class QHBoxLayout;
class QSlider;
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
	/* 3.12c: os números de overlay embaixo do quadro. meu = número desta fonte (0 = nenhum); noAr = este número está no ar */
	void PintarNumeros(int meu, bool noAr);
	/* A3 (prévia branca no PC do dono): medir antes de consertar. Quantas vezes este quadro foi desenhado,
	 * se a tela de vídeo dele existe, de que tamanho, e refazer a tela se ela não nasceu. */
	uint32_t Desenhos() const { return desenhos.load(); }
	bool TemTela() const;
	QSize TamanhoDaTela() const;
	bool TelaLigada() const { return imagemLigada && !pausado && !capaNaTela; }
	void RefazerTela();
	/* D6: a fonte está no ar e pediram para excluir. A pergunta abre em cima do próprio quadro, no lugar da imagem:
	 * "Está no ar", Tirar do ar e excluir, Cancelar. Nenhum dos dois botões pega o foco: Enter não confirma. */
	void PerguntarNoAr(bool mostrar, const QString &texto = QString());
	bool PerguntandoNoAr() const { return perguntando; }
	/* D2: a barra de mídia entra embaixo da imagem (PRÉVIA e NO AR); recado no meio da faixa ("Entra a partir de 0:35");
	 * no quadro da fonte, a linha de progresso e o texto do canto ("faltam 1:40", a duração, o sinal de repetir) */
	void PorEmbaixo(QWidget *barra);
	int AlturaForaDaImagem() const;
	void DefinirRecadoDoMeio(const QString &texto);
	void DefinirProgresso(double parte);
	void DefinirCanto(const QString &texto, bool alerta);
	/* D4: onde foi o último toque, em partes da imagem (0 a 1); false se foi fora da imagem */
	bool UltimoToque(double &x, double &y) const;
	double toqueX = -1.0, toqueY = -1.0;
	QString cantoPintado;

signals:
	void Tocado();
	/* a mesa desliga as teclas de corte enquanto o nome está sendo escrito */
	void Renomeando(bool escrevendo);
	void Recado(const QString &texto);
	void Renomeada();
	void MenuPedido(const QPoint &naTela);
	/* outro quadro de fonte foi solto em cima deste */
	void Solta(int deIndice);
	void NumeroTocado(int numero);
	void TirarDoArEExcluir();
	void CancelarNoAr();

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
	QWidget *linhaDosNumeros = nullptr;
	QPushButton *numeros[8] = {};

	std::mutex trava;
	OBSWeakSource fonte;
	OBSSource dona;
	bool imagemLigada = true;
	bool pausado = false;

	std::atomic<uint32_t> desenhos{0};
	bool Rato(QEvent *evento);
	void AcertarTela();
	BWCapa *capa = nullptr;
	QStackedLayout *pilhaDaImagem = nullptr;
	bool capaNaTela = false;
	QWidget *painelNoAr = nullptr;
	QLabel *avisoNoAr = nullptr;
	QLabel *meio = nullptr;
	QLabel *canto = nullptr;
	BWLinhaDaMidia *linhaDaMidia = nullptr;
	bool perguntando = false;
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
	void AcertarMultRec();
	void AcertarTelasLigadas();
	void MenuDasTelas();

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
	bool EstaMarcada(obs_source_t *cena);
	std::vector<OBSSource> Marcadas();
	void PintarMarcadas();
	void MarcarComTecla(int indice, bool intervalo);
	bool FonteNoAr(obs_source_t *cena);
	void RemoverMarcadas(bool confirmado);
	int IndiceDaSelecionada();
	void AcertarCapas();
	void AbrirMenuDaFonte(int indice, const QPoint &naTela);
	void RemoverSelecionada(bool confirmado);
	void DesfazerRemocao();
	void FecharPerguntaNoAr();
	/* as telas de trabalho, cada uma na sua janela solta */
	enum Qual {
		JanelaAdicionar = 0,
		JanelaVideos,
		JanelaRec,
		JanelaTelas,
		JanelaProjeto,
		JanelaCena,
		JanelaAjustar,
		JanelaRotas,
		JanelaGC,
		JanelaCronometro,
		JanelaPip,
		JanelaOverlay,
		JanelaReuniao,
		JanelaRotasDeVideo,
		JanelaAjustes,
		JanelaMusicas,
		JanelaBotoes,
		TotalDeJanelas
	};
	BWJanela *soltas[TotalDeJanelas] = {};
	void Soltar(Qual qual, const char *chave, const QString &titulo, QWidget *painel);
	bool AbrirJanela(Qual qual);
	bool JanelaAberta(Qual qual) const;
	void FecharJanela(Qual qual);
	void FecharJanelas();
	bool TeclaDoOverlay(QKeyEvent *evento, bool agir);
	void MostrarAjustar(obs_source_t *cena);
	void MostrarGC();
	void MostrarCronometro();
	void MostrarPip();
	void MostrarReuniao();
	void MostrarRotasDeVideo();
	void MostrarMusicas();
	void MostrarBotoes();
	void AcertarMusica();
	void MostrarAjustes();
	void MostrarOverlay(int numero);
	void MostrarRotas();
	BWGC *gc = nullptr;
	BWCronometro *cronometro = nullptr;
	BWOverlayTela *configOverlay = nullptr;
	BWAjustes *ajustesNossos = nullptr;
	void RolarAte(obs_source_t *cena);
	QLabel *rotuloDoTamanho = nullptr;
	/* D2: controle da mídia na mesa */
	void AcertarMidia();
	OBSSource CenaDaPrevia();
	/* a cópia da PRÉVIA quando o vídeo dela já está no ar (BWTocador::CriarEnsaio) */
	void AcertarEnsaio();
	void SoltarEnsaio();
	/* em quem os botões e as teclas da PRÉVIA mexem: o ensaio, ou a própria cena */
	OBSSource CenaDoControle();
	OBSSource CenaComMidiaNoAr();
	OBSScene ensaio;
	OBSWeakSource ensaioDe;
	QString assinaturaDoEnsaio;
	/* o começo marcado na última entrada no ar: cortar de novo repete o mesmo começo */
	OBSWeakSource marcadaAntes;
	qint64 marcaDeAntes = 0;
	BWBarraMidia *barraPrevia = nullptr;
	BWBarraMidia *barraDoAr = nullptr; /* a do que está no ar, com os botões: na PRÉVIA ou, nos formatos sem lugar nela, à parte */
	QTimer *tempoDaMidia = nullptr;
	QPointer<BWVideo> quadroPerguntando;
	void DuplicarSelecionada();
	void RenomearSelecionada();
	void TrocarArquivoDaSelecionada();
	void MudarOrdem(int de, int para);
	static bool TeclaDaMidia(QKeyEvent *evento);
	void FecharConfirmacao();
	void EsconderForaDaPrimeiraVersao();
	void MostrarAdicionarFonte();
	/* 3.13b: abre a tela Montar cena; com uma cena, é para editar aquela */
	void MostrarMontarCena(obs_source_t *cena = nullptr);
	/* 3.18: Projeto do evento */
	void MostrarProjeto();
	void MostrarVideos();
	void MostrarRec();
	void MostrarTelas();
	void LigarPainelSom(bool ligar);
	void AcertarBotoes();
	void ArrumarFaixa();
	void ArrumarLivre();
	void MudarMedida(bool deitada, int quanto);
	void ArrumarOverlay();
	/* 3.12c: overlay de 1 a 8 */
	void TocarNumero(int indiceDaFonte, int numero);
	void TocarBarraDoOverlay(int numero);
	void AcertarOverlay();
	void RolarAteASelecionada();
	void MudarAlturaDasTelas(int quanto);
	void VoltarUmQuadro();
	void MedirTroca(int de, int para);

	QPointer<QMainWindow> janela;
	QPointer<QAction> acaoMesa;
	QPointer<QToolBar> barraVoltar;
	/* tela baixa (1366 x 768): com 2 avisos ou mais, eles viram uma linha só ("2 avisos"), que abre ao tocar */
	QPushButton *resumoDosAvisos = nullptr;
	bool avisosAbertos = false;
	void JuntarAvisos();
	QWidget *suporteDoTamanho = nullptr;
	QWidget *alertaSaida = nullptr;
	QWidget *alertaRec = nullptr;
	QLabel *textoAlertaRec = nullptr;
	int vistoAlarmeDoRec = 0;
	QWidget *alertaMic = nullptr;
	QWidget *alertaDisco = nullptr;
	QWidget *alertaJanela = nullptr;
	QLabel *textoAlertaJanela = nullptr;
	QString janelaSemSom;
	QString vistoJanela;
	QLabel *textoAlertaDisco = nullptr;
	bool vistoDisco = false;
	std::deque<std::pair<qint64, qint64>> ritmoDoDisco;
	QLabel *textoAlertaSaida = nullptr;
	QLabel *textoAlertaMic = nullptr;
	bool vistoSemSaida = false;
	QString micsAbertos;
	QString vistoMic;
	bool mesaVisivel = false;
	/* o programa está fechando: nenhuma tela volta a pegar fonte, imagem ou som */
	bool fechando = false;
	void SoltarTelas();
	bool carregado = false;
	Formato formato = LadoALado;

	QLabel *colecao = nullptr;
	QLabel *quadros = nullptr;
	QLabel *disco = nullptr;
	QLabel *rede = nullptr;
	QPushButton *gravar = nullptr;
	QPushButton *transmitir = nullptr;
	QPushButton *multRec = nullptr;
	QPushButton *telasLigadas = nullptr;
	QPushButton *musicaTocando = nullptr;
	class BWMusicasTela *musicas = nullptr;
	class BWBotoesTela *botoes = nullptr;
	QPushButton *botoesFormato[TotalDeFormatos] = {};

	QWidget *conteudo = nullptr;
	BWAdicionarFonte *adicionar = nullptr;
	BWCenaPainel *montarCena = nullptr;
	BWProjetoPainel *projeto = nullptr;
	BWSom *som = nullptr;
	QPushButton *botaoSom = nullptr;
	QPushButton *botaoFormato = nullptr;
	QPushButton *botaoRotas = nullptr;
	BWRotasPainel *rotas = nullptr;
	QPushButton *botaoAjustar = nullptr;
	BWAjustar *ajustar = nullptr;
	QPushButton *botaoVideos = nullptr;
	QPushButton *botaoPip = nullptr;
	QPushButton *botaoControle = nullptr;
	QPushButton *botaoVinheta = nullptr;
	BWVideosTela *videos = nullptr;
	BWRecTela *rec = nullptr;
	BWTelasTela *telas = nullptr;
	BWPipPainel *pip = nullptr;
	BWControlePainel *controle = nullptr;
	BWVinhetaPainel *vinheta = nullptr;
	bool painelSom = false;
	QWidget *tirasDeSom = nullptr; /* MASTER e REC, sempre à vista */

	QWidget *area = nullptr;
	QGridLayout *grade = nullptr;
	BWVideo *previa = nullptr;
	BWVideo *noAr = nullptr;
	QWidget *quadroBotoes = nullptr;
	QBoxLayout *linhaBotoes = nullptr;
	BWBotao *cortar = nullptr;
	BWBotao *fusao = nullptr;
	BWBotao *mover = nullptr;
	BWBotao *telaPreta = nullptr;
	QWidget *barraDoOverlay = nullptr;
	QScrollArea *rolagemFontes = nullptr;
	/* 3.12c: a mesa no desenho MesaNova (formato Lado a lado) */
	QWidget *suporteDaBarra = nullptr;
	QWidget *faixaDoCorte = nullptr;
	QPushButton *rotuloDoOverlay = nullptr;
	QString nomesDoOverlay[8];
	int larguraDoOverlay = 0;
	int larguraDoMover = 94, larguraDaPreta = 116;
	QWidget *divisoria = nullptr;
	QWidget *divisoriaDeitada = nullptr, *divisoriaEmPe = nullptr; /* Programa grande, Mosaico e Corte direto */
	QSlider *tamanho = nullptr;
	int alturaDasTelas = 0; /* 0 = o maior que couber */
	int tamanhoDosQuadros = 210;
	int larguraUsadaNaGrade = 0;
	int refeitas = 0;
	int alturaDaAreaUsada = 0;
	bool arrumando = false;
	QPushButton *botoesDoOverlay[8] = {};
	QLabel *avisoDireto = nullptr;
	QWidget *quadroFontes = nullptr;
	QGridLayout *gradeFontes = nullptr;
	std::vector<BWVideo *> fontes;
	std::vector<BWMidia::DaCena> midias;
	std::vector<OBSWeakSource> ordemAtual;
	OBSWeakSource selecionada;
	std::vector<OBSData> removidas;
	std::vector<int> gruposRemovidos; /* quantas fontes cada Delete tirou: um Desfazer devolve o grupo */
	std::vector<OBSWeakSource> tambemMarcadas; /* marcadas com Ctrl ou Shift, além da selecionada */
	bool excluindoVarias = false;
	int sairamDoConjunto = 0;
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
	BWFila *fila = nullptr;
	BWAjustesBlocos *blocos = nullptr;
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
