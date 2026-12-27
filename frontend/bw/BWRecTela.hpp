/******************************************************************************
    BW Estúdio ao vivo: tela REC (B4). Criado em 27/12/2026 pela BW Audiovisual.
    GPL v2 ou posterior, como o resto. Desenho: docs/estudio-bw/desenho/Rec.dc.html

    Quatro receitas prontas em cima e os detalhes embaixo. Cada toque já vale para a
    próxima gravação. O que não combina fica apagado e, tocado, diz por quê.
******************************************************************************/
#pragma once

#include "BWRec.hpp"

#include <QWidget>

#include <functional>
#include <vector>

class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

class BWRecTela : public QWidget {
	Q_OBJECT

public:
	explicit BWRecTela(QWidget *parent = nullptr);

	void Abrir();
	void Fechar();
	QSize minimumSizeHint() const override { return QSize(1000, 540); }

signals:
	void Voltar();
	void Gravar();

private:
	struct Opcao {
		QPushButton *botao = nullptr;
		std::function<void(BWReceita &)> por;
		std::function<bool(const BWReceita &)> esta;
		QString nome;
		bool conserta = false; /* o Arquivo e o Vídeo mandam: o resto se ajeita a eles */
	};

	void Linha(QGridLayout *tabela, const char *nome, std::vector<Opcao> opcoes);
	void Tocar(const Opcao &opcao);
	static QString Consertar(BWReceita &r);
	void Usar(const BWReceita &r, const QString &dito);
	void Acertar();   /* botões conforme a receita */
	void Relogio();   /* disco, tempo e gravação */
	void Guardadas(); /* os jeitos salvos */
	void EscolherPasta(bool copia);
	void Dizer(const QString &texto);

	BWReceita receita;
	QPushButton *gravar = nullptr;
	QPushButton *prontas[4] = {};
	std::vector<Opcao> todas;
	QWidget *linhaDaTaxa = nullptr;
	QLabel *nomeDaTaxa = nullptr;
	QGridLayout *tabelaDosDetalhes = nullptr;
	int linhaDaTaxaNaTabela = 0;
	int linhas = 0;

	QLineEdit *nome = nullptr;
	QLabel *pasta = nullptr, *copia = nullptr;
	QPushButton *mudarPasta = nullptr, *mudarCopia = nullptr, *semCopia = nullptr;
	QLabel *cabeTitulo = nullptr, *cabe = nullptr, *gasto = nullptr, *nota = nullptr;
	QWidget *caixaDosJeitos = nullptr;
	QHBoxLayout *jeitos = nullptr;
	QLineEdit *nomeDoJeito = nullptr;
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	bool ocupado = false;
};
