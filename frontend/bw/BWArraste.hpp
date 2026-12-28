/******************************************************************************
    BW Estúdio ao vivo: a tela de arrastar. Mostra como vai ficar e deixa pegar
    cada peça com o rato: mover, puxar pelas pontas e pelos lados, com ímã no
    centro, nas margens e nas outras peças (Alt solta o ímã). Serve para o GC, o
    logo, o cronômetro, o PIP, o overlay e o Ajustar imagem.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QRectF>
#include <QString>
#include <QWidget>

#include <atomic>
#include <mutex>
#include <vector>

class OBSQTDisplay;
class QMouseEvent;
class QTimer;

class BWArraste : public QWidget {
	Q_OBJECT

public:
	struct Peca {
		QString nome;
		QRectF caixa;          /* em % da tela do evento */
		bool proporcao = true; /* pela ponta, guarda a proporção */
		bool sempre = false;   /* guarda também pelos lados (logo) */
		bool pega = true;      /* falsa: aparece, mas não se mexe */
	};

	explicit BWArraste(QWidget *pai = nullptr);
	~BWArraste();

	/* o que é desenhado, de trás para a frente; cada fonte fica à mostra enquanto esta tela estiver à vista */
	void DefinirImagens(const std::vector<OBSSource> &imagens);
	void DefinirPecas(const std::vector<Peca> &pecas, int escolhida);
	int Escolhida() const { return escolhida; }
	bool Arrastando() const { return alca != Nada; }
	/* só para olhar, sem alças */
	void SoOlhar(bool sim);
	/* conta-gotas: o próximo toque devolve o ponto (Tocou) e não arrasta */
	void PedirPonto(bool sim);
	QSize sizeHint() const override { return QSize(640, 360); }
	/* para conferir de fora que está mesmo desenhando */
	uint32_t Desenhos() const { return desenhos.load(); }
	bool TemTela() const;
	void RefazerTela();

signals:
	void Escolheu(int qual);
	void Mexeu(int qual, const QRectF &caixa);
	void Parou(int qual);
	void Tocou(double x, double y); /* 0 a 1 */

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;

private:
	enum Alca { Nada = 0, Mover = 1, Esq = 2, Dir = 4, Cima = 8, Baixo = 16 };
	static void Desenhar(void *dados, uint32_t cx, uint32_t cy);
	void AMostra(bool sim);
	void Conferir();
	QPointF Ponto(const QMouseEvent *evento) const;
	int AlcaEm(const QPointF &onde) const;
	int PecaEm(const QPointF &onde) const;
	void Cursor(const QPointF &onde);
	void Arrastar(const QPointF &onde, bool semIma);
	void Marcar(double gx = -1, double gy = -1);

	OBSQTDisplay *tela = nullptr;
	QTimer *conferencia = nullptr;
	std::vector<Peca> pecas;
	int escolhida = -1;
	int alca = Nada;
	bool soOlhar = false;
	bool pedePonto = false;
	QPointF pegou;
	QRectF comoEra;

	std::mutex trava;
	std::vector<OBSSource> imagens;
	std::vector<OBSSource> mostradas;
	bool aVista = false;
	QRectF marca;
	bool temMarca = false, marcaPresa = false;
	double guiaX = -1, guiaY = -1;
	std::atomic<uint32_t> desenhos{0};
	uint32_t vistos = 0;
	int refeitas = 0;
};
