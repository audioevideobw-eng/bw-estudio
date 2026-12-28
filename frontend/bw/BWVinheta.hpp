/******************************************************************************
    BW Estúdio ao vivo: vinheta animada na troca (tarefa 3.7).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Um vídeo curto (com transparência, se tiver) passa por cima de TUDO que está
    no ar. A prévia fica parada, esperando, e entra no ar com corte seco quando a
    vinheta acaba (ou num ponto escolhido no meio dela, se a vinheta tiver
    transparência). A vinheta toca numa camada própria, acima do programa, do PIP, do nome
    e cargo e do logo (canal de saída mais alto), numa fonte de mídia particular;
    quando acaba, a camada sai e não sobra nada no ar.
    O arquivo e o ponto da troca ficam salvos com o evento.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QDialog>
#include <QObject>
#include <QString>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QRadioButton;

class QTimer;

class BWVinheta : public QObject {
	Q_OBJECT

public:
	static BWVinheta *Instalar(QObject *dono);
	static BWVinheta *Motor();

	QString Arquivo() const { return arquivo; }
	/* true (de fábrica): a prévia espera a vinheta acabar e entra sozinha. false: entra no meio dela, em PontoMs
	 * (para vinheta com transparência, que cobre a tela num instante). Pedido do dono, 27/12. */
	bool NoFim() const { return noFim; }
	void DefinirNoFim(bool fim);
	/* só em "quando acabar": este tanto do final da vinheta não vai ao ar (final preto sobrando, por exemplo) */
	int SobraMs() const { return sobraMs; }
	void DefinirSobraMs(int ms);
	/* quanto falta para a prévia entrar, em ms; -1 se já entrou ou se não dá para saber */
	qint64 FaltaMs() const;
	/* instante, em milésimos de segundo depois do começo da vinheta, em que a prévia entra no ar */
	int PontoMs() const { return pontoMs; }
	void DefinirArquivo(const QString &novo);
	void DefinirPontoMs(int ms);
	/* há arquivo escolhido e, na última conferência (fora da linha da tela), ele existia */
	bool Pronta() const { return !arquivo.isEmpty() && existe; }
	bool Tocando() const { return tocando; }
	/* troca a prévia pelo que está no ar, com a vinheta. Devolve false e avisa se não deu. */
	bool Trocar();
	/* confere no disco, numa linha de trabalho, se o arquivo existe */
	void Conferir();

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWVinheta(QObject *dono);
	~BWVinheta();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	void Preparar();
	void Vigiar();
	void Cortar();
	void Terminar(bool voltarTransicao);
	void Soltar();

	qint64 QuandoEntra() const; /* instante da vinheta em que a prévia entra; -1 = só dá para saber no fim */

	OBSSource camada;       /* fonte de mídia particular que toca a vinheta */
	OBSScene quadro;        /* a camada dentro de uma cena particular, do tamanho do programa (arquivo 4K ou HD não sai cortado) */
	obs_sceneitem_t *peca = nullptr;
	OBSWeakSource programaDeAntes; /* o que estava no ar quando a vinheta começou */
	OBSWeakSource anterior; /* transição que estava escolhida antes do corte da vinheta */
	QTimer *vigia = nullptr;
	QString arquivo;
	int pontoMs = 1000;
	bool noFim = true;
	int sobraMs = 0;
	qint64 cortouEm = 0;
	bool existe = false;
	bool conferindo = false;
	bool fechando = false; /* o programa está fechando: recado atrasado não mexe em mais nada */
	bool tocando = false;
	bool comecou = false;
	bool cortou = false;
	qint64 inicio = 0;
};

class BWVinhetaPainel : public QDialog {
	Q_OBJECT

public:
	explicit BWVinhetaPainel(QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *evento) override;

private:
	void Atualizar();

	QLabel *estado = nullptr;
	QLabel *arquivo = nullptr;
	QRadioButton *noFim = nullptr;
	QRadioButton *noMeio = nullptr;
	QDoubleSpinBox *sobra = nullptr;
	QDoubleSpinBox *ponto = nullptr;
	QPushButton *trocar = nullptr;
	bool montando = false;
};
