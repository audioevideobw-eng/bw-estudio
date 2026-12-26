/******************************************************************************
    BW Estúdio ao vivo: PIP, a imagem pequena por cima do programa (etapa 3).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Uma fonte da mesa aparece pequena num canto, por cima do que está no ar.
    Liga e desliga por um botão, sem mexer nas cenas do evento: o PIP mora numa
    camada à parte do programa (um canal de saída acima do da mesa). Só leva a
    IMAGEM da fonte pequena; o som dela não entra por causa do PIP.
    Nada no núcleo: a camada usa o que o programa já tem.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QDialog>
#include <QObject>
#include <QString>

class QComboBox;
class QLabel;
class QPushButton;

class BWPip : public QObject {
	Q_OBJECT

public:
	enum Canto { EmCimaEsquerda = 0, EmCimaDireita = 1, EmbaixoEsquerda = 2, EmbaixoDireita = 3 };

	static BWPip *Instalar(QObject *dono);
	static BWPip *Motor();

	QString Fonte() const { return fonte; }
	void DefinirFonte(const QString &nome);
	Canto OndeFica() const { return canto; }
	void DefinirCanto(Canto novo);
	/* tamanho em % da largura da tela: 25, 33 ou 40 */
	int Tamanho() const { return tamanho; }
	void DefinirTamanho(int porCento);

	bool NoAr() const { return noAr; }
	/* devolve false se não deu (sem fonte escolhida ou a fonte não existe mais) */
	bool PorNoAr(bool sim);
	bool FonteExiste() const;

	static QString NomeDoCanto(Canto qual);

signals:
	void Mudou();

private:
	explicit BWPip(QObject *dono);
	~BWPip();

	static void Evento(enum obs_frontend_event evento, void *dados);
	void Ler();
	void Marcar();
	void Montar();
	void Arrumar();
	void Apontar();
	void Desmontar();

	OBSSource cena;    /* cena particular da camada */
	OBSSource espelho; /* fonte particular que só desenha a imagem da fonte escolhida */
	obs_sceneitem_t *item = nullptr;
	OBSSource mostrando; /* fonte que mantemos "à mostra" enquanto o PIP está no ar */

	QString fonte;
	Canto canto = EmbaixoDireita;
	int tamanho = 25;
	bool noAr = false;
};

class BWPipPainel : public QDialog {
	Q_OBJECT

public:
	explicit BWPipPainel(QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *evento) override;

private:
	void Atualizar();

	QLabel *estado = nullptr;
	QComboBox *fontes = nullptr;
	QPushButton *cantos[4] = {};
	QPushButton *tamanhos[3] = {};
	QPushButton *noAr = nullptr;
	bool montando = false;
};
