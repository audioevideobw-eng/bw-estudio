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
#include <utility>

class QCloseEvent;
class QKeyEvent;

class QHBoxLayout;
class QPushButton;
class QSplitter;

/* As telas de trabalho têm dois lados. Dois botões no topo mostram ou escondem cada um, e a divisória dosa a largura: assim a
 * janela solta pode ficar pequena só com o que interessa (pedido do dono, 27/12 16h20). Nunca ficam os dois escondidos. */
std::pair<QPushButton *, QPushButton *> BWBotoesDosLados(const QString &esquerda, const QString &direita, QHBoxLayout *topo, QWidget *dono,
							 std::function<void(bool esquerda, bool direita)> aoMudar);
QSplitter *BWDivisorDeLados(QWidget *esquerda, QWidget *direita, QWidget *dono);

class BWJanela : public QWidget {
public:
	/* chave: nome curto, sem acento, para guardar o lugar. dona: a mesa (a janela fica sempre por cima dela). */
	BWJanela(const QByteArray &chave, const QString &titulo, QWidget *painel, QWidget *dona);

	void Mostrar();
	/* a tela mudou o que precisa: cresce se faltar lugar, e volta ao tamanho de antes quando ela pede menos */
	void Ajustar();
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
	void Caber();
	int Barra() const;

	QByteArray chave;
	QWidget *painel = nullptr;
	bool posta = false;
	bool aberta = false;
	QSize antes;
};
