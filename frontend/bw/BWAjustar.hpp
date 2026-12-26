/******************************************************************************
    BW Estúdio ao vivo: janela Ajustar imagem (tarefa 3.11a).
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

#include <obs.hpp>

#include <QDialog>

class BWBotao;
class BWVideo;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

/* os ajustes de uma fonte, do jeito que a tela mostra (tudo em números inteiros) */
struct BWAjuste {
	int fundo = 0;      /* 0 não recorta, 1 verde, 2 azul */
	int forca = 40;     /* força do recorte, 0 a 100 */
	int borda = 8;      /* borda suave, 0 a 100 */
	int reflexo = 10;   /* tirar reflexo da cor, 0 a 100 */
	int zoom = 100;     /* 100 a 400 (%) */
	int ladoALado = 0;  /* posição do zoom, -100 (esquerda) a 100 (direita) */
	int altoEBaixo = 0; /* -100 (em cima) a 100 (embaixo) */
	int corte[4] = {0, 0, 0, 0}; /* esquerda, direita, em cima, embaixo: 0 a 45 (% da imagem) */
	int brilho = 0;     /* -100 a 100 */
	int contraste = 0;  /* -100 a 100 */
	int saturacao = 0;  /* -100 a 100 */

	bool Neutro() const;
	bool operator==(const BWAjuste &outro) const;
	bool operator!=(const BWAjuste &outro) const { return !(*this == outro); }
};

class BWAjustar : public QDialog {
	Q_OBJECT

public:
	explicit BWAjustar(QWidget *parent = nullptr);
	~BWAjustar();

	/* abre para a cena dada (uma fonte adicionada pela mesa); sem cena, abre na primeira que puder */
	void Abrir(obs_source_t *cenaDaFonte);
	/* A3: confere se a prévia está sendo desenhada e anota no registro (ver o .cpp) */
	void ConferirPrevia(int tentativa);
	int vezDaConferencia = 0;

	/* cena de fonte adicionada pela mesa: é o que esta janela ajusta */
	static bool PodeAjustar(obs_source_t *cena);
	/* põe os ajustes numa cena: corte da peça e os dois filtros. Usado na cópia, na cena e no que está no ar */
	static void Por(obs_scene_t *cena, const BWAjuste &ajuste);
	static BWAjuste Guardado(obs_source_t *cena);

protected:
	void hideEvent(QHideEvent *evento) override;

private:
	void EncherFontes(obs_source_t *preferida);
	void Escolher(obs_source_t *cena);
	void Soltar();
	void DaTela();
	void ParaATela(const BWAjuste &ajuste);
	void Mudou();
	void Aplicar();
	void AcertarAviso();
	QSlider *Deslizante(class QGridLayout *grade, int &linha, const char *titulo, int minimo, int maximo, const char *unidade);

	QComboBox *fontes = nullptr;
	BWVideo *previa = nullptr;
	QLabel *aviso = nullptr;
	QLabel *vazio = nullptr;
	QWidget *controles = nullptr;
	QPushButton *fundos[3] = {};
	QPushButton *verAntes = nullptr;
	QPushButton *original = nullptr;
	BWBotao *aplicar = nullptr;
	QSlider *forca = nullptr, *borda = nullptr, *reflexo = nullptr;
	QSlider *zoom = nullptr, *ladoALado = nullptr, *altoEBaixo = nullptr;
	QSlider *cortes[4] = {};
	QSlider *brilho = nullptr, *contraste = nullptr, *saturacao = nullptr;

	OBSWeakSource cena;  /* a cena de verdade da fonte */
	OBSScene copia;      /* a cópia particular em que a janela mexe */
	BWAjuste atual;      /* o que está na tela (e na cópia) */
	BWAjuste noAr;       /* o que foi aplicado por último */
	bool enchendo = false;
	QString aplicadoAs;
};
