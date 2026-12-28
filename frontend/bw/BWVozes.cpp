/******************************************************************************
    BW Estúdio ao vivo: a fonte que junta arquivos tocando (ver BWVozes.hpp).
******************************************************************************/
#include "BWVozes.hpp"

#include <media-io/audio-resampler.h>
#include <util/platform.h>
#include <util/threading.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

namespace {
constexpr float kMeiaVolta = 1.57079632679f;
const char *const kTipo = "bw_vozes";
/* o som sai com 40 ms de folga antes da hora dele: um engasgo da máquina não vira buraco na gravação */
constexpr uint64_t kFolga = 40000000ULL;
uint32_t Taxa()
{
	return obs_get_audio() ? audio_output_get_sample_rate(obs_get_audio()) : 48000;
}
uint32_t Canais()
{
	return obs_get_audio() ? uint32_t(std::clamp<size_t>(audio_output_get_channels(obs_get_audio()), 1, MAX_AUDIO_CHANNELS)) : 2;
}
} // namespace

/* Um arquivo tocando. Quem entrega o som é a mídia particular (ou a memória); quem lê é a linha da mistura. */
class BWVoz {
public:
	OBSSource midia;
	std::shared_ptr<const BWSomPronto> pronto;
	size_t lido = 0; /* na memória, em quadros */
	bool repete = false;

	std::mutex trava;
	std::vector<float> roda; /* 2 s, canais intercalados */
	size_t cabeca = 0, tem = 0;
	uint32_t canais = 2;
	uint64_t ignorarAte = 0;

	std::atomic<float> alvo{1.0f}, passo{1.0f};
	std::atomic<bool> pausada{false}, saltar{false}, sair{false}, acabou{false};
	std::atomic<int64_t> irPara{-1};
	float ganho = 0.0f; /* 0 a 1 em ângulo: na troca de uma música pela outra o volume não afunda no meio */
	float porta = 0.0f; /* 10 ms em cada parada e em cada volta */
	bool juntando = true;
	uint32_t folgaMs = 60; /* quanto espera juntar antes de começar */
	int secas = 0; /* quantas vezes a mídia não entregou a tempo */
	uint64_t nasceu = os_gettime_ns();
	bool jaTocou = false;
	bool viuTocar = false; /* a mídia nasce dizendo que acabou: só vale depois de ela ter tocado */

	~BWVoz()
	{
		if (midia) {
			obs_source_remove_audio_capture_callback(midia, Chegou, this);
		}
	}

	static void Chegou(void *dados, obs_source_t *, const struct audio_data *som, bool)
	{
		BWVoz *v = static_cast<BWVoz *>(dados);
		std::lock_guard<std::mutex> guarda(v->trava);
		if (os_gettime_ns() < v->ignorarAte) {
			return;
		}
		const size_t cabe = v->roda.size() / v->canais;
		for (uint32_t i = 0; i < som->frames; i++) {
			if (v->tem == cabe) { /* ninguém está lendo: vale o mais novo */
				v->cabeca = (v->cabeca + 1) % cabe;
				v->tem--;
			}
			const size_t em = (v->cabeca + v->tem) % cabe;
			for (uint32_t c = 0; c < v->canais; c++) {
				const float *plano = reinterpret_cast<const float *>(som->data[c]);
				v->roda[em * v->canais + c] = plano ? plano[i] : 0.0f;
			}
			v->tem++;
		}
	}

	/* soma um bloco desta voz; devolve se ela ainda vive */
	bool Somar(float *const *saida, uint32_t quadros, uint32_t taxa, uint64_t agora)
	{
		const float rampa = 1.0f / (float(taxa) * 0.010f);
		const obs_media_state estado = pronto ? OBS_MEDIA_STATE_NONE : obs_source_media_get_state(midia);
		std::lock_guard<std::mutex> guarda(trava);
		viuTocar = viuTocar || estado == OBS_MEDIA_STATE_PLAYING || tem > 0;
		const bool fim = estado == OBS_MEDIA_STATE_ENDED && viuTocar;
		if (juntando && !pronto) {
			if (tem >= size_t(taxa) * folgaMs / 1000 || (fim && tem > 0)) {
				juntando = false;
				jaTocou = true;
			} else if ((fim && agora > ignorarAte) || (!jaTocou && agora > nasceu + 8000000000ULL)) {
				return false; /* acabou, ou o arquivo não abriu */
			} else {
				return !(sair.load() && alvo.load() <= 0.0f && !jaTocou);
			}
		}
		const bool fechar = pausada.load() || saltar.load();
		const float a = alvo.load(), p = passo.load();
		const size_t cabe = roda.empty() ? 0 : roda.size() / canais;
		bool acabouAqui = false;
		for (uint32_t i = 0; i < quadros; i++) {
			if (fechar && porta <= 0.0f) {
				break;
			}
			porta = std::clamp(porta + (fechar ? -rampa : rampa), 0.0f, 1.0f);
			ganho = ganho < a ? std::min(a, ganho + p) : std::max(a, ganho - p);
			const float vale = std::sin(ganho * kMeiaVolta) * porta;
			if (pronto) {
				const size_t total = pronto->amostras.size() / pronto->canais;
				if (lido >= total) {
					if (!repete || !total) {
						acabouAqui = true;
						break;
					}
					lido = 0;
				}
				for (uint32_t c = 0; c < canais; c++) {
					saida[c][i] += pronto->amostras[lido * pronto->canais + std::min(c, pronto->canais - 1)] * vale;
				}
				lido++;
			} else {
				if (!tem) {
					acabouAqui = fim;
					secas += !fim;
					juntando = true;
					porta = 0.0f;
					break;
				}
				for (uint32_t c = 0; c < canais; c++) {
					saida[c][i] += roda[cabeca * canais + c] * vale;
				}
				cabeca = (cabeca + 1) % cabe;
				tem--;
			}
		}
		if (saltar.load() && porta <= 0.0f) {
			saltar.store(false);
			tem = cabeca = 0;
			juntando = true;
			ignorarAte = agora + 120000000ULL; /* o que ainda chega é do ponto antigo */
			obs_source_media_set_time(midia, std::max<int64_t>(0, irPara.exchange(-1)));
		}
		return !acabouAqui && !(sair.load() && ganho <= 0.0f);
	}
};

namespace {
struct Mistura {
	obs_source_t *fonte = nullptr;
	std::mutex trava;
	std::vector<std::shared_ptr<BWVoz>> vozes;
	std::atomic<bool> parar{false};
	std::thread linha;

	void Rodar()
	{
		os_set_thread_name("bw-vozes");
		const uint32_t taxa = Taxa(), canais = Canais(), bloco = taxa / 100;
		struct obs_audio_info info = {};
		obs_get_audio_info(&info);
		std::vector<std::vector<float>> dados(canais, std::vector<float>(bloco));
		std::vector<float *> planos;
		for (auto &d : dados) {
			planos.push_back(d.data());
		}
		uint64_t comeco = os_gettime_ns() + kFolga, feitos = 0;
		std::vector<std::shared_ptr<BWVoz>> agoraTocam, saem;
		while (!parar.load()) {
			const uint64_t hora = comeco + feitos * 1000000000ULL / taxa;
			const uint64_t agora = os_gettime_ns();
			if (agora + kFolga < hora) {
				os_sleepto_ns(hora - kFolga);
			} else if (agora > hora + 300000000ULL) { /* o computador dormiu: recomeça a contar daqui */
				comeco = agora + kFolga;
				feitos = 0;
				continue;
			}
			for (auto &d : dados) {
				std::fill(d.begin(), d.end(), 0.0f);
			}
			{
				std::lock_guard<std::mutex> guarda(trava);
				agoraTocam = vozes;
			}
			for (auto &v : agoraTocam) {
				if (!v->Somar(planos.data(), bloco, taxa, agora)) {
					saem.push_back(v);
				}
			}
			if (!saem.empty()) {
				std::lock_guard<std::mutex> guarda(trava);
				for (auto &v : saem) {
					v->acabou.store(true);
					if (v->secas) {
						blog(LOG_WARNING, "[BW vozes] um arquivo ficou sem som %d vez(es): disco ou processador nao deram conta", v->secas);
					}
					vozes.erase(std::remove(vozes.begin(), vozes.end(), v), vozes.end());
				}
			}
			agoraTocam.clear();
			saem.clear();
			struct obs_source_audio som = {};
			for (uint32_t c = 0; c < canais; c++) {
				som.data[c] = reinterpret_cast<uint8_t *>(planos[c]);
			}
			som.frames = bloco;
			som.speakers = info.speakers;
			som.format = AUDIO_FORMAT_FLOAT_PLANAR;
			som.samples_per_sec = taxa;
			som.timestamp = comeco + feitos * 1000000000ULL / taxa;
			obs_source_output_audio(fonte, &som);
			feitos += bloco;
		}
	}
};

const char *Nome(void *)
{
	return "BW lista de áudio e botões";
}
void *Criar(obs_data_t *, obs_source_t *fonte)
{
	Mistura *m = new Mistura();
	m->fonte = fonte;
	m->linha = std::thread([m]() { m->Rodar(); });
	return m;
}
void Destruir(void *dados)
{
	Mistura *m = static_cast<Mistura *>(dados);
	m->parar.store(true);
	m->linha.join();
	delete m;
}
} // namespace

void BWVozes::Registrar()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = kTipo;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE | OBS_SOURCE_CAP_DISABLED;
	info.get_name = Nome;
	info.create = Criar;
	info.destroy = Destruir;
	obs_register_source(&info);
}

BWVozes::BWVozes(const char *nome_, uint32_t canal_) : nome(nome_), canal(canal_)
{
	Registrar();
}

BWVozes::~BWVozes()
{
	Soltar();
}

bool BWVozes::Garantir()
{
	if (!fonte) {
		OBSSourceAutoRelease nova = obs_source_create(kTipo, nome.constData(), nullptr, nullptr);
		fonte = nova.Get();
	}
	if (fonte) {
		OBSSourceAutoRelease la = obs_get_output_source(canal);
		if (la.Get() != fonte.Get()) {
			obs_set_output_source(canal, fonte);
		}
	}
	return fonte != nullptr;
}

void BWVozes::Soltar()
{
	if (!fonte) {
		return;
	}
	if (Mistura *m = static_cast<Mistura *>(obs_obj_get_data(fonte))) {
		std::vector<Voz> todas;
		{
			std::lock_guard<std::mutex> guarda(m->trava);
			todas.swap(m->vozes);
		}
		for (auto &v : todas) {
			v->acabou.store(true);
		}
	}
	OBSSourceAutoRelease la = obs_get_output_source(canal);
	if (la.Get() == fonte.Get()) {
		obs_set_output_source(canal, nullptr);
	}
	obs_source_remove(fonte);
	fonte = nullptr;
}

void BWVozes::Escrever(obs_data_t *dados) const
{
	if (fonte) {
		OBSDataAutoRelease dela = obs_save_source(fonte);
		obs_data_set_obj(dados, "fonte", dela);
	}
}

void BWVozes::Ler(obs_data_t *dados)
{
	Soltar();
	OBSDataAutoRelease dela = obs_data_get_obj(dados, "fonte");
	const char *tipo = dela ? obs_data_get_string(dela, "id") : "";
	if (strcmp(tipo, kTipo) == 0) {
		OBSSourceAutoRelease lida = obs_load_source(dela);
		fonte = lida.Get();
	}
}

BWVozes::Voz BWVozes::Por(obs_source_t *midia, float ganho, int subidaMs, int folgaMs)
{
	if (!midia || !Garantir()) {
		return nullptr;
	}
	Mistura *m = static_cast<Mistura *>(obs_obj_get_data(fonte));
	Voz v = std::make_shared<BWVoz>();
	v->midia = midia;
	v->folgaMs = uint32_t(folgaMs);
	v->canais = Canais();
	v->roda.resize(size_t(Taxa()) * 2 * v->canais);
	v->ganho = subidaMs > 0 ? 0.0f : 1.0f;
	Ganho(v, ganho, subidaMs);
	if (subidaMs <= 0) {
		v->ganho = v->alvo.load();
	}
	obs_source_add_audio_capture_callback(midia, BWVoz::Chegou, v.get());
	std::lock_guard<std::mutex> guarda(m->trava);
	m->vozes.push_back(v);
	return v;
}

BWVozes::Voz BWVozes::Por(std::shared_ptr<const BWSomPronto> som, float ganho, bool repetir)
{
	if (!som || som->amostras.empty() || !Garantir()) {
		return nullptr;
	}
	Mistura *m = static_cast<Mistura *>(obs_obj_get_data(fonte));
	Voz v = std::make_shared<BWVoz>();
	v->pronto = som;
	v->repete = repetir;
	v->canais = Canais();
	v->juntando = false;
	v->porta = 1.0f; /* o ataque do som é dele: nada de rampa na entrada */
	Ganho(v, ganho, 0);
	v->ganho = v->alvo.load();
	std::lock_guard<std::mutex> guarda(m->trava);
	m->vozes.push_back(v);
	return v;
}

void BWVozes::Ganho(const Voz &voz, float ganho, int ms)
{
	if (voz) {
		voz->passo.store(1.0f / std::max(1.0f, float(Taxa()) * float(std::max(10, ms)) / 1000.0f));
		voz->alvo.store(std::asin(std::clamp(ganho, 0.0f, 1.0f)) / kMeiaVolta);
	}
}

void BWVozes::Pausar(const Voz &voz, bool sim)
{
	if (voz && voz->pausada.exchange(sim) != sim && voz->midia) {
		obs_source_media_play_pause(voz->midia, sim);
	}
}

void BWVozes::IrPara(const Voz &voz, qint64 ms)
{
	if (voz && voz->midia) {
		voz->irPara.store(ms);
		voz->saltar.store(true);
	}
}

void BWVozes::Tirar(const Voz &voz, int descidaMs)
{
	if (voz) {
		if (voz->pausada.load()) {
			voz->ganho = 0.0f;
			voz->pausada.store(false);
		}
		Ganho(voz, 0.0f, descidaMs);
		voz->sair.store(true);
	}
}

bool BWVozes::Acabou(const Voz &voz)
{
	return !voz || voz->acabou.load();
}

obs_source_t *BWVozes::Midia(const Voz &voz)
{
	return voz ? voz->midia.Get() : nullptr;
}

OBSSource BWVozes::Tocadora(const QString &arquivo, bool repetir, bool some)
{
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "is_local_file", true);
	obs_data_set_string(ajustes, "local_file", arquivo.toUtf8().constData());
	obs_data_set_bool(ajustes, "looping", repetir);
	obs_data_set_bool(ajustes, "restart_on_activate", false);
	obs_data_set_bool(ajustes, "clear_on_media_end", some);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	OBSSourceAutoRelease nova = obs_source_create_private("ffmpeg_source", "bw-tocando", ajustes);
	if (nova) {
		obs_source_set_audio_mixers(nova, 0); /* o som só sai pela fonte que junta */
		obs_source_set_monitoring_type(nova, OBS_MONITORING_TYPE_NONE);
	}
	return nova.Get();
}

/* ------------------------------------------------------------------------- */

std::shared_ptr<const BWSomPronto> BWVozes::Abrir(const QString &arquivo, int maximo)
{
	AVFormatContext *caixa = nullptr;
	if (avformat_open_input(&caixa, arquivo.toUtf8().constData(), nullptr, nullptr) < 0) {
		return nullptr;
	}
	auto som = std::make_shared<BWSomPronto>();
	AVCodecContext *leitor = nullptr;
	AVPacket *pacote = av_packet_alloc();
	AVFrame *quadro = av_frame_alloc();
	audio_resampler_t *acerto = nullptr;
	const AVCodec *codec = nullptr;
	bool deu = avformat_find_stream_info(caixa, nullptr) >= 0;
	const int faixa = deu ? av_find_best_stream(caixa, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0) : -1;
	deu = faixa >= 0 && codec && (caixa->duration <= 0 || caixa->duration / AV_TIME_BASE <= maximo);
	if (deu) {
		leitor = avcodec_alloc_context3(codec);
		deu = leitor && avcodec_parameters_to_context(leitor, caixa->streams[faixa]->codecpar) >= 0 && avcodec_open2(leitor, codec, nullptr) >= 0;
	}
	som->canais = Canais();
	som->taxa = Taxa();
	struct obs_audio_info info = {};
	obs_get_audio_info(&info);
	const size_t limite = size_t(maximo + 1) * som->taxa * som->canais;
	const auto formato = [](AVSampleFormat f) {
		switch (f) {
		case AV_SAMPLE_FMT_U8: return AUDIO_FORMAT_U8BIT;
		case AV_SAMPLE_FMT_S16: return AUDIO_FORMAT_16BIT;
		case AV_SAMPLE_FMT_S32: return AUDIO_FORMAT_32BIT;
		case AV_SAMPLE_FMT_FLT: return AUDIO_FORMAT_FLOAT;
		case AV_SAMPLE_FMT_U8P: return AUDIO_FORMAT_U8BIT_PLANAR;
		case AV_SAMPLE_FMT_S16P: return AUDIO_FORMAT_16BIT_PLANAR;
		case AV_SAMPLE_FMT_S32P: return AUDIO_FORMAT_32BIT_PLANAR;
		case AV_SAMPLE_FMT_FLTP: return AUDIO_FORMAT_FLOAT_PLANAR;
		default: return AUDIO_FORMAT_UNKNOWN;
		}
	};
	const auto guardar = [&]() {
		while (deu && avcodec_receive_frame(leitor, quadro) >= 0) {
			if (!acerto) {
				struct resample_info de = {};
				de.samples_per_sec = uint32_t(quadro->sample_rate);
				de.format = formato(AVSampleFormat(quadro->format));
				switch (quadro->ch_layout.nb_channels) {
				case 1: de.speakers = SPEAKERS_MONO; break;
				case 2: de.speakers = SPEAKERS_STEREO; break;
				case 3: de.speakers = SPEAKERS_2POINT1; break;
				case 4: de.speakers = SPEAKERS_4POINT0; break;
				case 5: de.speakers = SPEAKERS_4POINT1; break;
				case 6: de.speakers = SPEAKERS_5POINT1; break;
				case 8: de.speakers = SPEAKERS_7POINT1; break;
				default: de.speakers = SPEAKERS_UNKNOWN;
				}
				const struct resample_info para = {som->taxa, AUDIO_FORMAT_FLOAT, info.speakers};
				acerto = de.speakers != SPEAKERS_UNKNOWN && de.format != AUDIO_FORMAT_UNKNOWN ? audio_resampler_create(&para, &de) : nullptr;
				if (!acerto) {
					deu = false;
					break;
				}
			}
			uint8_t *saida[MAX_AV_PLANES] = {};
			uint32_t quantos = 0;
			uint64_t atraso = 0;
			if (audio_resampler_resample(acerto, saida, &quantos, &atraso, quadro->extended_data, uint32_t(quadro->nb_samples)) && quantos) {
				const float *f = reinterpret_cast<const float *>(saida[0]);
				som->amostras.insert(som->amostras.end(), f, f + size_t(quantos) * som->canais);
			}
			deu = som->amostras.size() <= limite;
		}
	};
	while (deu && av_read_frame(caixa, pacote) >= 0) {
		if (pacote->stream_index == faixa && avcodec_send_packet(leitor, pacote) >= 0) {
			guardar();
		}
		av_packet_unref(pacote);
	}
	if (deu) {
		avcodec_send_packet(leitor, nullptr);
		guardar();
	}
	audio_resampler_destroy(acerto);
	av_frame_free(&quadro);
	av_packet_free(&pacote);
	avcodec_free_context(&leitor);
	avformat_close_input(&caixa);
	return deu && !som->amostras.empty() ? som : nullptr;
}
