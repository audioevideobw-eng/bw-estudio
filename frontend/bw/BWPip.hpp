/******************************************************************************
    BW Estúdio ao vivo: PIP, a imagem pequena por cima do programa (etapa 3).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Uma fonte da mesa aparece pequena num canto, por cima do que está no ar.
    Liga e desliga por um botão, sem mexer nas cenas do evento: o PIP mora numa
    camada à parte do programa (um canal de saída acima do da mesa). Só leva a
    IMAGEM da fonte pequena; o som dela não entra por causa do PIP.
    Nada no núcleo: a camada usa o que o programa já tem.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QDialog>
#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>

class QComboBox;
class QLabel;
class QPushButton;
class OBSQTDisplay;

class BWPip : public QObject {
	Q_OBJECT

public:
	enum Canto { EmCimaEsquerda = 0, EmCimaDireita = 1, EmbaixoEsquerda = 2, EmbaixoDireita = 3 };

	static BWPip *Instalar(QObject *dono);
	static BWPip *Motor();

	QString Fonte() const { return fonte; }
	void DefinirFonte(const QString &nome);
	Canto OndeFica() const { return canto; }
	void DefinirCanto(Canto novo);
	/* tamanho em % da largura da tela: 25, 33 ou 40 */
	int Tamanho() const { return tamanho; }
	void DefinirTamanho(int porCento);

	bool NoAr() const { return noAr; }
	/* devolve false se não deu (sem fonte escolhida ou a fonte não existe mais) */
	bool PorNoAr(bool sim);
	bool FonteExiste() const;
	/* a fonte pequena é a mesma que está no ar em tela cheia */
	bool MesmaDoAr() const;
	/* a janela do PIP está aberta: a camada fica montada para a telinha mostrar como vai ficar */
	void Previa(bool sim);
	/* desenha, na telinha da janela, o programa com o PIP por cima (roda na linha de vídeo) */
	static void DesenharPrevia(void *dados, uint32_t cx, uint32_t cy);

	static QString NomeDoCanto(Canto qual);

signals:
	void Mudou();

private:
	explicit BWPip(QObject *dono);
	~BWPip();

	static void Evento(enum obs_frontend_event evento, void *dados);
	void Ler();
	void Marcar();
	void Montar();
	void Arrumar();
	void Apontar();
	void Desmontar();

	OBSSource cena;    /* cena particular da camada */
	OBSSource espelho; /* fonte particular que só desenha a imagem da fonte escolhida */
	obs_sceneitem_t *item = nullptr;
	OBSSource mostrando; /* fonte mantida "à mostra" enquanto só a telinha da janela a desenha */
	OBSSource ativa;     /* fonte mantida ATIVA enquanto o PIP está no ar (vídeo toca, câmera abre) */
	std::mutex travaDaCena; /* a telinha lê 'cena' na linha de vídeo */
	std::atomic<bool> noArVisto{false};
	bool previa = false;

	QString fonte;
	Canto canto = EmbaixoDireita;
	int tamanho = 25;
	bool noAr = false;
};

class BWPipPainel : public QDialog {
	Q_OBJECT

public:
	explicit BWPipPainel(QWidget *parent = nullptr);

	~BWPipPainel();

protected:
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;

private:
	void Atualizar();

	OBSQTDisplay *tela = nullptr;
	QLabel *estado = nullptr;
	QComboBox *fontes = nullptr;
	QPushButton *cantos[4] = {};
	QPushButton *tamanhos[3] = {};
	QPushButton *noAr = nullptr;
	bool montando = false;
};
