/******************************************************************************
    BW Estúdio ao vivo: tela "Adicionar fonte" (etapa 2, tarefa 2.4; blocos: B6).
    Criado em 25/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Quatro blocos, um para cada tipo de entrada: câmeras e placas, telas e
    programas, áudio e mídia. Cada item mostra a imagem (ou o nível, no áudio)
    e tem um botão: Adicionar ou Na mesa. Nada vai para o ar daqui.
    Cada fonte de imagem vira uma cena própria na mesa. O áudio entra como som
    geral do evento: fica aberto em qualquer cena.
    Reunião e rede (NDI) ficam para depois: não há botão que não funciona.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QPointer>
#include <QString>
#include <QWidget>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

class BWCapa;
class BWNivel;
class BWVideo;
class QDragEnterEvent;
class QDropEvent;
class QBoxLayout;
class QGridLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class QVBoxLayout;

class BWAdicionarFonte : public QWidget {
	Q_OBJECT

public:
	enum Bloco { Cameras = 0, Telas = 1, Audio = 2, Midia = 3, TotalDeBlocos = 4 };

	explicit BWAdicionarFonte(QWidget *parent = nullptr);
	~BWAdicionarFonte();

	void Abrir();
	void Fechar();
	/* uma fonte entrou ou saiu da mesa por outro caminho */
	void MesaMudou();
	QSize minimumSizeHint() const override { return QSize(1000, 540); }

protected:
	void resizeEvent(QResizeEvent *evento) override;

public:

	/* A1 (26/12): o som de uma janela é o som do PROGRAMA INTEIRO dela. Se outra fonte de janela do mesmo programa
	 * já traz esse som, devolve o nome dela (duas somariam o som duas vezes); senão devolve vazio. */
	static QString SomDoProgramaJaEntraPor(obs_source_t *menosEsta, const char *janela);
	/* nome do programa de uma janela ("chrome", "notepad"), tirado do texto que identifica a janela */
	static QString ProgramaDaJanela(const char *janela);
	/* câmera feita por outro programa (OBS, NDI, celular): fica num grupo recolhido */
	static bool CameraVirtual(const QString &nome, const QString &caminho);

signals:
	void Voltar();
	/* uma fonte entrou ou saiu: a mesa refaz a lista (a ordem dela depende do que foi guardado na cena) */
	void Mudou();

protected:
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	struct Item {
		QString nome;
		QString detalhe;
		std::string tipo;  /* tipo de fonte do programa, sem versão */
		std::string chave; /* identifica o aparelho, a tela, a janela ou o arquivo */
		std::string campo; /* nome do ajuste que recebe a chave */
	};
	/* o nível é medido na linha do som e mostrado na linha da tela */
	struct Medicao {
		std::atomic<float> pico[2] = {{-96.0f}, {-96.0f}};
	};
	struct Linha {
		Item item;
		Bloco bloco = Cameras;
		QWidget *quadro = nullptr;
		QBoxLayout *caixa = nullptr;
		BWVideo *video = nullptr;
		BWCapa *capa = nullptr;
		BWNivel *niveis[2] = {};
		QPushButton *som = nullptr;
		bool presoPorOutra = false; /* sem som porque o programa já entra por outra janela */
		QPushButton *botao = nullptr;
		OBSSource ouvindo;
		obs_volmeter_t *medidor = nullptr;
		std::unique_ptr<Medicao> medicao;
	};
	struct Parte {
		QWidget *miolo = nullptr;
		QGridLayout *linhas = nullptr;
		QScrollArea *rolagem = nullptr;
		QLabel *vazio = nullptr;
		QPushButton *mais = nullptr;
		QWidget *bloco = nullptr;
		QPushButton *ampliar = nullptr;
	};

	void Refazer(Bloco qual);
	/* um bloco só, na tela inteira; -1 volta aos quatro */
	void Ampliar(int qual);
	/* lista (quatro blocos à vista) ou mosaico grande (bloco ampliado: pedido do dono, 28/12 19h07) */
	void Arrumar(Bloco qual);
	void ArrumarLinha(Linha &linha, bool mosaico, int largura);
	int ampliado = -1;
	QGridLayout *gradeDosBlocos = nullptr;
	quint64 vezDaBusca = 0;
	QTimer *tempoDasMiniaturas = nullptr;
	void Limpar(Bloco qual);
	std::vector<Item> Listar(Bloco qual, int &escondidos);
	void CriarLinha(Bloco bloco, const Item &item);
	void Marcar(Linha &linha);
	void AcertarSomDasJanelas();
	void Alternar(const std::string &tipo, const std::string &chave);
	Linha *Achar(const std::string &tipo, const std::string &chave);
	bool Adicionar(const Item &item, bool comSom = true);
	void Tirar(const Item &item);
	void Desfazer();
	void PorArquivos(const QStringList &arquivos);
	void EscolherArquivo();
	void Dizer(const QString &texto, bool comDesfazer = false);

	bool AdicionarSom(const Item &item);
	/* canal de som geral em que este aparelho está; 0 = nenhum */
	static int CanalDoSom(const Item &item);
	bool NaMesa(const Item &item) const;

	static OBSSource CenaDaMesa(const Item &item);
	static OBSData Ajustes(const Item &item);
	static void Medido(void *dados, const float magnitude[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float picoEntrada[MAX_AUDIO_CHANNELS]);

	static QStringList Recentes();
	static void Lembrar(const QString &arquivo);

	Parte partes[TotalDeBlocos];
	std::vector<std::unique_ptr<Linha>> linhas;
	QLabel *recado = nullptr;
	QPushButton *desfazer = nullptr;
	QTimer *tempoDeDesfazer = nullptr;
	QTimer *tempoDosNiveis = nullptr;
	bool mostrarVirtuais = false;
	bool todasAsJanelas = false;
	bool aberta = false;
	QString ultimaPasta;

	/* o que saiu por último, para devolver igual (com chroma, volume e tudo) */
	OBSData saiu;
	QString nomeDoQueSaiu;
	OBSSource somQueSaiu;
	int canalQueSaiu = 0;
};
