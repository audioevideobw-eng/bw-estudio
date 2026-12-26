/******************************************************************************
    BW Estúdio ao vivo: abertura do evento (ver BWAbertura.hpp).
******************************************************************************/
#include "BWAbertura.hpp"

#include <qt-wrappers.hpp>

#include <QTimer>

#include <cstring>

namespace {
BWAbertura *aAbertura = nullptr;
}

BWAbertura *BWAbertura::Instalar(QObject *dono)
{
	if (!aAbertura) {
		aAbertura = new BWAbertura(dono);
	}
	return aAbertura;
}

bool BWAbertura::Abrindo()
{
	return aAbertura && aAbertura->abrindo;
}

BWAbertura::BWAbertura(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(BWAbertura::Evento, this);
	obs_frontend_add_save_callback(BWAbertura::Guardar, this);
}

BWAbertura::~BWAbertura()
{
	obs_frontend_remove_event_callback(BWAbertura::Evento, this);
	obs_frontend_remove_save_callback(BWAbertura::Guardar, this);
	if (aAbertura == this) {
		aAbertura = nullptr;
	}
}

void BWAbertura::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWAbertura *eu = static_cast<BWAbertura *>(ponteiro);

	if (salvando) {
		/* enquanto o evento abre, as fontes ainda não voltaram ao lugar: não grava por cima do que foi lido */
		if (eu->abrindo) {
			if (eu->haGuardado) {
				OBSDataAutoRelease meu = obs_data_create();
				obs_data_set_string(meu, "no_ar", QT_TO_UTF8(eu->noAr));
				obs_data_set_string(meu, "na_previa", QT_TO_UTF8(eu->naPrevia));
				obs_data_set_obj(dados, "bw_abertura", meu);
			}
			return;
		}
		OBSSourceAutoRelease ar = obs_frontend_get_current_scene();
		OBSSourceAutoRelease previa = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
										      : nullptr;
		OBSDataAutoRelease meu = obs_data_create();
		obs_data_set_string(meu, "no_ar", ar ? obs_source_get_name(ar) : "");
		obs_data_set_string(meu, "na_previa", previa ? obs_source_get_name(previa) : "");
		obs_data_set_obj(dados, "bw_abertura", meu);
		return;
	}

	eu->abrindo = true;
	eu->noAr.clear();
	eu->naPrevia.clear();
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_abertura");
	eu->haGuardado = !!meu;
	if (meu) {
		eu->noAr = QT_UTF8(obs_data_get_string(meu, "no_ar"));
		eu->naPrevia = QT_UTF8(obs_data_get_string(meu, "na_previa"));
	}
}

void BWAbertura::Evento(enum obs_frontend_event evento, void *dados)
{
	BWAbertura *eu = static_cast<BWAbertura *>(dados);
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
		eu->abrindo = true;
	} else if (evento == OBS_FRONTEND_EVENT_FINISHED_LOADING || evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		eu->abrindo = true;
		/* a mesa liga o modo com prévia logo depois de o evento abrir: espera ela */
		QTimer::singleShot(300, eu, [eu]() { eu->Devolver(1); });
	}
}

/* Devolve ao ar o que estava no ar e à prévia o que estava na prévia, com corte seco. */
void BWAbertura::Devolver(int tentativa)
{
	const bool comPrevia = obs_frontend_preview_program_mode_active();
	OBSSourceAutoRelease programa = obs_get_output_source(0);
	const bool trocando = programa && obs_source_get_type(programa) == OBS_SOURCE_TYPE_TRANSITION &&
			      obs_transition_is_active(programa);
	/* evento salvo com prévia e a mesa ainda não ligou a prévia, ou uma troca em curso: tenta de novo (até 3 s) */
	if (tentativa < 10 && ((!comPrevia && !naPrevia.isEmpty()) || trocando)) {
		QTimer::singleShot(300, this, [this, tentativa]() { Devolver(tentativa + 1); });
		return;
	}

	OBSSourceAutoRelease queriaNoAr = noAr.isEmpty() ? nullptr : obs_get_source_by_name(QT_TO_UTF8(noAr));
	OBSSourceAutoRelease queriaNaPrevia = naPrevia.isEmpty() ? nullptr : obs_get_source_by_name(QT_TO_UTF8(naPrevia));
	OBSSourceAutoRelease estaNoAr = obs_frontend_get_current_scene();

	if (queriaNoAr && obs_source_is_scene(queriaNoAr) && estaNoAr.Get() != queriaNoAr.Get()) {
		/* corte seco, e a transição escolhida volta a ser a de antes */
		OBSSourceAutoRelease escolhida = obs_frontend_get_current_transition();
		obs_frontend_source_list lista = {};
		obs_frontend_get_transitions(&lista);
		for (size_t i = 0; i < lista.sources.num; i++) {
			const char *tipo = obs_source_get_unversioned_id(lista.sources.array[i]);
			if (tipo && strcmp(tipo, "cut_transition") == 0) {
				obs_frontend_set_current_transition(lista.sources.array[i]);
				break;
			}
		}
		obs_frontend_source_list_free(&lista);
		blog(LOG_INFO, "[BW abertura] o evento abriu com '%s' no ar; volta para o ar o que estava no ar ao salvar: '%s'",
		     estaNoAr ? obs_source_get_name(estaNoAr) : "", QT_TO_UTF8(noAr));
		obs_frontend_set_current_scene(queriaNoAr);
		OBSWeakSource deAntes = OBSGetWeakRef(escolhida);
		QTimer::singleShot(400, this, [deAntes]() {
			OBSSource t = OBSGetStrongRef(deAntes);
			if (t) {
				obs_frontend_set_current_transition(t);
			}
		});
	} else if (haGuardado) {
		blog(LOG_INFO, "[BW abertura] o evento abriu com a fonte certa no ar: '%s'", estaNoAr ? obs_source_get_name(estaNoAr) : "");
	} else {
		blog(LOG_INFO, "[BW abertura] evento salvo antes desta versao: sem registro do que estava no ar; fica como abriu");
	}

	/* a prévia volta depois do corte (o programa pode trocar prévia e ar um com o outro ao cortar) */
	const bool querPrevia = comPrevia && queriaNaPrevia && obs_source_is_scene(queriaNaPrevia);
	OBSWeakSource previaFraca = querPrevia ? OBSGetWeakRef(queriaNaPrevia) : OBSWeakSource();
	QTimer::singleShot(600, this, [this, previaFraca]() {
		OBSSource p = OBSGetStrongRef(previaFraca);
		if (p && obs_frontend_preview_program_mode_active()) {
			OBSSourceAutoRelease agora = obs_frontend_get_current_preview_scene();
			if (agora.Get() != p.Get()) {
				obs_frontend_set_current_preview_scene(p);
				blog(LOG_INFO, "[BW abertura] na previa, o que estava na previa ao salvar: '%s'", obs_source_get_name(p));
			}
		}
		/* mais 2 s de folga antes de dar o evento por aberto */
		QTimer::singleShot(2000, this, [this]() {
			abrindo = false;
			blog(LOG_INFO, "[BW abertura] evento aberto");
		});
	});
}
