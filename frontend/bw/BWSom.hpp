/******************************************************************************
    BW Estúdio ao vivo: painel Som da mesa.
    Criado em 25/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Mostra cada fonte de som com o nível e um botão Aberto/Mudo. Usa só a API
    pública (medidor e mudo do libobs): o caminho do som não muda.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QFrame>

#include <atomic>
#include <vector>

class BWBotao;
class BWMedidorDeMistura;
class QLabel;
class QSlider;
class QTimer;
class QVBoxLayout;

/* Barra de nível: -60 dB vazio, 0 dB cheio */
class BWNivel : public QWidget {
	Q_OBJECT

public:
	explicit BWNivel(QWidget *parent = nullptr);
	void Definir(float db);

protected:
	void paintEvent(QPaintEvent *evento) override;

private:
	float nivel = -96.0f;
};

class BWSom : public QFrame {
	Q_OBJECT

public:
	explicit BWSom(QWidget *parent = nullptr);
	~BWSom();

	/* chamado pela mesa uma vez por segundo: refaz a lista se mudou e acerta nomes e botões */
	void Atualizar();
	void Ligar(bool ligar);

private:
	struct Linha {
		OBSWeakSource fonte;
		obs_volmeter_t *medidor = nullptr;
		std::atomic<float> pico{-96.0f};
		float mostrado = -96.0f;
		QWidget *quadro = nullptr;
		QLabel *nome = nullptr;
		BWNivel *barra = nullptr;
		BWBotao *botao = nullptr;
		QSlider *volume = nullptr;
		QLabel *db = nullptr;
		/* A1: fonte que pode ter som mas está com ele desligado (janela de programa): aparece apagada, com o motivo */
		bool semSom = false;
		QLabel *motivo = nullptr;
	};

	static void Medido(void *dados, const float magnitude[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float picoEntrada[MAX_AUDIO_CHANNELS]);
	void Refazer(const std::vector<OBSSource> &lista);
	void Limpar();
	void Niveis();
	static void AcertarVolume(Linha *linha, obs_source_t *fonte);

	QVBoxLayout *coluna = nullptr;
	/* D7: medidores do MASTER e do REC, sempre no alto do painel */
	BWMedidorDeMistura *medidorMaster = nullptr;
	BWMedidorDeMistura *medidorRec = nullptr;
	QLabel *vazio = nullptr;
	QTimer *relogio = nullptr;
	std::vector<Linha *> linhas;
	bool ligado = false;
};
