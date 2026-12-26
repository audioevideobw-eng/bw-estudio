#include "BWTelaPreta.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>
#include <util/base.h>

namespace {
OBSSource preta;
bool ligada = false;
bool escutando = false;

void Evento(enum obs_frontend_event evento, void *)
{
	/* a fonte é nossa e não pode sobrar num canal quando a coleção de cenas é trocada ou o programa fecha */
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		BWTelaPreta::Desligar();
		preta = nullptr;
	}
}
} // namespace

bool BWTelaPreta::Ligada()
{
	return ligada;
}

bool BWTelaPreta::Alternar()
{
	if (ligada) {
		Desligar();
		return false;
	}

	if (!escutando) {
		obs_frontend_add_event_callback(Evento, nullptr);
		escutando = true;
	}

	struct obs_video_info video = {};
	if (!obs_get_video_info(&video)) {
		return false;
	}

	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_int(ajustes, "color", 0xFF000000LL); /* preto, sem transparência */
	obs_data_set_int(ajustes, "width", video.base_width);
	obs_data_set_int(ajustes, "height", video.base_height);
	if (!preta) {
		OBSSourceAutoRelease nova = obs_source_create_private("color_source_v3", "bw-tela-preta", ajustes);
		preta = nova.Get();
	} else {
		obs_source_update(preta, ajustes);
	}
	if (!preta) {
		blog(LOG_WARNING, "[BW tela preta] nao foi possivel criar a fonte preta");
		return false;
	}

	obs_set_output_source(CANAL, preta);
	ligada = true;
	blog(LOG_INFO, "[BW tela preta] LIGADA: a imagem do Master esta preta; o som continua");
	return true;
}

void BWTelaPreta::Desligar()
{
	if (!ligada) {
		return;
	}
	obs_set_output_source(CANAL, nullptr);
	ligada = false;
	blog(LOG_INFO, "[BW tela preta] desligada: a imagem voltou");
}
