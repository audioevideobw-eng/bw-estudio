/******************************************************************************
    BW Estúdio ao vivo: motor das rotas de som. Veja BWRotas.hpp.
******************************************************************************/
#include "BWRotas.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <qt-wrappers.hpp>

#include <algorithm>
#include <cstring>

namespace {
BWRotas *motor = nullptr;

const char *const kNomes[BWRotas::TotalDeMisturas] = {"Gravação", "Transmissão", "Reunião", "Sala", "Fone", "Telão"};

/* Fonte nova: entra na Gravação e na Transmissão. Sala, Fone, Telão e Reunião só quando o operador ligar. */
const uint32_t kPadrao = (1u << BWRotas::Gravacao) | (1u << BWRotas::Transmissao);
const uint32_t kTodas = (1u << BWRotas::TotalDeMisturas) - 1u;

bool EhEntradaComSom(obs_source_t *fonte)
{
	return fonte && obs_source_get_type(fonte) == OBS_SOURCE_TYPE_INPUT &&
	       (obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) != 0;
}

/* "O som do PC inteiro": a captura da saída padrão do Windows. Nunca entra em nada por padrão. */
bool EhSomDoPcInteiro(obs_source_t *fonte)
{
	const char *tipo = obs_source_get_unversioned_id(fonte);
	return tipo && strcmp(tipo, "wasapi_output_capture") == 0;
}

bool JuntarEntradas(void *dados, obs_source_t *fonte)
{
	if (EhEntradaComSom(fonte)) {
		static_cast<std::vector<OBSSource> *>(dados)->push_back(fonte);
	}
	return true;
}
} // namespace

BWRotas *BWRotas::Instalar(QObject *dono)
{
	if (!motor) {
		motor = new BWRotas(dono);
	}
	return motor;
}

BWRotas *BWRotas::Motor()
{
	return motor;
}

const char *BWRotas::Nome(int mistura)
{
	return (mistura >= 0 && mistura < TotalDeMisturas) ? kNomes[mistura] : "";
}

bool BWRotas::Envia(int mistura)
{
	return mistura != Reuniao;
}

const char *BWRotas::Aviso(int mistura)
{
	return mistura == Reuniao ? "pelo microfone da interface" : "";
}

BWRotas::BWRotas(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(BWRotas::Evento, this);
	signal_handler_connect(obs_get_signal_handler(), "source_create", BWRotas::FonteCriada, this);
}

BWRotas::~BWRotas()
{
	signal_handler_disconnect(obs_get_signal_handler(), "source_create", BWRotas::FonteCriada, this);
	obs_frontend_remove_event_callback(BWRotas::Evento, this);
	if (motor == this) {
		motor = nullptr;
	}
}

void BWRotas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWRotas *eu = static_cast<BWRotas *>(dados);

	switch (evento) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING: {
		config_t *config = obs_frontend_get_user_config();
		config_set_default_int(config, "BWEstudio", "RotaSuaveMs", 15);
		/* 10 a 20 ms no uso; 0 existe só para a bancada comparar com o corte seco */
		const int pedido = int(config_get_int(config, "BWEstudio", "RotaSuaveMs"));
		eu->rampaMs = pedido <= 0 ? 0 : std::clamp(pedido, 10, 20);
		eu->ligado = true;
		blog(LOG_INFO, "[BW rotas] motor ligado; subida e descida de %d ms", eu->rampaMs);
		eu->PrepararTodas();
		break;
	}
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		if (eu->ligado) {
			eu->PrepararTodas();
		}
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		eu->ligado = false;
		signal_handler_disconnect(obs_get_signal_handler(), "source_create", BWRotas::FonteCriada, eu);
		break;
	default:
		break;
	}
}

/* Pode chegar de qualquer thread, e ANTES de o programa terminar de carregar a fonte do arquivo:
 * por isso só anota e prepara depois, na thread da tela. */
void BWRotas::FonteCriada(void *dados, calldata_t *chamada)
{
	obs_source_t *fonte = static_cast<obs_source_t *>(calldata_ptr(chamada, "source"));
	if (!EhEntradaComSom(fonte)) {
		return;
	}

	BWRotas *eu = static_cast<BWRotas *>(dados);
	OBSWeakSource fraca = OBSGetWeakRef(fonte);
	QMetaObject::invokeMethod(eu, [eu, fraca]() { eu->PrepararFonte(fraca); }, Qt::QueuedConnection);
}

void BWRotas::PrepararFonte(OBSWeakSource fraca)
{
	OBSSource fonte = OBSGetStrongRef(fraca);
	if (fonte && ligado) {
		Preparar(fonte);
		emit Mudou();
	}
}

std::vector<OBSSource> BWRotas::Fontes() const
{
	std::vector<OBSSource> lista;
	obs_enum_sources(JuntarEntradas, &lista);
	return lista;
}

void BWRotas::PrepararTodas()
{
	const std::vector<OBSSource> lista = Fontes();
	for (const OBSSource &fonte : lista) {
		Preparar(fonte);
	}

	blog(LOG_INFO, "[BW rotas] fontes de som preparadas: %d", int(lista.size()));
	emit Mudou();
}

/* Liga a rampa na fonte e, se a mesa nunca viu essa fonte, dá a ela as rotas de fonte nova */
void BWRotas::Preparar(obs_source_t *fonte)
{
	if (!EhEntradaComSom(fonte)) {
		return;
	}

	obs_source_set_audio_mix_fade(fonte, uint32_t(rampaMs));

	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	if (obs_data_get_bool(guardado, "bw_rotas")) {
		return;
	}

	/* So recebe as rotas de fonte nova quem ainda esta com as chaves de fabrica (todas ligadas). Evento
	 * montado antes das rotas, com trilhas ja escolhidas pelo operador: respeita e so marca. */
	const uint32_t atuais = obs_source_get_audio_mixers(fonte) & kTodas;
	obs_data_set_bool(guardado, "bw_rotas", true);
	if (atuais != kTodas) {
		blog(LOG_INFO, "[BW rotas] fonte '%s' ja tinha rotas escolhidas (0x%02x): mantidas",
		     obs_source_get_name(fonte), atuais);
		return;
	}

	const uint32_t rotas = EhSomDoPcInteiro(fonte) ? 0u : kPadrao;
	obs_source_set_audio_mixers(fonte, rotas);

	blog(LOG_INFO, "[BW rotas] fonte nova '%s': %s", obs_source_get_name(fonte),
	     rotas ? "Gravacao e Transmissao ligadas, o resto desligado"
		   : "som do PC inteiro, nada ligado ate o operador ligar");
}

bool BWRotas::Ligada(obs_source_t *fonte, int mistura) const
{
	if (!fonte || mistura < 0 || mistura >= TotalDeMisturas) {
		return false;
	}
	return (obs_source_get_audio_mixers(fonte) & (1u << mistura)) != 0;
}

void BWRotas::Ligar(obs_source_t *fonte, int mistura, bool ligar)
{
	if (!EhEntradaComSom(fonte) || mistura < 0 || mistura >= TotalDeMisturas) {
		return;
	}

	const uint32_t antes = obs_source_get_audio_mixers(fonte) & kTodas;
	const uint32_t depois = ligar ? (antes | (1u << mistura)) : (antes & ~(1u << mistura));
	if (antes == depois) {
		return;
	}

	obs_source_set_audio_mixers(fonte, depois);
	blog(LOG_INFO, "[BW rotas] '%s' em %d: %s", obs_source_get_name(fonte), mistura + 1, ligar ? "ligada" : "desligada");
	emit Mudou();
}
