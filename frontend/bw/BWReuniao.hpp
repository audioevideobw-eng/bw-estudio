/******************************************************************************
    BW Estúdio ao vivo: bloco REUNIÃO (item C da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Evento híbrido, como o dono trabalha: a mesa de som entra na reunião pela
    interface; a voz de quem está longe (o remoto) vai para o PA. O problema
    era ninguém ouvir o remoto antes do PA. Aqui:
      - escolhe-se a fonte de som da reunião (Zoom, Teams, Meet);
      - medidor do remoto, e ouvir o remoto no fone antes;
      - "LIBERAR PARA O PA": SEMPRE começa desligado (ao abrir o evento também).
        Desligado, o remoto não entra no OUT PA SOM nem no OUT HDMI;
      - trava: com a reunião ligada, a entrada que vem da mesa de som não vai
        para o OUT PA SOM (nem liberando à mão);
      - "Ouvir" e a escuta da conferência não tocam num aparelho que vai para
        a mesa de som.
    As travas valem por BWRotas::Trava: painel, janela de som e controle remoto.
    Guardado com o evento em modules/bw_reuniao (menos o "liberado").

    Para a mesa: `new BWReuniaoTela(dono)` é um QWidget comum.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QObject>
#include <QWidget>

#include <atomic>
#include <string>

class BWNivel;
class QComboBox;
class QLabel;
class QPushButton;
class QTimer;

class BWReuniao : public QObject {
	Q_OBJECT

public:
	static void Instalar(QObject *dono);
	static BWReuniao *Motor();

	static bool Ligada();
	static bool Liberada();
	void Ligar(bool ligar);
	/* devolve falso (e não libera) se não há remoto escolhido */
	bool Liberar(bool liberar);

	/* a fonte de som de quem está longe: a escolhida; sem escolha, a primeira que captura Zoom ou Teams */
	static OBSSource Remoto();
	void DefinirRemoto(obs_source_t *fonte);
	/* a entrada que vem da mesa de som; sem escolha, vale para toda entrada de microfone ou interface */
	static OBSSource Mesa();
	void DefinirMesa(obs_source_t *fonte);
	/* aparelho de saída ligado na mesa de som além do OUT PA SOM (o P2 do notebook, por exemplo); fica neste PC */
	static std::string AparelhoDaMesa();
	void DefinirAparelhoDaMesa(const std::string &id);

	/* para BWRotas::Trava: motivo, ou nullptr */
	static const char *Trava(obs_source_t *fonte, int mistura);
	/* para BWSaidas: com a reunião ligada, este aparelho leva som para a mesa? */
	static bool AparelhoVaiParaAMesa(const std::string &id);

signals:
	void Mudou();

private:
	explicit BWReuniao(QObject *dono);
	static void GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *eu);
	void Aplicar();
};

class BWReuniaoTela : public QWidget {
	Q_OBJECT

public:
	explicit BWReuniaoTela(QWidget *parent = nullptr);
	~BWReuniaoTela();

private:
	static void Medido(void *dados, const float magnitude[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			   const float entrada[MAX_AUDIO_CHANNELS]);
	void Acertar();
	void EncherListas();
	void PrenderMedidor(obs_source_t *fonte);
	void EscolherPrograma(const char *programas, const char *nome);

	QPushButton *ligada = nullptr, *liberar = nullptr, *ouvir = nullptr;
	QPushButton *zoom = nullptr, *teams = nullptr, *meet = nullptr;
	QComboBox *remoto = nullptr, *mesa = nullptr, *aparelho = nullptr;
	BWNivel *barra = nullptr;
	QLabel *estado = nullptr, *aviso = nullptr;
	QTimer *relogio = nullptr;
	obs_volmeter_t *medidor = nullptr;
	OBSWeakSource medida;
	std::atomic<float> pico{-96.0f};
	float mostrado = -96.0f;
	QString listaDita;
};
