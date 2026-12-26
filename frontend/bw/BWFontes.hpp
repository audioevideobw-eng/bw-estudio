/******************************************************************************
    BW Estúdio ao vivo: tela Adicionar fonte.
    Criado em 25/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Três tipos na primeira versão: câmeras e placas, tela e janelas, vídeos e
    imagens. Cada item tem miniatura e um botão. "Adicionar" cria uma cena com
    aquela fonte, que entra na mesa. Usa só a API pública: as listas vêm das
    propriedades das próprias fontes do programa; nada de captura é alterado.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QWidget>

#include <string>
#include <vector>

class BWVideo;
class QGridLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;

class BWAdicionarFonte : public QWidget {
	Q_OBJECT

public:
	enum Aba { Cameras = 0, Telas = 1, Arquivos = 2, TotalDeAbas = 3 };

	explicit BWAdicionarFonte(QWidget *parent = nullptr);
	~BWAdicionarFonte();

	void Abrir();
	void Fechar();

	/* A1 (26/12): o som de uma janela é o som do PROGRAMA INTEIRO dela. Se outra fonte de janela do mesmo programa
	 * já traz esse som, devolve o nome dela (duas somariam o som duas vezes); senão devolve vazio. */
	static QString SomDoProgramaJaEntraPor(obs_source_t *menosEsta, const char *janela);
	/* nome do programa de uma janela ("chrome", "notepad"), tirado do texto que identifica a janela */
	static QString ProgramaDaJanela(const char *janela);

signals:
	void Voltar();
	/* uma fonte entrou ou saiu: a mesa refaz a lista (a ordem dela depende do que foi guardado na cena) */
	void Mudou();

private:
	struct Item {
		QString nome;
		QString detalhe;
		std::string tipo;  /* tipo de fonte do programa, sem versão */
		std::string chave; /* identifica o aparelho, a tela, a janela ou o arquivo */
		std::string campo; /* nome do ajuste que recebe a chave */
	};
	struct Cartao {
		Item item;
		QWidget *quadro = nullptr;
		BWVideo *video = nullptr;
		QPushButton *botao = nullptr;
	};

	void AbrirAba(Aba nova);
	void Limpar();
	std::vector<Item> Listar(Aba qual);
	void CriarCartao(const Item &item);
	void Marcar(Cartao &cartao);
	void Alternar(size_t indice);
	bool Adicionar(const Item &item);
	bool Tirar(const Item &item);
	void EscolherArquivo();
	void Dizer(const QString &texto);

	static OBSSource CenaDaMesa(const Item &item);
	static OBSData Ajustes(const Item &item);

	Aba aba = Cameras;
	QPushButton *botoesAba[TotalDeAbas] = {};
	QLabel *dica = nullptr;
	QLabel *recado = nullptr;
	QPushButton *escolher = nullptr;
	QScrollArea *rolagem = nullptr;
	QWidget *miolo = nullptr;
	QGridLayout *grade = nullptr;
	std::vector<Cartao> cartoes;
	QString ultimaPasta;

	/* tirar da mesa pede dois toques: o primeiro vira "Tirar?" por 5 s */
	int pedidoDeTirar = -1;
	QTimer *tempoDeTirar = nullptr;
	void DesistirDeTirar();
};
