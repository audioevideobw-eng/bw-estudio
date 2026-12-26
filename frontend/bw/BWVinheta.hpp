/******************************************************************************
    BW Estúdio ao vivo: vinheta animada na troca (tarefa 3.7).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Um vídeo curto (com transparência, se tiver) passa por cima da tela e, no
    ponto escolhido, a prévia entra no ar por baixo dele. Usa a transição de
    vinheta que o programa já tem (stinger); a mesa só escolhe o arquivo e o
    ponto da troca, dispara e volta para o corte seco quando a vinheta acaba.
    O arquivo e o ponto ficam salvos com o evento, na própria transição.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QDialog>
#include <QObject>
#include <QString>

class QDoubleSpinBox;
class QLabel;
class QPushButton;

class BWVinheta : public QObject {
	Q_OBJECT

public:
	static BWVinheta *Instalar(QObject *dono);
	static BWVinheta *Motor();

	QString Arquivo() const;
	/* instante, em milésimos de segundo depois do começo da vinheta, em que a prévia entra no ar */
	int PontoMs() const;
	void DefinirArquivo(const QString &arquivo);
	void DefinirPontoMs(int ms);
	/* há arquivo escolhido e ele existe no computador */
	bool Pronta() const;
	bool Tocando() const { return tocando; }
	/* troca a prévia pelo que está no ar, com a vinheta. Devolve false e avisa se não deu. */
	bool Trocar();

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWVinheta(QObject *dono);
	~BWVinheta();

	OBSSource Transicao(bool criar) const;
	static void Parou(void *dados, calldata_t *chamada);
	void AoParar();
	void Voltar();

	OBSWeakSource ligada;   /* transição em que o aviso de fim está ligado */
	OBSWeakSource anterior; /* transição que estava escolhida antes da vinheta */
	bool tocando = false;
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
