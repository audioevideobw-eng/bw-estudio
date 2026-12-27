/******************************************************************************
    BW Estúdio ao vivo: vinheta animada na troca (tarefa 3.7).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Um vídeo curto (com transparência, se tiver) passa por cima de TUDO que está
    no ar e, no ponto escolhido, a prévia entra no ar por baixo dele, com corte
    seco. A vinheta toca numa camada própria, acima do programa, do PIP, do nome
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

class QTimer;

class BWVinheta : public QObject {
	Q_OBJECT

public:
	static BWVinheta *Instalar(QObject *dono);
	static BWVinheta *Motor();

	QString Arquivo() const { return arquivo; }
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

	OBSSource camada;       /* fonte de mídia particular que toca a vinheta */
	OBSWeakSource anterior; /* transição que estava escolhida antes do corte da vinheta */
	QTimer *vigia = nullptr;
	QString arquivo;
	int pontoMs = 1000;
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
	QDoubleSpinBox *ponto = nullptr;
	QPushButton *trocar = nullptr;
	bool montando = false;
};
