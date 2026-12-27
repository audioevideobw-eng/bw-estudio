/******************************************************************************
    BW Estúdio ao vivo: controle da mídia de outro programa (ver BWSessao.hpp).
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWSessao.hpp"

#ifdef _WIN32

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>

#include <util/base.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace {
using namespace winrt::Windows::Media::Control;
using Gerente = GlobalSystemMediaTransportControlsSessionManager;
using Sessao = GlobalSystemMediaTransportControlsSession;
using Situacao = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
using Relogio = std::chrono::steady_clock;

std::mutex trava;
std::condition_variable acorda;
std::thread linha;
bool parar = false;
bool semSuporte = false;
Relogio::time_point ultimaPergunta;
std::map<std::wstring, BWSessao::Estado> estados;
std::vector<std::function<void(const Gerente &)>> pedidos;

std::wstring Minusculas(std::wstring texto)
{
	std::transform(texto.begin(), texto.end(), texto.begin(), [](wchar_t c) { return wchar_t(towlower(c)); });
	return texto;
}

/* o nome que o Windows dá costuma ser "Chrome", "MSEdge", "Spotify.exe" ou "Pacote_abc!App" */
Sessao Achar(const Gerente &gerente, const std::wstring &programa)
{
	Sessao parada{nullptr};
	for (const Sessao &sessao : gerente.GetSessions()) {
		if (Minusculas(std::wstring(sessao.SourceAppUserModelId())).find(programa) == std::wstring::npos) {
			continue;
		}
		if (sessao.GetPlaybackInfo().PlaybackStatus() == Situacao::Playing) {
			return sessao;
		}
		if (!parada) {
			parada = sessao;
		}
	}
	return parada;
}

qint64 Ms(winrt::Windows::Foundation::TimeSpan tempo)
{
	return qint64(std::chrono::duration_cast<std::chrono::milliseconds>(tempo).count());
}

BWSessao::Estado LerSessao(const Sessao &sessao)
{
	BWSessao::Estado e;
	if (!sessao) {
		return e;
	}
	const auto info = sessao.GetPlaybackInfo();
	const auto tempo = sessao.GetTimelineProperties();
	e.existe = true;
	e.tocando = info.PlaybackStatus() == Situacao::Playing;
	e.podeIr = info.Controls().IsPlaybackPositionEnabled();
	const qint64 comeco = Ms(tempo.StartTime());
	e.durMs = std::max<qint64>(0, Ms(tempo.EndTime()) - comeco);
	e.posMs = std::max<qint64>(0, Ms(tempo.Position()) - comeco);
	if (e.tocando && e.durMs > 0) {
		/* a posição vem com a hora em que foi anotada: soma o que passou desde então */
		const auto passou = winrt::clock::now() - tempo.LastUpdatedTime();
		const qint64 andou = Ms(std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(passou));
		if (andou > 0) {
			e.posMs = std::min(e.durMs, e.posMs + andou);
		}
	}
	return e;
}

void Trabalhar()
{
	try {
		winrt::init_apartment(winrt::apartment_type::multi_threaded);
		const Gerente gerente = Gerente::RequestAsync().get();
		std::unique_lock<std::mutex> guarda(trava);
		while (!parar) {
			acorda.wait_for(guarda, std::chrono::milliseconds(250), []() { return parar || !pedidos.empty(); });
			if (parar) {
				break;
			}
			std::vector<std::function<void(const Gerente &)>> agora;
			agora.swap(pedidos);
			/* ninguém perguntou há 3 s (não há janela na mesa): não gasta nada */
			const bool ler = Relogio::now() - ultimaPergunta < std::chrono::seconds(3);
			std::vector<std::wstring> programas;
			for (const auto &par : estados) {
				programas.push_back(par.first);
			}
			guarda.unlock();
			for (const auto &pedido : agora) {
				try {
					pedido(gerente);
				} catch (const winrt::hresult_error &erro) {
					blog(LOG_WARNING, "[BW sessao] o outro programa nao aceitou o pedido (0x%08X)",
					     unsigned(erro.code().value));
				}
			}
			std::map<std::wstring, BWSessao::Estado> novos;
			if (ler) {
				for (const std::wstring &programa : programas) {
					try {
						novos[programa] = LerSessao(Achar(gerente, programa));
					} catch (const winrt::hresult_error &) {
						novos[programa] = BWSessao::Estado();
					}
				}
			}
			guarda.lock();
			for (const auto &par : novos) {
				estados[par.first] = par.second;
			}
		}
	} catch (const winrt::hresult_error &erro) {
		blog(LOG_WARNING, "[BW sessao] o Windows nao abriu o controle de midia (0x%08X)", unsigned(erro.code().value));
		std::lock_guard<std::mutex> guarda(trava);
		semSuporte = true;
		estados.clear();
	}
}

/* chamar com a trava na mão */
void Garantir()
{
	if (!linha.joinable() && !parar && !semSuporte) {
		linha = std::thread(Trabalhar);
	}
}

void Pedir(std::function<void(const Gerente &)> pedido)
{
	std::lock_guard<std::mutex> guarda(trava);
	if (parar || semSuporte) {
		return;
	}
	Garantir();
	pedidos.push_back(std::move(pedido));
	acorda.notify_one();
}
} // namespace

BWSessao::Estado BWSessao::Ler(const QString &programa)
{
	if (programa.isEmpty()) {
		return Estado();
	}
	std::lock_guard<std::mutex> guarda(trava);
	if (parar || semSuporte) {
		return Estado();
	}
	ultimaPergunta = Relogio::now();
	Garantir();
	return estados[programa.toStdWString()]; /* na primeira vez vem vazio; em 250 ms já tem */
}

void BWSessao::TocarPausar(const QString &programa)
{
	const std::wstring nome = programa.toStdWString();
	Pedir([nome](const Gerente &gerente) {
		if (const Sessao sessao = Achar(gerente, nome)) {
			const bool tocando = sessao.GetPlaybackInfo().PlaybackStatus() == Situacao::Playing;
			const bool aceitou = tocando ? sessao.TryPauseAsync().get() : sessao.TryPlayAsync().get();
			blog(LOG_INFO, "[BW sessao] %s: %s", tocando ? "pausar" : "tocar", aceitou ? "aceito" : "recusado");
		}
	});
}

void BWSessao::IrPara(const QString &programa, qint64 ms)
{
	const std::wstring nome = programa.toStdWString();
	Pedir([nome, ms](const Gerente &gerente) {
		if (const Sessao sessao = Achar(gerente, nome)) {
			const auto comeco = sessao.GetTimelineProperties().StartTime();
			const auto ponto = comeco + std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(std::chrono::milliseconds(ms));
			const bool aceitou = sessao.TryChangePlaybackPositionAsync(ponto.count()).get();
			blog(LOG_INFO, "[BW sessao] ir para %lld ms: %s", (long long)ms, aceitou ? "aceito" : "recusado");
		}
	});
}

void BWSessao::Fechar()
{
	{
		std::lock_guard<std::mutex> guarda(trava);
		parar = true;
		pedidos.clear();
		acorda.notify_one();
	}
	if (linha.joinable()) {
		linha.join();
	}
}

#else

BWSessao::Estado BWSessao::Ler(const QString &)
{
	return Estado();
}
void BWSessao::TocarPausar(const QString &) {}
void BWSessao::IrPara(const QString &, qint64) {}
void BWSessao::Fechar() {}

#endif
