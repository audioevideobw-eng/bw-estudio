/*
obs-websocket
Copyright (C) 2016-2021 Stephane Lepin <stephane.lepin@gmail.com>
Copyright (C) 2020-2021 Kyle Manning <tt2468@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "RequestHandler.h"

/* BW Estudio (versao modificada): a midia de uma fonte da mesa e mexida pelo mesmo caminho da barra da mesa (pausa com
 * rampa de som, marca "entra a partir de" na previa, Repetir). O pedido pode trazer o nome da fonte da mesa ou o da
 * entrada de midia dentro dela. Quem responde e o comando "bw_midia" do programa; se ele disser que nao e midia da mesa
 * (resultado 0), o pedido segue igual ao do OBS. Nada de novo e aberto: e o mesmo servidor, neste PC, com senha. */
struct BwMidiaResposta {
	int resultado = 0;
	std::string entrada;
	bool repete = false;
	long long entraMs = 0;
};

static std::string BwNomeDoPedido(const Request &request)
{
	if (!request.RequestData.is_object())
		return "";
	if (request.RequestData.contains("inputName") && request.RequestData["inputName"].is_string())
		return request.RequestData["inputName"].get<std::string>();
	if (request.RequestData.contains("inputUuid") && request.RequestData["inputUuid"].is_string()) {
		std::string uuid = request.RequestData["inputUuid"].get<std::string>();
		OBSSourceAutoRelease fonte = obs_get_source_by_uuid(uuid.c_str());
		if (fonte)
			return obs_source_get_name(fonte);
	}
	return "";
}

static BwMidiaResposta BwMidia(const std::string &nome, const char *acao, long long ms)
{
	BwMidiaResposta r;
	if (nome.empty())
		return r;
	calldata_t cd = {0};
	calldata_set_string(&cd, "nome", nome.c_str());
	calldata_set_string(&cd, "acao", acao);
	calldata_set_int(&cd, "ms", ms);
	if (proc_handler_call(obs_get_proc_handler(), "bw_midia", &cd)) {
		r.resultado = (int)calldata_int(&cd, "resultado");
		const char *entrada = nullptr;
		if (calldata_get_string(&cd, "entrada", &entrada) && entrada)
			r.entrada = entrada;
		r.repete = calldata_bool(&cd, "repete");
		r.entraMs = calldata_int(&cd, "entra_ms");
	}
	calldata_free(&cd);
	return r;
}

bool IsMediaTimeValid(obs_source_t *input)
{
	auto mediaState = obs_source_media_get_state(input);
	return mediaState == OBS_MEDIA_STATE_PLAYING || mediaState == OBS_MEDIA_STATE_PAUSED;
}

/**
 * Gets the status of a media input.
 *
 * Media States:
 *
 * - `OBS_MEDIA_STATE_NONE`
 * - `OBS_MEDIA_STATE_PLAYING`
 * - `OBS_MEDIA_STATE_OPENING`
 * - `OBS_MEDIA_STATE_BUFFERING`
 * - `OBS_MEDIA_STATE_PAUSED`
 * - `OBS_MEDIA_STATE_STOPPED`
 * - `OBS_MEDIA_STATE_ENDED`
 * - `OBS_MEDIA_STATE_ERROR`
 *
 * @requestField ?inputName | String | Name of the media input
 * @requestField ?inputUuid | String | UUID of the media input
 *
 * @responseField mediaState    | String | State of the media input
 * @responseField mediaDuration | Number | Total duration of the playing media in milliseconds. `null` if not playing
 * @responseField mediaCursor   | Number | Position of the cursor in milliseconds. `null` if not playing
 *
 * @requestType GetMediaInputStatus
 * @complexity 2
 * @rpcVersion -1
 * @initialVersion 5.0.0
 * @api requests
 * @category media inputs
 */
RequestResult RequestHandler::GetMediaInputStatus(const Request &request)
{
	RequestStatus::RequestStatus statusCode;
	std::string comment;
	/* BW Estudio (versao modificada): aceita o nome da fonte da mesa e conta tambem o Repetir e a marca da previa */
	BwMidiaResposta bw = BwMidia(BwNomeDoPedido(request), "ler", 0);
	if (bw.resultado == 2)
		return RequestResult::Error(RequestStatus::InvalidResourceType, "This source of the BW mixer is not a media file.");
	OBSSourceAutoRelease input;
	if (bw.resultado == 1 && !bw.entrada.empty())
		input = obs_get_source_by_name(bw.entrada.c_str());
	if (!input) {
		bw.resultado = 0;
		input = request.AcquireInput(statusCode, comment);
	}
	if (!input)
		return RequestResult::Error(statusCode, comment);

	json responseData;
	responseData["mediaState"] = obs_source_media_get_state(input);
	if (bw.resultado == 1) {
		responseData["bwRepete"] = bw.repete;
		responseData["bwEntraMs"] = bw.entraMs;
	}

	if (IsMediaTimeValid(input)) {
		responseData["mediaDuration"] = obs_source_media_get_duration(input);
		responseData["mediaCursor"] = obs_source_media_get_time(input);
	} else {
		responseData["mediaDuration"] = nullptr;
		responseData["mediaCursor"] = nullptr;
	}

	return RequestResult::Success(responseData);
}

/**
 * Sets the cursor position of a media input.
 *
 * This request does not perform bounds checking of the cursor position.
 *
 * @requestField ?inputName  | String | Name of the media input
 * @requestField ?inputUuid  | String | UUID of the media input
 * @requestField mediaCursor | Number | New cursor position to set | >= 0
 *
 * @requestType SetMediaInputCursor
 * @complexity 2
 * @rpcVersion -1
 * @initialVersion 5.0.0
 * @api requests
 * @category media inputs
 */
RequestResult RequestHandler::SetMediaInputCursor(const Request &request)
{
	RequestStatus::RequestStatus statusCode;
	std::string comment;
	/* BW Estudio (versao modificada): midia da mesa vai ao ponto pelo caminho da barra da mesa (abre se estava fechada;
	 * na previa, parada, o ponto vira a marca de onde ela entra) */
	if (request.RequestData.is_object() && request.RequestData.contains("mediaCursor") &&
	    request.RequestData["mediaCursor"].is_number() && request.RequestData["mediaCursor"].get<double>() >= 0) {
		BwMidiaResposta bw = BwMidia(BwNomeDoPedido(request), "ir", (long long)request.RequestData["mediaCursor"].get<double>());
		if (bw.resultado == 1)
			return RequestResult::Success();
		if (bw.resultado == 2)
			return RequestResult::Error(RequestStatus::InvalidResourceType,
						    "This source of the BW mixer is not a media file.");
	}
	OBSSourceAutoRelease input = request.AcquireInput(statusCode, comment);
	if (!(input && request.ValidateNumber("mediaCursor", statusCode, comment, 0)))
		return RequestResult::Error(statusCode, comment);

	if (!IsMediaTimeValid(input))
		return RequestResult::Error(RequestStatus::InvalidResourceState,
					    "The media input must be playing or paused in order to set the cursor position.");

	int64_t mediaCursor = request.RequestData["mediaCursor"];

	// Yes, we're setting the time without checking if it's valid. Can't baby everything.
	obs_source_media_set_time(input, mediaCursor);

	return RequestResult::Success();
}

/**
 * Offsets the current cursor position of a media input by the specified value.
 *
 * This request does not perform bounds checking of the cursor position.
 *
 * @requestField ?inputName        | String | Name of the media input
 * @requestField ?inputUuid        | String | UUID of the media input
 * @requestField mediaCursorOffset | Number | Value to offset the current cursor position by | None
 *
 * @requestType OffsetMediaInputCursor
 * @complexity 2
 * @rpcVersion -1
 * @initialVersion 5.0.0
 * @api requests
 * @category media inputs
 */
RequestResult RequestHandler::OffsetMediaInputCursor(const Request &request)
{
	RequestStatus::RequestStatus statusCode;
	std::string comment;
	/* BW Estudio (versao modificada): o mesmo, andando para a frente ou para tras a partir de onde a midia da mesa esta */
	if (request.RequestData.is_object() && request.RequestData.contains("mediaCursorOffset") &&
	    request.RequestData["mediaCursorOffset"].is_number()) {
		BwMidiaResposta bw =
			BwMidia(BwNomeDoPedido(request), "andar", (long long)request.RequestData["mediaCursorOffset"].get<double>());
		if (bw.resultado == 1)
			return RequestResult::Success();
		if (bw.resultado == 2)
			return RequestResult::Error(RequestStatus::InvalidResourceType,
						    "This source of the BW mixer is not a media file.");
	}
	OBSSourceAutoRelease input = request.AcquireInput(statusCode, comment);
	if (!(input && request.ValidateNumber("mediaCursorOffset", statusCode, comment)))
		return RequestResult::Error(statusCode, comment);

	if (!IsMediaTimeValid(input))
		return RequestResult::Error(RequestStatus::InvalidResourceState,
					    "The media input must be playing or paused in order to set the cursor position.");

	int64_t mediaCursorOffset = request.RequestData["mediaCursorOffset"];
	int64_t mediaCursor = obs_source_media_get_time(input) + mediaCursorOffset;

	if (mediaCursor < 0)
		mediaCursor = 0;

	obs_source_media_set_time(input, mediaCursor);

	return RequestResult::Success();
}

/**
 * Triggers an action on a media input.
 *
 * @requestField ?inputName  | String | Name of the media input
 * @requestField ?inputUuid  | String | UUID of the media input
 * @requestField mediaAction | String | Identifier of the `ObsMediaInputAction` enum
 *
 * @requestType TriggerMediaInputAction
 * @complexity 2
 * @rpcVersion -1
 * @initialVersion 5.0.0
 * @api requests
 * @category media inputs
 */
RequestResult RequestHandler::TriggerMediaInputAction(const Request &request)
{
	RequestStatus::RequestStatus statusCode;
	std::string comment;
	/* BW Estudio (versao modificada): tocar, pausar e voltar ao comeco de uma midia da mesa passam pela barra da mesa
	 * (a pausa no ar cala o som com rampa, sem estalo). Repetir nao existe no OBS: sao duas acoes nossas, que so valem
	 * para midia da mesa. Parar, em midia da mesa, pausa com rampa e volta ao comeco (a imagem nao some). Proxima e anterior ficam como no OBS. */
	if (request.RequestData.is_object() && request.RequestData.contains("mediaAction") &&
	    request.RequestData["mediaAction"].is_string()) {
		const std::string pedida = request.RequestData["mediaAction"].get<std::string>();
		const char *acao = nullptr;
		if (pedida == "OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY")
			acao = "tocar";
		else if (pedida == "OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE")
			acao = "pausar";
		else if (pedida == "OBS_WEBSOCKET_MEDIA_INPUT_ACTION_RESTART")
			acao = "inicio";
		else if (pedida == "OBS_WEBSOCKET_MEDIA_INPUT_ACTION_STOP")
			acao = "parar"; /* em midia da mesa, parar nao descarrega: pausa com rampa e volta ao comeco */
		else if (pedida == "BW_MEDIA_INPUT_ACTION_REPEAT_ON")
			acao = "repetir_ligar";
		else if (pedida == "BW_MEDIA_INPUT_ACTION_REPEAT_OFF")
			acao = "repetir_desligar";
		if (acao) {
			BwMidiaResposta bw = BwMidia(BwNomeDoPedido(request), acao, 0);
			if (bw.resultado == 1)
				return RequestResult::Success();
			if (bw.resultado == 2 || pedida.rfind("BW_", 0) == 0)
				return RequestResult::Error(RequestStatus::InvalidResourceType,
							    "This action needs a media file source of the BW mixer.");
		}
	}
	OBSSourceAutoRelease input = request.AcquireInput(statusCode, comment);
	if (!(input && request.ValidateString("mediaAction", statusCode, comment)))
		return RequestResult::Error(statusCode, comment);

	enum ObsMediaInputAction mediaAction = request.RequestData["mediaAction"];

	switch (mediaAction) {
	default:
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_NONE:
		return RequestResult::Error(RequestStatus::InvalidRequestField,
					    "You have specified an invalid media input action.");
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY:
		// Shoutout to whoever implemented this API call like this
		obs_source_media_play_pause(input, false);
		break;
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE:
		obs_source_media_play_pause(input, true);
		break;
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_STOP:
		obs_source_media_stop(input);
		break;
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_RESTART:
		// I'm only implementing this because I'm nice. I think its a really dumb action.
		obs_source_media_restart(input);
		break;
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_NEXT:
		obs_source_media_next(input);
		break;
	case OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PREVIOUS:
		obs_source_media_previous(input);
		break;
	}

	return RequestResult::Success();
}
