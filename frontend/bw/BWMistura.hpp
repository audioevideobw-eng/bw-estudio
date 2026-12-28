/******************************************************************************
    BW Estúdio ao vivo: MISTURA DA GRAVAÇÃO (item B da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    "Mistura própria" do REC passa a abrir esta tela: uma linha por fonte de
    som, marcada ou não, com o medidor dela. Marcada = entra no arquivo.
    Exemplo do dono: grava a interface e os vídeos e deixa fora o Zoom que vem
    de dentro do PC. Marcar e desmarcar vale gravando: é a chave de Gravação
    da fonte, com a rampa das rotas, sem parar o arquivo.
    Não mexe na Transmissão, no Master nem nas saídas.

    Para a mesa: é um QWidget comum. `new BWMistura(dono)` e pôr numa janela.
    `BWMistura::Abrir(perto)` já faz isso sozinha, numa BWJanela ("mistura").
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QWidget>

#include <atomic>
#include <vector>

class BWNivel;
class QLabel;
class QPushButton;
class QTimer;
class QVBoxLayout;

class BWMistura : public QWidget {
	Q_OBJECT

public:
	explicit BWMistura(QWidget *parent = nullptr);
	~BWMistura();

	/* abre (ou traz para a frente) a janela solta com esta tela */
	static void Abrir(QWidget *perto);

private:
	struct Linha {
		OBSWeakSource fonte;
		obs_volmeter_t *medidor = nullptr;
		std::atomic<float> pico{-96.0f};
		float mostrado = -96.0f;
		QWidget *quadro = nullptr;
		QPushButton *marca = nullptr;
		QLabel *nome = nullptr;
		BWNivel *barra = nullptr;
	};

	static void Medido(void *dados, const float magnitude[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float entrada[MAX_AUDIO_CHANNELS]);
	void Refazer();
	void Acertar();
	void Soltar();
	void Marcar(obs_source_t *fonte, bool entra);
	void MarcarTodas(bool entra);

	std::vector<Linha *> linhas;
	QVBoxLayout *coluna = nullptr;
	QLabel *estado = nullptr;
	QLabel *aviso = nullptr;
	QPushButton *usarPropria = nullptr;
	QPushButton *todas = nullptr, *nenhuma = nullptr;
	QTimer *relogio = nullptr;
};
