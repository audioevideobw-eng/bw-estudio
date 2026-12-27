#pragma once

/* D7 (CONFERENCIA 27/12 00h16 e 00h26): medidores do MASTER e do REC no alto do painel Som.
 * Desenho: docs/estudio-bw/desenho/MasterRec.html (sem cor: moldura discreta, nome em branco; no REC só o ponto vermelho).
 *
 * O medidor lê a MISTURA pronta (a trilha de som que o programa entrega), e não as fontes: é o que de fato sai.
 *  - MASTER: a mistura Transmissão (o som que sai para o evento).
 *  - REC:    a mistura Gravação (o que o gravador recebe). Mede também com a gravação parada.
 * Só mede: não liga, não desliga e não muda nenhum som. Volume do Master, Mudo, Ouvir e a escolha do que o REC grava
 * entram com o motor de Som e rotas; botão sem motor não aparece. */

#include <obs.hpp>

#include <QFrame>
#include <QString>

#include <atomic>

class QLabel;
class QPushButton;
class QSlider;
class QTimer;
class BWBarrasDoMedidor;

/* D7: o MASTER. Volume geral e Mudo comandam as saídas que SEGUEM o Master: de fábrica Transmissão, Sala e Telão.
 * Reunião e Fone não seguem; a Gravação só segue quando o REC grava "Master" (parte do REC, ainda por fazer).
 * Transmissão: ganho da mistura no núcleo (obs_bw_set_mix_gain). Sala e Telão: ganho na soma da saída de aparelho.
 * Em 0 dB e sem Mudo nada é tocado. Guardado com o evento, em modules/bw_master. */
namespace BWMaster {
void Instalar(); /* uma vez, com o programa de pé: liga o guardar e o carregar do evento */
float VolumeDb();
bool Mudo();
void DefinirVolumeDb(float db);
void DefinirMudo(bool mudo);
bool Segue(int mistura);
void DefinirSegue(int mistura, bool segue);
} // namespace BWMaster

class BWMedidorDeMistura : public QFrame {
public:
	BWMedidorDeMistura(const QString &titulo, int mistura, bool eRec, QWidget *parent = nullptr);
	~BWMedidorDeMistura();

	void Ligar(bool ligar);

private:
	static void Som(void *param, size_t mistura, struct audio_data *dados);
	static void Evento(enum obs_frontend_event evento, void *dados);
	void Volta();

	QString titulo;
	int mistura;
	bool eRec;
	bool ligado = false;
	/* maior pico (linear) de cada lado desde a última leitura da tela; escrito na linha do som */
	std::atomic<float> pico[2];
	float mostrado[2] = {-96.0f, -96.0f};
	float seguro[2] = {-96.0f, -96.0f};
	qint64 seguroDesde[2] = {0, 0};
	QLabel *nome = nullptr;
	QLabel *ponto = nullptr;
	QLabel *valor = nullptr;
	BWBarrasDoMedidor *barras = nullptr;
	/* só no MASTER */
	QPushButton *mudo = nullptr;
	QSlider *volume = nullptr;
	void AcertarControles();
	QTimer *relogio = nullptr;
	int voltas = 0;
};
