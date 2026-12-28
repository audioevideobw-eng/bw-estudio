/******************************************************************************
    BW Estúdio ao vivo: duas peças das janelas de som (lista de áudio e botões).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    BWConferir: ouvir (e ver) um arquivo antes, só o operador. Igual à conferência
    dos vídeos: o som vai direto ao aparelho e não tem caminho para mistura nenhuma.
    BWSaiEm: para onde vai o som de uma fonte; mexe nas mesmas chaves de Rotas de
    áudio, para o operador não ter de sair da janela.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QWidget>

#include <functional>
#include <vector>

class BWVideo;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;

class BWConferir : public QWidget {
	Q_OBJECT

public:
	BWConferir(bool comImagem, QWidget *pai);
	~BWConferir();

	/* vazio fecha. abrir cria a mídia particular (com o fundo já tirado, se for o caso) */
	void Por(const QString &nome, std::function<OBSSource()> abrir, bool temImagem = false);
	void Fechar();
	void AcertarSaidas();

signals:
	void Recado(const QString &texto);

private:
	void Tocar();
	void MandarSom();
	void Pedir(int onde);
	void Volta();

	std::function<OBSSource()> comoAbrir;
	OBSSource midia;
	bool tocando = false, puxando = false;
	int onde = -1, pedindo = -1; /* nasce muda; a sala pede um segundo toque */
	QLabel *nome = nullptr, *tempo = nullptr, *semAparelho = nullptr;
	BWVideo *quadro = nullptr;
	QPushButton *tocar = nullptr;
	QSlider *trilho = nullptr, *volume = nullptr;
	std::vector<QPushButton *> saidas;
	QTimer *relogio = nullptr, *prazo = nullptr;
};

class BWSaiEm : public QWidget {
	Q_OBJECT

public:
	BWSaiEm(std::function<OBSSource()> fonte, QWidget *pai);
	void Acertar();
	/* o som não chega a nenhuma caixa nem fone daqui */
	bool SoGravaETransmite() const;

private:
	std::function<OBSSource()> fonte;
	std::vector<QPushButton *> chaves;
	QSlider *volume = nullptr;
	QLabel *quanto = nullptr;
};
