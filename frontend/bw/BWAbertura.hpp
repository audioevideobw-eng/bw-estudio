/******************************************************************************
    BW Estúdio ao vivo: abertura do evento (correção pedida pelo líder em 26/12).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    O programa abre o evento com a cena da PRÉVIA e só depois a mesa liga o modo
    com prévia; o resultado era a fonte da prévia indo para o ar ao abrir.
    Este módulo guarda com o evento qual fonte estava no ar e qual estava na
    prévia e, ao abrir, devolve cada uma ao seu lugar, com corte seco.
    Enquanto o evento abre, Abrindo() é verdadeiro: a lista de vídeos usa isso
    para ficar pronta no primeiro quadro em vez de começar a tocar sozinha.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QObject>
#include <QString>

class BWAbertura : public QObject {
	Q_OBJECT

public:
	static BWAbertura *Instalar(QObject *dono);
	/* o evento está abrindo (do começo da leitura até 2 s depois de as fontes voltarem ao lugar) */
	static bool Abrindo();

private:
	explicit BWAbertura(QObject *dono);
	~BWAbertura();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	void Devolver(int tentativa);

	QString noAr;
	QString naPrevia;
	bool abrindo = true;
	bool haGuardado = false;
};
