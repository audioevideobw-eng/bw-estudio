/******************************************************************************
    BW Estúdio ao vivo: o GC (nomes, cargos e logo por cima da imagem) e a
    janela do Cronômetro. O GC nasceu em 26/12/2026 (3.16); em 28/12/2026 os
    nomes, o logo e o cronômetro saíram da janela "Nome, logo e cronômetro":
    nomes e logo ficaram aqui, o cronômetro ganhou a janela dele (pedido do
    dono). BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#pragma once

#include <QString>
#include <QWidget>

#include <functional>

class BWArraste;
class BWEntradaPainel;
class BWEstiloPainel;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTimer;
class QVBoxLayout;

class BWGC : public QWidget {
	Q_OBJECT

public:
	explicit BWGC(QWidget *parent = nullptr);

	void Abrir();
	void Fechar();
	void MostrarLogo(bool logo);
	std::function<void()> aoVoltar;
	std::function<void()> aoConfigurarOverlay;
	QSize minimumSizeHint() const override { return QSize(1000, 540); }

private:
	void Atualizar();
	void RefazerPessoas();
	void Dizer(const QString &texto);
	int Peca() const;

	QTabWidget *abas = nullptr;
	QVBoxLayout *colunaDasPessoas = nullptr;
	QWidget *caixaDasPessoas = nullptr;
	QLineEdit *campoNome = nullptr, *campoCargo = nullptr;
	QPushButton *corrigir = nullptr;
	QLabel *arquivoDoLogo = nullptr;
	BWArraste *tela = nullptr;
	BWEstiloPainel *estilos[2] = {};
	BWEntradaPainel *entradas[2] = {};
	QPushButton *noAr[2] = {};
	QPushButton *aplicar = nullptr, *descartar = nullptr;
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	QString retratoDasPessoas;
	QList<QPushButton *> botoesDasPessoas;
	bool aberta = false;
};

class BWCronometro : public QWidget {
	Q_OBJECT

public:
	explicit BWCronometro(QWidget *parent = nullptr);

	void Abrir();
	void Fechar();
	QSize minimumSizeHint() const override { return QSize(880, 500); }

private:
	void Atualizar();

	BWArraste *tela = nullptr;
	BWEstiloPainel *estilo = nullptr;
	BWEntradaPainel *entrada = nullptr;
	QSpinBox *minutos = nullptr;
	QLabel *hora = nullptr;
	QPushButton *comecar = nullptr, *noAr = nullptr, *aplicar = nullptr, *descartar = nullptr;
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	bool aberta = false;
};
