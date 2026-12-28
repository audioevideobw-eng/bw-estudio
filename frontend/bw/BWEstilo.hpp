/******************************************************************************
    BW Estúdio ao vivo: a aparência do nome, do logo e do cronômetro (lugar,
    cores, letra, borda, cantos), a pintura de cada um, os modelos e os
    controles que mexem nela. Criado em 28/12/2026 pela BW Audiovisual.
    GPL v2 ou posterior, como o resto.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;
class QVBoxLayout;

struct BWEstilo {
	enum Peca { Nome = 0, Logo, Crono, TotalDePecas };

	QRectF caixa{5, 78, 46, 15}; /* em % da tela */
	QString letra = "Segoe UI";
	bool negrito = true;
	int alinhar = 0; /* 0 esquerda, 1 centro, 2 direita */
	QString corTexto = "#FFFFFF", corTexto2 = "#FFFFFF";
	QString corFundo = "#10141C";
	double fundo = 100; /* quanto o fundo cobre: 0 = sem fundo */
	QString corFaixa = "#FFB547";
	double faixa = 0.8; /* largura da faixa da esquerda, em % da largura da tela */
	QString corBorda = "#FFFFFF";
	double borda = 0;  /* em pontos de uma tela de 1920 */
	double cantos = 0; /* 0 a 100 */
	bool sombra = false;
	double opacidade = 100; /* da peça inteira */
	QString corAlerta = "#FF4B4B";
	int alerta = 0; /* cronômetro: segundos finais em que o número muda de cor (0 = nunca) */

	bool operator==(const BWEstilo &o) const;
	bool operator!=(const BWEstilo &o) const { return !(*this == o); }
	OBSDataAutoRelease Dados() const;
	static BWEstilo DosDados(obs_data_t *dados, const BWEstilo &seFaltar);
	static BWEstilo DeFabrica(int peca);
};

struct BWModeloDeEstilo {
	QString nome;
	BWEstilo estilo;
	bool meu = false;
};

namespace BWEstilos {
/* a imagem pronta e o ponto da tela em que ela entra. um = nome ou relógio; dois = cargo; alerta = cor do fim */
QImage Pintar(int peca, const BWEstilo &estilo, const QSize &tela, const QString &um, const QString &dois, const QImage &logo, bool alerta,
	      QPoint &lugar);
std::vector<BWModeloDeEstilo> Modelos(int peca);
bool Salvar(int peca, const QString &nome, const BWEstilo &estilo);
void Apagar(int peca, const QString &nome);
/* estilo das telas de trabalho novas; %1 = nome do objeto da tela */
QString Folha(const char *tela);
/* botão de cor: mostra a cor e abre o seletor */
QPushButton *BotaoDeCor(const QString &nome, QWidget *pai, std::function<void(const QString &)> aoEscolher);
void Colorir(QPushButton *botao, const QString &cor);
} // namespace BWEstilos

/* a régua com nome, controle deslizante e número que também se digita */
class BWRegua : public QWidget {
	Q_OBJECT

public:
	BWRegua(const QString &nome, double de, double ate, double passo, const QString &sufixo, QWidget *pai);
	void Por(double valor); /* sem avisar */
	double Valor() const;

signals:
	void Mudou(double valor);

private:
	QSlider *regua = nullptr;
	QDoubleSpinBox *numero = nullptr;
	double passo = 1;
	bool acertando = false;
};

/* todos os controles de uma peça; mostra só os que servem para ela */
class BWEstiloPainel : public QWidget {
	Q_OBJECT

public:
	BWEstiloPainel(int peca, QWidget *pai);
	void Por(const BWEstilo &estilo); /* sem avisar */
	const BWEstilo &Estilo() const { return estilo; }

signals:
	void Mudou(const BWEstilo &estilo);
	void Recado(const QString &texto);

private:
	void Avisar();
	void RefazerModelos();
	void PorNoLugar(int qual);

	const int peca;
	BWEstilo estilo;
	bool acertando = false;
	QComboBox *modelos = nullptr;
	QPushButton *apagar = nullptr;
	QFontComboBox *letra = nullptr;
	QPushButton *negrito = nullptr, *sombra = nullptr;
	QPushButton *alinhar[3] = {};
	QPushButton *corTexto = nullptr, *corTexto2 = nullptr, *corFundo = nullptr, *corFaixa = nullptr, *corBorda = nullptr, *corAlerta = nullptr;
	BWRegua *fundo = nullptr, *faixa = nullptr, *borda = nullptr, *cantos = nullptr, *opacidade = nullptr, *alerta = nullptr;
	BWRegua *medidas[4] = {};
};
