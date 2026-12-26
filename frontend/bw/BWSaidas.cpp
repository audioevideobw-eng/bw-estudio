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
#include <util/platform.h>
#include <util/threading.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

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

/* tamanho de um quadro de som: 2 canais de 32 bits */
const size_t kQuadro = 2 * sizeof(float);
/* atraso que a fila procura manter entre a mistura e o aparelho */
const uint32_t kFilaAlvoMs = 60;
/* acidente: passou disso ACIMA do alvo (o aparelho parou de puxar por um tempo), a fila volta ao alvo com emenda suave */
const uint32_t kFilaFolgaMs = 200;
/* se o som chega aos trancos e a fila quase esvazia, o alvo sobe de 10 em 10 ms, até este teto */
const uint32_t kFilaAlvoTetoMs = 200;
/* o aparelho fica com pouco som guardado: o atraso mora na nossa fila, onde dá para medir e corrigir */
const uint32_t kNoAparelhoMs = 40;
const char *const kPrefixoArquivo = "arquivo:";

/* ------------------------------------------------------------------------- */
/* Seguidor de relógio.
 * Nenhum aparelho roda a 48.000 Hz exatos. Sem correção, a fila enche ou esvazia aos poucos e, depois de alguns
 * minutos, é preciso jogar som fora ou falta som. O seguidor entrega o som ao aparelho reamostrando bem fino
 * (no máximo 0,1% para mais ou para menos, mudando devagar) para manter a fila perto do alvo.
 * Enquanto a fila nunca saiu de perto do alvo, ele não toca no som: entrega amostra por amostra, igual.
 * Só o acidente (fila muito acima do máximo) pula som, com emenda de 10 ms. Falta de som vira silêncio e a volta
 * entra em rampa. Os dois são contados e vão para o registro. */
class BWSeguidor {
public:
	explicit BWSeguidor(uint32_t taxa_, uint32_t alvoMs = kFilaAlvoMs) : taxa(taxa_ ? taxa_ : 48000)
	{
		anel.assign(size_t(kCapacidade) * 2, 0.0f);
		alvoDeFabrica = double(taxa) * alvoMs / 1000.0;
		alvo = alvoDeFabrica;
		maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
		emenda = int(taxa / 100); /* 10 ms */
		FazerTabela();
		Limpar();
	}

	void Limpar()
	{
		escritos = kMeio;
		lido = double(kMeio);
		razao = 1.0;
		alvo = alvoDeFabrica;
		maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
		media = alvo;
		ganhoDoFim = 1.0f;
		quadrosDesdeASubida = 0;
		seguindo = false;
		enchendo = true;
		subindo = 0;
		pulando = 0;
		pulo = 0.0;
		std::fill(anel.begin(), anel.end(), 0.0f);
	}

	/* som chegando da mistura (2 canais intercalados) */
	void Entrar(const float *quadros, size_t n)
	{
		{
			const uint64_t agora = os_gettime_ns();
			pausaDaEntrada = ultimaEntrada ? agora - ultimaEntrada : 0;
			ultimaEntrada = agora;
		}
		for (size_t i = 0; i < n; i++) {
			const size_t onde = size_t(escritos & kMascara) * 2;
			anel[onde] = quadros[i * 2];
			anel[onde + 1] = quadros[i * 2 + 1];
			escritos++;
		}

		/* ninguém está puxando (aparelho parado): o mais velho é sobrescrito; quem lê recomeça do alvo */
		if (double(escritos) - lido > double(kCapacidade - 4 * kMeio)) {
			lido = double(escritos) - alvo;
			Ocorreu('e', double(kCapacidade));
			razao = 1.0;
			media = alvo;
			subindo = emenda;
			pulando = 0;
			ajustes++;
		}
	}

	/* som saindo para o aparelho: sempre entrega n quadros (silêncio onde faltar) */
	void Sair(float *destino, size_t n)
	{
		const double nivel = double(escritos) - lido;
		const double passou = double(n) / double(taxa);
		{
			const uint64_t agora = os_gettime_ns();
			pausaDaSaida = ultimaSaida ? agora - ultimaSaida : 0;
			ultimaSaida = agora;
		}

		/* nível médio da fila (cerca de 1 s): os blocos chegam de 21 em 21 ms e fariam o nível dançar */
		media += (nivel - media) * (passou < 1.0 ? passou : 1.0);

		/* O som está chegando aos trancos (máquina carregada, o programa aumentou a própria fila): depois de
		 * entregar este pedaço sobrariam menos de 12 ms. O alvo sobe 10 ms e o seguidor enche a fila devagar.
		 * No máximo uma subida a cada 5 s. */
		quadrosDesdeASubida += n;
		if (!enchendo && nivel - double(n) < 0.012 * taxa && quadrosDesdeASubida > uint64_t(taxa) * 5 &&
		    alvo < double(taxa) * kFilaAlvoTetoMs / 1000.0) {
			alvo += 0.010 * taxa;
			maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
			seguindo = true;
			subidasDoAlvo++;
			quadrosDesdeASubida = 0;
		}

		const double erro = media - alvo;
		if (!seguindo && (erro > 0.015 * taxa || erro < -0.015 * taxa)) {
			seguindo = true;
		}

		/* quanto reamostrar: corrige o erro em uns 10 s, até 0,1%, e muda no máximo 0,02% por segundo */
		double pedida = 1.0;
		if (seguindo) {
			pedida = 1.0 + erro / (double(taxa) * 10.0);
			pedida = pedida > 1.001 ? 1.001 : (pedida < 0.999 ? 0.999 : pedida);
		}
		const double passo = 0.0002 * passou;
		if (pedida > razao + passo) {
			razao += passo;
		} else if (pedida < razao - passo) {
			razao -= passo;
		} else {
			razao = pedida;
		}

		/* acidente: fila muito acima do máximo. Pula de volta ao alvo, emendando 10 ms. */
		if (pulando == 0 && nivel > maximo) {
			Ocorreu('a', nivel);
			pulo = double(int64_t(nivel - alvo));
			pulando = emenda;
			ajustes++;
		}

		for (size_t i = 0; i < n; i++) {
			const double resta = double(escritos) - lido;

			if (enchendo) {
				/* depois de faltar som, espera a fila chegar ao alvo e volta em rampa */
				if (resta >= alvo) {
					enchendo = false;
					subindo = emenda;
					ganhoDoFim = 1.0f;
				} else {
					destino[i * 2] = 0.0f;
					destino[i * 2 + 1] = 0.0f;
					continue;
				}
			} else if (resta < double(kMeio + 2) + (pulando ? pulo : 0.0)) {
				/* faltou som: buraco */
				Ocorreu('b', resta);
				buracos++;
				enchendo = true;
				pulando = 0;
				destino[i * 2] = 0.0f;
				destino[i * 2 + 1] = 0.0f;
				continue;
			}

			float esquerda, direita;
			Ler(lido, esquerda, direita);

			if (pulando > 0) {
				float e2, d2;
				Ler(lido + pulo, e2, d2);
				const float peso = 1.0f - float(pulando) / float(emenda);
				esquerda += (e2 - esquerda) * peso;
				direita += (d2 - direita) * peso;
				if (--pulando == 0) {
					lido += pulo;
					media = alvo;
				}
			}
			if (subindo > 0) {
				const float ganho = 1.0f - float(subindo) / float(emenda);
				esquerda *= ganho;
				direita *= ganho;
				subindo--;
			}
			/* O som está acabando: os últimos 10 ms descem em rampa, para o buraco não começar com estalo.
			 * Se o som chegar a tempo, o ganho VOLTA também em rampa (nunca de uma vez). */
			{
				float pedido = 1.0f;
				if (!pulando && resta < double(kMeio + 2 + emenda)) {
					pedido = float((resta - double(kMeio + 2)) / double(emenda));
				}
				const float passoDoGanho = 1.0f / float(emenda);
				if (pedido < ganhoDoFim) {
					ganhoDoFim = pedido; /* descer acompanha a fila, amostra por amostra */
				} else if (pedido > ganhoDoFim + passoDoGanho) {
					ganhoDoFim += passoDoGanho;
				} else {
					ganhoDoFim = pedido;
				}
				if (ganhoDoFim < 1.0f) {
					esquerda *= ganhoDoFim;
					direita *= ganhoDoFim;
				}
			}

			destino[i * 2] = esquerda;
			destino[i * 2 + 1] = direita;
			lido += razao;
		}
	}

	double NaFilaMs() const { return (double(escritos) - lido) * 1000.0 / double(taxa); }
	double AlvoMs() const { return alvo * 1000.0 / double(taxa); }
	long subidasDoAlvo = 0;
	double MediaMs() const { return media * 1000.0 / double(taxa); }
	double Razao() const { return razao; }
	bool Seguindo() const { return seguindo; }
	bool Enchendo() const { return enchendo; }
	long ajustes = 0;
	long buracos = 0;

	/* Cada buraco ou ajuste fica anotado com o tamanho da fila logo antes e com o tempo que a linha de som do
	 * programa (quem põe) e a linha da saída (quem tira) ficaram sem rodar. Serve para separar "a máquina travou"
	 * de "o seguidor errou". Quem chama Sair() lê e esvazia a lista, fora da hora crítica. */
	struct Ocorrencia {
		char tipo; /* b = buraco; a = ajuste de uma vez (fila alta demais); e = ajuste porque ninguém puxava */
		uint64_t quando;
		double filaMs;
		double pausaDaEntradaMs;
		double pausaDaSaidaMs;
		double desdeAEntradaMs;
	};
	std::vector<Ocorrencia> ocorrencias;
	void Ocorreu(char tipo, double fila)
	{
		if (ocorrencias.size() >= 64) {
			return;
		}
		const uint64_t agora = os_gettime_ns();
		ocorrencias.push_back({tipo, agora, fila * 1000.0 / double(taxa), double(pausaDaEntrada) / 1e6, double(pausaDaSaida) / 1e6,
				       ultimaEntrada ? double(agora - ultimaEntrada) / 1e6 : 0.0});
	}
	uint64_t ultimaEntrada = 0, ultimaSaida = 0, pausaDaEntrada = 0, pausaDaSaida = 0;

private:
	static const int kToques = 32;
	static const int kMeio = kToques / 2;
	static const int kFases = 512;
	static const uint64_t kCapacidade = 1 << 17; /* quadros: 2,7 s a 48 kHz */
	static const uint64_t kMascara = kCapacidade - 1;

	/* filtro de reamostragem: seno cardinal com janela de Kaiser, 32 pontos, 512 posições entre amostras */
	void FazerTabela()
	{
		tabela.assign(size_t(kFases + 1) * kToques, 0.0f);
		const double pi = 3.14159265358979323846;
		const double beta = 9.0;
		const auto bessel = [](double x) {
			double soma = 1.0, termo = 1.0;
			for (int k = 1; k < 40; k++) {
				termo *= (x / (2.0 * k)) * (x / (2.0 * k));
				soma += termo;
			}
			return soma;
		};
		const double base = bessel(beta);

		for (int fase = 0; fase <= kFases; fase++) {
			const double fracao = double(fase) / double(kFases);
			double soma = 0.0;
			double linha[kToques];
			for (int k = 0; k < kToques; k++) {
				const double x = double(k - (kMeio - 1)) - fracao;
				const double seno = (x > -1e-9 && x < 1e-9) ? 1.0 : sin(pi * x) / (pi * x);
				const double pos = x / double(kMeio);
				const double janela = (pos <= -1.0 || pos >= 1.0) ? 0.0 : bessel(beta * sqrt(1.0 - pos * pos)) / base;
				linha[k] = seno * janela;
				soma += linha[k];
			}
			for (int k = 0; k < kToques; k++) {
				tabela[size_t(fase) * kToques + k] = float(linha[k] / soma);
			}
		}
	}

	inline void Ler(double onde, float &esquerda, float &direita) const
	{
		const uint64_t inteiro = uint64_t(onde);
		const double fracao = onde - double(inteiro);

		/* em cima da amostra: devolve a própria amostra, sem conta nenhuma */
		if (fracao == 0.0) {
			const size_t lugar = size_t(inteiro & kMascara) * 2;
			esquerda = anel[lugar];
			direita = anel[lugar + 1];
			return;
		}

		const double posicao = fracao * double(kFases);
		const int fase = int(posicao);
		const float mistura = float(posicao - double(fase));
		const float *a = &tabela[size_t(fase) * kToques];
		const float *b = a + kToques;

		float e = 0.0f, d = 0.0f;
		uint64_t i = inteiro - uint64_t(kMeio - 1);
		for (int k = 0; k < kToques; k++, i++) {
			const float peso = a[k] + (b[k] - a[k]) * mistura;
			const size_t lugar = size_t(i & kMascara) * 2;
			e += anel[lugar] * peso;
			d += anel[lugar + 1] * peso;
		}
		esquerda = e;
		direita = d;
	}

	const uint32_t taxa;
	std::vector<float> anel;
	std::vector<float> tabela;
	uint64_t escritos = 0;
	double lido = 0.0;
	double razao = 1.0;
	double media = 0.0;
	double alvo = 0.0;
	double alvoDeFabrica = 0.0;
	double maximo = 0.0;
	float ganhoDoFim = 1.0f;
	uint64_t quadrosDesdeASubida = 0;
	double pulo = 0.0;
	int emenda = 480;
	int subindo = 0;
	int pulando = 0;
	bool seguindo = false;
	bool enchendo = true;
};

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
	BWSaidaDeSom(int mistura_, const std::string &id_, const std::string &nome_, double relogioDeBancada_, uint32_t alvoMs)
		: mistura(mistura_),
		  id(id_),
		  nomeDoAparelho(nome_),
		  relogioDeBancada(relogioDeBancada_)
	{
		audio = obs_get_audio();
		taxa = audio ? audio_output_get_sample_rate(audio) : 48000;
		if (taxa == 0) {
			taxa = 48000;
		}
		seguidor = std::make_unique<BWSeguidor>(taxa, alvoMs);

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
		if (eu->recebendo) {
			eu->seguidor->Entrar(reinterpret_cast<const float *>(dados->data[0]), size_t(dados->frames));
		}
	}

	void Receber(bool sim)
	{
		std::lock_guard<std::mutex> guarda(travaDaFila);
		recebendo = sim;
		seguidor->Limpar();
		contas = 0;
		menorMs = 1000000;
		maiorMs = -1;
		menorRazao = 1.0;
		maiorRazao = 1.0;
		buracosDoAparelho = 0;
	}

	/* dorme até 'ms' ou até mandarem parar; devolve false se é para parar */
	bool Dormir(int ms)
	{
		std::unique_lock<std::mutex> guarda(travaDoSono);
		acorda.wait_for(guarda, std::chrono::milliseconds(ms), [this]() { return parar.load(); });
		return !parar.load();
	}

	/* chamada com a trava da fila na mão, depois de cada entrega: anota o atraso para a tela e para o registro */
	/* escreve no registro as ocorrências do seguidor (chamado com a trava da fila na mão, depois de Sair) */
	void Ocorrencias()
	{
		if (!seguidor || seguidor->ocorrencias.empty()) {
			return;
		}
		for (const auto &o : seguidor->ocorrencias) {
			blog(LOG_WARNING,
			     "[BW saidas] %s: %s; fila logo antes: %.1f ms; a linha de som do programa estava ha %.1f ms sem entregar (entre as duas ultimas entregas: %.1f ms); entre as duas ultimas retiradas da saida: %.1f ms",
			     Nome(),
			     o.tipo == 'b' ? "BURACO (faltou som na fila)"
					   : (o.tipo == 'a' ? "AJUSTE de uma vez (fila alta demais)" : "AJUSTE de uma vez (a saida nao puxava)"),
			     o.filaMs, o.desdeAEntradaMs, o.pausaDaEntradaMs, o.pausaDaSaidaMs);
		}
		seguidor->ocorrencias.clear();
	}

	void Anotar(int noAparelhoMs)
	{
		const int daFila = int(seguidor->MediaMs() + 0.5);
		filaMs.store(daFila);
		aparelhoMs.store(noAparelhoMs);
		atrasoMs.store(daFila + noAparelhoMs);

		/* os 5 primeiros segundos são o arranque e ficam fora do mínimo e do máximo */
		if (++contas > 1000 && !seguidor->Enchendo()) {
			const int total = daFila + noAparelhoMs;
			menorMs = total < menorMs ? total : menorMs;
			maiorMs = total > maiorMs ? total : maiorMs;
			const double razao = seguidor->Razao();
			menorRazao = razao < menorRazao ? razao : menorRazao;
			maiorRazao = razao > maiorRazao ? razao : maiorRazao;
		}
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

	/* chamada ao parar de tocar (fim do programa, troca de aparelho ou aparelho que sumiu) */
	void Resumo()
	{
		long ajustes, buracos, subidas;
		bool seguindo;
		int alvoAgora;
		{
			std::lock_guard<std::mutex> guarda(travaDaFila);
			ajustes = seguidor->ajustes;
			buracos = seguidor->buracos + buracosDoAparelho;
			seguindo = seguidor->Seguindo();
			subidas = seguidor->subidasDoAlvo;
			alvoAgora = int(seguidor->AlvoMs() + 0.5);
		}
		blog(LOG_INFO,
		     "[BW saidas] %s: atraso da saida de %d a %d ms (alvo %d na fila, subiu %ld vezes por som chegando aos trancos; + ate %d no aparelho); a mistura chega %d ms depois do som entrar; %ld ajustes de uma vez; %ld buracos; relogio do aparelho %s (reamostragem de %+.4f%% a %+.4f%%)",
		     Nome(), maiorMs < 0 ? 0 : menorMs, maiorMs < 0 ? 0 : maiorMs, alvoAgora, subidas, aparelhoMs.load(),
		     atrasoDaMisturaMs.load(), ajustes, buracos, seguindo ? "seguido" : "igual ao do programa, som entregue sem mexer",
		     (menorRazao - 1.0) * 100.0, (maiorRazao - 1.0) * 100.0);
	}

	/* Aparelho de bancada: grava num arquivo o que iria para o aparelho (float de 32 bits, 2 canais).
	 * Só existe para a máquina de prova, que não tem placa de som. Puxa o som no ritmo de um relógio próprio,
	 * que a bancada pode pôr um pouco fora de 48.000 Hz para imitar um aparelho de verdade. */
	bool TocarEmArquivo()
	{
		FILE *saida = os_fopen(id.c_str() + strlen(kPrefixoArquivo), "wb");
		if (!saida) {
			return false;
		}

		const double relogio = relogioDeBancada > 1000.0 ? relogioDeBancada : double(taxa);
		blog(LOG_INFO, "[BW saidas] %s: saindo para um arquivo de bancada; o programa a %u Hz, o aparelho de bancada a %.0f Hz",
		     Nome(), taxa, relogio);
		Receber(true);
		estado.store(BWSaidas::Tocando);

		std::vector<float> pedaco;
		const uint64_t inicio = os_gettime_ns();
		uint64_t entregues = 0;
		bool bem = true;
		while (bem && Dormir(5)) {
			const double segundos = double(os_gettime_ns() - inicio) / 1000000000.0;
			const uint64_t devidos = uint64_t(segundos * relogio);
			size_t vai = devidos > entregues ? size_t(devidos - entregues) : 0;
			if (vai == 0) {
				continue;
			}
			/* se a máquina travou por um instante, não tenta recuperar tudo de uma vez */
			vai = vai > size_t(taxa) ? size_t(taxa) : vai;

			pedaco.resize(vai * 2);
			{
				std::lock_guard<std::mutex> guarda(travaDaFila);
				seguidor->Sair(pedaco.data(), vai);
				Ocorrencias();
				Anotar(0);
			}
			entregues = devidos;
			bem = fwrite(pedaco.data(), sizeof(float), pedaco.size(), saida) == pedaco.size();
		}

		Resumo();
		Receber(false);
		fclose(saida);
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

		/* o aparelho fica com uns 40 ms guardados (o relógio do Windows acorda a cada 15 ms); o resto do atraso
		 * mora na nossa fila, onde o seguidor mede e corrige */
		const UINT32 guardar = UINT32(uint64_t(taxa) * kNoAparelhoMs / 1000);
		bool alimentou = false;

		while (Dormir(5)) {
			UINT32 cheio = 0;
			if (FAILED(cliente->GetCurrentPadding(&cheio))) {
				break;
			}

			const UINT32 livre = quadrosDoAparelho > cheio ? quadrosDoAparelho - cheio : 0;
			UINT32 vai = cheio < guardar ? guardar - cheio : 0;
			vai = vai < livre ? vai : livre;
			const int noAparelho = int(uint64_t(cheio) * 1000 / taxa) + int(declarado / 10000);

			if (vai == 0) {
				continue;
			}

			BYTE *destino = nullptr;
			if (FAILED(entrega->GetBuffer(vai, &destino)) || !destino) {
				break;
			}
			{
				std::lock_guard<std::mutex> guarda(travaDaFila);
				seguidor->Sair(reinterpret_cast<float *>(destino), size_t(vai));
				/* o aparelho esvaziou entre duas entregas: tocou silêncio por um instante */
				if (alimentou && cheio == 0 && !seguidor->Enchendo()) {
					buracosDoAparelho++;
				}
				alimentou = !seguidor->Enchendo();
				Ocorrencias();
				Anotar(noAparelho);
			}
			if (FAILED(entrega->ReleaseBuffer(vai, 0))) {
				break;
			}
		}

		Resumo();
		Receber(false);
		cliente->Stop();
		return true;
	}
#endif

	const int mistura;
	const std::string id;
	const std::string nomeDoAparelho;
	const double relogioDeBancada;
	audio_t *audio = nullptr;
	uint32_t taxa = 48000;
	bool ligadaNaMistura = false;

	/* a trava da fila guarda o seguidor e as anotações abaixo */
	std::mutex travaDaFila;
	std::unique_ptr<BWSeguidor> seguidor;
	bool recebendo = false;
	long contas = 0;
	int menorMs = 1000000;
	int maiorMs = -1;
	double menorRazao = 1.0;
	double maiorRazao = 1.0;
	long buracosDoAparelho = 0;

	std::thread fio;
	std::mutex travaDoSono;
	std::condition_variable acorda;
	std::atomic<bool> parar{false};

	std::atomic<int> estado{BWSaidas::Desligada};
	std::atomic<int> atrasoMs{0};
	std::atomic<int> filaMs{0};
	std::atomic<int> aparelhoMs{0};
	std::atomic<int> atrasoDaMisturaMs{0};
};

/* ------------------------------------------------------------------------- */
/* Ensaio do seguidor em tempo simulado (só na bancada): a mesma classe que toca de verdade recebe um tom de 1 kHz
 * em blocos de 1024, como o programa entrega, e é puxada de 5 em 5 ms por um "aparelho" com o relógio pedido.
 * Roda o equivalente a horas em segundos e diz no registro o que aconteceu. */
static void EnsaiarRelogio(double hz, int segundos, bool aosTrancos)
{
	const uint32_t taxa = 48000;
	const double amplitude = 0.25;
	const double doisPi = 6.283185307179586;
	BWSeguidor seguidor(taxa);

	std::vector<float> bloco(1024 * 2);
	std::vector<float> saida;
	double fase = 0.0;
	const double passoDaFase = doisPi * 1000.0 / double(taxa);
	double deveProduzir = 0.0, deveConsumir = 0.0;
	double anterior = 0.0;
	double maiorSalto = 0.0;
	double menorMedia = 1e9, maiorMedia = -1e9, menorFila = 1e9;
	double menorRazao = 1.0, maiorRazao = 1.0;
	uint64_t tocados = 0;
	const uint64_t inicio = os_gettime_ns();
	const long voltas = long(segundos) * 200;

	for (long volta = 0; volta < voltas; volta++) {
		deveProduzir += double(taxa) * 0.005;
		/* aos trancos: a cada 2 s, o som atrasa 45 ms e depois chega tudo junto */
		const bool segurando = aosTrancos && (volta % 400) < 9;
		while (!segurando && deveProduzir >= 1024.0) {
			for (int i = 0; i < 1024; i++) {
				const float valor = float(amplitude * sin(fase));
				bloco[size_t(i) * 2] = valor;
				bloco[size_t(i) * 2 + 1] = valor;
				fase += passoDaFase;
				if (fase > doisPi) {
					fase -= doisPi;
				}
			}
			seguidor.Entrar(bloco.data(), 1024);
			deveProduzir -= 1024.0;
		}

		deveConsumir += hz * 0.005;
		const size_t vai = size_t(deveConsumir);
		deveConsumir -= double(vai);
		if (vai == 0) {
			continue;
		}
		saida.resize(vai * 2);
		seguidor.Sair(saida.data(), vai);

		/* o arranque (encher a fila e a rampa de entrada) fica fora das medidas: vale depois de 10 s */
		const bool valendo = volta > 2000;
		for (size_t i = 0; i < vai; i++) {
			const double agora = double(saida[i * 2]);
			if (valendo) {
				const double salto = agora > anterior ? agora - anterior : anterior - agora;
				maiorSalto = salto > maiorSalto ? salto : maiorSalto;
				tocados++;
			}
			anterior = agora;
		}
		if (valendo) {
			const double media = seguidor.MediaMs();
			const double fila = seguidor.NaFilaMs();
			menorMedia = media < menorMedia ? media : menorMedia;
			maiorMedia = media > maiorMedia ? media : maiorMedia;
			menorFila = fila < menorFila ? fila : menorFila;
			const double razao = seguidor.Razao();
			menorRazao = razao < menorRazao ? razao : menorRazao;
			maiorRazao = razao > maiorRazao ? razao : maiorRazao;
		}
	}

	const double saltoNormal = amplitude * doisPi * 1000.0 / double(taxa);
	blog(LOG_INFO,
	     "[BW saidas] ensaio de relogio: aparelho a %.0f Hz%s, %d s simulados em %.1f s: %ld ajustes de uma vez, %ld buracos, atraso medio de %.1f a %.1f ms (alvo %d, subiu %ld vezes), fila nunca abaixo de %.1f ms, maior salto %.3fx a onda de 1 kHz em %llu amostras, reamostragem de %+.4f%% a %+.4f%%, relogio %s",
	     hz, aosTrancos ? " com o som chegando aos trancos" : "", segundos, double(os_gettime_ns() - inicio) / 1000000000.0,
	     seguidor.ajustes, seguidor.buracos, menorMedia, maiorMedia, int(seguidor.AlvoMs() + 0.5), seguidor.subidasDoAlvo,
	     menorFila, maiorSalto / saltoNormal, (unsigned long long)tocados,
	     (menorRazao - 1.0) * 100.0, (maiorRazao - 1.0) * 100.0, seguidor.Seguindo() ? "seguido" : "igual, som sem mexer");
}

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
	relogioDeBancada = deBancada ? config_get_double(config, "BWEstudio", "SaidasRelogioDeBancada") : 0.0;
	/* alvo da fila de cada saída: 60 ms de fábrica; de 30 a 200 para quem quiser medir com menos atraso */
	config_set_default_int(config, "BWEstudio", "SaidasAlvoMs", kFilaAlvoMs);
	const int pedido = int(config_get_int(config, "BWEstudio", "SaidasAlvoMs"));
	alvoMs = uint32_t(pedido < 30 ? 30 : (pedido > 200 ? 200 : pedido));
	ligado = true;

	/* só na bancada: ensaio do seguidor de relógio em tempo simulado, numa linha de trabalho à parte */
	const char *ensaio = deBancada ? config_get_string(config, "BWEstudio", "SaidasEnsaioDeRelogio") : nullptr;
	if (ensaio && *ensaio) {
		const int segundos = int(config_get_int(config, "BWEstudio", "SaidasEnsaioSegundos"));
		const std::string lista = ensaio;
		linhaDoEnsaio = std::thread([lista, segundos]() {
			os_set_thread_name("bw-ensaio-de-relogio");
			size_t inicio = 0;
			while (inicio < lista.size()) {
				size_t fim = lista.find(',', inicio);
				if (fim == std::string::npos) {
					fim = lista.size();
				}
				const std::string pedaco = lista.substr(inicio, fim - inicio);
				const double hz = atof(pedaco.c_str());
				/* um "t" no fim (48010t) ensaia com o som chegando aos trancos */
				const bool aosTrancos = !pedaco.empty() && pedaco.back() == 't';
				if (hz > 40000.0 && hz < 60000.0) {
					EnsaiarRelogio(hz, segundos > 0 && segundos <= 36000 ? segundos : 7200, aosTrancos);
				}
				inicio = fim + 1;
			}
		});
	}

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
	     "[BW saidas] motor ligado; %d de 3 saidas com aparelho escolhido (Sala, Fone, Telao); o Windows mostra %d aparelhos de saida de som; alvo da fila %u ms",
	     escolhidas, int(Aparelhos().size()), alvoMs);
}

void BWSaidas::Desligar()
{
	ligado = false;
	for (auto &saida : saidas) {
		saida.reset();
	}
	if (linhaDoEnsaio.joinable()) {
		linhaDoEnsaio.join();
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
		saidas[mistura] = std::make_unique<BWSaidaDeSom>(mistura, id, nome, arquivo ? relogioDeBancada : 0.0, alvoMs);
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
