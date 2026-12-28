/******************************************************************************
    BW Estúdio ao vivo: a pintura (uma imagem feita por nós, num lugar da tela)
    e a porta (por onde uma camada entra e sai do ar, com corte, fusão ou
    deslizando). Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior,
    como o resto. Nada no núcleo do programa.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QRectF>
#include <QString>

class QTimer;

/* fonte particular do tamanho da tela do evento, transparente, com uma imagem num ponto dela */
namespace BWPintura {
OBSSource Criar(const char *nome);
/* troca a imagem inteira de uma vez: nunca aparece metade nova e metade velha */
void Por(obs_source_t *pintura, const QImage &imagem, const QPoint &lugar);
/* a pintura passa a ter o tamanho da imagem, e não o da tela do evento */
void PorInteira(obs_source_t *pintura, const QImage &imagem);
} // namespace BWPintura

struct BWEntrada {
	enum Tipo { Corte = 0, Fusao, Deslizar, TotalDeTipos };
	enum Lado { Baixo = 0, Cima, Esquerda, Direita, TotalDeLados };
	int tipo = Fusao;
	int lado = Baixo;
	int ms = 300;
	bool operator==(const BWEntrada &o) const { return tipo == o.tipo && lado == o.lado && ms == o.ms; }
	void Escrever(obs_data_t *dados, const char *chave) const;
	void Ler(obs_data_t *dados, const char *chave);
};

class BWPorta : public QObject {
	Q_OBJECT

public:
	/* sem saída: a mesma entrada e a mesma saída, só para ver numa telinha (Configurar overlay, PREVIEW) */
	static constexpr uint32_t kSemSaida = UINT32_MAX;
	BWPorta(uint32_t canal, QObject *dono);
	OBSSource Imagem() const { return caixa; }
	~BWPorta();

	/* pedido para estar no ar (vale já no toque, mesmo com a entrada ainda andando) */
	bool NoAr() const { return noAr; }
	/* ainda tem alguma coisa dela na imagem (saindo) */
	bool NaTela() const { return caixa != nullptr; }
	/* onde: o pedaço da tela que ela ocupa, em %, para o deslizar começar logo fora da beirada */
	bool Por(obs_source_t *fonte, const BWEntrada &como, const QRectF &onde = QRectF(0, 0, 100, 100));
	void Tirar(const BWEntrada &como);
	/* sem animação: o evento está fechando */
	void Soltar();

signals:
	void Saiu();

private:
	void Passo();
	void Pintar();

	const uint32_t canal;
	OBSSource caixa; /* cena particular com a fonte dentro */
	obs_sceneitem_t *item = nullptr;
	OBSSource fusao;
	BWEntrada andando;
	QRectF lugar;
	double fora = 0.0; /* 0 = no lugar, 1 = todo fora */
	bool noAr = false;
	QTimer *tempo = nullptr;
	QElapsedTimer relogio;
};
