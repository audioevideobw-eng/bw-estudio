/******************************************************************************
    BW Estúdio ao vivo: a cor profissional do Ajustar imagem: luz, temperatura,
    rodas de cor, curvas, LUT .cube, nitidez, redução de ruído e vinheta; e os
    medidores (forma de onda e vetorscópio). Criado em 28/12/2026 pela BW
    Audiovisual. GPL v2 ou posterior, como o resto.

    Para não pesar: tudo o que é conta de cor (ponto a ponto) é feito uma vez
    pelo processador numa tabela de 33 x 33 x 33 cores; a placa de vídeo só
    consulta a tabela, uma leitura por ponto, esteja ligado um ajuste ou todos.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QImage>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

#include <array>
#include <vector>

class QTimer;

struct BWCorPro {
	/* luz e cor, -100 a 100; exposição em centésimos de ponto de luz (-300 a 300) */
	enum Numero {
		Exposicao = 0,
		Realces,
		Sombras,
		Brancos,
		Pretos,
		Temperatura,
		Matiz,
		Vibracao,
		LutForca, /* 0 a 100 */
		Nitidez,  /* 0 a 100 */
		Ruido,    /* 0 a 100 */
		Vinheta,  /* 0 a 100 */
		TotalDeNumeros
	};
	std::array<int, TotalDeNumeros> n = {0, 0, 0, 0, 0, 0, 0, 0, 100, 0, 0, 0};
	/* rodas: sombras, meios, realces; x e y de -100 a 100 (a cor), nível de -100 a 100 */
	struct Roda {
		int x = 0, y = 0, nivel = 0;
		bool operator==(const Roda &o) const { return x == o.x && y == o.y && nivel == o.nivel; }
	};
	std::array<Roda, 3> rodas;
	/* curvas: todas, vermelho, verde, azul; pontos de 0 a 1. Vazia = reta */
	std::array<QVector<QPointF>, 4> curvas;
	QString lut; /* arquivo .cube */
	int emVolta = -1; /* cor em volta da imagem encolhida (0xRRGGBB); -1 = transparente */

	bool operator==(const BWCorPro &o) const
	{
		return n == o.n && rodas == o.rodas && curvas == o.curvas && lut == o.lut && emVolta == o.emVolta;
	}
	bool operator!=(const BWCorPro &o) const { return !(*this == o); }
	/* nada a fazer: o filtro nem fica ligado */
	bool Neutro() const;
	OBSDataAutoRelease Dados() const;
	static BWCorPro DosDados(obs_data_t *dados);
};

namespace BWCor {
extern const char *const kTipoDoFiltro;
void Registrar();
/* a curva lisa que passa pelos pontos, sem barriga: valor para x de 0 a 1 */
double Curva(const QVector<QPointF> &pontos, double x);
/* a conta inteira numa cor (0 a 1), como sai na tela; sem nitidez, ruído e vinheta */
void Conta(const BWCorPro &cor, const double entra[3], double sai[3]);
/* copia o .cube para a pasta do programa e devolve o caminho novo; vazio se o arquivo não serve */
QString TrazerLut(const QString &arquivo, QString *erro);
/* temperatura e matiz que deixam esta cor (0xRRGGBB) cinza */
void Equilibrar(int rgb, int &temperatura, int &matiz);
struct Look {
	QString nome;
	BWCorPro cor;
	int brilho = 0, contraste = 0, saturacao = 0;
	bool meu = false;
};
std::vector<Look> Looks();
bool SalvarLook(const Look &look);
void ApagarLook(const QString &nome);
} // namespace BWCor

/* roda de cor: arrastar o ponto dá a cor; dois cliques volta ao meio */
class BWRodaDeCor : public QWidget {
	Q_OBJECT

public:
	BWRodaDeCor(const QString &nome, QWidget *pai);
	void Por(int x, int y); /* sem avisar */
	QSize sizeHint() const override { return QSize(118, 118); }

signals:
	void Mudou(int x, int y);

protected:
	void paintEvent(QPaintEvent *evento) override;
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseDoubleClickEvent(QMouseEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;

private:
	void Pegar(const QPointF &onde);
	int x = 0, y = 0;
	QImage fundo;
};

/* curva: tocar cria ponto, arrastar move, botão direito tira */
class BWCurva : public QWidget {
	Q_OBJECT

public:
	explicit BWCurva(QWidget *pai);
	void Por(const std::array<QVector<QPointF>, 4> &curvas); /* sem avisar */
	void Canal(int qual);
	QSize sizeHint() const override { return QSize(300, 220); }

signals:
	void Mudou(int canal, const QVector<QPointF> &pontos);

protected:
	void paintEvent(QPaintEvent *evento) override;
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;

private:
	QPointF ParaTela(const QPointF &p) const;
	QPointF DaTela(const QPointF &p) const;
	std::array<QVector<QPointF>, 4> curvas;
	int canal = 0;
	int preso = -1;
};

/* forma de onda e vetorscópio da imagem que a tela está mostrando */
class BWEscopos : public QWidget {
	Q_OBJECT

public:
	explicit BWEscopos(QWidget *pai);
	~BWEscopos();
	void Olhar(obs_source_t *fonte);
	QSize sizeHint() const override { return QSize(400, 130); }
	/* para a bancada */
	const QImage &Onda() const { return onda; }

protected:
	void paintEvent(QPaintEvent *evento) override;
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;

private:
	void Medir();
	OBSWeakSource fonte;
	QTimer *relogio = nullptr;
	gs_texrender_t *trabalho = nullptr;
	gs_stagesurf_t *leitura = nullptr;
	bool pedida = false;
	QImage onda, vetor;
};
