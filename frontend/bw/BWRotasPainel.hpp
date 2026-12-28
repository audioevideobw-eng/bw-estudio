/******************************************************************************
    BW Estúdio ao vivo: tela Som e rotas (tarefas 3.9b-3 e 3.14).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
    Desenho: docs/estudio-bw/desenho/SomRotas.dc.html (foto 2-som-e-rotas.png).

    Uma tabela: cada linha é um som, cada coluna é uma saída (Gravação, Ao vivo,
    Reunião, e as saídas de aparelho: Sala, Telão e Fone). Cada cruzamento liga
    ou desliga sozinho. Cada fonte tem nível, volume e Aberto/Mudo; cada saída
    tem nível, volume e, nas de aparelho, o aparelho e o atraso medido.
    A tela não tem regra própria: quem decide é o motor (BWRotas, com as
    travas), quem toca são as saídas (BWSaidas) e o volume de cada saída é do
    BWMaster. É uma TELA dentro da janela da mesa (antes era uma janela solta).
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QWidget>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

class BWBotao;
class BWNivel;
class QComboBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;

class BWRotasPainel : public QWidget {
	Q_OBJECT

public:
	explicit BWRotasPainel(QWidget *parent = nullptr);
	~BWRotasPainel();

	void Abrir();
	void Fechar();
	std::function<void()> aoVoltar;
	QSize sizeHint() const override;

signals:
	/* os dois botões do canto do cabeçalho. O Som da gravação o painel já abre sozinho (BWMistura::Abrir);
	 * a janela Reunião é da mesa: ligue PedirReuniao no MostrarReuniao. */
	void PedirSomDaGravacao();
	void PedirReuniao();

private:
	QWidget *miolo = nullptr;
	QWidget *cantoDosBotoes = nullptr;
	struct Linha {
		OBSWeakSource fonte;
		QWidget *quadro = nullptr;
		QPushButton *nome = nullptr;
		QLabel *tipo = nullptr;
		BWNivel *barra = nullptr;
		QSlider *volume = nullptr;
		QLabel *db = nullptr;
		BWBotao *mudo = nullptr;
		BWBotao *travar = nullptr;
		BWBotao *chaves[6] = {};
		obs_volmeter_t *medidor = nullptr;
		std::atomic<float> pico{-96.0f};
		float mostrado = -96.0f;
	};
	/* uma por saída: lê o nível da mistura pronta */
	struct Saida {
		BWRotasPainel *dona = nullptr;
		int mistura = 0;
		std::atomic<float> pico{0.0f};
		float mostrado = -96.0f;
		bool ligada = false;
		BWNivel *barra = nullptr;
		QSlider *volume = nullptr;
		QLabel *porcento = nullptr;
		QPushButton *segue = nullptr;
		QSlider *daFonte = nullptr;
		QLabel *daFontePorcento = nullptr;
	};

	static void Medido(void *dados, const float magnitude[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float picoEntrada[MAX_AUDIO_CHANNELS]);
	static void SomDaMistura(void *param, size_t mistura, struct audio_data *dados);
	void Atualizar();
	void Niveis();
	void Refazer(const std::vector<OBSSource> &lista);
	void Limpar();
	void AcertarChaves();
	void AcertarSaidas();
	void AcertarEscolhida();
	void EncherAparelhos(bool forcar);
	void Modelo(int qual);
	OBSSource Escolhida() const;

	QGridLayout *grade = nullptr;
	QLabel *vazio = nullptr;
	QComboBox *aparelhos[6] = {};
	QPushButton *segueATela = nullptr; /* A: o OUT HDMI acompanha a tela ligada em Saídas */
	bool ouvindoAvisos = false;
	QLabel *estados[6] = {};
	Saida saidas[6];
	QLabel *tituloDaEscolhida = nullptr;
	QLabel *notaDaEscolhida = nullptr;
	QPushButton *modelos[3] = {};
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;
	QTimer *rapido = nullptr;
	std::vector<Linha *> linhas;
	OBSWeakSource escolhida;
	/* fonte cuja trava da Sala está na pergunta "Liberar mesmo?", e até quando (5 s) */
	OBSWeakSource pedindo;
	qint64 pedindoAte = 0;
	std::string retrato;
	std::string retratoDosAparelhos;
	int voltas = 0;
	/* o que a janela mostra: as fontes (nome, nível, volume), as saídas (chaves) ou os dois */
	bool verFontes = true, verSaidas = true;
	QPushButton *botaoFontes = nullptr, *botaoSaidas = nullptr, *grava = nullptr, *voltar = nullptr;
	QWidget *pe = nullptr;
	QLabel *notaDoTopo = nullptr, *dica = nullptr;
	std::vector<QWidget *> colunasDeSaida;
	void AcertarVista();
	bool aberta = false;
};
