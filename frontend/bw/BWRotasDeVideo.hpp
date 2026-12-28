/******************************************************************************
    BW Estúdio ao vivo: ROTAS DE VÍDEO (item K, pedido do dono em 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    No desenho das Rotas de áudio: uma linha por imagem (PROGRAMA, PROGRAMA
    sem GC, PRÉVIA, TELA PRETA e cada fonte da mesa) e uma coluna por saída.
    Duas partes: SAÍDAS DE VÍDEO (HDMI, placa, dock: uma coluna por tela que o
    Windows mostra) e EXTERNO (a transmissão mostra sempre o PROGRAMA; a câmera
    virtual tem imagem própria desde o item L: PROGRAMA, PRÉVIA ou uma fonte). Cada saída mostra UMA imagem: marcar outra
    linha troca. Escolher não liga a tela: liga-se no alto da coluna.
    Só usa o motor que já existe (BWTelas::Escolher e Ligar).

    Para a mesa: `new BWRotasDeVideo(dono)` é um QWidget comum.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <obs-frontend-api.h>

#include <QObject>
#include <QString>
#include <QWidget>

#include <string>
#include <vector>

class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;

/* EXTERNO com imagem própria (item L, decisão do dono em 28/12): a câmera virtual mostra o PROGRAMA, a PRÉVIA ou uma
 * fonte da mesa, sem ter de ser a imagem do HDMI. Só comanda o que o motor já traz (vcamConfig do OBS): não registra
 * nem instala a câmera no Windows. A escolha fica guardada no evento (modules/bw_camera_virtual). */
class BWCameraVirtual : public QObject {
	Q_OBJECT

public:
	static BWCameraVirtual *Instalar(QObject *dono);
	static BWCameraVirtual *Motor();

	bool Existe() const;  /* a câmera está registrada neste Windows (o motor trouxe a saída) */
	bool Ligada() const;
	bool LigarNestePC(QString &erro); /* registra a câmera no Windows; o operador confirma na pergunta do próprio Windows */
	bool Trocando() const { return reiniciando; }
	int Tipo() const { return tipo; } /* BWImagemDeSaida::Master, Previa ou Fonte */
	OBSSource Fonte() const;
	bool Escolher(int tipo, obs_source_t *fonte, QString &erro);
	bool Ligar(bool ligar, QString &erro);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWCameraVirtual(QObject *dono);
	static void Evento(enum obs_frontend_event evento, void *dados);
	static void GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *dados);
	void Aplicar();
	void Vigiar();
	void VoltarAoPrograma(const QString &porque);

	int tipo = 0;
	OBSWeakSource fonte;
	std::string nomeDaFonte;
	std::string uuidDaFonte;
	int tipoNoMotor = 0; /* o que o motor recebeu por último */
	std::string fonteNoMotor;
	bool motorSabe = false;
	bool pronto = false;
	bool saindo = false;
	bool reiniciando = false;
	bool trocaPendente = false;
	uint64_t pedidoDeReinicio = 0;
	QTimer *vigia = nullptr;
};

class BWRotasDeVideo : public QWidget {
	Q_OBJECT

public:
	explicit BWRotasDeVideo(QWidget *parent = nullptr);

signals:
	void Aviso(const QString &texto);
	void PedirSaidas(); /* botão SAÍDAS no alto: a mesa abre a tela Saídas */
	void PedirRec();    /* botão REC no alto: a mesa abre a tela do REC */

private:
	struct Linha {
		int tipo = 0;        /* BWImagemDeSaida::Tipo */
		OBSWeakSource fonte; /* só no tipo Fonte */
		QString nome;
	};
	struct Celula {
		QPushButton *botao = nullptr;
		int linha = 0;
		QString chave;
	};
	struct Coluna {
		QString chave;
		QPushButton *ligar = nullptr;
		QLabel *onde = nullptr;
	};

	QString Assinatura() const;
	void Refazer();
	void Acertar();
	void Dizer(const QString &texto);

	QWidget *miolo = nullptr;
	QGridLayout *grade = nullptr;
	QLabel *dito = nullptr;
	QTimer *relogio = nullptr;
	std::vector<Linha> linhas;
	std::vector<Coluna> colunas;
	std::vector<Celula> celulas;
	QPushButton *estadoExterno[2] = {};
	QLabel *mostraDaCamera = nullptr;
	std::vector<Celula> celulasDaCamera;
	QString assinatura;
};
