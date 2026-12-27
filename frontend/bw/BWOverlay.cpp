#include "BWOverlay.hpp"
#include "BWMidia.hpp"
#include "BWTocador.hpp"

#include <obs-frontend-api.h>
#include <util/base.h>

namespace {
const char *const kChave = "bw_overlay";
OBSWeakSource noAr[BWOverlay::ULTIMO + 1];
bool ligado[BWOverlay::ULTIMO + 1] = {};
bool escutando = false;

int Canal(int numero)
{
	return 20 + numero;
}

bool Valido(int numero)
{
	return numero >= BWOverlay::PRIMEIRO_LIVRE && numero <= BWOverlay::ULTIMO;
}

void Evento(enum obs_frontend_event evento, void *)
{
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		BWOverlay::TirarTodos();
	}
}

void Escutar()
{
	if (!escutando) {
		obs_frontend_add_event_callback(Evento, nullptr);
		escutando = true;
	}
}

struct Procura {
	int numero;
	OBSSource achada;
};
} // namespace

int BWOverlay::NumeroDa(obs_source_t *fonte)
{
	if (!fonte) {
		return 0;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	const int numero = int(obs_data_get_int(guardado, kChave));
	return Valido(numero) ? numero : 0;
}

OBSSource BWOverlay::FonteDo(int numero)
{
	if (!Valido(numero)) {
		return nullptr;
	}
	Procura procura{numero, nullptr};
	const auto olhar = [](void *dado, obs_source_t *fonte) {
		Procura *p = static_cast<Procura *>(dado);
		if (BWOverlay::NumeroDa(fonte) == p->numero) {
			p->achada = fonte;
			return false;
		}
		return true;
	};
	obs_enum_sources(olhar, &procura);
	if (!procura.achada) {
		obs_enum_scenes(olhar, &procura);
	}
	return procura.achada;
}

bool BWOverlay::NoAr(int numero)
{
	return Valido(numero) && ligado[numero];
}

bool BWOverlay::Definir(obs_source_t *fonte, int numero, QString *porque)
{
	if (!fonte || (numero != 0 && !Valido(numero))) {
		return false;
	}
	const int atual = NumeroDa(fonte);
	if (atual == numero) {
		return true;
	}
	/* trava do desenho: número no ar não troca de fonte, e fonte no ar não troca de número */
	if (atual && NoAr(atual)) {
		if (porque) {
			*porque = QString::fromUtf8("Esta fonte está no ar no overlay %1. Tire do ar antes de trocar o número.").arg(atual);
		}
		return false;
	}
	if (numero && NoAr(numero)) {
		if (porque) {
			*porque = QString::fromUtf8("O overlay %1 está no ar com outra fonte. Tire do ar antes de trocar.").arg(numero);
		}
		return false;
	}
	/* o número era de outra fonte: ela fica sem número */
	if (numero) {
		OBSSource antiga = FonteDo(numero);
		if (antiga && antiga != fonte) {
			OBSDataAutoRelease dela = obs_source_get_private_settings(antiga);
			obs_data_set_int(dela, kChave, 0);
		}
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	obs_data_set_int(guardado, kChave, numero);
	blog(LOG_INFO, "[BW overlay] fonte '%s': numero %d", obs_source_get_name(fonte), numero);
	return true;
}

bool BWOverlay::Alternar(int numero, QString *porque)
{
	if (!Valido(numero)) {
		return false;
	}
	Escutar();

	if (ligado[numero]) {
		obs_set_output_source(Canal(numero), nullptr);
		ligado[numero] = false;
		noAr[numero] = nullptr;
		blog(LOG_INFO, "[BW overlay] %d saiu do ar", numero);
		return false;
	}

	OBSSource fonte = FonteDo(numero);
	if (!fonte) {
		if (porque) {
			*porque = QString::fromUtf8("O overlay %1 está livre: escolha uma fonte para ele.").arg(numero);
		}
		return false;
	}
	BWTocador::AntesDeEntrar(fonte); /* D1: overlay com vídeo que já está no ar recomeça */
	obs_set_output_source(Canal(numero), fonte);
	ligado[numero] = true;
	noAr[numero] = OBSGetWeakRef(fonte);
	blog(LOG_INFO, "[BW overlay] %d NO AR por cima do programa: '%s' (canal %d)", numero, obs_source_get_name(fonte), Canal(numero));
	return true;
}

void BWOverlay::TirarTodos()
{
	for (int numero = PRIMEIRO_LIVRE; numero <= ULTIMO; numero++) {
		if (ligado[numero]) {
			obs_set_output_source(Canal(numero), nullptr);
			ligado[numero] = false;
			noAr[numero] = nullptr;
		}
	}
}
