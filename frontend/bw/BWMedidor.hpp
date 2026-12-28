#pragma once

/* D7 (CONFERENCIA 27/12 00h16 e 00h26): medidores do MASTER e do REC, em pé, sempre à vista
 * no canto direito da mesa, ao lado dos inputs (28/12).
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
#include <functional>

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
/* 3.14: volume de cada saída, de 0 a 1 (100%); multiplica por cima do Master. Em 1 nada é tocado. Guardado com o evento. */
float VolumeDaSaida(int mistura);
void DefinirVolumeDaSaida(int mistura, float volume);
} // namespace BWMaster

class BWMedidorDeMistura : public QFrame {
public:
	BWMedidorDeMistura(const QString &titulo, int mistura, bool eRec, QWidget *parent = nullptr);
	~BWMedidorDeMistura();

	static const int kLargura = 92; /* a largura de uma tira */
	void Ligar(bool ligar);
	/* D7: alarme do REC para a mesa mostrar mesmo com o painel Som fechado. 0 = nada, 1 = a gravação está sem som
	 * (abaixo de -50 dB por 10 s, gravando), 2 = estourando (acima de -1 dB por 1 s) */
	static std::function<void(int estado, const QString &texto)> aoAlarmeDoRec;
	/* a mesma escolha do som do REC, aberta de outro lugar (coluna Gravação, em Rotas) */
	static void EscolherSomDoRec(QWidget *perto);
	static QString TextoDoSomDoRec();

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
	float ultimoDb[2] = {-96.0f, -96.0f};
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
	/* só no REC */
	QPushButton *grava = nullptr;
	QPushButton *ouvir = nullptr;
	void AcertarOuvir();
	QSlider *volumeDoRec = nullptr;
	QLabel *porCento = nullptr;
	void AcertarVolumeDoRec();
	void Moldura(int alarme);
	void AbrirEscolha(QWidget *perto = nullptr);
	static BWMedidorDeMistura *doRec;
	void AcertarEscolha();
	void ConferirAlarme(float dbAgora, qint64 agora);
	int estadoDoAlarme = 0;
	qint64 semSomDesde = 0, estourandoDesde = 0, ultimoEstouro = 0;
	bool pedidoPendente = false;
	qint64 pedidoAte = 0;
	int tipoPendente = 0;
	QString fontePendente;
	QTimer *relogio = nullptr;
	int voltas = 0;
};
