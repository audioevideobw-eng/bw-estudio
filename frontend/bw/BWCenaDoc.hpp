/******************************************************************************
    BW Estúdio ao vivo: Montar cena (3.13b), o documento da cena.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Uma cena montada é uma lista de camadas, de trás para a frente. As medidas
    são em % da tela: a mesma cena serve em 1080p e em 720p. Cada camada guarda
    o PAPEL dela ("Libras", "Câmera principal") e, só dentro deste evento, qual
    fonte da mesa está fazendo esse papel.
    Este arquivo não conhece janela nem vídeo: só lê, escreve e pinta.
******************************************************************************/
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

#include <vector>

struct BWCamada {
	enum Tipo { Fonte = 0, Fundo, Logo, Placa, GC, Imagem, Forma };
	enum Mascara { Inteira = 0, Redonda = 1, Curva = 2, PorDesenho = 3 };
	/* os desenhos: servem de máscara numa janela e de camada própria (tipo Forma) */
	enum Desenho {
		Retangulo = 0,
		Elipse,
		Triangulo,
		Losango,
		Pentagono,
		Hexagono,
		Octogono,
		Estrela,
		Faixa,
		Porta,
		Seta,
		Coracao,
		TotalDeDesenhos
	};
	/* como a camada Forma é pintada. Vazada: a caixa inteira pintada, com o desenho furado no meio. */
	enum Estilo { Cheia = 0, Contorno = 1, Vazada = 2 };
	/* o que preenche o fundo: 0 a 15 são os desenhos nossos */
	enum { FundoImagem = 100, FundoVideo = 101 };

	QString id;
	Tipo tipo = Fonte;
	QString papel;
	QString fonte;     /* nome da fonte da mesa que faz o papel agora */
	QString fonteUuid; /* a mesma fonte, para seguir quando trocam o nome */
	double x = 0, y = 0, l = 100, a = 100;
	Mascara mascara = Inteira;
	double espessura = 0; /* da borda, em pontos de uma tela de 1920 */
	double cantos = -1;   /* 0 a 100: 100 é o mais redondo que cabe; -1: a curva de sempre */
	int desenho = Elipse;
	int estilo = Contorno;
	double furo = 80;       /* tamanho do furo da Vazada, em % da caixa */
	double opacidade = 100; /* 0 a 100 */
	double suave = 0;       /* 0 a 100: a beirada some aos poucos */
	bool espelhar = false;
	QString corDaBorda = "#FFFFFF";
	bool sombra = false;
	double forcaDaSombra = 65; /* 0 a 100 */
	bool oculta = false;
	bool travada = false;
	bool som = true; /* o som desta janela entra quando a cena usa "Som desta cena" */
	double focoX = 0.5, focoY = 0.5, zoom = 1.0;
	double corte[4] = {0, 0, 0, 0}; /* tirado da imagem antes de tudo, em %: esquerda, cima, direita, baixo */
	int fundo = 0;
	QString cor1 = "#2A2252", cor2 = "#6A48C8";
	QString arquivo;
	QString texto1, texto2;

	bool TemImagemViva() const { return tipo == Fonte || (tipo == Fundo && fundo == FundoVideo); }
	/* quem tem máscara, borda e sombra feitas na placa de vídeo */
	bool TemContorno() const { return tipo == Fonte || (tipo == Forma && estilo == Cheia); }
	QString Nome() const;
};

struct BWCenaDoc {
	enum Som { SomPrincipal = 0, SomDaCena = 1 };

	QString nome;
	int som = SomDaCena;
	std::vector<BWCamada> camadas; /* a primeira é a de trás */

	/* paraLevar: arquivo que sai deste PC. Vai a imagem, não vai nome de aparelho nem caminho de pasta. */
	QJsonObject Json(bool paraLevar = false, QStringList *ficouDeFora = nullptr) const;
	/* pastaDasImagens: onde gravar as imagens que vieram dentro do arquivo (vazio = não gravar) */
	static bool Ler(const QJsonObject &json, BWCenaDoc &saida, const QString &pastaDasImagens = QString());
	QByteArray Texto() const;
	static bool DoTexto(const QByteArray &texto, BWCenaDoc &saida);

	int Achar(const QString &id) const;
	static QString NovoId();
};

struct BWModeloDeCena {
	QString nome;
	BWCenaDoc cena;
};

struct BWCorDeFundo {
	const char *nome;
	const char *cor1;
	const char *cor2;
};

namespace BWCenaPintura {
const std::vector<BWModeloDeCena> &Modelos();
const std::vector<BWCorDeFundo> &Cores();
QStringList Fundos();
QStringList Desenhos();

/* o contorno de um desenho dentro da caixa, já com os cantos arredondados (0 a 100) */
QPainterPath Caminho(int desenho, const QRectF &caixa, double cantos);
/* o contorno que a janela ou a forma tem de verdade, do tamanho dado (vazio = a caixa inteira) */
QPainterPath CaminhoDa(const BWCamada &camada, const QSizeF &tamanho);
/* o ponto (0 a 1, dentro da caixa) cai numa parte pintada? Pelo furo de uma forma se pega o que está atrás. */
bool Cobre(const BWCamada &camada, const QPointF &ponto, const QSizeF &tamanho);

/* pinta um fundo pela fórmula, no tamanho pedido */
QImage Fundo(int qual, const QColor &a, const QColor &b, const QSize &tamanho);
/* pinta uma camada que não é vídeo (fundo, logo, placa, GC, imagem).
 * Sem texto ou sem arquivo ela sai transparente; na montagem (rascunho) mostra um exemplo no lugar. */
QImage Arte(const BWCamada &camada, const QSize &tamanho, bool rascunho);
/* janela sem fonte: só aparece na montagem, nunca na mesa */
QImage Vazia(const BWCamada &camada, const QSize &tamanho);
/* etiqueta com o nome da janela (só na montagem) */
QImage Etiqueta(const QString &texto, double escala);
QColor CorDoPapel(const BWCamada &camada);
/* desenho pequeno do modelo: caixas coloridas */
QImage Miniatura(const BWCenaDoc &cena, const QSize &tamanho);
} // namespace BWCenaPintura
