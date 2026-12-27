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
#include <QSize>
#include <QString>
#include <QStringList>

#include <vector>

struct BWCamada {
	enum Tipo { Fonte = 0, Fundo, Logo, Placa, GC, Imagem };
	enum Mascara { Inteira = 0, Redonda = 1, Curva = 2 };
	/* o que preenche o fundo: 0 a 15 são os desenhos nossos */
	enum { FundoImagem = 100, FundoVideo = 101 };

	QString id;
	Tipo tipo = Fonte;
	QString papel;
	QString fonte;     /* nome da fonte da mesa que faz o papel agora */
	QString fonteUuid; /* a mesma fonte, para seguir quando trocam o nome */
	double x = 0, y = 0, l = 100, a = 100;
	Mascara mascara = Inteira;
	int borda = 0; /* 0 sem, 1 fina, 2 grossa */
	QString corDaBorda = "#FFFFFF";
	bool sombra = false;
	bool oculta = false;
	bool travada = false;
	bool som = true; /* o som desta janela entra quando a cena usa "Som desta cena" */
	double focoX = 0.5, focoY = 0.5, zoom = 1.0;
	int fundo = 0;
	QString cor1 = "#2A2252", cor2 = "#6A48C8";
	QString arquivo;
	QString texto1, texto2;

	bool TemImagemViva() const { return tipo == Fonte || (tipo == Fundo && fundo == FundoVideo); }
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
