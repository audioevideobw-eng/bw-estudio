/******************************************************************************
    BW Estúdio ao vivo: a fila de botões da mesa (formatos e telas), o aviso
    rápido e a pergunta. Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou
    posterior, como o resto.

    Antes a pergunta "Entrar AO VIVO agora?" ficava com o resto da fila e, no PC
    do dono, sobravam só pedaços dos botões ("rar ao v", "gora nã"). Agora:
      - a pergunta toma a fila inteira, com a frase e os botões sempre inteiros;
      - o aviso rápido tem um lugar reservado, com até duas linhas;
      - quando a janela é estreita, os formatos viram um menu e, se ainda faltar
        lugar, as telas também, por grupo. Nenhum botão é cortado.
******************************************************************************/
#pragma once

#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QFrame;
class QLabel;
class QPushButton;
class QTimer;

class BWFila : public QWidget {
	Q_OBJECT

public:
	enum Grupo { Som = 0, Imagem, Midia, Saidas, Controle, TotalDeGrupos };

	explicit BWFila(QWidget *parent = nullptr);

	void PorFormatos(const std::vector<QPushButton *> &botoes);
	void Por(Grupo grupo, QPushButton *botao);
	/* o aviso rápido (texto e, às vezes, Desfazer) ocupa o fim da fila */
	void PorAviso(QWidget *aviso);
	/* pergunta que precisa de resposta: some sozinha em 8 s, sem fazer nada */
	void Perguntar(const QString &pergunta, const QString &sim, std::function<void()> acao);
	void FecharPergunta();
	/* refaz as contas (o texto de um botão mudou, por exemplo) */
	void Arrumar();
	int Aperto() const { return aperto; } /* 0 tudo à vista, 1 formatos no menu, 2 telas nos menus */

protected:
	void resizeEvent(QResizeEvent *evento) override;
	void showEvent(QShowEvent *evento) override;

private:
	QPushButton *NovoMenu(const QString &nome);
	void EncherMenu(QPushButton *menu, const std::vector<QPushButton *> &botoes);

	std::vector<QPushButton *> formatos;
	std::vector<QPushButton *> telas[TotalDeGrupos];
	QPushButton *menuDosFormatos = nullptr;
	QPushButton *menus[TotalDeGrupos] = {};
	QWidget *aviso = nullptr;
	QFrame *pergunta = nullptr;
	QLabel *textoDaPergunta = nullptr;
	QPushButton *botaoSim = nullptr;
	QPushButton *botaoNao = nullptr;
	QTimer *tempo = nullptr;
	std::function<void()> acao;
	int aperto = -1;
};
