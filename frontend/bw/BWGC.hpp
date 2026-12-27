#pragma once

/* 3.16 · GC: nomes e artes por cima. Desenho: docs/estudio-bw/desenho/GC.dc.html (foto 8-gc.png).
 *
 * É uma TELA dentro da janela da mesa (como Ajustar imagem), e não um motor novo: ela é o painel dos oito números de
 * overlay que já existem. 1 = nome e cargo e 2 = logo (motor BWCamadas, canais 21 e 22); 3 a 8 = fontes da mesa com
 * número (motor BWOverlay, canais 23 a 28). Mesa, barra OVERLAY, GC e Shift + número mexem no MESMO estado.
 *
 * O que NÃO está aqui, porque não tem motor (ver o diário de 27/12): "Aparece em" (ao vivo, gravação, telão e reunião
 * separados), os modelos "Lateral com foto" e "Tela cheia (BG)". */

#include <obs.hpp>

#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

class BWVideo;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QVBoxLayout;

class BWGC : public QWidget {
public:
	explicit BWGC(QWidget *parent = nullptr);
	~BWGC();

	void Abrir();
	void Fechar();
	/* a mesa faz: põe ou tira o número do ar (o mesmo caminho da barra OVERLAY) */
	std::function<void(int numero)> aoTocarNumero;
	std::function<void()> aoVoltar;
	std::function<void(const QString &)> aoAvisar;

private:
	void Atualizar();
	void RefazerPessoas();
	void MontarPrevia();
	void UsarArte();

	QPushButton *numeros[8] = {};
	QVBoxLayout *colunaDasPessoas = nullptr;
	QWidget *caixaDasPessoas = nullptr;
	QLineEdit *campoNome = nullptr;
	QLineEdit *campoCargo = nullptr;
	BWVideo *previa = nullptr;
	QPushButton *modelos[2] = {};
	QPushButton *entradas[3] = {};
	QPushButton *tempos[4] = {};
	QPushButton *guardar = nullptr;
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	OBSScene moldura;
	OBSWeakSource noArDaPrevia; /* com a janela solta, o que está no ar muda enquanto ela está aberta */
	QString retratoDasPessoas;
	QList<QPushButton *> botoesDasPessoas;
	int escolhido = 1;
	bool aberta = false;
};
