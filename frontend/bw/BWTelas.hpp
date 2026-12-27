/******************************************************************************
    BW Estúdio ao vivo: saídas de vídeo (3.17). Criado em 27/12/2026 pela BW
    Audiovisual. GPL v2 ou posterior, como o resto.

    Cada tela ligada no computador (HDMI, USB-C, dock) mostra o que o operador
    escolher: Master, Master sem GC, Prévia, tela preta ou uma fonte ou cena fixa.
    A tela é reconhecida pelo aparelho e pelo conector, não pela ordem do Windows.
    A tela do operador nunca recebe saída: nem ao ligar, nem se um cabo soltar.
******************************************************************************/
#pragma once

#include <widgets/OBSQTDisplay.hpp>

#include <obs-frontend-api.h>

#include <QPointer>
#include <QRect>
#include <QScreen>
#include <QString>

#include <mutex>
#include <vector>

/* desenha uma saída: o quadro da tela Saídas de vídeo e a janela cheia são a mesma coisa */
class BWImagemDeSaida : public OBSQTDisplay {
	Q_OBJECT

public:
	enum Tipo { Master = 0, MasterSemGC = 1, Previa = 2, Preta = 3, Fonte = 4 };
	enum Modo { Inteira = 0, Preencher = 1, Janela = 2 };

	explicit BWImagemDeSaida(QWidget *parent = nullptr, Qt::WindowFlags bandeiras = Qt::WindowFlags());
	~BWImagemDeSaida();

	void Definir(int tipo, obs_source_t *fonte, int modo, bool ligada);
	uint32_t Desenhos() const { return desenhos.load(); }
	static void DefinirPrevia(obs_source_t *cena);

private:
	static void Desenhar(void *dados, uint32_t cx, uint32_t cy);

	std::mutex trava;
	int tipo = Master;
	int modo = Inteira;
	bool ligada = false;
	OBSWeakSource fonte;
	std::atomic<uint32_t> desenhos{0};
};

/* a janela que cobre a tela de saída (ou solta, no modo Janela) */
class BWTelaCheia : public BWImagemDeSaida {
	Q_OBJECT

public:
	BWTelaCheia(QScreen *tela, const QRect &area, const QString &nome, bool solta);

signals:
	void Fechada();     /* o X da janela solta */
	void ForaDoLugar(); /* o Windows levou a janela para outra tela */

protected:
	void closeEvent(QCloseEvent *evento) override;
	void moveEvent(QMoveEvent *evento) override;

private:
	QPointer<QScreen> minha;
	const bool solta;
};

class BWTelas : public QObject {
	Q_OBJECT

public:
	struct Saida {
		QString chave; /* aparelho e conector */
		QString nome;  /* o que o operador deu, ou "Tela 2" */
		QString onde;  /* "HDMI, 1920 x 1080" */
		bool nomeada = false;
		int numero = 0;
		QPointer<QScreen> tela; /* vazio = cabo solto */
		QRect area;             /* onde a janela cheia abre: a tela inteira */
		bool operador = false;
		bool ligada = false;
		bool esperando = false; /* o cabo voltou e o ajuste é esperar o toque */
		int tipo = BWImagemDeSaida::Master;
		QString uuid, nomeDaFonte;
		int modo = BWImagemDeSaida::Inteira;
		bool voltaSozinha = true;
		QPointer<BWTelaCheia> janela;
	};

	static BWTelas *Instalar(QObject *dono);
	static BWTelas *Motor();
	~BWTelas();

	const std::vector<Saida> &Saidas() const { return saidas; }
	int Indice(const QString &chave) const;
	OBSSource FonteDa(const Saida &s) const;
	QString Mostra(const Saida &s) const;

	bool Ligar(const QString &chave, bool ligar, QString &erro);
	void Escolher(const QString &chave, int tipo, obs_source_t *fonte = nullptr);
	void DefinirModo(const QString &chave, int modo);
	void DefinirVolta(const QString &chave, bool sozinha);
	void Renomear(const QString &chave, const QString &nome);
	void TudoNoMaster();
	void MostrarNumeros();

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWTelas(QObject *dono);

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool guardando, void *eu);
	void Conferir(); /* vê as telas do computador e acerta as janelas */
	void Marcar(int ms);
	void AcertarJanela(Saida &s);
	void FecharJanela(Saida &s);
	void FecharTudo();
	void PegarPrevia();
	QScreen *DoOperador() const;

	std::vector<Saida> saidas;
	class QTimer *relogio = nullptr;
	bool pronto = false;
	bool saindo = false;
	bool trocandoDeEvento = false;
};
