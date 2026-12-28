/******************************************************************************
    BW Estúdio ao vivo: cada mistura num aparelho de som. Veja BWSaidas.hpp.
    O jeito de abrir e alimentar o aparelho segue o monitor de som do próprio
    programa (libobs/audio-monitoring/win32/wasapi-output.c, GPL v2 ou posterior).
******************************************************************************/
#include "BWSaidas.hpp"
#include "BWRotas.hpp"
#include "BWTelas.hpp"
#include "BWReuniao.hpp"

#include <QGuiApplication>
#include <QScreen>

#include <obs-frontend-api.h>
#include <media-io/audio-io.h>
#include <util/config-file.h>
#include <util/platform.h>
#include <util/threading.h>
#include <graphics/graphics.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <algorithm>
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
/* bancada: aos N segundos de aparelho aberto, o aparelho de bancada fica parado tantos ms e NÃO recupera (como um
 * aparelho de verdade que travou). Chaves SaidasDeBancadaTrancoMs e SaidasDeBancadaTrancoAosS; só com SaidasDeBancada. */
std::atomic<int> gTrancoDeBancadaMs{0};
std::atomic<int> gTrancoDeBancadaAosS{0};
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
	/* fontePodeParar: o seguidor recebe o som de UMA fonte (3.14), e fonte para de mandar som por conta própria
	 * (o vídeo acabou). Mais de 150 ms sem entrega é "parada da fonte": não conta buraco nem sobe o alvo. */
	explicit BWSeguidor(uint32_t taxa_, uint32_t alvoMs = kFilaAlvoMs, bool fontePodeParar_ = false)
		: taxa(taxa_ ? taxa_ : 48000),
		  fontePodeParar(fontePodeParar_)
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
		quadrosDesdeADescida = 0;
		esperaDaDescida = uint64_t(taxa) * 60;
		jaSubiu = false;
		seguindo = false;
		enchendo = true;
		subindo = 0;
		pulando = 0;
		pulo = 0.0;
		baseValida = false;
		quadrosAcimaDoMaximo = 0;
		quadrosAcimaDaVolta = 0;
		std::fill(anel.begin(), anel.end(), 0.0f);
	}

	/* som chegando da mistura (2 canais intercalados) */
	void Entrar(const float *quadros, size_t n)
	{
		{
			const uint64_t agora = os_gettime_ns();
			pausaDaEntrada = ultimaEntrada ? agora - ultimaEntrada : 0;
			ultimaEntrada = agora;
			/* Cada fonte entrega o som em blocos do tamanho dela: um vídeo com AAC, 21 ms; um WAV ou um MOV
			 * com som PCM, 85 ms, e o bloco inteiro chega no COMEÇO da hora dele. Contar o atraso pelo tanto
			 * que há na fila faria o som de bloco grande sair mais tarde (ou, com fila curta, faltar a cada
			 * bloco: medido na 3.14b). Por isso o atraso é contado pela HORA do som: guarda-se a hora em que
			 * o primeiro som de cada bloco chegou, menos a posição dele no fluxo; o menor valor dos últimos
			 * 1 a 2 s diz a que hora cada amostra "vence". O que está na fila mas ainda não venceu não conta
			 * como atraso (ver NaoVencido). A fila guarda o bloco inteiro; o som toca sempre alvo ms depois
			 * da hora dele, seja o bloco de 10, 21 ou 85 ms. */
			if (fontePodeParar) {
				if (baseValida && pausaDaEntrada > 150000000ULL) {
					baseValida = false; /* a fonte parou e voltou: recomeça a conta da hora */
				}
				if (!baseValida) {
					quadrosDaFonte = 0;
				}
				const int64_t desvio = int64_t(agora) - int64_t(double(quadrosDaFonte) * 1e9 / double(taxa));
				if (!baseValida) {
					menorAnterior = desvio;
					menorAtual = desvio;
					inicioDaJanela = agora;
					baseValida = true;
				} else if (agora - inicioDaJanela > 1000000000ULL) {
					menorAnterior = menorAtual;
					menorAtual = desvio;
					inicioDaJanela = agora;
				} else if (desvio < menorAtual) {
					menorAtual = desvio;
				}
				quadrosDaFonte += n;
				if (double(n) > maiorBloco) {
					maiorBloco = double(n);
					blocoMudou = maiorBloco > 0.030 * taxa;
				}
			}
			if (pendente) {
				/* o som voltou logo: a falta foi buraco de verdade */
				pendente = false;
				buracos++;
				Ocorreu('b', pendenteFila);
			}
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

	/* Quadros que estão na fila mas cuja hora ainda não chegou (o resto do bloco que a fonte entregou adiantado). */
	double NaoVencido(uint64_t agora) const
	{
		if (!fontePodeParar || !baseValida) {
			return 0.0;
		}
		const int64_t base = menorAnterior < menorAtual ? menorAnterior : menorAtual;
		const double vencidos = double(int64_t(agora) - base) * double(taxa) / 1e9;
		const double sobra = double(quadrosDaFonte) - vencidos;
		const double fisico = double(escritos) - lido;
		if (sobra <= 0.0 || fisico <= 0.0) {
			return 0.0;
		}
		return sobra < fisico ? sobra : fisico;
	}

	/* som saindo para o aparelho: sempre entrega n quadros (silêncio onde faltar) */
	void Sair(float *destino, size_t n)
	{
		const double naoVencido = NaoVencido(os_gettime_ns());
		const double fisico = double(escritos) - lido;
		/* nível = atraso do som que está tocando, em quadros (para a mistura inteira, é a própria fila) */
		const double nivel = fisico - naoVencido;
		const double passou = double(n) / double(taxa);
		{
			const uint64_t agora = os_gettime_ns();
			pausaDaSaida = ultimaSaida ? agora - ultimaSaida : 0;
			ultimaSaida = agora;
		}

		/* faltou som e ele não voltou em 150 ms: a fonte parou (não é buraco). Desfaz a subida de alvo que a
		 * parada tenha causado e deixa o seguidor pronto para recomeçar do zero quando o som voltar. */
		if (pendente && ultimaSaida - ultimaEntrada > 150000000ULL) {
			pendente = false;
			paradas++;
			Ocorreu('p', pendenteFila);
			if (subiuEm && ultimaSaida - subiuEm < 1000000000ULL && alvo > alvoDeFabrica) {
				alvo -= 0.010 * taxa;
				maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
				subidasDoAlvo--;
			}
			subiuEm = 0;
			razao = 1.0;
			seguindo = false;
			lido = double(escritos);
			media = alvo;
			baseValida = false;
			quadrosAcimaDoMaximo = 0;
			quadrosAcimaDaVolta = 0;
		}

		/* nível médio da fila (cerca de 1 s): os blocos chegam de 21 em 21 ms e fariam o nível dançar.
		 * Enquanto a fila enche (fonte parada ou recomeçando), a média fica no alvo: não há o que seguir. */
		/* a fonte não entrega há mais de um bloco e 60 ms (acabou, ou está travada): a fila só esvazia e não há
		 * relógio para seguir. Sem isto, o fim de cada vídeo ligava o seguidor por engano (visto na 3.9b-2). */
		const bool fonteCalada = fontePodeParar && ultimaEntrada &&
					 ultimaSaida - ultimaEntrada > uint64_t((maiorBloco / double(taxa) + 0.060) * 1e9) && ultimaSaida > ultimaEntrada;
		if ((enchendo || fonteCalada || pendente) && fontePodeParar) {
			if (enchendo) {
				media = alvo;
			}
		} else {
			media += (nivel - media) * (passou < 1.0 ? passou : 1.0);
		}

		/* O som está chegando aos trancos (máquina carregada, o programa aumentou a própria fila): depois de
		 * entregar este pedaço sobrariam menos de 12 ms. O alvo sobe 10 ms e o seguidor enche a fila devagar.
		 * No máximo uma subida a cada 5 s. */
		quadrosDesdeASubida += n;
		if (!enchendo && !fonteCalada && !pendente && fisico - double(n) < 0.012 * taxa && quadrosDesdeASubida > uint64_t(taxa) * 5 &&
		    alvo < double(taxa) * kFilaAlvoTetoMs / 1000.0) {
			/* subiu de novo menos de 5 minutos depois da última subida: a espera para descer dobra (até 10 minutos),
			 * para o alvo não ficar no sobe e desce (líder, 26/12 16h35) */
			if (jaSubiu && quadrosDesdeASubida < uint64_t(taxa) * 300) {
				esperaDaDescida = std::min<uint64_t>(esperaDaDescida * 2, uint64_t(taxa) * 600);
			}
			jaSubiu = true;
			alvo += 0.010 * taxa;
			maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
			seguindo = true;
			subidasDoAlvo++;
			quadrosDesdeASubida = 0;
			quadrosDesdeADescida = 0;
			subiuEm = ultimaSaida;
		}

		/* O alvo que subiu por causa de um tranco DESCE: 10 ms a cada 60 s de som entregue sem nova subida, até o
		 * valor de fábrica. Sem pulo: só o alvo muda, e o seguidor esvazia a diferença devagar (1 ms por segundo). */
		quadrosDesdeADescida += n;
		if (alvo > alvoDeFabrica + 1.0 && !enchendo && !pendente && quadrosDesdeASubida > esperaDaDescida &&
		    quadrosDesdeADescida > esperaDaDescida) {
			alvo = std::max(alvoDeFabrica, alvo - 0.010 * taxa);
			maximo = alvo + double(taxa) * kFilaFolgaMs / 1000.0;
			seguindo = true;
			jaSeguiu = true;
			descidasDoAlvo++;
			quadrosDesdeADescida = 0;
		}

		const double erro = media - alvo;
		if (!seguindo && !fonteCalada && !pendente && !enchendo && (erro > 0.015 * taxa || erro < -0.015 * taxa)) {
			seguindo = true;
			jaSeguiu = true;
			Ocorreu('s', media);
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

		/* acidente: fila muito acima do máximo. Pula de volta ao alvo, emendando 10 ms.
		 * Só depois de 250 ms seguidos acima do máximo: quando quem tira o som trava um instante (medido na
		 * 3.14: 243 ms), a fila enche e o próprio aparelho a esvazia em seguida. Pular nessa hora jogava fora
		 * som que ia ser pedido logo depois, e virava buraco.
		 *
		 * VOLTA DEPOIS DE UM TRANCO (líder, 26/12 15h15): o seguidor só corrige 1 ms por segundo; um tranco de
		 * 130 ms deixaria o som atrasado por minutos. Mais de 40 ms acima do alvo por 2 s seguidos de som
		 * entregue: volta ao alvo de uma vez, com a mesma emenda de 10 ms.
		 * O tempo é contado em som já entregue ANTES desta chamada (não em relógio): o pedaço grande que o
		 * aparelho pede para recuperar um travamento não dispara o pulo. */
		const bool acimaDoMaximo = nivel > maximo;
		const bool acimaDaVolta = !enchendo && nivel > alvo + 0.040 * taxa;
		if (pulando == 0 && ((acimaDoMaximo && quadrosAcimaDoMaximo > uint64_t(taxa) / 4) ||
				     (acimaDaVolta && quadrosAcimaDaVolta > uint64_t(taxa) * 2))) {
			Ocorreu('a', nivel);
			pulo = double(int64_t(nivel - alvo));
			pulando = emenda;
			ajustes++;
			quadrosAcimaDoMaximo = 0;
			quadrosAcimaDaVolta = 0;
		} else {
			quadrosAcimaDoMaximo = acimaDoMaximo ? quadrosAcimaDoMaximo + n : 0;
			quadrosAcimaDaVolta = acimaDaVolta ? quadrosAcimaDaVolta + n : 0;
		}

		for (size_t i = 0; i < n; i++) {
			const double resta = double(escritos) - lido;

			if (enchendo) {
				/* depois de faltar som, espera o atraso chegar ao alvo e volta em rampa */
				const double aindaNaoVenceu = naoVencido > double(i) ? naoVencido - double(i) : 0.0;
				if (resta - aindaNaoVenceu >= alvo) {
					/* voltando de um buraco: o som que já venceu além do alvo é descartado aqui mesmo, no
					 * silêncio, para o som voltar no atraso certo (e não atrasado pelo que acumulou) */
					const double sobra = resta - aindaNaoVenceu - alvo;
					if (sobra >= 1.0) {
						lido += double(int64_t(sobra));
					}
					enchendo = false;
					subindo = emenda;
					ganhoDoFim = 1.0f;
				} else {
					destino[i * 2] = 0.0f;
					destino[i * 2 + 1] = 0.0f;
					continue;
				}
			} else if (resta < double(kMeio + 2) + (pulando ? pulo : 0.0)) {
				/* faltou som: buraco. Com uma fonte só, espera 150 ms para saber se foi buraco ou se a fonte parou */
				if (fontePodeParar) {
					pendente = true;
					pendenteFila = resta;
				} else {
					Ocorreu('b', resta);
					buracos++;
				}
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
	long descidasDoAlvo = 0;
	double MediaMs() const { return media * 1000.0 / double(taxa); }
	double Razao() const { return razao; }
	bool Seguindo() const { return seguindo; }
	bool jaSeguiu = false;
	bool Enchendo() const { return enchendo; }
	long ajustes = 0;
	long buracos = 0;
	long paradas = 0;
	/* a fila desta fonte subiu por causa do tamanho do bloco dela: quem chama anota no registro e apaga */
	bool blocoMudou = false;
	double BlocoMs() const { return maiorBloco * 1000.0 / double(taxa); }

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
	/* conta da hora do som (ver Entrar) */
	bool baseValida = false;
	uint64_t quadrosDaFonte = 0, inicioDaJanela = 0, quadrosAcimaDoMaximo = 0, quadrosAcimaDaVolta = 0;
	uint64_t quadrosDesdeADescida = 0, esperaDaDescida = 0;
	bool jaSubiu = false;
	int64_t menorAnterior = 0, menorAtual = 0;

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
	const bool fontePodeParar;
	double maiorBloco = 0.0;
	bool pendente = false;
	double pendenteFila = 0.0;
	uint64_t subiuEm = 0;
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
/* 3.14 · Saídas direto da fonte.
 * O som de cada saída física é tirado de cada FONTE (antes da mistura do programa, que tem uma reserva que só cresce)
 * e somado aqui. Plano: docs/estudio-bw/entregas/3.14-saidas-direto-da-fonte.md no repositório da pasta compartilhada. */

/* Uma fonte ligada numa saída: a fila com o seguidor de relógio dela e o ganho em rampa. */
struct BWEntrada {
	BWEntrada(uint32_t taxa, uint32_t alvoMs, const std::string &nome_, std::atomic<bool> *aberta_)
		: seguidor(taxa, alvoMs, true),
		  nome(nome_),
		  aberta(aberta_)
	{
	}
	std::mutex trava;
	BWSeguidor seguidor;
	const std::string nome;
	/* a saída está tocando? fechada, a tomada nem guarda o som */
	std::atomic<bool> *aberta;
	std::atomic<float> alvoDoGanho{0.0f};
	std::atomic<bool> calada{true};
	/* só a linha do aparelho mexe */
	float ganho = 0.0f;
};

/* D7: volume do MASTER nas saídas de aparelho que seguem o Master (de fábrica, Sala e Telão; Fone não segue).
 * Um ganho por saída, escrito pela tela e lido pela linha do aparelho, sem trava. 1 = não mexe. */
static std::atomic<float> gGanhoDaSaida[6] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

/* Um por saída. Roda na linha do aparelho: puxa de cada entrada, aplica o ganho em rampa e soma. */
class BWMisturador {
public:
	/* D7: de qual ganho de saída esta soma depende (nullptr = nenhum) */
	std::atomic<float> *ganhoDaSaida = nullptr;
	float ganhoDaSaidaAgora = 1.0f;

	BWMisturador(uint32_t taxa_, uint32_t alvoMs_, int rampaMs) : taxa(taxa_ ? taxa_ : 48000), alvoMs(alvoMs_)
	{
		const int ms = rampaMs < 1 ? 1 : rampaMs;
		passoDoGanho = 1000.0f / (float(taxa) * float(ms));
	}

	std::shared_ptr<BWEntrada> Nova(const std::string &nome)
	{
		auto entrada = std::make_shared<BWEntrada>(taxa, alvoMs, nome, &aberta);
		std::lock_guard<std::mutex> guarda(travaDaLista);
		entradas.push_back(entrada);
		return entrada;
	}

	void Tirar(const std::shared_ptr<BWEntrada> &entrada)
	{
		std::lock_guard<std::mutex> guarda(travaDaLista);
		for (size_t i = 0; i < entradas.size(); i++) {
			if (entradas[i] == entrada) {
				std::lock_guard<std::mutex> dela(entrada->trava);
				ajustesDasQueSairam += entrada->seguidor.ajustes;
				buracosDasQueSairam += entrada->seguidor.buracos;
				entradas.erase(entradas.begin() + ptrdiff_t(i));
				break;
			}
		}
	}

	void Abrir(bool sim)
	{
		aberta.store(sim);
		std::lock_guard<std::mutex> guarda(travaDaLista);
		for (auto &entrada : entradas) {
			std::lock_guard<std::mutex> dela(entrada->trava);
			entrada->seguidor.Limpar();
			entrada->seguidor.ajustes = 0;
			entrada->seguidor.buracos = 0;
			entrada->seguidor.subidasDoAlvo = 0;
			entrada->seguidor.jaSeguiu = false;
			entrada->seguidor.ocorrencias.clear();
			entrada->ganho = 0.0f;
		}
		ajustesDasQueSairam = 0;
		buracosDasQueSairam = 0;
		seguiu = false;
	}

	struct Anotada {
		std::string fonte;
		BWSeguidor::Ocorrencia o;
	};

	/* sempre entrega n quadros (2 canais intercalados) */
	void Sair(float *destino, size_t n)
	{
		std::fill(destino, destino + n * 2, 0.0f);
		{
			std::lock_guard<std::mutex> guarda(travaDaLista);
			copia = entradas;
		}
		if (rascunho.size() < n * 2) {
			rascunho.resize(n * 2);
		}

		int tocando = 0;
		double maiorMedia = 0.0, maiorAlvo = 0.0, razaoMaisLonge = 1.0;
		bool algumaSeguindo = false;
		long somaAjustes = ajustesDasQueSairam, somaBuracos = buracosDasQueSairam, somaSubidas = 0;

		for (auto &entrada : copia) {
			const float alvo = entrada->alvoDoGanho.load();
			bool enchendo;
			{
				std::lock_guard<std::mutex> dela(entrada->trava);
				entrada->seguidor.Sair(rascunho.data(), n);
				for (const auto &o : entrada->seguidor.ocorrencias) {
					if (anotadas.size() < 64) {
						anotadas.push_back({entrada->nome, o});
					}
				}
				entrada->seguidor.ocorrencias.clear();
				if (entrada->seguidor.blocoMudou) {
					entrada->seguidor.blocoMudou = false;
					blocos.push_back({entrada->nome, entrada->seguidor.BlocoMs(), entrada->seguidor.AlvoMs()});
				}
				enchendo = entrada->seguidor.Enchendo();
				somaAjustes += entrada->seguidor.ajustes;
				somaBuracos += entrada->seguidor.buracos;
				somaSubidas += entrada->seguidor.subidasDoAlvo;
				if (!enchendo) {
					tocando++;
					maiorMedia = std::max(maiorMedia, entrada->seguidor.MediaMs());
					maiorAlvo = std::max(maiorAlvo, entrada->seguidor.AlvoMs());
					algumaSeguindo = algumaSeguindo || entrada->seguidor.Seguindo();
					seguiu = seguiu || entrada->seguidor.jaSeguiu;
					const double r = entrada->seguidor.Razao();
					if (fabs(r - 1.0) > fabs(razaoMaisLonge - 1.0)) {
						razaoMaisLonge = r;
					}
				}
			}

			float g = entrada->ganho;
			if (g == 0.0f && alvo == 0.0f) {
				entrada->calada.store(true);
				continue;
			}
			entrada->calada.store(false);
			const float *de = rascunho.data();
			for (size_t i = 0; i < n; i++) {
				if (g < alvo) {
					g = (g + passoDoGanho > alvo) ? alvo : g + passoDoGanho;
				} else if (g > alvo) {
					g = (g - passoDoGanho < alvo) ? alvo : g - passoDoGanho;
				}
				destino[i * 2] += de[i * 2] * g;
				destino[i * 2 + 1] += de[i * 2 + 1] * g;
			}
			entrada->ganho = g;
		}
		copia.clear();

		/* D7: o volume do Master, por cima da soma. Em 1 a soma não é tocada; a mudança anda em rampa de 10 ms. */
		if (ganhoDaSaida) {
			const float alvoDaSaida = ganhoDaSaida->load();
			float agora = ganhoDaSaidaAgora;
			if (!(alvoDaSaida == 1.0f && agora == 1.0f)) {
				const float passo = 100.0f / float(taxa);
				for (size_t i = 0; i < n; i++) {
					if (agora < alvoDaSaida) {
						agora = (agora + passo > alvoDaSaida) ? alvoDaSaida : agora + passo;
					} else if (agora > alvoDaSaida) {
						agora = (agora - passo < alvoDaSaida) ? alvoDaSaida : agora - passo;
					}
					destino[i * 2] *= agora;
					destino[i * 2 + 1] *= agora;
				}
				ganhoDaSaidaAgora = agora;
			}
		}

		nenhumaTocando = tocando == 0;
		mediaMs = tocando ? maiorMedia : double(alvoMs);
		alvoAgoraMs = tocando ? maiorAlvo : double(alvoMs);
		razao = razaoMaisLonge;
		seguindo = algumaSeguindo || seguiu;
		ajustes = somaAjustes;
		buracos = somaBuracos;
		subidasDoAlvo = somaSubidas;
		fontes = int(tocando);
	}

	/* lidos pela saída com a trava dela na mão, logo depois de Sair */
	bool nenhumaTocando = true;
	double mediaMs = 0.0;
	double alvoAgoraMs = 0.0;
	double razao = 1.0;
	bool seguindo = false;
	bool seguiu = false; /* alguma fonte desta saída precisou seguir o relógio desde que a saída abriu */
	long ajustes = 0;
	long buracos = 0;
	long subidasDoAlvo = 0;
	int fontes = 0;
	std::vector<Anotada> anotadas;
	struct Bloco {
		std::string fonte;
		double blocoMs;
		double filaMs;
	};
	std::vector<Bloco> blocos;

private:
	const uint32_t taxa;
	const uint32_t alvoMs;
	float passoDoGanho = 0.01f;
	std::atomic<bool> aberta{false};
	std::mutex travaDaLista;
	std::vector<std::shared_ptr<BWEntrada>> entradas;
	std::vector<std::shared_ptr<BWEntrada>> copia;
	std::vector<float> rascunho;
	long ajustesDasQueSairam = 0;
	long buracosDasQueSairam = 0;
};

/* As tomadas: uma por fonte com som. E a linha do mapa, que a cada 5 ms diz quanto de cada fonte está no ar. */
class BWTomadas {
public:
	static BWTomadas &Unica()
	{
		static BWTomadas unica;
		return unica;
	}

	void Registrar(int mistura, BWMisturador *misturador)
	{
		std::lock_guard<std::mutex> guarda(trava);
		misturadores[mistura] = misturador;
		if (misturador && mistura >= 0 && mistura < 6) {
			misturador->ganhoDaSaida = &gGanhoDaSaida[mistura];
		}
		if (!rodando) {
			rodando = true;
			parar.store(false);
			fio = std::thread([this]() { Mapa(); });
		}
	}

	/* a saída vai acabar: nenhuma tomada pode continuar apontando para as entradas dela */
	void Soltar(int mistura)
	{
		if (mistura == BWRotas::Fone) {
			Ouvir(-1);
		}
		std::lock_guard<std::mutex> guarda(trava);
		for (auto &par : tomadas) {
			std::lock_guard<std::mutex> dela(par.second->trava);
			par.second->destinos[mistura].reset();
		}
		misturadores[mistura] = nullptr;
	}

	/* B2: a fonte particular da conferência e para onde ela toca */
	void DefinirEscuta(obs_source_t *fonte, int mistura, float volume)
	{
		std::lock_guard<std::mutex> guarda(trava);
		escuta = OBSGetWeakRef(fonte);
		escutaEm = fonte ? mistura : -1;
		escutaVolume = volume < 0.0f ? 0.0f : (volume > 1.0f ? 1.0f : volume);
	}

	/* D7 · Ouvir: uma entrada a mais na soma do Fone, alimentada pela mistura pronta. A conexão com o som do programa
	 * é feita fora da trava: ela tem a trava dela, e a linha do som não pode esperar por esta. */
	bool Ouvir(int mistura)
	{
		std::lock_guard<std::mutex> um(travaDoPedido);
		if (ouvindo.load() == mistura) {
			return true;
		}
		audio_t *som = obs_get_audio();
		if (ouvindo.load() >= 0 && som) {
			audio_output_disconnect(som, size_t(ouvindo.load()), ChegouOuvido, this);
		}
		ouvindo.store(-1);
		{
			std::lock_guard<std::mutex> guarda(trava);
			std::shared_ptr<BWEntrada> velha;
			{
				std::lock_guard<std::mutex> dela(travaDoOuvido);
				velha = std::move(ouvido);
				ouvido.reset();
			}
			if (velha && misturadores[BWRotas::Fone]) {
				misturadores[BWRotas::Fone]->Tirar(velha);
			}
			if (mistura < 0) {
				return true;
			}
			if (!som || !misturadores[BWRotas::Fone]) {
				return false;
			}
			std::shared_ptr<BWEntrada> nova = misturadores[BWRotas::Fone]->Nova("ouvir a mistura");
			nova->alvoDoGanho.store(1.0f);
			std::lock_guard<std::mutex> dela(travaDoOuvido);
			ouvido = nova;
		}
		struct audio_convert_info pedido = {};
		pedido.samples_per_sec = audio_output_get_sample_rate(som);
		pedido.format = AUDIO_FORMAT_FLOAT;
		pedido.speakers = SPEAKERS_STEREO;
		if (!audio_output_connect(som, size_t(mistura), &pedido, ChegouOuvido, this)) {
			std::lock_guard<std::mutex> guarda(trava);
			std::lock_guard<std::mutex> dela(travaDoOuvido);
			if (ouvido && misturadores[BWRotas::Fone]) {
				misturadores[BWRotas::Fone]->Tirar(ouvido);
			}
			ouvido.reset();
			return false;
		}
		ouvindo.store(mistura);
		return true;
	}
	int Ouvindo() const { return ouvindo.load(); }

	/* fim do programa: tira as tomadas das fontes que ainda existem */
	void Encerrar()
	{
		Ouvir(-1);
		{
			std::lock_guard<std::mutex> guarda(trava);
			if (!rodando) {
				return;
			}
			parar.store(true);
		}
		if (fio.joinable()) {
			fio.join();
		}
		std::lock_guard<std::mutex> guarda(trava);
		rodando = false;
		for (auto &par : tomadas) {
			OBSSource fonte = OBSGetStrongRef(par.second->fonte);
			if (fonte && !par.second->morta.load()) {
				obs_source_remove_audio_capture_callback(fonte, Som, par.second.get());
				signal_handler_disconnect(obs_source_get_signal_handler(fonte), "destroy", Destruida, par.second.get());
			}
		}
		tomadas.clear();
		cemiterio.clear();
		escuta = nullptr;
	}

private:
	/* linha do som do programa: só copia para a fila do Fone */
	static void ChegouOuvido(void *param, size_t, struct audio_data *dados)
	{
		BWTomadas *eu = static_cast<BWTomadas *>(param);
		if (!dados || !dados->data[0] || !dados->frames) {
			return;
		}
		std::shared_ptr<BWEntrada> entrada;
		{
			std::lock_guard<std::mutex> guarda(eu->travaDoOuvido);
			entrada = eu->ouvido;
		}
		if (entrada && entrada->aberta->load()) {
			std::lock_guard<std::mutex> dela(entrada->trava);
			entrada->seguidor.Entrar(reinterpret_cast<const float *>(dados->data[0]), size_t(dados->frames));
		}
	}

	struct Tomada {
		OBSWeakSource fonte;
		std::string nome;
		std::mutex trava;
		std::shared_ptr<BWEntrada> destinos[6];
		std::vector<float> intercalado;
		/* atraso de sincronia da própria fonte (a lista de Vídeos usa 35 ms): o som espera aqui antes de seguir */
		std::vector<float> espera;
		std::atomic<int> atrasoEmQuadros{0};
		std::atomic<bool> muda{false};
		std::atomic<bool> morta{false};
		uint64_t mortaEm = 0;
		uint64_t semRotaDesde[6] = {};
		float noArDaVoltaAnterior = 0.0f;
		float noArVisto = 0.0f;
		bool atrasoSoNaMistura = false;
		bool marcaLida = false;
		/* 3.14: volume desta fonte em cada saída de aparelho (1 = igual ao volume da fonte); lido das marcas da fonte */
		float volumeNaSaida[6] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
	};

	/* linha de som da fonte: vira 2 canais e entrega a cada saída ligada. Não espera por ninguém. */
	static void Som(void *param, obs_source_t *, const struct audio_data *dados, bool muda)
	{
		Tomada *tomada = static_cast<Tomada *>(param);
		tomada->muda.store(muda);
		if (!dados || !dados->data[0] || !dados->frames) {
			return;
		}

		std::lock_guard<std::mutex> guarda(tomada->trava);
		bool alguma = false;
		for (auto &destino : tomada->destinos) {
			alguma = alguma || (destino && destino->aberta->load());
		}
		if (!alguma) {
			return;
		}

		const size_t n = size_t(dados->frames);
		const float *esquerda = reinterpret_cast<const float *>(dados->data[0]);
		const float *direita = dados->data[1] ? reinterpret_cast<const float *>(dados->data[1]) : esquerda;
		if (tomada->intercalado.size() < n * 2) {
			tomada->intercalado.resize(n * 2);
		}
		float *junto = tomada->intercalado.data();
		for (size_t i = 0; i < n; i++) {
			junto[i * 2] = esquerda[i];
			junto[i * 2 + 1] = direita[i];
		}

		const float *vai = junto;
		size_t quantos = n;
		const size_t atraso = size_t(tomada->atrasoEmQuadros.load());
		if (atraso > 0 || !tomada->espera.empty()) {
			tomada->espera.insert(tomada->espera.end(), junto, junto + n * 2);
			const size_t guardados = tomada->espera.size() / 2;
			quantos = guardados > atraso ? guardados - atraso : 0;
			if (quantos == 0) {
				return;
			}
			if (tomada->intercalado.size() < quantos * 2) {
				tomada->intercalado.resize(quantos * 2);
			}
			std::copy(tomada->espera.begin(), tomada->espera.begin() + ptrdiff_t(quantos * 2), tomada->intercalado.begin());
			tomada->espera.erase(tomada->espera.begin(), tomada->espera.begin() + ptrdiff_t(quantos * 2));
			vai = tomada->intercalado.data();
		}
		for (auto &destino : tomada->destinos) {
			if (destino && destino->aberta->load()) {
				std::lock_guard<std::mutex> dela(destino->trava);
				destino->seguidor.Entrar(vai, quantos);
			}
		}
	}

	static void Destruida(void *param, calldata_t *)
	{
		static_cast<Tomada *>(param)->morta.store(true);
	}

	void Garantir(obs_source_t *fonte)
	{
		if (!fonte || (obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) == 0) {
			return;
		}
		auto achada = tomadas.find(fonte);
		if (achada != tomadas.end()) {
			if (!achada->second->morta.load()) {
				return;
			}
			/* a fonte que morava neste endereço acabou e uma NOVA nasceu no mesmo lugar: a tomada velha sai da
			 * frente na hora (fica guardada 2 s, por segurança) e a nova ganha a dela já */
			Tomada *velha = achada->second.get();
			{
				std::lock_guard<std::mutex> dela(velha->trava);
				for (int m = 0; m < 6; m++) {
					if (velha->destinos[m] && misturadores[m]) {
						misturadores[m]->Tirar(velha->destinos[m]);
					}
					velha->destinos[m].reset();
				}
			}
			velha->mortaEm = os_gettime_ns();
			cemiterio.push_back(std::move(achada->second));
			tomadas.erase(achada);
		}
		/* cenas e transições somam o som dos filhos; a tomada é só nas fontes de verdade */
		const enum obs_source_type tipo = obs_source_get_type(fonte);
		if (tipo != OBS_SOURCE_TYPE_INPUT) {
			return;
		}
		auto tomada = std::make_unique<Tomada>();
		tomada->fonte = OBSGetWeakRef(fonte);
		tomada->nome = obs_source_get_name(fonte) ? obs_source_get_name(fonte) : "";
		signal_handler_connect(obs_source_get_signal_handler(fonte), "destroy", Destruida, tomada.get());
		obs_source_add_audio_capture_callback(fonte, Som, tomada.get());
		tomadas[fonte] = std::move(tomada);
	}

	struct NoAr {
		/* referência segura: a fonte não some no meio da volta */
		struct Uma {
			OBSSource fonte;
			float ganho;
			int lado;
		};
		std::vector<Uma> lista;
		float ganho = 1.0f;
		/* cada raiz olhada é um "lado": dentro do mesmo lado vale o maior; lados diferentes SOMAM
		 * (a mesma fonte na cena que sai e na que entra de uma fusão continua inteira: 1 - t + t) */
		int lado = 0;
	};

	static void Juntar(NoAr *noAr, obs_source_t *fonte)
	{
		if (!fonte || (obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) == 0) {
			return;
		}
		for (auto &uma : noAr->lista) {
			if (uma.fonte.Get() == fonte) {
				if (uma.lado == noAr->lado) {
					uma.ganho = std::max(uma.ganho, noAr->ganho);
				} else {
					uma.ganho = std::min(1.0f, uma.ganho + noAr->ganho);
					uma.lado = noAr->lado;
				}
				return;
			}
		}
		OBSSource segura(fonte);
		if (segura) {
			noAr->lista.push_back({segura, noAr->ganho, noAr->lado});
		}
	}

	static void Somar(NoAr *noAr, obs_source_t *raiz, float ganho)
	{
		if (!raiz || ganho <= 0.0f) {
			return;
		}
		noAr->ganho = ganho;
		noAr->lado++;
		Juntar(noAr, raiz);
		obs_source_enum_active_tree(
			raiz, [](obs_source_t *, obs_source_t *filha, void *dados) { Juntar(static_cast<NoAr *>(dados), filha); }, noAr);
	}

	/* Quanto de cada fonte está no ar AGORA, pelo que o programa mostra na imagem (e não pela reserva do som):
	 * canais de som fixos e vinheta valem 1; em fusão, quem sai vale 1 - t e quem entra vale t. */
	void OlharOPrograma(NoAr &noAr)
	{
		/* 1 a 6: som fixo (microfones e som do PC); 21 a 28: overlays; 30: vinheta; 32: lista de áudio; 33: botões. (O PIP, no 20, é só imagem.) Sem os overlays aqui, o som deles ia
		 * para a gravação e a transmissão mas não saía no Fone, na Sala nem no Telão (gravação do dono, 27/12 15h22). */
		for (uint32_t canal : {1u, 2u, 3u, 4u, 5u, 6u, 21u, 22u, 23u, 24u, 25u, 26u, 27u, 28u, 30u, 32u, 33u}) {
			OBSSourceAutoRelease fonte = obs_get_output_source(canal);
			Somar(&noAr, fonte, 1.0f);
		}
		OBSSourceAutoRelease programa = obs_get_output_source(0);
		if (!programa) {
			return;
		}
		if (obs_source_get_type(programa) == OBS_SOURCE_TYPE_TRANSITION) {
			OBSSourceAutoRelease sai = obs_transition_get_source(programa, OBS_TRANSITION_SOURCE_A);
			OBSSourceAutoRelease entra = obs_transition_get_source(programa, OBS_TRANSITION_SOURCE_B);
			if (entra) {
				float t = obs_transition_get_time(programa);
				t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
				Somar(&noAr, sai, 1.0f - t);
				Somar(&noAr, entra, t);
			} else {
				Somar(&noAr, sai, 1.0f);
			}
		} else {
			Somar(&noAr, programa, 1.0f);
		}
	}

	void Mapa()
	{
		os_set_thread_name("bw-mapa-do-som");
		int volta = 0;
		NoAr noAr;

		while (!parar.load()) {
			os_sleep_ms(5);
			std::lock_guard<std::mutex> guarda(trava);
			const uint64_t agora = os_gettime_ns();

			noAr.lista.clear();
			noAr.lado = 0;
			OlharOPrograma(noAr);

			/* fontes novas: as do programa, a cada 250 ms; as que estão no ar (a vinheta é particular), sempre */
			if (volta++ % 50 == 0) {
				obs_enum_sources(
					[](void *dados, obs_source_t *fonte) {
						static_cast<BWTomadas *>(dados)->Garantir(fonte);
						return true;
					},
					this);
			}
			for (auto &uma : noAr.lista) {
				Garantir(uma.fonte.Get());
			}
			OBSSource daEscuta = OBSGetStrongRef(escuta);
			if (daEscuta) {
				Garantir(daEscuta);
			}

			for (size_t i = 0; i < cemiterio.size();) {
				if (agora - cemiterio[i]->mortaEm > 2000000000ULL) {
					cemiterio.erase(cemiterio.begin() + ptrdiff_t(i));
				} else {
					i++;
				}
			}

			for (auto it = tomadas.begin(); it != tomadas.end();) {
				Tomada *tomada = it->second.get();
				if (tomada->morta.load()) {
					/* a fonte acabou: solta as entradas já e joga a tomada fora 2 s depois */
					if (!tomada->mortaEm) {
						tomada->mortaEm = agora;
						std::lock_guard<std::mutex> dela(tomada->trava);
						for (int m = 0; m < 6; m++) {
							if (tomada->destinos[m] && misturadores[m]) {
								misturadores[m]->Tirar(tomada->destinos[m]);
							}
							tomada->destinos[m].reset();
						}
					}
					if (agora - tomada->mortaEm > 2000000000ULL) {
						it = tomadas.erase(it);
						continue;
					}
					++it;
					continue;
				}

				OBSSource fonte = OBSGetStrongRef(tomada->fonte);
				if (!fonte) {
					++it;
					continue;
				}
				float noArAgora = 0.0f;
				for (auto &uma : noAr.lista) {
					if (uma.fonte.Get() == fonte.Get()) {
						noArAgora = uma.ganho;
						break;
					}
				}
				/* O programa troca de cena entre uma leitura e outra desta volta: por um instante a fonte pode
				 * parecer fora do ar sem estar. Uma queda só vale se a volta seguinte (5 ms depois) confirmar. */
				if (noArAgora < tomada->noArDaVoltaAnterior) {
					const float confirmado = std::max(noArAgora, tomada->noArVisto);
					tomada->noArVisto = noArAgora;
					noArAgora = confirmado;
				} else {
					tomada->noArVisto = noArAgora;
				}
				tomada->noArDaVoltaAnterior = noArAgora;
				const float volume = obs_source_get_volume(fonte);
				const bool muda = tomada->muda.load() || obs_source_muted(fonte);
				{
					/* de 0 a 500 ms; atraso negativo não existe aqui (não dá para adiantar o som) */
					/* a lista de Vídeos marca o atraso dela como "só na mistura" (ver BWVideos): aqui vale zero */
					if (volta % 50 == 1 || !tomada->marcaLida) {
						OBSDataAutoRelease marcas = obs_source_get_private_settings(fonte);
						tomada->atrasoSoNaMistura = obs_data_get_bool(marcas, "bw_atraso_so_na_mistura");
						OBSDataAutoRelease volumes = obs_data_get_obj(marcas, "bw_volume_nas_saidas");
						for (int m = 0; m < 6; m++) {
							const char chave[2] = {char('0' + m), 0};
							tomada->volumeNaSaida[m] = (volumes && obs_data_has_user_value(volumes, chave))
											   ? float(std::clamp(obs_data_get_double(volumes, chave), 0.0, 1.0))
											   : 1.0f;
						}
						tomada->marcaLida = true;
					}
					const int64_t pedido = tomada->atrasoSoNaMistura ? 0 : obs_source_get_sync_offset(fonte);
					const int64_t limitado = pedido < 0 ? 0 : (pedido > 500000000LL ? 500000000LL : pedido);
					/* na taxa do programa (48.000 ou 44.100), que é a do som que a tomada recebe */
					audio_t *somDoPrograma = obs_get_audio();
					const int64_t taxaDoPrograma = somDoPrograma ? int64_t(audio_output_get_sample_rate(somDoPrograma)) : 48000LL;
					tomada->atrasoEmQuadros.store(int(limitado * (taxaDoPrograma ? taxaDoPrograma : 48000LL) / 1000000000LL));
				}
				/* a fonte da conferência não segue as chaves nem o NO AR: toca só no aparelho escolhido */
				const bool eEscuta = daEscuta && fonte.Get() == daEscuta.Get();
				const uint32_t chaves = eEscuta ? (escutaEm >= 0 ? 1u << escutaEm : 0u) : obs_source_get_audio_mixers(fonte);
				const float ganhoDela = eEscuta ? escutaVolume : (muda ? 0.0f : noArAgora * volume);

				for (int m = 0; m < 6; m++) {
					BWMisturador *misturador = misturadores[m];
					if (!misturador) {
						continue;
					}
					const bool ligada = (chaves & (1u << m)) != 0;
					std::shared_ptr<BWEntrada> entrada = tomada->destinos[m];
					if (ligada && !entrada) {
						entrada = misturador->Nova(tomada->nome);
						std::lock_guard<std::mutex> dela(tomada->trava);
						tomada->destinos[m] = entrada;
					}
					if (!entrada) {
						continue;
					}
					/* ouvindo uma mistura, o Fone cala o que tocava: senão o mesmo som sairia duas vezes, atrasado */
					const bool caladaPeloOuvir = m == BWRotas::Fone && ouvindo.load() >= 0 && !eEscuta;
					/* 3.14: o volume da fonte nesta saída (1 = não mexe); a escuta do Ouvir não passa por ele */
					const float nestaSaida = eEscuta ? 1.0f : tomada->volumeNaSaida[m];
					entrada->alvoDoGanho.store(ligada && !caladaPeloOuvir ? ganhoDela * nestaSaida : 0.0f);
					if (ligada) {
						tomada->semRotaDesde[m] = 0;
					} else if (!tomada->semRotaDesde[m]) {
						tomada->semRotaDesde[m] = agora;
					} else if (agora - tomada->semRotaDesde[m] > 300000000ULL && entrada->calada.load()) {
						/* a chave foi desligada e a rampa já desceu: a entrada sai */
						{
							std::lock_guard<std::mutex> dela(tomada->trava);
							tomada->destinos[m].reset();
						}
						misturador->Tirar(entrada);
						tomada->semRotaDesde[m] = 0;
					}
				}
				++it;
			}
		}
	}

	std::mutex trava;
	BWMisturador *misturadores[6] = {};
	std::unordered_map<obs_source_t *, std::unique_ptr<Tomada>> tomadas;
	std::vector<std::unique_ptr<Tomada>> cemiterio;
	OBSWeakSource escuta;
	int escutaEm = -1;
	float escutaVolume = 1.0f;
	std::mutex travaDoPedido; /* uma troca de Ouvir por vez */
	std::mutex travaDoOuvido; /* só em volta do ponteiro: a linha do som passa por aqui */
	std::shared_ptr<BWEntrada> ouvido;
	std::atomic<int> ouvindo{-1};
	std::thread fio;
	std::atomic<bool> parar{false};
	bool rodando = false;
};

/* ------------------------------------------------------------------------- */
/* Uma mistura tocando num aparelho.                                          */

class BWSaidaDeSom {
public:
	BWSaidaDeSom(int mistura_, const std::string &id_, const std::string &nome_, double relogioDeBancada_, uint32_t alvoMs,
		     bool pelaMistura_, int rampaMs)
		: mistura(mistura_),
		  id(id_),
		  nomeDoAparelho(nome_),
		  relogioDeBancada(relogioDeBancada_),
		  pelaMistura(pelaMistura_)
	{
		audio = obs_get_audio();
		taxa = audio ? audio_output_get_sample_rate(audio) : 48000;
		if (taxa == 0) {
			taxa = 48000;
		}
		if (!pelaMistura) {
			/* 3.14: o som vem de cada fonte, pelas tomadas; a mistura do programa não é usada por esta saída */
			misturador = std::make_unique<BWMisturador>(taxa, alvoMs, rampaMs);
			BWTomadas::Unica().Registrar(mistura, misturador.get());
			blog(LOG_INFO, "[BW saidas] %s: som tirado direto de cada fonte (fila de %u ms por fonte)", Nome(), alvoMs);
			estado.store(BWSaidas::Procurando);
			fio = std::thread([this]() { Trabalhar(); });
			return;
		}
		blog(LOG_WARNING, "[BW saidas] %s: caminho ANTIGO, pela mistura do programa (SaidasPelaMistura=true): herda a reserva dela",
		     Nome());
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
		if (misturador) {
			BWTomadas::Unica().Soltar(mistura);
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
		if (misturador) {
			misturador->Abrir(sim);
		} else {
			seguidor->Limpar();
		}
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
		if (misturador) {
			for (const auto &a : misturador->anotadas) {
				const auto &o = a.o;
				if (o.tipo == 'p') {
					blog(LOG_INFO, "[BW saidas] %s: a fonte '%s' parou de mandar som (nao e falha: o video acabou ou a fonte saiu)", Nome(),
					     a.fonte.c_str());
					continue;
				}
				if (o.tipo == 's') {
					blog(LOG_INFO, "[BW saidas] %s: fonte '%s': o relogio do aparelho passou a ser seguido (atraso medio estava em %.1f ms)",
					     Nome(), a.fonte.c_str(), o.filaMs);
					continue;
				}
				blog(LOG_WARNING,
				     "[BW saidas] %s: %s; fonte '%s'; fila logo antes: %.1f ms; a fonte estava ha %.1f ms sem entregar (entre as duas ultimas entregas: %.1f ms); entre as duas ultimas retiradas da saida: %.1f ms",
				     Nome(),
				     o.tipo == 'b' ? "BURACO (faltou som na fila)"
						   : (o.tipo == 'a' ? "AJUSTE de uma vez (fila alta demais)" : "AJUSTE de uma vez (a saida nao puxava)"),
				     a.fonte.c_str(), o.filaMs, o.desdeAEntradaMs, o.pausaDaEntradaMs, o.pausaDaSaidaMs);
			}
			misturador->anotadas.clear();
			for (const auto &b : misturador->blocos) {
				blog(LOG_INFO, "[BW saidas] %s: a fonte '%s' entrega o som em blocos de %.0f ms; a fila guarda o bloco e o som toca %.0f ms depois da hora dele", Nome(),
				     b.fonte.c_str(), b.blocoMs, b.filaMs);
			}
			misturador->blocos.clear();
			return;
		}
		if (!seguidor || seguidor->ocorrencias.empty()) {
			return;
		}
		for (const auto &o : seguidor->ocorrencias) {
			if (o.tipo == 's') {
				blog(LOG_INFO, "[BW saidas] %s: o relogio do aparelho passou a ser seguido (atraso medio estava em %.1f ms)", Nome(), o.filaMs);
				continue;
			}
			blog(LOG_WARNING,
			     "[BW saidas] %s: %s; fila logo antes: %.1f ms; a linha de som do programa estava ha %.1f ms sem entregar (entre as duas ultimas entregas: %.1f ms); entre as duas ultimas retiradas da saida: %.1f ms",
			     Nome(),
			     o.tipo == 'b' ? "BURACO (faltou som na fila)"
					   : (o.tipo == 'a' ? "AJUSTE de uma vez (fila alta demais)" : "AJUSTE de uma vez (a saida nao puxava)"),
			     o.filaMs, o.desdeAEntradaMs, o.pausaDaEntradaMs, o.pausaDaSaidaMs);
		}
		seguidor->ocorrencias.clear();
	}

	/* o mesmo pedido serve aos dois caminhos: pelas fontes (misturador) ou pela mistura do programa (seguidor) */
	void Puxar(float *destino, size_t n)
	{
		if (misturador) {
			misturador->Sair(destino, n);
		} else {
			seguidor->Sair(destino, n);
		}
	}
	bool SemSom() const { return misturador ? misturador->nenhumaTocando : seguidor->Enchendo(); }
	double FilaMediaMs() const { return misturador ? misturador->mediaMs : seguidor->MediaMs(); }
	double RazaoAgora() const { return misturador ? misturador->razao : seguidor->Razao(); }

	void Anotar(int noAparelhoMs)
	{
		const int daFila = int(FilaMediaMs() + 0.5);
		filaMs.store(daFila);
		aparelhoMs.store(noAparelhoMs);
		atrasoMs.store(daFila + noAparelhoMs);

		/* os 5 primeiros segundos são o arranque e ficam fora do mínimo e do máximo */
		if (++contas > 1000 && !SemSom()) {
			const int total = daFila + noAparelhoMs;
			menorMs = total < menorMs ? total : menorMs;
			maiorMs = total > maiorMs ? total : maiorMs;
			const double razao = RazaoAgora();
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
			if (misturador) {
				ajustes = misturador->ajustes;
				buracos = misturador->buracos + buracosDoAparelho;
				seguindo = misturador->seguindo;
				subidas = misturador->subidasDoAlvo;
				alvoAgora = int(misturador->alvoAgoraMs + 0.5);
			} else {
				ajustes = seguidor->ajustes;
				buracos = seguidor->buracos + buracosDoAparelho;
				seguindo = seguidor->Seguindo();
				subidas = seguidor->subidasDoAlvo;
				alvoAgora = int(seguidor->AlvoMs() + 0.5);
			}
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
		uint64_t inicio = os_gettime_ns();
		uint64_t entregues = 0;
		bool bem = true;
		bool trancou = false;
		const std::string nomeDosBips = std::string(id.c_str() + strlen(kPrefixoArquivo)) + ".bips.txt";
		FILE *bips = os_fopen(nomeDosBips.c_str(), "wb");
		uint64_t quietos = 0;
		while (bem && Dormir(5)) {
			double segundos = double(os_gettime_ns() - inicio) / 1000000000.0;
			if (!trancou && gTrancoDeBancadaMs.load() > 0 && gTrancoDeBancadaAosS.load() > 0 && segundos >= double(gTrancoDeBancadaAosS.load())) {
				trancou = true;
				const int ms = gTrancoDeBancadaMs.load();
				blog(LOG_INFO, "[BW saidas] %s: TRANCO DE BANCADA de %d ms (o aparelho parou e nao recupera)", Nome(), ms);
				os_sleep_ms(uint32_t(ms));
				inicio += uint64_t(ms) * 1000000ULL;
				segundos = double(os_gettime_ns() - inicio) / 1000000000.0;
			}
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
				Puxar(pedaco.data(), vai);
				Ocorrencias();
				Anotar(0);
			}
			/* bancada: a hora exata em que cada bip chega ao "aparelho" (para medir som contra imagem) */
			if (bips) {
				for (size_t i = 0; i < vai; i++) {
					const float v = fabsf(pedaco[i * 2]);
					if (v > 0.05f) {
						if (quietos > uint64_t(relogio * 0.3)) {
							const uint64_t quando = inicio + uint64_t(double(entregues + i) * 1000000000.0 / relogio);
							fprintf(bips, "%llu\n", (unsigned long long)quando);
							fflush(bips);
						}
						quietos = 0;
					} else {
						quietos++;
					}
				}
			}
			entregues = devidos;
			bem = fwrite(pedaco.data(), sizeof(float), pedaco.size(), saida) == pedaco.size();
		}

		Resumo();
		Receber(false);
		fclose(saida);
		if (bips) {
			fclose(bips);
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
				Puxar(reinterpret_cast<float *>(destino), size_t(vai));
				/* o aparelho esvaziou entre duas entregas: tocou silêncio por um instante */
				if (alimentou && cheio == 0 && !SemSom()) {
					buracosDoAparelho++;
				}
				alimentou = !SemSom();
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
	/* 3.14: no caminho novo, quem entrega é o misturador (um seguidor por fonte) */
	std::unique_ptr<BWMisturador> misturador;
	const bool pelaMistura;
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

void BWSaidas::GanhoDaSaida(int mistura, float ganho)
{
	if (mistura < 0 || mistura >= 6) {
		return;
	}
	gGanhoDaSaida[mistura].store(ganho < 0.0f ? 0.0f : (ganho > 4.0f ? 4.0f : ganho));
}

bool BWSaidas::TemSaida(int mistura)
{
	return mistura == BWRotas::Sala || mistura == BWRotas::Fone || mistura == BWRotas::Telao;
}

float BWSaidas::VolumeDaFonte(obs_source_t *fonte, int mistura)
{
	if (!fonte || !TemSaida(mistura)) {
		return 1.0f;
	}
	OBSDataAutoRelease marcas = obs_source_get_private_settings(fonte);
	OBSDataAutoRelease volumes = obs_data_get_obj(marcas, "bw_volume_nas_saidas");
	const char chave[2] = {char('0' + mistura), 0};
	return (volumes && obs_data_has_user_value(volumes, chave)) ? float(std::clamp(obs_data_get_double(volumes, chave), 0.0, 1.0)) : 1.0f;
}

void BWSaidas::DefinirVolumeDaFonte(obs_source_t *fonte, int mistura, float volume)
{
	if (!fonte || !TemSaida(mistura)) {
		return;
	}
	OBSDataAutoRelease marcas = obs_source_get_private_settings(fonte);
	OBSDataAutoRelease volumes = obs_data_get_obj(marcas, "bw_volume_nas_saidas");
	if (!volumes) {
		volumes = obs_data_create();
	}
	const char chave[2] = {char('0' + mistura), 0};
	obs_data_set_double(volumes, chave, double(std::clamp(volume, 0.0f, 1.0f)));
	obs_data_set_obj(marcas, "bw_volume_nas_saidas", volumes);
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
	gTrancoDeBancadaMs.store(deBancada ? int(config_get_int(config, "BWEstudio", "SaidasDeBancadaTrancoMs")) : 0);
	gTrancoDeBancadaAosS.store(deBancada ? int(config_get_int(config, "BWEstudio", "SaidasDeBancadaTrancoAosS")) : 0);
	/* alvo da fila de cada saída: 60 ms de fábrica; de 30 a 200 para quem quiser medir com menos atraso */
	config_set_default_int(config, "BWEstudio", "SaidasAlvoMs", kFilaAlvoMs);
	const int pedido = int(config_get_int(config, "BWEstudio", "SaidasAlvoMs"));
	alvoMs = uint32_t(pedido < 30 ? 30 : (pedido > 200 ? 200 : pedido));
	/* 3.14: de fábrica o som das saídas sai direto de cada fonte. "SaidasPelaMistura=true" volta ao caminho
	 * antigo (pela mistura do programa), para medir um contra o outro. */
	pelaMistura = config_get_bool(config, "BWEstudio", "SaidasPelaMistura");
	ligado = true;
	if (deBancada) {
		BancadaDeSincronia(config);
	}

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
	/* A: aparelho que já estava escolhido antes de existir o "acompanha a tela" foi escolhido à mão: fica como está */
	if (!config_has_user_value(config, "BWEstudio", "SaidaTelaoAMao")) {
		const char *jaTinha = config_get_string(config, "BWEstudio", kChaves[BWRotas::Telao]);
		config_set_bool(config, "BWEstudio", "SaidaTelaoAMao", jaTinha && *jaTinha);
	}
	config_set_default_bool(config, "BWEstudio", "HdmiSegueATela", true);
	if (BWTelas *telas = BWTelas::Motor()) {
		if (!olhandoTelas) {
			olhandoTelas = true;
			connect(telas, &BWTelas::Mudou, this, &BWSaidas::OlharAsTelas);
		}
		/* o que já abre ligado não troca nada: só conta daqui para a frente */
		for (const BWTelas::Saida &s : telas->Saidas()) {
			if (s.ligada && s.tela && !s.operador) {
				telasLigadas.append(s.chave);
			}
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
	BWTomadas::Unica().Encerrar();
	FimDaBancadaDeSincronia();
	if (linhaDoEnsaio.joinable()) {
		linhaDoEnsaio.join();
	}
}

/* ------------------------------------------------------------------------- */
/* Só na bancada: a prova de som contra imagem (3.14).
 * (1) "SaidasDeBancadaClaroes=<arquivo>": a cada quadro, lê um ponto da imagem do programa (a mesma que vai para a
 *     tela e para o telão) e anota a hora em que ela clareia.
 * (2) "SaidasDeBancadaReservaMs=<ms>": uma fonte de prova entrega som com esse atraso, que é o que faz o programa
 *     crescer a reserva da mistura. Serve para provar que as saídas não herdam mais essa reserva. */
namespace {
struct Olheiro {
	FILE *arquivo = nullptr;
	gs_texrender_t *desenho = nullptr;
	gs_stagesurf_t *palco = nullptr;
	bool eraClaro = false;
};
Olheiro olheiro;
std::thread linhaDaReserva;

/* bancada: aos N segundos de programa desenhando, a linha de DESENHO para 2 s de uma vez (chave
 * SaidasDeBancadaTravarDesenhoAosS). Serve para provar o que a fila de quadros das fontes faz depois de um travamento. */
std::atomic<int> gTravarDesenhoAosS{0};
uint64_t gPrimeiroDesenho = 0;
bool gDesenhoJaTravou = false;

void OlharAImagem(void *)
{
	if (gTravarDesenhoAosS.load() > 0 && !gDesenhoJaTravou) {
		const uint64_t agora = os_gettime_ns();
		if (!gPrimeiroDesenho) {
			gPrimeiroDesenho = agora;
		} else if (agora - gPrimeiroDesenho > uint64_t(gTravarDesenhoAosS.load()) * 1000000000ULL) {
			gDesenhoJaTravou = true;
			blog(LOG_WARNING, "[BW saidas] BANCADA: TRAVANDO A LINHA DE DESENHO por 2000 ms");
			os_sleep_ms(2000);
			blog(LOG_WARNING, "[BW saidas] BANCADA: a linha de desenho voltou");
		}
	}
	gs_texture_t *imagem = obs_get_main_texture();
	if (!imagem || !olheiro.arquivo) {
		return;
	}
	if (!olheiro.desenho) {
		olheiro.desenho = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		olheiro.palco = gs_stagesurface_create(4, 4, GS_RGBA);
	}
	const uint32_t largura = gs_texture_get_width(imagem);
	const uint32_t altura = gs_texture_get_height(imagem);
	gs_texrender_reset(olheiro.desenho);
	if (!gs_texrender_begin(olheiro.desenho, 4, 4)) {
		return;
	}
	gs_ortho(0.0f, float(largura), 0.0f, float(altura), -100.0f, 100.0f);
	gs_blend_state_push();
	gs_enable_blending(false);
	gs_effect_t *efeito = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(efeito, "image"), imagem);
	while (gs_effect_loop(efeito, "Draw")) {
		gs_draw_sprite(imagem, 0, largura, altura);
	}
	gs_blend_state_pop();
	gs_texrender_end(olheiro.desenho);

	gs_stage_texture(olheiro.palco, gs_texrender_get_texture(olheiro.desenho));
	uint8_t *pontos = nullptr;
	uint32_t passo = 0;
	if (!gs_stagesurface_map(olheiro.palco, &pontos, &passo)) {
		return;
	}
	int soma = 0;
	for (int y = 0; y < 4; y++) {
		for (int x = 0; x < 4; x++) {
			soma += pontos[y * passo + x * 4] + pontos[y * passo + x * 4 + 1] + pontos[y * passo + x * 4 + 2];
		}
	}
	gs_stagesurface_unmap(olheiro.palco);

	const bool claro = soma / 48 > 128;
	if (claro && !olheiro.eraClaro) {
		fprintf(olheiro.arquivo, "%llu\n", (unsigned long long)os_gettime_ns());
		fflush(olheiro.arquivo);
	}
	olheiro.eraClaro = claro;
}
} // namespace

void BWSaidas::BancadaDeSincronia(config_t *config)
{
	const char *claroes = config_get_string(config, "BWEstudio", "SaidasDeBancadaClaroes");
	if (claroes && *claroes && !olheiro.arquivo) {
		olheiro.arquivo = os_fopen(claroes, "wb");
		gTravarDesenhoAosS.store(int(config_get_int(config, "BWEstudio", "SaidasDeBancadaTravarDesenhoAosS")));
		if (olheiro.arquivo) {
			obs_add_main_rendered_callback(OlharAImagem, nullptr);
			blog(LOG_WARNING, "[BW saidas] BANCADA: anotando a hora dos claroes da imagem do programa");
		}
	}

	const int reservaMs = int(config_get_int(config, "BWEstudio", "SaidasDeBancadaReservaMs"));
	if (reservaMs > 0 && reservaMs <= 900 && !linhaDaReserva.joinable()) {
		blog(LOG_WARNING, "[BW saidas] BANCADA: forcando a reserva da mistura do programa a crescer %d ms", reservaMs);
		linhaDaReserva = std::thread([reservaMs]() {
			os_set_thread_name("bw-bancada-reserva");
			OBSSourceAutoRelease fonte = obs_source_create_private("audio_line", "bw-bancada-reserva", nullptr);
			if (!fonte) {
				return;
			}
			obs_set_output_source(40, fonte);
			std::vector<float> silencio(1024, 0.0f);
			struct obs_source_audio som = {};
			som.data[0] = reinterpret_cast<const uint8_t *>(silencio.data());
			som.frames = 1024;
			som.speakers = SPEAKERS_MONO;
			som.format = AUDIO_FORMAT_FLOAT_PLANAR;
			som.samples_per_sec = 48000;
			const uint64_t inicio = os_gettime_ns();
			uint64_t blocos = 0;
			bool atrasou = false;
			/* 2 s no ritmo certo, uma parada do tamanho pedido, e mais 4 s com tudo chegando atrasado */
			while (blocos < 282) {
				const uint64_t devido = inicio + blocos * 1024ULL * 1000000000ULL / 48000ULL + (atrasou ? uint64_t(reservaMs) * 1000000ULL : 0);
				const uint64_t agora = os_gettime_ns();
				if (agora < devido) {
					os_sleepto_ns(devido);
				}
				som.timestamp = inicio + blocos * 1024ULL * 1000000000ULL / 48000ULL;
				obs_source_output_audio(fonte, &som);
				blocos++;
				if (blocos == 94) {
					atrasou = true;
				}
			}
			obs_set_output_source(40, nullptr);
		});
	}
}

void BWSaidas::FimDaBancadaDeSincronia()
{
	if (linhaDaReserva.joinable()) {
		linhaDaReserva.join();
	}
	if (olheiro.arquivo) {
		obs_remove_main_rendered_callback(OlharAImagem, nullptr);
		obs_enter_graphics();
		gs_texrender_destroy(olheiro.desenho);
		gs_stagesurface_destroy(olheiro.palco);
		obs_leave_graphics();
		olheiro.desenho = nullptr;
		olheiro.palco = nullptr;
		fclose(olheiro.arquivo);
		olheiro.arquivo = nullptr;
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
		const int rampa = BWRotas::Motor() ? BWRotas::Motor()->RampaMs() : 15;
		saidas[mistura] = std::make_unique<BWSaidaDeSom>(mistura, id, nome, arquivo ? relogioDeBancada : 0.0, alvoMs, pelaMistura,
								 rampa > 0 ? rampa : 15);
	} else if (id.empty()) {
		blog(LOG_INFO, "[BW saidas] %s: desligada", kNomesSemAcento[mistura]);
	}

	config_t *config = obs_frontend_get_user_config();
	config_set_string(config, "BWEstudio", kChaves[mistura], id.c_str());
	config_save_safe(config, "tmp", nullptr);

	emit Mudou();
}

/* ---- A (28/12): o som do OUT HDMI acompanha a imagem ---- */
bool BWSaidas::HdmiSegueATela() const
{
	config_t *config = obs_frontend_get_user_config();
	return config ? config_get_bool(config, "BWEstudio", "HdmiSegueATela") : true;
}

void BWSaidas::DefinirHdmiSegueATela(bool segue)
{
	config_t *config = obs_frontend_get_user_config();
	if (!config) {
		return;
	}
	config_set_bool(config, "BWEstudio", "HdmiSegueATela", segue);
	if (segue) {
		/* ligar de novo é pedir para acompanhar: a escolha à mão deixa de travar */
		config_set_bool(config, "BWEstudio", "SaidaTelaoAMao", false);
	}
	config_save_safe(config, "tmp", nullptr);
	blog(LOG_INFO, "[BW saidas] OUT HDMI %s a tela ligada em Saidas", segue ? "acompanha" : "nao acompanha");
	emit Mudou();
}

bool BWSaidas::EscolhidoAMao(int mistura) const
{
	config_t *config = obs_frontend_get_user_config();
	return mistura == BWRotas::Telao && config && config_get_bool(config, "BWEstudio", "SaidaTelaoAMao");
}

void BWSaidas::EscolherAMao(int mistura, const std::string &id)
{
	config_t *config = obs_frontend_get_user_config();
	if (mistura == BWRotas::Telao && config) {
		/* "Sem aparelho" não é uma escolha de aparelho: a tela pode voltar a escolher */
		config_set_bool(config, "BWEstudio", "SaidaTelaoAMao", !id.empty());
	}
	DefinirAparelho(mistura, id);
}

std::string BWSaidas::AparelhoDaTela(const QString &nomeDoMonitor, int iguais, const std::vector<Aparelho> &aparelhos, QString *porque)
{
	auto motivo = [porque](const char *texto) {
		if (porque) {
			*porque = QString::fromUtf8(texto);
		}
		return std::string();
	};
	const QString nome = nomeDoMonitor.trimmed();
	const QString baixo = nome.toLower();
	/* nomes que o Windows dá quando o monitor não diz quem é: não servem para casar */
	if (nome.size() < 3 || baixo.contains("generic") || baixo.contains("genérico") || baixo.contains("generico") ||
	    baixo.contains("default monitor") || baixo.contains("pnp")) {
		return motivo("o Windows não diz o nome desta tela");
	}
	if (iguais > 1) {
		return motivo("há duas telas com o mesmo nome");
	}
	std::string achado;
	int quantos = 0;
	for (const Aparelho &aparelho : aparelhos) {
		if (QString::fromStdString(aparelho.nome).toLower().contains(baixo)) {
			achado = aparelho.id;
			quantos++;
		}
	}
	if (quantos == 0) {
		return motivo("esta tela não tem som, ou o som dela está desligado no Windows");
	}
	if (quantos > 1) {
		return motivo("o Windows mostra mais de um aparelho de som com o nome desta tela");
	}
	return achado;
}

void BWSaidas::OlharAsTelas()
{
	BWTelas *telas = BWTelas::Motor();
	if (!telas || !ligado) {
		return;
	}
	QStringList agora;
	const BWTelas::Saida *nova = nullptr;
	for (const BWTelas::Saida &s : telas->Saidas()) {
		if (s.ligada && s.tela && !s.operador) {
			agora.append(s.chave);
			if (!telasLigadas.contains(s.chave)) {
				nova = &s; /* acabou de ser ligada */
			}
		}
	}
	telasLigadas = agora;
	if (!nova || !HdmiSegueATela()) {
		return;
	}
	const QString nomeDoSom = QString::fromUtf8(BWRotas::Nome(BWRotas::Telao));
	if (EscolhidoAMao(BWRotas::Telao)) {
		blog(LOG_INFO, "[BW saidas] tela ligada; o OUT HDMI foi escolhido a mao: nao troca");
		return;
	}
	const QString monitor = nova->tela->model();
	int iguais = 0;
	for (QScreen *tela : QGuiApplication::screens()) {
		if (tela && tela->model().trimmed().compare(monitor.trimmed(), Qt::CaseInsensitive) == 0) {
			iguais++;
		}
	}
	QString porque;
	const std::vector<Aparelho> lista = Aparelhos();
	const std::string id = AparelhoDaTela(monitor, iguais, lista, &porque);
	if (id.empty()) {
		blog(LOG_INFO, "[BW saidas] tela ligada ('%s'); o OUT HDMI nao trocou: %s (%d aparelhos de som)",
		     monitor.toUtf8().constData(), porque.toUtf8().constData(), int(lista.size()));
		emit Aviso(QString::fromUtf8("%1 não trocou de aparelho: %2. Escolha em Rotas de áudio.").arg(nomeDoSom, porque));
		return;
	}
	if (AparelhoDa(BWRotas::Telao) == id) {
		return;
	}
	QString nomeDoAparelho;
	for (const Aparelho &aparelho : lista) {
		if (aparelho.id == id) {
			nomeDoAparelho = QString::fromStdString(aparelho.nome);
		}
	}
	blog(LOG_INFO, "[BW saidas] tela ligada ('%s'); o OUT HDMI passou para o som dela: '%s'", monitor.toUtf8().constData(),
	     nomeDoAparelho.toUtf8().constData());
	DefinirAparelho(BWRotas::Telao, id);
	emit Aviso(QString::fromUtf8("%1 agora toca em %2 (o som da tela que você ligou).").arg(nomeDoSom, nomeDoAparelho));
}

BWSaidas::Estado BWSaidas::EstadoDa(int mistura) const
{
	return (TemSaida(mistura) && saidas[mistura]) ? saidas[mistura]->Estado() : Desligada;
}

bool BWSaidas::DefinirEscuta(obs_source_t *fonte, int mistura, float volume)
{
	/* a trava: só fonte particular (fora do evento) e só nas saídas de aparelho */
	if (fonte && (!obs_obj_is_private(fonte) || (mistura >= 0 && !TemSaida(mistura)))) {
		blog(LOG_WARNING, "[BW saidas] escuta recusada: fonte do evento ou mistura que nao e saida de aparelho");
		return false;
	}
	/* C: com a reunião ligada, a conferência não toca num aparelho que está indo para a mesa de som */
	if (fonte && mistura >= 0 && motorDasSaidas && BWReuniao::AparelhoVaiParaAMesa(motorDasSaidas->AparelhoDa(mistura))) {
		blog(LOG_INFO, "[BW saidas] escuta recusada: reuniao ligada e o aparelho vai para a mesa de som");
		emit motorDasSaidas->Aviso(QString::fromUtf8("Reunião ligada: este aparelho vai para a mesa de som. Ouça no fone."));
		return false;
	}
	BWTomadas::Unica().DefinirEscuta(fonte, mistura, volume);
	return true;
}

bool BWSaidas::Ouvir(int mistura)
{
	if (mistura >= 0 && motorDasSaidas && BWReuniao::AparelhoVaiParaAMesa(motorDasSaidas->AparelhoDa(BWRotas::Fone))) {
		blog(LOG_INFO, "[BW saidas] ouvir recusado: reuniao ligada e o aparelho do fone vai para a mesa de som");
		emit motorDasSaidas->Aviso(QString::fromUtf8("Reunião ligada: o aparelho do OUT P2 FONE vai para a mesa de som. Ouvir não toca nele."));
		return false;
	}
	const bool foi = BWTomadas::Unica().Ouvir(mistura);
	blog(LOG_INFO, "[BW saidas] ouvir no Fone: %s%s", mistura >= 0 && mistura < 6 ? kNomesSemAcento[mistura] : "o de sempre",
	     foi ? "" : " (o Fone nao tem aparelho)");
	return foi;
}

int BWSaidas::Ouvindo()
{
	return BWTomadas::Unica().Ouvindo();
}

int BWSaidas::AtrasoMs(int mistura) const
{
	return (TemSaida(mistura) && saidas[mistura]) ? saidas[mistura]->AtrasoMs() : -1;
}
