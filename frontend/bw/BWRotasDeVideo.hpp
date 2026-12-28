/******************************************************************************
    BW Estúdio ao vivo: ROTAS DE VÍDEO (item K, pedido do dono em 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    No desenho das Rotas de áudio: uma linha por imagem (PROGRAMA, PROGRAMA
    sem GC, PRÉVIA, TELA PRETA e cada fonte da mesa) e uma coluna por saída.
    Duas partes: SAÍDAS DE VÍDEO (HDMI, placa, dock: uma coluna por tela que o
    Windows mostra) e EXTERNO (transmissão e câmera virtual, que nesta versão
    mostram sempre o PROGRAMA). Cada saída mostra UMA imagem: marcar outra
    linha troca. Escolher não liga a tela: liga-se no alto da coluna.
    Só usa o motor que já existe (BWTelas::Escolher e Ligar).

    Para a mesa: `new BWRotasDeVideo(dono)` é um QWidget comum.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QString>
#include <QWidget>

#include <vector>

class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;

class BWRotasDeVideo : public QWidget {
	Q_OBJECT

public:
	explicit BWRotasDeVideo(QWidget *parent = nullptr);

signals:
	void Aviso(const QString &texto);

private:
	struct Linha {
		int tipo = 0;        /* BWImagemDeSaida::Tipo */
		OBSWeakSource fonte; /* só no tipo Fonte */
		QString nome;
	};
	struct Celula {
		QPushButton *botao = nullptr;
		int linha = 0;
		QString chave;
	};
	struct Coluna {
		QString chave;
		QPushButton *ligar = nullptr;
		QLabel *onde = nullptr;
	};

	QString Assinatura() const;
	void Refazer();
	void Acertar();
	void Dizer(const QString &texto);

	QWidget *miolo = nullptr;
	QGridLayout *grade = nullptr;
	QLabel *dito = nullptr;
	QTimer *relogio = nullptr;
	std::vector<Linha> linhas;
	std::vector<Coluna> colunas;
	std::vector<Celula> celulas;
	QPushButton *estadoExterno[2] = {};
	QString assinatura;
};
