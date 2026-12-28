/******************************************************************************
    BW Estúdio ao vivo: a tela Configurar overlay e os controles de entrada,
    saída e tempo no ar (usados também no GC e no Cronômetro).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#pragma once

#include "BWPorta.hpp"

#include <QWidget>

#include <functional>

class BWArraste;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTimer;

class BWEntradaPainel : public QWidget {
	Q_OBJECT

public:
	explicit BWEntradaPainel(QWidget *pai);
	void Por(const BWEntrada &entra, const BWEntrada &sai, int segundos); /* sem avisar */

signals:
	void Mudou(const BWEntrada &entra, const BWEntrada &sai, int segundos);

private:
	struct Linha {
		QComboBox *tipo = nullptr, *lado = nullptr;
		QSpinBox *ms = nullptr;
	};
	Linha NovaLinha(const char *nome);
	static BWEntrada Ler(const Linha &l);
	void PorNa(const Linha &l, const BWEntrada &e);
	void Avisar();
	Linha entra, sai;
	QComboBox *tempo = nullptr;
	QSpinBox *segundos = nullptr;
	bool acertando = false;
};

class BWOverlayTela : public QWidget {
	Q_OBJECT

public:
	explicit BWOverlayTela(QWidget *pai = nullptr);

	void Abrir();
	void Fechar();
	void Escolher(int numero);
	/* abrir a tela que edita a peça (GC, cronômetro, PIP) */
	std::function<void(int tipo)> aoEditar;
	QSize minimumSizeHint() const override { return QSize(940, 520); }

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;

private:
	void Atualizar();
	void Dizer(const QString &texto);
	/* a imagem do número para a telinha: vídeo parado entra como cópia particular, que toca só aqui */
	OBSSource ImagemPara(int numero);
	void Prever(); /* PREVIEW: mostra a entrada, a permanência e a saída na telinha, sem pôr no ar */
	void PararPreview();

	QPushButton *linhas[8] = {};
	QPushButton *olhos[8] = {}; /* ver junto na telinha */
	BWArraste *tela = nullptr;
	QLabel *titulo = nullptr;
	QLabel *recado = nullptr;
	QComboBox *oQue = nullptr;
	BWEntradaPainel *entrada = nullptr;
	QPushButton *editar = nullptr, *salvar = nullptr, *ver = nullptr, *zerar = nullptr, *desfazer = nullptr;
	QTimer *relogio = nullptr;
	BWPorta *ensaio = nullptr;
	QTimer *fimDoEnsaio = nullptr;
	OBSScene copia; /* do vídeo escolhido */
	QString daCopia;
	int escolhido = 1;
	int levando = 0;
	bool levou = false;
	QPoint pegou;
	bool aberta = false;
	bool acertando = false;
};
