/******************************************************************************
    BW Estúdio ao vivo: a janela solta das telas de trabalho.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Pedido do dono (27/12): Vídeos, REC, GC, Montar cena e as outras abrem
    desprendidas da mesa, com tamanho livre, e podem ir para outro monitor. A
    mesa continua viva atrás: dá para ver o NO AR e cortar com elas abertas.
    Cada janela lembra o lugar e o tamanho.
******************************************************************************/
#pragma once

#include <QWidget>

#include <functional>

class QCloseEvent;
class QKeyEvent;

class BWJanela : public QWidget {
public:
	/* chave: nome curto, sem acento, para guardar o lugar. dona: a mesa (a janela fica sempre por cima dela). */
	BWJanela(const QByteArray &chave, const QString &titulo, QWidget *painel, QWidget *dona);

	void Mostrar();
	/* guarda o lugar e some */
	void Esconder();
	/* aberta pela mesa. Não se pergunta à janela se está escondida: no Windows, na primeira vez, ela respondia que não. */
	bool Aberta() const { return aberta; }

	std::function<void()> aoFechar;
	/* teclas que valem com esta janela na frente (Shift + número). Devolve se a tecla é dela; agir = false só pergunta. */
	std::function<bool(QKeyEvent *evento, bool agir)> aoTeclar;

protected:
	void closeEvent(QCloseEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;
	bool event(QEvent *evento) override;

private:
	void PrimeiroLugar();

	QByteArray chave;
	QWidget *painel = nullptr;
	bool posta = false;
	bool aberta = false;
};
