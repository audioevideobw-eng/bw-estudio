/******************************************************************************
    BW Estúdio ao vivo: cada mistura num aparelho de som. Veja BWSaidas.hpp.
    O jeito de abrir e alimentar o aparelho segue o monitor de som do próprio
    programa (libobs/audio-monitoring/win32/wasapi-output.c, GPL v2 ou posterior).
******************************************************************************/
#include "BWSaidas.hpp"
#include "BWRotas.hpp"

#include <obs-frontend-api.h>
#include <media-io/audio-io.h>
#include <util/config-file.h>
#include <util/deque.h>
#include <util/platform.h>
#include <util/threading.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <util/windows/ComPtr.hpp>

#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif
#endif

namespace {
BWSaidas *motorDasSaidas = nullptr;

const char *const kChaves[6] = {nullptr, nullptr, nullptr, "SaidaSala", "SaidaFone", "SaidaTelao"};
const char *const kNomesSemAcento[6] = {"Gravacao", "Transmissao", "Reuniao", "Sala", "Fone", "Telao"};

/* tamanho de um quadro de som na fila: 2 canais de 32 bits */
const size_t kQuadro = 2 * sizeof(float);
/* a fila entre a mistura e o aparelho: enche até 200 ms; passou disso, volta para 60 ms de uma vez */
const uint32_t kFilaMaxMs = 200;
const uint32_t kFilaAlvoMs = 60;
/* depois de esvaziar, espera juntar 30 ms antes de voltar a entregar, para não picotar */
const uint32_t kAlmofadaMs = 30;
const char *const kPrefixoArquivo = "arquivo:";

bool JuntarAparelho(void *dados, const char *nome, const char *id)
{
	auto *lista = static_cast<std::vector<BWSaidas::Aparelho> *>(dados);
	if (id && *id) {
		lista->push_back({id, nome ? nome : ""});
	}
	return true;
}
} // namespace

/* ------------------------------------------------------------------------- */
/* Uma mistura tocando num aparelho.                                          */

class BWSaidaDeSom {
public:
	BWSaidaDeSom(int mistura_, const std::string &id_, const std::string &nome_)
		: mistura(mistura_),
		  id(id_),
		  nomeDoAparelho(nome_)
	{
		deque_init(&fila);
		audio = obs_get_audio();
		taxa = audio ? audio_output_get_sample_rate(audio) : 48000;
		if (taxa == 0) {
			taxa = 48000;
		}

		struct audio_convert_info pedido = {};
		pedido.samples_per_sec = taxa;
		pedido.format = AUDIO_FORMAT_FLOAT;
		pedido.speakers = SPEAKERS_STEREO;
		ligadaNaMistura = audio && audio_output_connect(audio, size_t(mistura), &pedido, Chegou, this);
		if (!ligadaNaMistura) {
			blog(LOG_WARNING, "[BW saidas] %s: nao consegui ligar na mistura; saida desligada", Nome());
			return;
		}

		estado.store(BWSaidas::Procurando);
		fio = std::thread([this]() { Trabalhar(); });
	}

	~BWSaidaDeSom()
	{
		if (ligadaNaMistura) {
			audio_output_disconnect(audio, size_t(mistura), Chegou, this);
		}
		{
			std::lock_guard<std::mutex> guarda(travaDoSono);
			parar.store(true);
		}
		acorda.notify_all();
		if (fio.joinable()) {
			fio.join();
		}
		deque_free(&fila);
	}

	const std::string &Id() const { return id; }
	BWSaidas::Estado Estado() const { return BWSaidas::Estado(estado.load()); }
	int AtrasoMs() const { return estado.load() == BWSaidas::Tocando ? atrasoMs.load() : -1; }

private:
	const char *Nome() const { return kNomesSemAcento[mistura]; }

	/* linha do som do programa: só copia para a fila, nunca espera pelo aparelho */
	static void Chegou(void *param, size_t, struct audio_data *dados)
	{
		auto *eu = static_cast<BWSaidaDeSom *>(param);
		if (!dados || !dados->data[0] || !dados->frames) {
			return;
		}

		const uint64_t agora = os_gettime_ns();
		if (agora > dados->timestamp) {
			eu->atrasoDaMisturaMs.store(int((agora - dados->timestamp) / 1000000ULL));
		}

		std::lock_guard<std::mutex> guarda(eu->travaDaFila);
		if (!eu->recebendo) {
			return;
		}
		deque_push_back(&eu->fila, dados->data[0], size_t(dados->frames) * kQuadro);

		const size_t maximo = size_t(eu->taxa) * kFilaMaxMs / 1000 * kQuadro;
		if (eu->fila.size > maximo) {
			const size_t alvo = size_t(eu->taxa) * kFilaAlvoMs / 1000 * kQuadro;
			deque_pop_front(&eu->fila, nullptr, eu->fila.size - alvo);
			eu->ajustes.fetch_add(1);
		}
	}

	void Receber(bool sim)
	{
		std::lock_guard<std::mutex> guarda(travaDaFila);
		recebendo = sim;
		deque_pop_front(&fila, nullptr, fila.size);
	}

	/* dorme até 'ms' ou até mandarem parar; devolve false se é para parar */
	bool Dormir(int ms)
	{
		std::unique_lock<std::mutex> guarda(travaDoSono);
		acorda.wait_for(guarda, std::chrono::milliseconds(ms), [this]() { return parar.load(); });
		return !parar.load();
	}

	void Trabalhar()
	{
		os_set_thread_name("bw-saida-de-som");
		const bool arquivo = id.compare(0, strlen(kPrefixoArquivo), kPrefixoArquivo) == 0;
#ifdef _WIN32
		const bool comOk = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
#endif
		bool avisouQueNaoAchou = false;
		bool jaTocou = false;

		while (!parar.load()) {
			bool tocou = false;
			if (arquivo) {
				tocou = TocarEmArquivo();
			} else {
#ifdef _WIN32
				tocou = TocarNoAparelho(jaTocou);
#endif
			}

			if (parar.load()) {
				break;
			}

			estado.store(BWSaidas::Procurando);
			if (tocou) {
				jaTocou = true;
				avisouQueNaoAchou = false;
				blog(LOG_WARNING,
				     "[BW saidas] %s: o aparelho sumiu; o programa segue e a saida volta sozinha quando ele voltar",
				     Nome());
				Resumo();
			} else if (!avisouQueNaoAchou) {
				avisouQueNaoAchou = true;
				blog(LOG_WARNING,
				     "[BW saidas] %s: aparelho nao encontrado; procurando de novo a cada 2 s, sem parar o programa",
				     Nome());
			}
			Dormir(2000);
		}

#ifdef _WIN32
		if (comOk) {
			CoUninitialize();
		}
#endif
	}

	void Resumo()
	{
		blog(LOG_INFO, "[BW saidas] %s: atraso da saida %d ms (fila %d ms + aparelho %d ms); a mistura chega %d ms depois do som entrar; %ld ajustes de fila",
		     Nome(), atrasoMs.load(), filaMs.load(), aparelhoMs.load(), atrasoDaMisturaMs.load(), ajustes.load());
	}

	/* Aparelho de bancada: grava num arquivo o que iria para o aparelho (float de 32 bits, 2 canais).
	 * Só existe para a máquina de prova, que não tem placa de som. */
	bool TocarEmArquivo()
	{
		FILE *saida = os_fopen(id.c_str() + strlen(kPrefixoArquivo), "wb");
		if (!saida) {
			return false;
		}

		blog(LOG_INFO, "[BW saidas] %s: saindo para um arquivo de bancada, a %u Hz", Nome(), taxa);
		Receber(true);
		estado.store(BWSaidas::Tocando);

		std::vector<uint8_t> pedaco;
		bool bem = true;
		while (bem && Dormir(5)) {
			{
				std::lock_guard<std::mutex> guarda(travaDaFila);
				pedaco.resize(fila.size);
				if (!pedaco.empty()) {
					deque_pop_front(&fila, pedaco.data(), pedaco.size());
				}
			}
			filaMs.store(int(pedaco.size() / kQuadro * 1000 / taxa));
			aparelhoMs.store(0);
			atrasoMs.store(filaMs.load());
			if (!pedaco.empty()) {
				bem = fwrite(pedaco.data(), 1, pedaco.size(), saida) == pedaco.size();
			}
		}

		Receber(false);
		fclose(saida);
		if (parar.load()) {
			Resumo();
		}
		return true;
	}

#ifdef _WIN32
	bool TocarNoAparelho(bool jaTocou)
	{
		ComPtr<IMMDeviceEnumerator> lista;
		ComPtr<IMMDevice> aparelho;
		ComPtr<IAudioClient> cliente;
		ComPtr<IAudioRenderClient> entrega;

		HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
					      __uuidof(IMMDeviceEnumerator), (void **)lista.Assign());
		if (FAILED(hr)) {
			return false;
		}

		if (id == "default") {
			hr = lista->GetDefaultAudioEndpoint(eRender, eConsole, aparelho.Assign());
		} else {
			wchar_t *largo = nullptr;
			os_utf8_to_wcs_ptr(id.c_str(), 0, &largo);
			hr = largo ? lista->GetDevice(largo, aparelho.Assign()) : E_FAIL;
			bfree(largo);
		}
		if (FAILED(hr) || !aparelho) {
			return false;
		}

		DWORD situacao = 0;
		if (FAILED(aparelho->GetState(&situacao)) || situacao != DEVICE_STATE_ACTIVE) {
			return false;
		}

		hr = aparelho->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)cliente.Assign());
		if (FAILED(hr)) {
			return false;
		}

		/* pedimos o nosso formato (2 canais, 32 bits, na taxa do programa) e o Windows converte para o do aparelho */
		static const GUID kFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
		WAVEFORMATEXTENSIBLE formato = {};
		formato.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
		formato.Format.nChannels = 2;
		formato.Format.nSamplesPerSec = taxa;
		formato.Format.wBitsPerSample = 32;
		formato.Format.nBlockAlign = WORD(kQuadro);
		formato.Format.nAvgBytesPerSec = taxa * DWORD(kQuadro);
		formato.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
		formato.Samples.wValidBitsPerSample = 32;
		formato.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
		formato.SubFormat = kFloat;

		const REFERENCE_TIME cemMs = 1000000; /* em unidades de 100 ns */
		hr = cliente->Initialize(AUDCLNT_SHAREMODE_SHARED,
					 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, cemMs,
					 0, &formato.Format, nullptr);
		if (FAILED(hr)) {
			return false;
		}

		UINT32 quadrosDoAparelho = 0;
		if (FAILED(cliente->GetBufferSize(&quadrosDoAparelho)) || quadrosDoAparelho == 0) {
			return false;
		}
		if (FAILED(cliente->GetService(__uuidof(IAudioRenderClient), (void **)entrega.Assign()))) {
			return false;
		}

		REFERENCE_TIME declarado = 0;
		cliente->GetStreamLatency(&declarado);

		if (FAILED(cliente->Start())) {
			return false;
		}

		blog(LOG_INFO, "[BW saidas] %s: %s em '%s' (a %u Hz; o aparelho declara %d ms de atraso proprio)", Nome(),
		     jaTocou ? "aparelho de volta, tocando" : "tocando", nomeDoAparelho.c_str(), taxa,
		     int(declarado / 10000));

		Receber(true);
		estado.store(BWSaidas::Tocando);

		const size_t almofada = size_t(taxa) * kAlmofadaMs / 1000;
		bool enchendo = true;
		uint64_t somaAtraso = 0;
		uint32_t contas = 0;

		while (Dormir(5)) {
			UINT32 cheio = 0;
			if (FAILED(cliente->GetCurrentPadding(&cheio))) {
				break;
			}

			const UINT32 livre = quadrosDoAparelho > cheio ? quadrosDoAparelho - cheio : 0;
			size_t naFila = 0;
			bool falhou = false;
			{
				std::lock_guard<std::mutex> guarda(travaDaFila);
				naFila = fila.size / kQuadro;

				if (cheio == 0 && naFila < almofada) {
					enchendo = true;
				} else if (naFila >= almofada) {
					enchendo = false;
				}

				const UINT32 vai = enchendo ? 0 : UINT32(naFila < size_t(livre) ? naFila : size_t(livre));
				if (vai > 0) {
					BYTE *destino = nullptr;
					if (FAILED(entrega->GetBuffer(vai, &destino)) || !destino) {
						falhou = true;
					} else {
						deque_pop_front(&fila, destino, size_t(vai) * kQuadro);
						naFila -= vai;
						cheio += vai;
						if (FAILED(entrega->ReleaseBuffer(vai, 0))) {
							falhou = true;
						}
					}
				}
			}
			if (falhou) {
				break;
			}

			const int daFila = int(naFila * 1000 / taxa);
			const int doAparelho = int(uint64_t(cheio) * 1000 / taxa) + int(declarado / 10000);
			filaMs.store(daFila);
			aparelhoMs.store(doAparelho);
			somaAtraso += uint64_t(daFila + doAparelho);
			if (++contas >= 200) { /* media de 1 s */
				atrasoMs.store(int(somaAtraso / contas));
				somaAtraso = 0;
				contas = 0;
			}
		}

		Receber(false);
		cliente->Stop();
		if (parar.load()) {
			Resumo();
		}
		return true;
	}
#endif

	const int mistura;
	const std::string id;
	const std::string nomeDoAparelho;
	audio_t *audio = nullptr;
	uint32_t taxa = 48000;
	bool ligadaNaMistura = false;

	std::mutex travaDaFila;
	struct deque fila;
	bool recebendo = false;

	std::thread fio;
	std::mutex travaDoSono;
	std::condition_variable acorda;
	std::atomic<bool> parar{false};

	std::atomic<int> estado{BWSaidas::Desligada};
	std::atomic<int> atrasoMs{0};
	std::atomic<int> filaMs{0};
	std::atomic<int> aparelhoMs{0};
	std::atomic<int> atrasoDaMisturaMs{0};
	std::atomic<long> ajustes{0};
};

/* ------------------------------------------------------------------------- */

BWSaidas *BWSaidas::Instalar(QObject *dono)
{
	if (!motorDasSaidas) {
		motorDasSaidas = new BWSaidas(dono);
	}
	return motorDasSaidas;
}

BWSaidas *BWSaidas::Motor()
{
	return motorDasSaidas;
}

bool BWSaidas::TemSaida(int mistura)
{
	return mistura == BWRotas::Sala || mistura == BWRotas::Fone || mistura == BWRotas::Telao;
}

std::vector<BWSaidas::Aparelho> BWSaidas::Aparelhos()
{
	std::vector<Aparelho> lista;
	obs_enum_audio_monitoring_devices(JuntarAparelho, &lista);
	return lista;
}

BWSaidas::BWSaidas(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(BWSaidas::Evento, this);
}

BWSaidas::~BWSaidas()
{
	Desligar();
	obs_frontend_remove_event_callback(BWSaidas::Evento, this);
	if (motorDasSaidas == this) {
		motorDasSaidas = nullptr;
	}
}

void BWSaidas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWSaidas *eu = static_cast<BWSaidas *>(dados);

	if (evento == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		eu->Ligar();
	} else if (evento == OBS_FRONTEND_EVENT_EXIT) {
		eu->Desligar();
	}
}

void BWSaidas::Ligar()
{
	config_t *config = obs_frontend_get_user_config();
	/* a bancada (máquina sem placa de som) pode mandar a saída para um arquivo; no uso normal, não */
	deBancada = config_get_bool(config, "BWEstudio", "SaidasDeBancada");
	ligado = true;

	int escolhidas = 0;
	for (int mistura = 0; mistura < kTotal; mistura++) {
		if (!TemSaida(mistura)) {
			continue;
		}
		const char *id = config_get_string(config, "BWEstudio", kChaves[mistura]);
		if (id && *id) {
			DefinirAparelho(mistura, id);
			escolhidas++;
		}
	}
	blog(LOG_INFO,
	     "[BW saidas] motor ligado; %d de 3 saidas com aparelho escolhido (Sala, Fone, Telao); o Windows mostra %d aparelhos de saida de som",
	     escolhidas, int(Aparelhos().size()));
}

void BWSaidas::Desligar()
{
	ligado = false;
	for (auto &saida : saidas) {
		saida.reset();
	}
}

std::string BWSaidas::AparelhoDa(int mistura) const
{
	return (TemSaida(mistura) && saidas[mistura]) ? saidas[mistura]->Id() : std::string();
}

void BWSaidas::DefinirAparelho(int mistura, const std::string &id)
{
	if (!TemSaida(mistura) || !ligado) {
		return;
	}
	if (saidas[mistura] && saidas[mistura]->Id() == id) {
		return;
	}

	/* a saída antiga para e solta o aparelho antes de a nova começar */
	saidas[mistura].reset();

	const bool arquivo = id.compare(0, strlen(kPrefixoArquivo), kPrefixoArquivo) == 0;
	if (!id.empty() && (!arquivo || deBancada)) {
		std::string nome = arquivo ? "arquivo de bancada" : id;
		for (const Aparelho &aparelho : Aparelhos()) {
			if (aparelho.id == id) {
				nome = aparelho.nome;
			}
		}
		saidas[mistura] = std::make_unique<BWSaidaDeSom>(mistura, id, nome);
	} else if (id.empty()) {
		blog(LOG_INFO, "[BW saidas] %s: desligada", kNomesSemAcento[mistura]);
	}

	config_t *config = obs_frontend_get_user_config();
	config_set_string(config, "BWEstudio", kChaves[mistura], id.c_str());
	config_save_safe(config, "tmp", nullptr);

	emit Mudou();
}

BWSaidas::Estado BWSaidas::EstadoDa(int mistura) const
{
	return (TemSaida(mistura) && saidas[mistura]) ? saidas[mistura]->Estado() : Desligada;
}

int BWSaidas::AtrasoMs(int mistura) const
{
	return (TemSaida(mistura) && saidas[mistura]) ? saidas[mistura]->AtrasoMs() : -1;
}
