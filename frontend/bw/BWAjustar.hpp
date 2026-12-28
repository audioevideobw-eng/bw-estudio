/******************************************************************************
    BW Estúdio ao vivo: tela Ajustar imagem (tarefas 3.11a, 3.15 e D4).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Corte, zoom, cor e recorte de fundo (verde ou azul) de uma fonte da mesa,
    só com o que o programa já tem: o corte da peça na cena e os filtros
    "chroma key" e "correção de cor" do OBS.
    Mexer aqui NÃO muda o que está no ar: a janela trabalha numa cópia particular
    da cena da fonte. Só "Aplicar no ar" leva os ajustes para a cena de verdade
    e, se ela estiver no ar, para o que o público está vendo, de uma vez.
    Os ajustes moram na cena da fonte (não na câmera) e ficam salvos com o evento.
******************************************************************************/
#pragma once

#include "BWCor.hpp"

#include <obs.hpp>

#include <QWidget>

#include <functional>

class BWBotao;
class BWArraste;
class BWBarraMidia;
class QTimer;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;
class QGridLayout;
class QHBoxLayout;
class QLineEdit;

/* os ajustes de uma fonte, do jeito que a tela mostra (tudo em números inteiros) */
struct BWAjuste {
	int fundo = 0;      /* 0 não recorta, 1 verde, 2 azul, 3 vermelho, 4 a cor pega com o conta-gotas */
	int corPega = 0x00B140; /* 0xRRGGBB; só vale com fundo 4 */
	int nivel = 1;      /* 0 leve, 1 médio, 2 agressivo, 3 manual (só para a tela lembrar) */
	int forca = 40;     /* semelhança da cor, 0 a 100 */
	int borda = 8;      /* suavidade da borda, 0 a 100 */
	int reflexo = 10;   /* tirar reflexo da cor, 0 a 100 */
	int encolher = 0;   /* encolher a borda do recorte, 0 a 100 (100 = 2% da altura da imagem) */
	int opacidade = 100; /* opacidade da pessoa, 0 a 100 */
	int zoom = 100;     /* 10 a 400 (%); abaixo de 100 a imagem encolhe */
	int ladoALado = 0;  /* posição do zoom, -100 (esquerda) a 100 (direita) */
	int altoEBaixo = 0; /* -100 (em cima) a 100 (embaixo) */
	int corte[4] = {0, 0, 0, 0}; /* esquerda, direita, em cima, embaixo: 0 a 45 (% da imagem) */
	int brilho = 0;     /* -100 a 100 */
	int contraste = 0;  /* -100 a 100 */
	int saturacao = 0;  /* -100 a 100 */
	/* 28/12: enquadrar e cor profissional */
	bool preencher = false; /* cobre a tela inteira, cortando a sobra (senão, cabe inteira) */
	int giro = 0;           /* graus, -180 a 180 */
	bool espelharH = false, espelharV = false;
	BWCorPro pro;

	bool Neutro() const;
	bool operator==(const BWAjuste &outro) const;
	bool operator!=(const BWAjuste &outro) const { return !(*this == outro); }
};

/* D4 (27/12): deixou de ser uma janela à parte. É uma TELA dentro da janela da mesa (como Adicionar fonte): no PC do
 * dono a tela de vídeo de uma janela separada nunca chegou a existir; as de dentro da janela principal desenham. */
class BWAjustar : public QWidget {
	Q_OBJECT

public:
	explicit BWAjustar(QWidget *parent = nullptr);
	~BWAjustar();

	/* abre para a cena dada (uma fonte adicionada pela mesa); sem cena, abre na primeira que puder */
	void Abrir(obs_source_t *cenaDaFonte);
	/* sai da tela: o que não foi aplicado é jogado fora */
	void Fechar();
	/* já aberta: passa a ajustar outra fonte, se não há ajuste fora do ar */
	void TrocarPara(obs_source_t *cenaDaFonte);
	/* uma fonte entrou ou saiu da mesa com a janela aberta */
	void MesaMudou();
	/* a mesa diz o que fazer quando o operador toca em Voltar para a mesa */
	std::function<void()> aoVoltar;
	/* fechada com ajuste de um input NO AR: a mesa pergunta se aplica */
	std::function<void(const QString &nome, std::function<void()> aplicar)> aoPendente;
	/* confere se a prévia está sendo desenhada, anota no registro e DIZ NA TELA quando não está */
	void ConferirPrevia(int tentativa);
	int vezDaConferencia = 0;

	/* cena de fonte adicionada pela mesa: é o que esta tela ajusta */
	static bool PodeAjustar(obs_source_t *cena);
	/* põe os ajustes numa cena: corte da peça e os dois filtros. Usado na cópia, na cena e no que está no ar */
	static void Por(obs_scene_t *cena, const BWAjuste &ajuste);
	static void AcertarMedidas(obs_source_t *cenaDaFonte);
	static BWAjuste Guardado(obs_source_t *cena);
	/* onde a imagem fica na tela, em %, com estes ajustes (sem contar o giro livre) */
	static QRectF CaixaDa(obs_scene_t *cena, const BWAjuste &ajuste);
	/* o filtro que mostra a máscara em preto e branco (só na prévia desta tela) */
	static void Registrar();
	/* "Meus ajustes": recortes guardados com o evento (modules/bw_meus_ajustes). De pé antes de o evento abrir. */
	static void InstalarMeusAjustes();

private:
	void EncherFontes(obs_source_t *preferida);
	void Escolher(obs_source_t *cena);
	void Soltar();
	void DaTela();
	void ParaATela(const BWAjuste &ajuste);
	void Mudou();
	void Aplicar(bool sozinho = false);
	static bool AplicarEm(obs_source_t *deVerdade, const BWAjuste &ajuste, double largura, double altura);
	bool NoArAgora() const;
	void SalvarPendente();
	void AcertarAviso();
	void AcertarVista();
	void AcertarAmostra();
	void PorNivel(int nivel);
	void PegarCor(double x, double y);
	void Arrastou(const QRectF &caixa);
	void AcertarCaixa();
	void MontarCor(QWidget *dono);
	void AcertarCor();
	void UsarLook(const BWCor::Look &look);
	void RefazerLooks();
	void Dizer(const QString &texto);
	void RefazerMeusAjustes();
	void UsarMeuAjuste(int qual);
	void SalvarMeuAjuste();
	QSlider *Deslizante(QGridLayout *grade, int &linha, const char *titulo, int minimo, int maximo, const char *unidade);

	QComboBox *fontes = nullptr;
	BWArraste *previa = nullptr;
	BWBarraMidia *barraDoVideo = nullptr;
	QTimer *relogioDoVideo = nullptr;
	uint32_t larguraVista = 0;
	void AcertarVideo();
	QLabel *aviso = nullptr;
	QLabel *vazio = nullptr;
	QLabel *estadoDaImagem = nullptr;
	QWidget *controles = nullptr;
	QStackedWidget *paginas = nullptr;
	QPushButton *abas[3] = {};
	QPushButton *fundos[4] = {};
	QPushButton *niveis[4] = {};
	QLabel *dicaDoNivel = nullptr;
	QLabel *amostra = nullptr;
	QPushButton *contaGotas = nullptr;
	QPushButton *vistas[2] = {};
	QPushButton *fundosDaPrevia[3] = {};
	QPushButton *verAntes = nullptr;
	QPushButton *original = nullptr;
	QPushButton *comoEstava = nullptr;
	QTimer *salvar = nullptr, *vigiaDoAr = nullptr;
	bool estavaNoAr = false;
	BWBotao *aplicar = nullptr;
	QSlider *forca = nullptr, *borda = nullptr, *reflexo = nullptr, *opacidade = nullptr, *encolher = nullptr;
	QWidget *caixaDosMeus = nullptr;
	QHBoxLayout *linhaDosMeus = nullptr;
	QLineEdit *nomeDoMeu = nullptr;
	QPushButton *guardarOMeu = nullptr;
	QSlider *zoom = nullptr, *ladoALado = nullptr, *altoEBaixo = nullptr;
	QSlider *cortes[4] = {};
	QSlider *brilho = nullptr, *contraste = nullptr, *saturacao = nullptr;
	QPushButton *preencher[2] = {};
	QSlider *giro = nullptr;
	QPushButton *espelhos[2] = {};
	QPushButton *emVolta = nullptr, *corEmVolta = nullptr;
	QSlider *numeros[BWCorPro::TotalDeNumeros] = {};
	QPushButton *partesDaCor[5] = {};
	QStackedWidget *folhasDaCor = nullptr;
	BWRodaDeCor *rodas[3] = {};
	QSlider *niveisDasRodas[3] = {};
	BWCurva *curva = nullptr;
	QPushButton *canais[4] = {};
	QPushButton *gotasDoBranco = nullptr;
	QLabel *nomeDaLut = nullptr;
	QComboBox *looks = nullptr;
	QPushButton *apagarLook = nullptr;
	QPushButton *medidores = nullptr;
	BWEscopos *escopos = nullptr;

	OBSWeakSource cena;  /* a cena de verdade da fonte */
	OBSScene copia;      /* a cópia particular em que a tela mexe */
	OBSScene moldura;    /* o que a prévia mostra: o fundo (xadrez, branco) e, por cima, a cópia */
	BWAjuste atual;      /* o que está na tela (e na cópia) */
	BWAjuste noAr;       /* o que foi aplicado por último */
	BWAjuste aoAbrir;    /* como o input estava ao ser aberto aqui */
	bool enchendo = false;
	bool aberta = false;
	int corPegaAgora = 0x00B140;
	int vista = 0;          /* 0 imagem, 1 máscara */
	int fundoDaPrevia = 0;  /* 0 xadrez, 1 preto, 2 branco */
	QString aplicadoAs;
};
