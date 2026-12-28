/******************************************************************************
    BW Estúdio ao vivo: PIP (uma fonte pequena por cima do que está no ar).
    Criado em 26/12/2026; refeito em 28/12/2026 (lugar e tamanho livres, corte,
    borda, cantos, sombra, modelos e Aplicar) pela BW Audiovisual. GPL v2 ou
    posterior, como o resto.

    A imagem é a mesma "janela" do Montar cena, numa cena particular. O PIP
    leva só a imagem: o som da fonte não entra no ar por causa dele.
******************************************************************************/
#pragma once

#include "BWCenaDoc.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QObject>
#include <QRectF>
#include <QString>
#include <QWidget>

#include <functional>

class BWArraste;
class BWRegua;
class QComboBox;
class QLabel;
class QPushButton;
class QTimer;

class BWPip : public QObject {
	Q_OBJECT

public:
	static BWPip *Instalar(QObject *dono);
	static BWPip *Motor();

	/* o que o operador está mexendo (fora do ar, vale na hora) */
	const BWCamada &Janela() const { return rascunho; }
	void DefinirJanela(const BWCamada &nova);
	bool Pendente() const;
	void Aplicar();
	void Descartar();

	QString Fonte() const { return rascunho.fonte; }
	/* a fonte que está no ar pequena (ou a que vai, se o PIP está fora) */
	QString FonteNoAr() const { return noArAgora.fonte; }
	void DefinirFonte(const QString &nome);
	bool FonteExiste() const;
	/* a fonte pequena é a mesma que está no ar em tela cheia */
	bool MesmaDoAr() const;

	bool NoAr() const;
	/* devolve false se não deu (sem fonte escolhida ou a fonte não existe mais) */
	bool PorNoAr(bool sim);
	OBSSource ComoVaiFicar();

	/* altura da caixa, em % da tela, para a parte da imagem que sobrou do corte não esticar nem cortar mais */
	static double AlturaPara(const BWCamada &c, double largura);

signals:
	void Mudou();

private:
	explicit BWPip(QObject *dono);
	~BWPip();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	void LerAntigo();
	void Montar();
	void Pintar(bool aDoAr);
	void Desmontar();

	OBSScene viva, ensaio;
	BWCamada noArAgora, rascunho;
	bool eventoAntigo = false;
};

class BWPipPainel : public QWidget {
	Q_OBJECT

public:
	explicit BWPipPainel(QWidget *parent = nullptr);

	void Abrir();
	void Fechar();
	std::function<void()> aoVoltar;
	QSize minimumSizeHint() const override { return QSize(900, 520); }

private:
	void Atualizar();
	void Mudar(const std::function<void(BWCamada &)> &como);
	void RefazerModelos();
	void Dizer(const QString &texto);

	enum Regua { Largura = 0, Esquerda, Alto, CorteE, CorteC, CorteD, CorteB, Aproximar, Borda, Cantos, Opacidade, TotalDeReguas };
	BWArraste *tela = nullptr;
	QLabel *recado = nullptr;
	QComboBox *fontes = nullptr;
	QComboBox *modelos = nullptr;
	QPushButton *apagar = nullptr;
	BWRegua *reguas[TotalDeReguas] = {};
	QPushButton *redondo = nullptr, *sombra = nullptr, *espelhar = nullptr, *corDaBorda = nullptr;
	QPushButton *aplicar = nullptr, *descartar = nullptr, *noAr = nullptr;
	QTimer *relogio = nullptr;
	bool aberta = false;
	bool acertando = false;
};
