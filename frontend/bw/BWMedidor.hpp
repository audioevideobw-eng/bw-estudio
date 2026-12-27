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
class QTimer;
class BWBarrasDoMedidor;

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
	QTimer *relogio = nullptr;
	int voltas = 0;
};
