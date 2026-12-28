/******************************************************************************
    BW Estúdio ao vivo: a linha de cima da mesa, o aviso rápido e a pergunta.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Mesa nova (dono, 28/12 09h41): à esquerda Input, formato, Som e Ajustes; na
    mesma linha, no canto direito, GRAVAR, MULT REC e TRANSMITIR. As outras telas
    moram no painel Ajustes (BWAjustesBlocos).
      - a pergunta toma a linha inteira, com a frase e os botões sempre inteiros;
      - o aviso rápido ocupa o meio, no lugar de quadros perdidos, disco e rede;
      - janela estreita: somem primeiro o nome do evento e depois o do programa.
        Nenhum botão é cortado.
******************************************************************************/
#pragma once

#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QTimer;

class BWFila : public QWidget {
	Q_OBJECT

public:
	explicit BWFila(QWidget *parent = nullptr);

	void PorNome(QWidget *programa, QWidget *evento);
	void PorNaEsquerda(QWidget *peca);
	void PorNoMeio(QWidget *estado); /* quadros perdidos, disco, rede: cedem o lugar ao aviso */
	void PorNaDireita(QWidget *peca);
	/* o aviso rápido (texto e, às vezes, Desfazer) */
	void PorAviso(QWidget *aviso);
	void MostrarAviso(bool mostrar);
	/* pergunta que precisa de resposta: some sozinha em 8 s, sem fazer nada */
	void Perguntar(const QString &pergunta, const QString &sim, std::function<void()> acao);
	void FecharPergunta();
	/* refaz as contas (o texto de um botão mudou, por exemplo) */
	void Arrumar();

protected:
	bool event(QEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	void showEvent(QShowEvent *evento) override;

private:
	QHBoxLayout *linha = nullptr;
	QHBoxLayout *esquerda = nullptr, *meio = nullptr, *direita = nullptr;
	QWidget *programa = nullptr, *evento = nullptr;
	std::vector<QWidget *> daEsquerda, doMeio, daDireita;
	QWidget *aviso = nullptr;
	bool comAviso = false;
	bool arrumando = false;
	QFrame *pergunta = nullptr;
	QLabel *textoDaPergunta = nullptr;
	QPushButton *botaoSim = nullptr;
	QPushButton *botaoNao = nullptr;
	QTimer *tempo = nullptr;
	std::function<void()> acao;
};
