/******************************************************************************
    BW Estúdio ao vivo: MULT REC (item M, desenho do dono em 28/12 08h44).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    O REC grava o que está no ar. O MULT REC é outro botão: grava, num arquivo
    para cada um, só os inputs que o operador marcou, e liga e desliga a qualquer
    momento, com ou sem o REC. Cada vez que liga nascem arquivos novos, numerados
    e com a hora; nunca escreve por cima.

    Input de imagem: MP4 à prova de queda (o "mp4_output" do OBS), no tamanho e nos
    quadros do programa, sem GC, overlay nem corte. Faixa 1: o som ORIGINAL do input
    (sem o volume e sem o mudo da mesa). Faixa 2, se marcada: o som do REC, que
    ajuda a sincronizar na edição.
    Input só de som (interface, microfone): WAV de 24 bits.

    Gravar não põe nada no ar, não toca vídeo parado e não mexe na saída principal.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QObject>
#include <QString>
#include <QWidget>

#include <map>
#include <memory>
#include <vector>

class QLabel;
class QPushButton;
class QTimer;
class QVBoxLayout;
class BWGravadorDeInput;

class BWMultRec : public QObject {
	Q_OBJECT

public:
	static BWMultRec *Instalar(QObject *dono);
	static BWMultRec *Motor();
	~BWMultRec();

	struct Input {
		OBSSource fonte;
		QString uuid, nome;
		bool soSom = false;
		bool marcado = false;
		bool gravando = false;
		qint64 ms = 0, bytes = 0;
	};
	std::vector<Input> Inputs() const;
	int Marcados() const;
	void Marcar(const QString &uuid, bool marcar); /* ligado, só mexe naquele */

	bool Ligado() const { return ligado; }
	bool Ligar(QString &erro);
	void Desligar();
	qint64 HaQuantoMs() const;
	int Gravando() const { return int(gravadores.size()); }

	QString Pasta() const;
	bool DefinirPasta(const QString &pasta, QString &erro);
	bool SegundaFaixa() const;
	void DefinirSegundaFaixa(bool sim);
	bool JuntoComOREC() const; /* de fábrica: não */
	void DefinirJuntoComOREC(bool sim);
	int Qualidade() const; /* 0 = alta, 1 = leve */
	void DefinirQualidade(int qual);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWMultRec(QObject *dono);
	static void Evento(enum obs_frontend_event evento, void *dados);
	static void GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *dados);
	bool Comecar(const Input &input, QString &erro);
	void Parar(const QString &uuid);
	void PararTudoEEsperar();
	void Vigiar();
	int ProximoNumero() const;

	std::vector<QString> marcados;
	std::map<QString, std::unique_ptr<BWGravadorDeInput>> gravadores;
	std::vector<std::unique_ptr<BWGravadorDeInput>> parando; /* fechando o arquivo */
	bool ligado = false;
	bool peloREC = false; /* ligado pelo "começar junto": para junto também */
	bool saindo = false;
	int numero = 0;
	qint64 desde = 0;
	QTimer *vigia = nullptr;
};

class BWMultRecTela : public QWidget {
	Q_OBJECT

public:
	explicit BWMultRecTela(QWidget *pai = nullptr);
	static void Abrir(QWidget *perto);

private:
	struct Linha {
		QString uuid;
		QWidget *quadro = nullptr;
		QPushButton *marca = nullptr;
		QLabel *nome = nullptr, *estado = nullptr;
	};
	void Acertar();

	std::vector<Linha> linhas;
	QVBoxLayout *coluna = nullptr;
	QLabel *vazio = nullptr, *pasta = nullptr, *recado = nullptr;
	QPushButton *ligar = nullptr, *faixa = nullptr, *junto = nullptr, *alta = nullptr, *leve = nullptr, *mudarPasta = nullptr;
	QTimer *relogio = nullptr;
};
