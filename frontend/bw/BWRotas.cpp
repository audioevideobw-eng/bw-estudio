/******************************************************************************
    BW Estúdio ao vivo: motor das rotas de som. Veja BWRotas.hpp.
******************************************************************************/
#include "BWRotas.hpp"
#include "BWReuniao.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <qt-wrappers.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

namespace {
BWRotas *motor = nullptr;

const char *const kNomes[BWRotas::TotalDeMisturas] = {"Gravação", "Transmissão", "Reunião", "OUT PA SOM", "OUT P2 FONE", "OUT HDMI"};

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

/* o programa da janela capturada: a captura por aplicativo guarda "titulo:classe:programa.exe" */
std::string ProgramaDaJanela(obs_source_t *fonte)
{
	OBSDataAutoRelease ajustes = obs_source_get_settings(fonte);
	const char *janela = obs_data_get_string(ajustes, "window");
	if (!janela) {
		return std::string();
	}
	const char *ultimo = strrchr(janela, ':');
	std::string programa = ultimo ? ultimo + 1 : janela;
	std::transform(programa.begin(), programa.end(), programa.begin(),
		       [](unsigned char letra) { return char(tolower(letra)); });
	return programa;
}

uint32_t TirarTravadas(obs_source_t *fonte, uint32_t rotas)
{
	for (int mistura = 0; mistura < BWRotas::TotalDeMisturas; mistura++) {
		if ((rotas & (1u << mistura)) != 0 && BWRotas::Trava(fonte, mistura)) {
			rotas &= ~(1u << mistura);
		}
	}
	return rotas;
}

/* entrada de som do Windows: microfone, mesa pela interface, e também a entrada de linha de uma placa */
bool EhEntradaDeMicrofone(obs_source_t *fonte)
{
	const char *tipo = obs_source_get_unversioned_id(fonte);
	return tipo && strcmp(tipo, "wasapi_input_capture") == 0;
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
		BWReuniao::Instalar(motor);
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

bool BWRotas::EhReuniao(obs_source_t *fonte)
{
	if (!fonte) {
		return false;
	}

	/* marcada à mão (a tela "Adicionar reunião" da etapa 5 vai marcar assim) */
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	if (obs_data_get_bool(guardado, "bw_reuniao")) {
		return true;
	}

	const char *tipo = obs_source_get_unversioned_id(fonte);
	if (!tipo || strcmp(tipo, "wasapi_process_output_capture") != 0) {
		return false;
	}

	const std::string programa = ProgramaDaJanela(fonte);
	return programa == "zoom.exe" || programa == "ms-teams.exe" || programa == "teams.exe" ||
	       programa == "cpthost.exe";
}

bool BWRotas::PodeLiberar(obs_source_t *fonte, int mistura)
{
	return fonte && mistura == Sala && EhEntradaDeMicrofone(fonte) && !BWReuniao::Trava(fonte, mistura);
}

bool BWRotas::Liberada(obs_source_t *fonte)
{
	if (!fonte) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	return obs_data_get_bool(guardado, "bw_sala_liberada");
}

void BWRotas::Liberar(obs_source_t *fonte, bool liberar)
{
	if (!PodeLiberar(fonte, Sala) || Liberada(fonte) == liberar) {
		return;
	}

	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	obs_data_set_bool(guardado, "bw_sala_liberada", liberar);
	blog(LOG_INFO, "[BW rotas] '%s': %s", obs_source_get_name(fonte),
	     liberar ? "trava da Sala liberada pelo operador" : "Sala travada de novo");

	if (!liberar) {
		/* travou de novo: se estava ligada na Sala, desliga agora */
		ConferirTravas();
	}
	emit Mudou();
}

bool BWRotas::EhMicrofone(obs_source_t *fonte)
{
	return fonte && EhEntradaDeMicrofone(fonte);
}

std::string BWRotas::ProgramaDe(obs_source_t *fonte)
{
	const char *tipo = fonte ? obs_source_get_unversioned_id(fonte) : nullptr;
	if (!tipo || strcmp(tipo, "wasapi_process_output_capture") != 0) {
		return std::string();
	}
	return ProgramaDaJanela(fonte);
}

void BWRotas::ConferirAgora()
{
	ConferirTravas();
}

const char *BWRotas::Trava(obs_source_t *fonte, int mistura)
{
	if (!fonte) {
		return nullptr;
	}

	/* C: com a reunião ligada, o remoto só vai ao PA e ao HDMI depois de liberado, e a mesa de som não volta ao PA */
	if (const char *daReuniao = BWReuniao::Trava(fonte, mistura)) {
		return daReuniao;
	}

	if (mistura == Sala && EhEntradaDeMicrofone(fonte) && !Liberada(fonte)) {
		return "Microfone e mesa não voltam para o OUT PA SOM: dá microfonia. Toque para liberar se esta fonte não é microfone.";
	}
	if (mistura == Reuniao && EhReuniao(fonte)) {
		return "Quem está na reunião ouviria a própria voz.";
	}
	return nullptr;
}

/* Toda mudança de trilhas de uma fonte passa por aqui antes de valer, venha de onde vier (painel, janela de som
 * do programa, controle remoto): a rota travada é tirada do pedido. */
void BWRotas::TrilhasMudando(void *, calldata_t *chamada)
{
	obs_source_t *fonte = static_cast<obs_source_t *>(calldata_ptr(chamada, "source"));
	const uint32_t pedido = uint32_t(calldata_int(chamada, "mixers"));
	const uint32_t aceito = TirarTravadas(fonte, pedido);

	if (aceito != pedido) {
		calldata_set_int(chamada, "mixers", aceito);
		blog(LOG_INFO, "[BW rotas] '%s': rota travada recusada (pedido 0x%02x, ficou 0x%02x)",
		     obs_source_get_name(fonte), pedido & kTodas, aceito & kTodas);
	}
}

/* A trava da reunião depende de qual programa a fonte captura, e isso pode mudar depois: confere de tempos em tempos */
void BWRotas::ConferirTravas()
{
	if (!ligado) {
		return;
	}
	for (const OBSSource &fonte : Fontes()) {
		const uint32_t atuais = obs_source_get_audio_mixers(fonte);
		const uint32_t aceitas = TirarTravadas(fonte, atuais);
		if (aceitas != atuais) {
			obs_source_set_audio_mixers(fonte, aceitas);
			blog(LOG_INFO, "[BW rotas] '%s': rota travada desligada (0x%02x)", obs_source_get_name(fonte),
			     aceitas & kTodas);
			emit Mudou();
		}
	}
}

BWRotas::BWRotas(QObject *dono) : QObject(dono)
{
	vigia.setInterval(2000);
	connect(&vigia, &QTimer::timeout, this, &BWRotas::ConferirTravas);
	vigia.start();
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
		eu->vigia.stop();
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
	/* ligar duas vezes o mesmo aviso não repete: o libobs ignora */
	signal_handler_connect(obs_source_get_signal_handler(fonte), "audio_mixers", BWRotas::TrilhasMudando, nullptr);

	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	if (obs_data_get_bool(guardado, "bw_rotas")) {
		/* evento salvo antes das travas existirem: a rota travada que estiver ligada é desligada aqui */
		const uint32_t salvas = obs_source_get_audio_mixers(fonte);
		const uint32_t aceitas = TirarTravadas(fonte, salvas);
		if (aceitas != salvas) {
			obs_source_set_audio_mixers(fonte, aceitas);
			blog(LOG_INFO, "[BW rotas] '%s': rota travada desligada ao abrir (0x%02x)",
			     obs_source_get_name(fonte), aceitas & kTodas);
		}
		return;
	}

	/* So recebe as rotas de fonte nova quem ainda esta com as chaves de fabrica (todas ligadas). Evento
	 * montado antes das rotas, com trilhas ja escolhidas pelo operador: respeita e so marca. */
	const uint32_t atuais = obs_source_get_audio_mixers(fonte) & kTodas;
	obs_data_set_bool(guardado, "bw_rotas", true);
	if (atuais != kTodas) {
		const uint32_t aceitas = TirarTravadas(fonte, atuais);
		if (aceitas != atuais) {
			obs_source_set_audio_mixers(fonte, aceitas);
		}
		blog(LOG_INFO, "[BW rotas] fonte '%s' ja tinha rotas escolhidas (0x%02x): mantidas",
		     obs_source_get_name(fonte), aceitas);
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

	if (ligar && Trava(fonte, mistura)) {
		blog(LOG_INFO, "[BW rotas] '%s' em %d: travada, nao liga", obs_source_get_name(fonte), mistura + 1);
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
