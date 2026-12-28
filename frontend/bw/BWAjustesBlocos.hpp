/******************************************************************************
    BW Estúdio ao vivo: o painel Ajustes da mesa, em blocos.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Dono, 28/12: na linha de cima ficam só Input, formato, Som, Ajustes e os três
    da direita; todo o resto entra em Ajustes, agrupado. O painel abre embaixo do
    botão; tocar num item abre a janela dele e fecha o painel. O painel não sabe o
    que cada botão faz: a mesa cria os botões e os põe aqui.
******************************************************************************/
#pragma once

#include <QFrame>

class QGridLayout;
class QPushButton;
class QHBoxLayout;

class BWAjustesBlocos : public QFrame {
	Q_OBJECT

public:
	enum Bloco { Imagem = 0, CriarListas, Botoes, RotasDeAudio, RotasDeVideo, Evento, TotalDeBlocos };

	explicit BWAjustesBlocos(QWidget *mesa);

	/* principal: o botão cheio, no alto do bloco (Abrir rotas) */
	void Por(Bloco bloco, QPushButton *botao, bool principal = false);
	void AbrirEm(QWidget *botao);

protected:
	void hideEvent(QHideEvent *evento) override;

private:
	QGridLayout *grades[TotalDeBlocos] = {};
	int quantos[TotalDeBlocos] = {};
	qint64 fechouEm = 0;
};
