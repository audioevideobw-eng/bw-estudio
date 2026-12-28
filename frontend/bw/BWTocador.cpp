#include "BWTocador.hpp"
#include "BWMidia.hpp"
#include <obs-frontend-api.h>
#include "BWVideos.hpp"
#include "BWFontes.hpp"
#include "BWSessao.hpp"

#include <callback/calldata.h>
#include <callback/proc.h>
#include <util/platform.h>

#include <QAbstractButton>
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <vector>
#include <cmath>

/* ------------------------------------------------------------------------- */
/* a rampa de som: desce em 10 ms, fica calada 150 ms de relógio e volta a subir sozinha em 10 ms quando houver som.
 * Como a mídia pausada não entrega som, a subida acontece na hora em que ela volta a tocar: sem estalo nas duas pontas.
 * Passado o prazo ela nunca segura o som: não existe como a mídia ficar muda por esquecimento. */

namespace {

struct Rampa {
	std::atomic<uint64_t> caladaAte{0};
	/* a mídia vai voltar a tocar: o som recomeça do zero e sobe em 10 ms, mesmo que a descida não tenha chegado a
	 * acontecer (a mídia pode ter parado antes de entregar o bloco seguinte: rodada 52065149861, estalo na volta) */
	std::atomic<bool> doZero{false};
	float ganho = 1.0f;
};

const char *RampaNome(void *)
{
	return "BW rampa de pausa";
}

void *RampaCriar(obs_data_t *, obs_source_t *)
{
	return new Rampa();
}

void RampaDestruir(void *dados)
{
	delete static_cast<Rampa *>(dados);
}

struct obs_audio_data *RampaSom(void *dados, struct obs_audio_data *som)
{
	Rampa *rampa = static_cast<Rampa *>(dados);
	if (!rampa || !som || !som->frames) {
		return som;
	}
	if (rampa->doZero.exchange(false)) {
		rampa->ganho = 0.0f;
	}
	const float alvo = os_gettime_ns() < rampa->caladaAte.load() ? 0.0f : 1.0f;
	if (alvo == 1.0f && rampa->ganho >= 1.0f) {
		return som;
	}
	const float passo = 1.0f / 480.0f; /* 10 ms em 48 kHz */
	float ganho = rampa->ganho;
	for (uint32_t i = 0; i < som->frames; i++) {
		if (ganho < alvo) {
			ganho = std::min(alvo, ganho + passo);
		} else if (ganho > alvo) {
			ganho = std::max(alvo, ganho - passo);
		}
		for (size_t plano = 0; plano < MAX_AV_PLANES; plano++) {
			if (som->data[plano]) {
				reinterpret_cast<float *>(som->data[plano])[i] *= ganho;
			}
		}
	}
	rampa->ganho = ganho;
	return som;
}

const char *const NOME_DA_RAMPA = "BW rampa de pausa";

/* pede a descida do som desta mídia; cria o filtro na primeira vez */
void Calar(obs_source_t *entrada)
{
	if (!entrada) {
		return;
	}
	OBSSourceAutoRelease filtro = obs_source_get_filter_by_name(entrada, NOME_DA_RAMPA);
	if (!filtro) {
		filtro = obs_source_create_private("bw_rampa", NOME_DA_RAMPA, nullptr);
		if (!filtro) {
			return;
		}
		obs_source_filter_add(entrada, filtro);
	}
	Rampa *rampa = static_cast<Rampa *>(obs_obj_get_data(filtro));
	if (rampa) {
		rampa->caladaAte.store(os_gettime_ns() + 200000000ULL);
	}
}

/* a mídia vai voltar a tocar (ou recomeçar): solta o som, que sobe do zero em 10 ms */
void Soltar(obs_source_t *entrada, bool doZero = false)
{
	if (!entrada) {
		return;
	}
	OBSSourceAutoRelease filtro = obs_source_get_filter_by_name(entrada, NOME_DA_RAMPA);
	if (filtro) {
		Rampa *rampa = static_cast<Rampa *>(obs_obj_get_data(filtro));
		if (rampa) {
			rampa->caladaAte.store(0);
			if (doZero) {
				rampa->doZero.store(true);
			}
		}
	}
}

void Marcar(obs_source_t *cena, obs_source_t *entrada, qint64 ms)
{
	if (!cena || !entrada) {
		return;
	}
	if (ms < 0) {
		ms = 0;
	}
	OBSDataAutoRelease privado = obs_source_get_private_settings(cena);
	const qint64 antes = obs_data_get_int(privado, "bw_entra_ms");
	if (antes == ms) {
		return;
	}
	obs_data_set_int(privado, "bw_entra_ms", ms);
	/* com marca, a mídia NÃO recomeça ao entrar no ar: ela continua do ponto em que foi parada na prévia */
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "restart_on_activate", ms == 0);
	obs_source_update(entrada, ajustes);
	if (ms > 0) {
		blog(LOG_INFO, "[BW tocador] '%s' entra a partir de %lld ms", obs_source_get_name(cena), (long long)ms);
	} else {
		blog(LOG_INFO, "[BW tocador] '%s' volta a entrar do comeco", obs_source_get_name(cena));
	}
}

/* roda mais tarde, se a cena e a mídia ainda existirem */
void Depois(int ms, obs_source_t *cena, obs_source_t *entrada, std::function<void(obs_source_t *, obs_source_t *)> acao)
{
	OBSWeakSource cenaFraca = OBSGetWeakRef(cena);
	OBSWeakSource entradaFraca = OBSGetWeakRef(entrada);
	QTimer::singleShot(ms, qApp, [cenaFraca, entradaFraca, acao]() {
		OBSSource c = OBSGetStrongRef(cenaFraca);
		OBSSource e = OBSGetStrongRef(entradaFraca);
		if (c && e) {
			acao(c, e);
		}
	});
}

bool Aberta(obs_media_state estado);

/* Item 4 (27/12): o controle remoto (só neste PC, com senha) mexe na mídia PELO MESMO caminho da barra da mesa:
 * pausar com a rampa de som, voltar ao começo, ir a um ponto, Repetir, e a marca "entra a partir de" na prévia.
 * O servidor do controle remoto chama este comando com o nome que veio no pedido: o da fonte da mesa, ou o da entrada
 * de mídia que está dentro dela.
 *   resultado: 0 = não é mídia da mesa (o pedido segue como no OBS); 1 = feito; 2 = é fonte da mesa, mas não é mídia
 *   acao: ler, tocar, pausar, inicio, ir (ms), andar (ms a mais ou a menos), repetir_ligar, repetir_desligar */
/* dúvida 14 (líder, 28/12): com o programa fechando, o pedido de fora é recusado em vez de esperar a linha da tela */
std::atomic<bool> gFechando{false};

void OuvirOFechamento(enum obs_frontend_event evento, void *)
{
	if (evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN || evento == OBS_FRONTEND_EVENT_EXIT) {
		gFechando.store(true);
	}
}

void ControleDaMidia(void *, calldata_t *cd)
{
	if (gFechando.load()) {
		calldata_set_int(cd, "resultado", 2);
		calldata_set_string(cd, "entrada", "");
		calldata_set_bool(cd, "repete", false);
		calldata_set_int(cd, "entra_ms", 0);
		return;
	}
	const char *nomeCru = nullptr, *acaoCrua = nullptr;
	calldata_get_string(cd, "nome", &nomeCru);
	calldata_get_string(cd, "acao", &acaoCrua);
	const QByteArray nome(nomeCru ? nomeCru : ""), acao(acaoCrua ? acaoCrua : "");
	const long long ms = calldata_int(cd, "ms");

	struct Resposta {
		int resultado = 0;
		QByteArray entrada;
		bool repete = false;
		long long entraMs = 0;
	} r;
	auto fazer = [&r, nome, acao, ms]() {
		if (gFechando.load()) {
			r.resultado = 2;
			return;
		}
		OBSSourceAutoRelease achada = obs_get_source_by_name(nome.constData());
		if (!achada) {
			return;
		}
		OBSSource cena;
		const bool eCena = obs_scene_from_source(achada) != nullptr;
		if (eCena) {
			cena = achada.Get();
		} else {
			struct Busca {
				obs_source_t *entrada;
				OBSSource cena;
			} busca = {achada.Get(), nullptr};
			obs_enum_scenes(
				[](void *dados, obs_source_t *umaCena) {
					Busca *b = static_cast<Busca *>(dados);
					const BWMidia::DaCena lida = BWMidia::Ler(umaCena);
					if (lida.entrada.Get() == b->entrada) {
						b->cena = umaCena;
						return false;
					}
					return true;
				},
				&busca);
			cena = busca.cena;
		}
		if (!cena) {
			return;
		}
		const BWTocador::Estado e = BWTocador::Ler(cena);
		if (!e.midia) {
			r.resultado = eCena ? 2 : 0;
			return;
		}
		if (acao == "tocar") {
			if (!e.tocando) {
				BWTocador::TocarPausar(cena);
			}
		} else if (acao == "pausar") {
			if (e.tocando) {
				BWTocador::TocarPausar(cena);
			}
		} else if (acao == "parar") {
			/* dúvida 13 (líder, 28/12): "Parar" de fora não descarrega a mídia (a imagem sumiria do ar): pausa com a
			 * rampa e volta ao começo */
			if (e.tocando) {
				BWTocador::TocarPausar(cena);
			}
			BWTocador::IrPara(cena, 0);
		} else if (acao == "inicio") {
			BWTocador::Inicio(cena);
		} else if (acao == "ir") {
			BWTocador::IrPara(cena, ms);
		} else if (acao == "andar") {
			BWTocador::IrPara(cena, e.posMs + ms);
		} else if (acao == "repetir_ligar" || acao == "repetir_desligar") {
			BWTocador::Repetir(cena, acao == "repetir_ligar");
		} else if (acao != "ler") {
			return;
		}
		if (acao != "ler") {
			blog(LOG_INFO, "[BW tocador] controle remoto: %s em '%s' (%s)", acao.constData(), obs_source_get_name(cena),
			     e.noAr ? "NO AR" : "fora do ar");
		}
		const BWMidia::DaCena lida = BWMidia::Ler(cena);
		const BWTocador::Estado depois = BWTocador::Ler(cena);
		r.resultado = 1;
		r.entrada = lida.entrada ? QByteArray(obs_source_get_name(lida.entrada)) : QByteArray();
		r.repete = depois.repete;
		r.entraMs = depois.entraMs;
	};
	/* o pedido chega na linha do servidor; a mídia da mesa (relógios, marca, rampa) é mexida na linha da tela */
	if (QThread::currentThread() == qApp->thread()) {
		fazer();
	} else {
		QMetaObject::invokeMethod(qApp, fazer, Qt::BlockingQueuedConnection);
	}
	calldata_set_int(cd, "resultado", r.resultado);
	calldata_set_string(cd, "entrada", r.entrada.constData());
	calldata_set_bool(cd, "repete", r.repete);
	calldata_set_int(cd, "entra_ms", r.entraMs);
}

bool Aberta(obs_media_state estado)
{
	return estado == OBS_MEDIA_STATE_PLAYING || estado == OBS_MEDIA_STATE_PAUSED;
}

} // namespace

namespace BWTocador {

void Registrar()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;

	static struct obs_source_info info = {};
	info.id = "bw_rampa";
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_CAP_DISABLED;
	info.get_name = RampaNome;
	info.create = RampaCriar;
	info.destroy = RampaDestruir;
	info.filter_audio = RampaSom;
	obs_register_source(&info);

	obs_frontend_add_event_callback(OuvirOFechamento, nullptr);
	proc_handler_add(obs_get_proc_handler(),
			 "void bw_midia(in string nome, in string acao, in int ms, out int resultado, out string entrada, out bool repete, out int entra_ms)",
			 ControleDaMidia, nullptr);
}

QString Relogio(qint64 ms)
{
	if (ms < 0) {
		ms = 0;
	}
	const qint64 s = ms / 1000;
	if (s >= 3600) {
		return QString("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
	}
	return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

/* a cena é a fonte "Vídeos"? Então quem toca é o motor da lista */
static BWVideos *DaLista(obs_source_t *cena)
{
	BWVideos *motor = BWVideos::Motor();
	return motor && cena && motor->Cena().Get() == cena ? motor : nullptr;
}

/* a cena é uma janela de outro programa? Devolve qual ("chrome"); vazio se não é */
static QString DaJanela(obs_source_t *cena, bool *noAr = nullptr)
{
	if (!cena) {
		return QString();
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
	if (!tipo || strcmp(tipo, "window_capture") != 0) {
		return QString();
	}
	if (noAr) {
		*noAr = obs_source_active(cena);
	}
	return BWAdicionarFonte::ProgramaDaJanela(obs_data_get_string(guardado, "bw_fonte_chave"));
}

Estado Ler(obs_source_t *cena)
{
	Estado e;
	if (!cena) {
		return e;
	}
	if (BWVideos *lista = DaLista(cena)) {
		const obs_media_state estado = lista->Estado();
		e.midia = lista->Atual() >= 0;
		e.lista = true;
		e.noAr = lista->NoAr();
		e.tocando = estado == OBS_MEDIA_STATE_PLAYING || estado == OBS_MEDIA_STATE_OPENING || estado == OBS_MEDIA_STATE_BUFFERING;
		e.pausada = estado == OBS_MEDIA_STATE_PAUSED;
		e.acabou = estado == OBS_MEDIA_STATE_ENDED;
		e.durMs = std::max<int64_t>(0, lista->DuracaoMs());
		e.posMs = Aberta(estado) ? std::clamp<qint64>(lista->TempoMs(), 0, std::max<qint64>(0, e.durMs)) : (e.acabou ? e.durMs : 0);
		return e;
	}
	bool janelaNoAr = false;
	const QString programa = DaJanela(cena, &janelaNoAr);
	if (!programa.isEmpty()) {
		const BWSessao::Estado s = BWSessao::Ler(programa);
		e.midia = s.existe;
		e.janela = true;
		e.noAr = janelaNoAr;
		e.tocando = s.tocando;
		e.pausada = s.existe && !s.tocando;
		e.posMs = s.posMs;
		e.durMs = s.podeIr ? s.durMs : 0; /* sem duração a linha do tempo fica apagada: o programa não deixa ir a um ponto */
		return e;
	}
	const BWMidia::DaCena lida = BWMidia::Ler(cena);
	if (!lida.entrada || (lida.tipo != BWMidia::Video && lida.tipo != BWMidia::Audio)) {
		return e;
	}
	e.midia = true;
	e.noAr = obs_source_active(lida.entrada);
	const obs_media_state estado = obs_source_media_get_state(lida.entrada);
	e.tocando = estado == OBS_MEDIA_STATE_PLAYING || estado == OBS_MEDIA_STATE_OPENING || estado == OBS_MEDIA_STATE_BUFFERING;
	e.pausada = estado == OBS_MEDIA_STATE_PAUSED;
	e.acabou = estado == OBS_MEDIA_STATE_ENDED;
	e.durMs = obs_source_media_get_duration(lida.entrada);
	if (e.durMs <= 0 && BWCapas::Motor()) {
		e.durMs = BWCapas::Motor()->Pedir(lida.caminho, lida.tipo).duracaoMs;
	}
	if (Aberta(estado)) {
		e.posMs = obs_source_media_get_time(lida.entrada);
	} else if (e.acabou) {
		e.posMs = e.durMs;
	}
	if (e.durMs > 0 && e.posMs > e.durMs) {
		e.posMs = e.durMs;
	}
	OBSDataAutoRelease ajustes = obs_source_get_settings(lida.entrada);
	e.repete = obs_data_get_bool(ajustes, "looping");
	OBSDataAutoRelease privado = obs_source_get_private_settings(cena);
	e.entraMs = obs_data_get_int(privado, "bw_entra_ms");
	return e;
}

void TocarPausar(obs_source_t *cena)
{
	if (const QString programa = DaJanela(cena); !programa.isEmpty()) {
		BWSessao::TocarPausar(programa);
		return;
	}
	if (BWVideos *lista = DaLista(cena)) {
		const obs_media_state estado = lista->Estado();
		if (estado == OBS_MEDIA_STATE_PLAYING) {
			lista->Pausar(true);
		} else if (estado == OBS_MEDIA_STATE_PAUSED) {
			lista->Pausar(false);
		} else {
			lista->Tocar();
		}
		return;
	}
	const BWMidia::DaCena lida = BWMidia::Ler(cena);
	if (!cena || !lida.entrada || (lida.tipo != BWMidia::Video && lida.tipo != BWMidia::Audio)) {
		return;
	}
	obs_source_t *entrada = lida.entrada;
	const bool noAr = obs_source_active(entrada);
	const obs_media_state estado = obs_source_media_get_state(entrada);
	const char *nome = obs_source_get_name(cena);

	if (noAr) {
		if (estado == OBS_MEDIA_STATE_PLAYING) {
			/* o som desce primeiro (10 ms), a mídia para logo depois: o quadro fica parado no ar, sem estalo */
			Calar(entrada);
			Depois(80, cena, entrada, [](obs_source_t *, obs_source_t *e) { obs_source_media_play_pause(e, true); });
			blog(LOG_INFO, "[BW tocador] NO AR: '%s' pausada (quadro parado, som calado com rampa)", nome);
		} else if (estado == OBS_MEDIA_STATE_PAUSED) {
			Soltar(entrada, true);
			obs_source_media_play_pause(entrada, false);
			blog(LOG_INFO, "[BW tocador] NO AR: '%s' voltou a tocar", nome);
		} else {
			Soltar(entrada);
			obs_source_media_restart(entrada);
			blog(LOG_INFO, "[BW tocador] NO AR: '%s' toca do comeco", nome);
		}
		return;
	}

	if (estado == OBS_MEDIA_STATE_PLAYING) {
		const qint64 onde = obs_source_media_get_time(entrada);
		obs_source_media_play_pause(entrada, true);
		Marcar(cena, entrada, onde);
		blog(LOG_INFO, "[BW tocador] PREVIA: '%s' parada em %lld ms", nome, (long long)onde);
	} else if (estado == OBS_MEDIA_STATE_PAUSED) {
		Marcar(cena, entrada, 0);
		obs_source_media_play_pause(entrada, false);
		blog(LOG_INFO, "[BW tocador] PREVIA: '%s' voltou a tocar", nome);
	} else {
		Marcar(cena, entrada, 0);
		obs_source_media_restart(entrada);
		blog(LOG_INFO, "[BW tocador] PREVIA: '%s' toca do comeco (nao vai ao ar nem para a gravacao)", nome);
	}
}

void IrPara(obs_source_t *cena, qint64 ms)
{
	if (const QString programa = DaJanela(cena); !programa.isEmpty()) {
		BWSessao::IrPara(programa, std::max<qint64>(0, ms));
		return;
	}
	if (BWVideos *lista = DaLista(cena)) {
		OBSSource entrada = lista->Entrada();
		if (entrada && Aberta(lista->Estado())) {
			obs_source_media_set_time(entrada, std::max<qint64>(0, ms));
			blog(LOG_INFO, "[BW tocador] lista de videos vai para %lld ms", (long long)ms);
		}
		return;
	}
	const BWMidia::DaCena lida = BWMidia::Ler(cena);
	if (!cena || !lida.entrada || (lida.tipo != BWMidia::Video && lida.tipo != BWMidia::Audio)) {
		return;
	}
	obs_source_t *entrada = lida.entrada;
	const bool noAr = obs_source_active(entrada);
	const obs_media_state estado = obs_source_media_get_state(entrada);
	if (ms < 0) {
		ms = 0;
	}
	blog(LOG_INFO, "[BW tocador] %s: '%s' vai para %lld ms", noAr ? "NO AR" : "PREVIA", obs_source_get_name(cena), (long long)ms);

	if (Aberta(estado)) {
		obs_source_media_set_time(entrada, ms);
		if (!noAr && estado == OBS_MEDIA_STATE_PAUSED) {
			Marcar(cena, entrada, ms);
		}
		return;
	}
	/* a mídia estava fechada (parada ou acabada): abre, e só depois vai ao ponto. As ações de mídia do OBS entram numa
	 * fila que anda a cada quadro; por isso o ponto é pedido um instante depois. */
	if (noAr) {
		Soltar(entrada);
		obs_source_media_restart(entrada);
		Depois(220, cena, entrada, [ms](obs_source_t *, obs_source_t *e) { obs_source_media_set_time(e, ms); });
		return;
	}
	obs_source_media_restart(entrada);
	Depois(220, cena, entrada, [ms](obs_source_t *c, obs_source_t *e) {
		if (obs_source_active(e)) {
			return; /* foi para o ar nesse meio tempo: não se pausa o que está no ar */
		}
		obs_source_media_play_pause(e, true);
		obs_source_media_set_time(e, ms);
		Marcar(c, e, ms);
	});
}

void Inicio(obs_source_t *cena)
{
	if (DaLista(cena) || !DaJanela(cena).isEmpty()) {
		IrPara(cena, 0);
		return;
	}
	const BWMidia::DaCena lida = BWMidia::Ler(cena);
	if (!cena || !lida.entrada || (lida.tipo != BWMidia::Video && lida.tipo != BWMidia::Audio)) {
		return;
	}
	obs_source_t *entrada = lida.entrada;
	if (obs_source_active(entrada)) {
		Soltar(entrada);
		obs_source_media_restart(entrada);
		blog(LOG_INFO, "[BW tocador] NO AR: '%s' voltou ao inicio", obs_source_get_name(cena));
		return;
	}
	Marcar(cena, entrada, 0);
	if (Aberta(obs_source_media_get_state(entrada))) {
		obs_source_media_stop(entrada);
	}
	blog(LOG_INFO, "[BW tocador] PREVIA: '%s' voltou ao inicio (marca apagada)", obs_source_get_name(cena));
}

void Repetir(obs_source_t *cena, bool repetir)
{
	BWMidia::DefinirRepetir(cena, repetir);
}

OBSScene CriarEnsaio(obs_source_t *cena, bool repetir)
{
	obs_scene_t *deVerdade = cena ? obs_scene_from_source(cena) : nullptr;
	if (!deVerdade) {
		return OBSScene();
	}
	OBSSceneAutoRelease nova = obs_scene_duplicate(deVerdade, obs_source_get_name(cena), OBS_SCENE_DUP_PRIVATE_REFS);
	if (!nova) {
		return OBSScene();
	}
	obs_source_t *fonte = obs_scene_get_source(nova);
	OBSDataAutoRelease privado = obs_source_get_private_settings(fonte);
	obs_data_set_int(privado, "bw_entra_ms", 0);
	const BWMidia::DaCena lida = BWMidia::Ler(fonte);
	if (!lida.entrada) {
		return OBSScene(nova.Get());
	}

	/* o programa nunca duplica mídia ao copiar uma cena: usa a mesma. A do ensaio é aberta aqui, com o mesmo arquivo. */
	OBSDataAutoRelease ajustes = obs_data_create();
	OBSDataAutoRelease dela = obs_source_get_settings(lida.entrada);
	obs_data_apply(ajustes, dela);
	obs_data_set_bool(ajustes, "looping", repetir);
	obs_data_set_bool(ajustes, "restart_on_activate", true);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	obs_data_set_bool(ajustes, "clear_on_media_end", false); /* acabou: fica o último quadro */
	OBSSourceAutoRelease outra =
		obs_source_create_private(obs_source_get_id(lida.entrada), obs_source_get_name(lida.entrada), ajustes);
	if (!outra) {
		return OBSScene();
	}
	obs_source_set_muted(outra, true);
	obs_source_copy_filters(outra, lida.entrada);
	OBSDataAutoRelease particularDela = obs_source_get_private_settings(lida.entrada);
	OBSDataAutoRelease particular = obs_source_get_private_settings(outra);
	obs_data_apply(particular, particularDela);

	struct Busca {
		obs_source_t *velha;
		std::vector<OBSSceneItem> itens;
	} busca = {lida.entrada, {}};
	obs_scene_enum_items(
		nova,
		[](obs_scene_t *, obs_sceneitem_t *item, void *dados) {
			Busca *b = static_cast<Busca *>(dados);
			if (obs_sceneitem_get_source(item) == b->velha) {
				b->itens.push_back(item);
			}
			return true;
		},
		&busca);
	for (OBSSceneItem &velho : busca.itens) {
		obs_sceneitem_t *novo = obs_scene_add(nova, outra);
		if (!novo) {
			continue;
		}
		struct obs_transform_info lugar = {};
		struct obs_sceneitem_crop corte = {};
		obs_sceneitem_get_info2(velho, &lugar);
		obs_sceneitem_get_crop(velho, &corte);
		const int ordem = obs_sceneitem_get_order_position(velho);
		obs_sceneitem_defer_update_begin(novo);
		obs_sceneitem_set_info2(novo, &lugar);
		obs_sceneitem_set_crop(novo, &corte);
		obs_sceneitem_set_scale_filter(novo, obs_sceneitem_get_scale_filter(velho));
		obs_sceneitem_defer_update_end(novo);
		obs_sceneitem_set_visible(novo, obs_sceneitem_visible(velho));
		obs_sceneitem_remove(velho);
		obs_sceneitem_set_order_position(novo, ordem);
	}
	return OBSScene(nova.Get());
}

QString AssinaturaDoEnsaio(obs_source_t *cena)
{
	if (!cena) {
		return QString();
	}
	OBSDataAutoRelease privado = obs_source_get_private_settings(cena);
	OBSDataAutoRelease ajuste = obs_data_get_obj(privado, "bw_ajuste");
	return BWMidia::Ler(cena).caminho + '|' + QString::fromUtf8(ajuste ? obs_data_get_json(ajuste) : "");
}

void AntesDeEntrar(obs_source_t *cena, qint64 marcaDoEnsaio)
{
	if (!cena) {
		return;
	}
	if (BWVideos *lista = DaLista(cena)) {
		if (lista->NoAr()) {
			/* a lista já está no ar: o vídeo entra de novo, do jeito que a regra dele manda em "Ao entrar" */
			const int marcado = lista->Proximo_();
			blog(LOG_INFO, "[BW tocador] a lista de videos ja estava no ar: entra de novo");
			lista->Escolher(marcado >= 0 ? marcado : lista->Atual(), true, true);
		}
		return;
	}
	const BWMidia::DaCena lida = BWMidia::Ler(cena);
	if (!lida.entrada || (lida.tipo != BWMidia::Video && lida.tipo != BWMidia::Audio)) {
		return;
	}
	obs_source_t *entrada = lida.entrada;
	if (obs_source_active(entrada)) {
		/* D1: já está no ar (tocando ou acabada): recomeça */
		Soltar(entrada, true);
		/* o tocador já parte do ponto: o começo do vídeo não aparece no ar. Do zero também passa por aqui (1 ms cai no
		 * primeiro quadro), porque assim a imagem que está no ar fica até chegar a nova, sem piscar preto. */
		calldata_t cd = {};
		calldata_set_int(&cd, "ms", std::max<qint64>(1, marcaDoEnsaio));
		proc_handler_call(obs_source_get_proc_handler(entrada), "bw_comecar_em", &cd);
		calldata_free(&cd);
		if (marcaDoEnsaio > 0) {
			blog(LOG_INFO, "[BW tocador] '%s' ja estava no ar: corta de novo a partir de %lld ms", obs_source_get_name(cena),
			     (long long)marcaDoEnsaio);
		}
		BWMidia::TocarDoComeco(cena);
		return;
	}
	OBSDataAutoRelease privado = obs_source_get_private_settings(cena);
	const qint64 marca = obs_data_get_int(privado, "bw_entra_ms");
	if (marca <= 0) {
		return; /* entra do começo: a própria mídia recomeça ao entrar no ar */
	}
	/* com marca: a mídia está parada no ponto e NÃO recomeça ao entrar. Um instante depois de entrar, toca dali. */
	Depois(30, cena, entrada, [marca](obs_source_t *c, obs_source_t *e) {
		if (!obs_source_active(e)) {
			return; /* o corte não aconteceu: a marca continua valendo */
		}
		Soltar(e);
		if (obs_source_media_get_state(e) == OBS_MEDIA_STATE_PAUSED) {
			obs_source_media_play_pause(e, false);
		} else {
			/* evento reaberto: a marca veio guardada, mas a mídia ainda não tinha sido aberta */
			obs_source_media_restart(e);
			Depois(220, c, e, [marca](obs_source_t *, obs_source_t *e2) { obs_source_media_set_time(e2, marca); });
		}
		blog(LOG_INFO, "[BW tocador] '%s' entrou no ar a partir de %lld ms (marca da previa)", obs_source_get_name(c),
		     (long long)marca);
		Marcar(c, e, 0); /* a marca vale para uma entrada */
	});
}

} // namespace BWTocador

/* ------------------------------------------------------------------------- */
/* a barra                                                                   */

/* botão de 36 x 32 com o desenho feito por nós (início, tocar, pausar): não depende de letra de símbolo */
class BWIconeDaMidia : public QAbstractButton {
public:
	enum Desenho { Inicio, Tocar, Pausar };

	explicit BWIconeDaMidia(Desenho desenho_, QWidget *parent = nullptr) : QAbstractButton(parent), desenho(desenho_)
	{
		setFixedSize(36, 32);
		setCursor(Qt::PointingHandCursor);
		setFocusPolicy(Qt::NoFocus); /* Espaço e Enter são da mesa, nunca de um botão */
	}
	void Definir(Desenho novo)
	{
		if (novo != desenho) {
			desenho = novo;
			update();
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(QPen(QColor(isDown() ? "#FFB547" : "#4A5060"), 1));
		p.setBrush(QColor(underMouse() ? "#1A1F2A" : "#12151D"));
		p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1.0, height() - 1.0), 6, 6);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(isEnabled() ? "#F5F1EA" : "#5A6070"));
		const double cx = width() / 2.0, cy = height() / 2.0;
		if (desenho == Pausar) {
			p.drawRect(QRectF(cx - 6, cy - 7, 4, 14));
			p.drawRect(QRectF(cx + 2, cy - 7, 4, 14));
		} else if (desenho == Tocar) {
			QPainterPath seta;
			seta.moveTo(cx - 5, cy - 7);
			seta.lineTo(cx + 7, cy);
			seta.lineTo(cx - 5, cy + 7);
			seta.closeSubpath();
			p.drawPath(seta);
		} else {
			p.drawRect(QRectF(cx - 7, cy - 7, 3, 14));
			QPainterPath seta;
			seta.moveTo(cx + 7, cy - 7);
			seta.lineTo(cx - 3, cy);
			seta.lineTo(cx + 7, cy + 7);
			seta.closeSubpath();
			p.drawPath(seta);
		}
	}

private:
	Desenho desenho;
};

/* o trilho: 6 de altura, cheio em âmbar até o ponto, bolinha de 16, risco azul na marca da prévia */
class BWTrilhoDaMidia : public QWidget {
public:
	explicit BWTrilhoDaMidia(QWidget *parent = nullptr) : QWidget(parent)
	{
		setFixedHeight(24);
		setMinimumWidth(40);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setCursor(Qt::PointingHandCursor);
		setFocusPolicy(Qt::NoFocus);
	}
	void Definir(double parte_, double marca_)
	{
		if (arrastando) {
			marca = marca_;
			return; /* enquanto arrasta, a bolinha é de quem arrasta */
		}
		if (std::fabs(parte_ - parte) > 0.0005 || std::fabs(marca_ - marca) > 0.0005) {
			parte = parte_;
			marca = marca_;
			update();
		}
	}
	bool Arrastando() const { return arrastando; }
	std::function<void(double)> aoSoltar;

protected:
	double DoPonto(const QPointF &ponto) const
	{
		const double util = std::max(1.0, width() - 16.0);
		return std::clamp((ponto.x() - 8.0) / util, 0.0, 1.0);
	}
	void mousePressEvent(QMouseEvent *evento) override
	{
		if (evento->button() != Qt::LeftButton || !isEnabled()) {
			return;
		}
		arrastando = true;
		parte = DoPonto(evento->position());
		update();
	}
	void mouseMoveEvent(QMouseEvent *evento) override
	{
		if (arrastando) {
			parte = DoPonto(evento->position());
			update();
		}
	}
	void mouseReleaseEvent(QMouseEvent *evento) override
	{
		if (!arrastando || evento->button() != Qt::LeftButton) {
			return;
		}
		arrastando = false;
		parte = DoPonto(evento->position());
		update();
		if (aoSoltar) {
			aoSoltar(parte);
		}
	}
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		const double util = std::max(1.0, width() - 16.0);
		const double cy = height() / 2.0;
		p.setPen(Qt::NoPen);
		p.setBrush(QColor("#3A404D"));
		p.drawRoundedRect(QRectF(8, cy - 3, util, 6), 3, 3);
		const double x = 8 + util * std::clamp(parte, 0.0, 1.0);
		p.setBrush(QColor(isEnabled() ? "#FFB547" : "#5A6070"));
		p.drawRoundedRect(QRectF(8, cy - 3, x - 8, 6), 3, 3);
		if (marca > 0.0) {
			p.setBrush(QColor("#3FD0E0"));
			p.drawRect(QRectF(8 + util * std::clamp(marca, 0.0, 1.0) - 1.5, cy - 10, 3, 20));
		}
		if (isEnabled()) {
			p.setBrush(QColor("#FFB547"));
			p.drawEllipse(QPointF(x, cy), 8, 8);
		}
	}

private:
	double parte = 0.0;
	double marca = 0.0;
	bool arrastando = false;
};

BWBarraMidia::BWBarraMidia(bool doAr_, QWidget *parent, bool comanda_) : QWidget(parent), doAr(doAr_), comanda(comanda_)
{
	const QString onde = QString::fromUtf8(doAr ? "NO AR" : "PREVIEW");
	setObjectName("bwBarraMidia");
	setAttribute(Qt::WA_StyledBackground, true);
	setFixedHeight(44);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	setAccessibleName(QString::fromUtf8(comanda ? "Barra de mídia: %1" : "Tempo da mídia: %1").arg(onde));
	setStyleSheet("#bwBarraMidia { background: #0B0E15; border-top: 1px solid #2A2F3A; }"
		      "#bwBarraMidia QLabel { color: #F5F1EA; font-size: 13px; font-weight: 600; }"
		      "#bwBarraMidia QPushButton { margin: 0; height: 32px; min-height: 32px; max-height: 32px; padding: 0 10px; border: 1px solid #4A5060;"
		      " border-radius: 6px; background: #12151D; color: #F5F1EA; font-size: 13px; font-weight: 600; }"
		      "#bwBarraMidia QPushButton:checked { background: #7FE3B0; border-color: #7FE3B0; color: #06080D; }");

	QHBoxLayout *linha = new QHBoxLayout(this);
	linha->setContentsMargins(8, 0, 8, 0);
	linha->setSpacing(8);

	inicio = new BWIconeDaMidia(BWIconeDaMidia::Inicio, this);
	inicio->setAccessibleName(QString::fromUtf8("Voltar ao início: %1").arg(onde));
	tocar = new BWIconeDaMidia(BWIconeDaMidia::Tocar, this);
	tocar->setAccessibleName(QString::fromUtf8("Tocar: %1").arg(onde));
	trilho = new BWTrilhoDaMidia(this);
	trilho->setAccessibleName(QString::fromUtf8("Ponto da mídia: %1").arg(onde));
	tempo = new QLabel(this);
	tempo->setTextFormat(Qt::RichText);
	/* sem nome próprio: o que o leitor de tela (e a prova) lê é o próprio tempo */
	repetir = new QPushButton(QString::fromUtf8("\xE2\x86\xBB Repetir"), this);
	repetir->setCheckable(true);
	repetir->setFocusPolicy(Qt::NoFocus);
	repetir->setCursor(Qt::PointingHandCursor);
	repetir->setFixedHeight(32);
	repetir->setAccessibleName(QString::fromUtf8("Repetir: %1: desligado").arg(onde));
	recado = new QLabel(QString::fromUtf8("Já está no ar"), this);
	recado->setAccessibleName(QString::fromUtf8("Já está no ar: use a barra do NO AR"));
	recado->hide();

	if (comanda && doAr) {
		/* fica na PRÉVIA, mas mexe no que o público vê: por isso diz, em vermelho */
		QLabel *selo = new QLabel(onde, this);
		selo->setStyleSheet("background: #C4262E; color: #FFFFFF; border-radius: 4px; padding: 3px 7px; font-size: 11px; font-weight: 800;");
		selo->setFixedHeight(24);
		linha->addWidget(selo);
	}
	linha->addWidget(inicio);
	linha->addWidget(tocar);
	linha->addWidget(trilho, 1);
	linha->addWidget(tempo);
	linha->addWidget(repetir);
	linha->addWidget(recado, 1);
	if (!comanda) {
		/* quem comanda é a PRÉVIA: aqui só se vê o tempo */
		trilho->setAttribute(Qt::WA_TransparentForMouseEvents, true);
		trilho->setCursor(Qt::ArrowCursor);
	}

	QObject::connect(inicio, &QAbstractButton::clicked, this, [this]() {
		if (aoInicio) {
			aoInicio();
		}
	});
	QObject::connect(tocar, &QAbstractButton::clicked, this, [this]() {
		if (aoTocar) {
			aoTocar();
		}
	});
	QObject::connect(repetir, &QPushButton::clicked, this, [this](bool marcado) {
		if (aoRepetir) {
			aoRepetir(marcado);
		}
	});
	trilho->aoSoltar = [this](double parte) {
		if (aoIr) {
			aoIr(parte);
		}
	};
}

void BWBarraMidia::Mostrar(const BWTocador::Estado &e, bool jaNoAr)
{
	const QString onde = QString::fromUtf8(doAr ? "NO AR" : "PREVIEW");
	const bool controles = !jaNoAr;
	/* no quadro estreito (Programa grande, Mosaico) sai primeiro o que faz menos falta */
	const int w = width();
	inicio->setVisible(controles && comanda && w >= 190);
	tocar->setVisible(controles && comanda);
	trilho->setVisible(controles);
	tempo->setVisible(controles && w >= 300);
	repetir->setVisible(controles && comanda && !e.lista && !e.janela && w >= 430);
	recado->setVisible(!controles);
	if (!controles) {
		return;
	}

	tocar->Definir(e.tocando ? BWIconeDaMidia::Pausar : BWIconeDaMidia::Tocar);
	const QString nomeDoTocar = QString::fromUtf8(e.tocando ? "Pausar: %1" : "Tocar: %1").arg(onde);
	if (tocar->accessibleName() != nomeDoTocar) {
		tocar->setAccessibleName(nomeDoTocar);
	}
	const bool temDuracao = e.durMs > 0;
	trilho->setEnabled(temDuracao);
	trilho->Definir(temDuracao ? double(e.posMs) / double(e.durMs) : 0.0,
			(!doAr && temDuracao && e.entraMs > 0) ? double(e.entraMs) / double(e.durMs) : 0.0);

	QString texto = BWTocador::Relogio(e.posMs) + " / " + (temDuracao ? BWTocador::Relogio(e.durMs) : QString("--:--"));
	if (doAr && temDuracao && (e.tocando || e.pausada) && w >= (comanda ? 520 : 300)) {
		const qint64 faltam = std::max<qint64>(0, e.durMs - e.posMs);
		/* âmbar; vermelho nos últimos 10 s */
		texto += QString::fromUtf8(" · <span style='color:%1'>faltam %2</span>")
				 .arg(QString(faltam <= 10000 ? "#FF5A5A" : "#FFB547"), BWTocador::Relogio(faltam));
	}
	if (!comanda && e.repete) {
		texto = QString::fromUtf8("\xE2\x86\xBB ") + texto;
	}
	if (texto != ultimoTexto) {
		ultimoTexto = texto;
		tempo->setText(texto);
	}
	if (repetir->isChecked() != e.repete) {
		repetir->setChecked(e.repete);
	}
	const QString nomeDoRepetir = QString::fromUtf8("Repetir: %1: %2").arg(onde, QString(e.repete ? "ligado" : "desligado"));
	if (repetir->accessibleName() != nomeDoRepetir) {
		repetir->setAccessibleName(nomeDoRepetir);
	}
}

/* ------------------------------------------------------------------------- */

BWLinhaDaMidia::BWLinhaDaMidia(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(4);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void BWLinhaDaMidia::Definir(double nova)
{
	if (std::fabs(nova - parte) > 0.002 || (nova < 0) != (parte < 0)) {
		parte = nova;
		update();
	}
}

void BWLinhaDaMidia::paintEvent(QPaintEvent *)
{
	if (parte < 0.0) {
		return;
	}
	QPainter p(this);
	p.fillRect(rect(), QColor("#3A404D"));
	p.fillRect(QRectF(0, 0, width() * std::clamp(parte, 0.0, 1.0), height()), QColor("#FFB547"));
}
