/******************************************************************************
    BW Estúdio ao vivo: tela Saídas de vídeo (3.17). Criado em 27/12/2026 pela BW
    Audiovisual. GPL v2 ou posterior. Desenho: docs/estudio-bw/desenho/SaidasVideo.dc.html
******************************************************************************/
#pragma once

#include "BWTelas.hpp"

#include <QWidget>

#include <vector>

class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QTimer;

class BWCartaoDeTela : public QWidget {
	Q_OBJECT

public:
	BWCartaoDeTela(const QString &chave, QWidget *parent);
	void Acertar(const BWTelas::Saida &s, bool escolhida);
	const QString chave;

signals:
	void Tocado(const QString &chave);
	void Ligar(const QString &chave, bool ligar);

protected:
	void mousePressEvent(QMouseEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;

private:
	QLabel *nome = nullptr, *onde = nullptr, *mostra = nullptr;
	QPushButton *liga = nullptr;
	BWImagemDeSaida *imagem = nullptr;
};

class BWTelasTela : public QWidget {
	Q_OBJECT

public:
	explicit BWTelasTela(QWidget *parent = nullptr);

	void Abrir();
	void Fechar();
	QSize minimumSizeHint() const override { return QSize(1000, 540); }

signals:
	void Voltar();

private:
	void Refazer();  /* as telas do computador mudaram */
	void Acertar();  /* o que cada uma mostra mudou */
	void ListarFontes();
	void Dizer(const QString &texto);
	const BWTelas::Saida *Escolhida() const;

	QGridLayout *grade = nullptr;
	QScrollArea *rolagem = nullptr;
	QWidget *miolo = nullptr;
	QLabel *vazia = nullptr;
	std::vector<BWCartaoDeTela *> cartoes;
	QString retrato, retratoDasFontes;

	QWidget *lado = nullptr;
	QLabel *titulo = nullptr;
	QLineEdit *nome = nullptr;
	QPushButton *gerais[4] = {};
	QWidget *caixaDasFontes = nullptr;
	QGridLayout *gradeDasFontes = nullptr;
	std::vector<QPushButton *> fontes;
	QPushButton *modos[3] = {};
	QPushButton *voltas[2] = {};
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	QString escolhida;
};
