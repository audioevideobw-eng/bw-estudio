/******************************************************************************
    BW Estúdio ao vivo: os oito números de overlay (ver BWOverlay.hpp).
******************************************************************************/
#include "BWOverlay.hpp"
#include "BWTocador.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>
#include <util/base.h>

#include <QCoreApplication>
#include <QTimer>

#include <algorithm>

namespace {
/* até 27/12 o número ficava guardado na própria fonte; só é lido para trazer eventos antigos */
const char *const kChaveAntiga = "bw_overlay";

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

struct Porta {
	BWPorta *porta = nullptr;
	QTimer *prazo = nullptr;
};

BWOverlaySinais *sinais = nullptr;
BWOverlay::Casa casas[BWOverlay::ULTIMO + 1];
BWOverlay::Casa pecas[BWOverlay::TotalDeTipos];   /* entrada, saída e tempo de cada peça */
BWOverlay::Peca ligadas[BWOverlay::TotalDeTipos]; /* quem desenha cada peça */
Porta doNumero[BWOverlay::ULTIMO + 1];
Porta daPeca[BWOverlay::TotalDeTipos];
std::vector<BWOverlay::Casa> antesDeZerar;
bool eventoAntigo = false;

bool Valido(int numero)
{
	return numero >= BWOverlay::PRIMEIRO_LIVRE && numero <= BWOverlay::ULTIMO;
}

bool EPeca(int tipo)
{
	return tipo >= BWOverlay::Nome && tipo < BWOverlay::TotalDeTipos;
}

void Avisar()
{
	if (sinais) {
		emit sinais->Mudou();
	}
}

void DeFabrica()
{
	for (BWOverlay::Casa &c : casas) {
		c = BWOverlay::Casa();
	}
	for (int t = 0; t < BWOverlay::TotalDeTipos; t++) {
		pecas[t] = BWOverlay::Casa();
		pecas[t].tipo = t;
	}
	pecas[BWOverlay::Nome].entra.tipo = pecas[BWOverlay::Nome].sai.tipo = BWEntrada::Deslizar;
	pecas[BWOverlay::Logo].entra.tipo = pecas[BWOverlay::Logo].sai.tipo = BWEntrada::Fusao;
	pecas[BWOverlay::Crono].entra.tipo = pecas[BWOverlay::Crono].sai.tipo = BWEntrada::Fusao;
	antesDeZerar.clear();
}

/* a porta por onde a peça passa agora: a do número dela, ou a própria */
Porta &PortaDaPeca(int tipo)
{
	const int n = BWOverlay::NumeroDaPeca(tipo);
	return n ? doNumero[n] : daPeca[tipo];
}

OBSSource Achar(const BWOverlay::Casa &c)
{
	OBSSource achada;
	if (c.tipo != BWOverlay::Fonte) {
		return achada;
	}
	if (!c.uuid.isEmpty()) {
		OBSSourceAutoRelease f = obs_get_source_by_uuid(QT_TO_UTF8(c.uuid));
		achada = f.Get();
	}
	if (!achada && !c.nome.isEmpty()) {
		OBSSourceAutoRelease f = obs_get_source_by_name(QT_TO_UTF8(c.nome));
		achada = f.Get();
	}
	if (achada && obs_source_removed(achada)) {
		achada = nullptr;
	}
	return achada;
}

void Guardar(obs_data_t *dados, bool salvando, void *)
{
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		const auto lista = [&](const char *chave, const BWOverlay::Casa *de, int inicio, int fim) {
			OBSDataArrayAutoRelease todos = obs_data_array_create();
			for (int i = inicio; i <= fim; i++) {
				OBSDataAutoRelease um = obs_data_create();
				obs_data_set_int(um, "tipo", de[i].tipo);
				obs_data_set_string(um, "uuid", QT_TO_UTF8(de[i].uuid));
				obs_data_set_string(um, "nome", QT_TO_UTF8(de[i].nome));
				de[i].entra.Escrever(um, "entra");
				de[i].sai.Escrever(um, "sai");
				obs_data_set_int(um, "segundos", de[i].segundos);
				obs_data_array_push_back(todos, um);
			}
			obs_data_set_array(meu, chave, todos);
		};
		lista("numeros", casas, 1, BWOverlay::ULTIMO);
		lista("pecas", pecas, BWOverlay::Nome, BWOverlay::TotalDeTipos - 1);
		obs_data_set_obj(dados, "bw_overlays", meu);
		return;
	}

	BWOverlay::TirarTodos();
	DeFabrica();
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_overlays");
	eventoAntigo = !meu;
	if (meu) {
		const auto lista = [&](const char *chave, BWOverlay::Casa *em, int inicio, int fim) {
			OBSDataArrayAutoRelease todos = obs_data_get_array(meu, chave);
			const int quantos = todos ? int(obs_data_array_count(todos)) : 0;
			for (int i = inicio; i <= fim && i - inicio < quantos; i++) {
				OBSDataAutoRelease um = obs_data_array_item(todos, size_t(i - inicio));
				BWOverlay::Casa &c = em[i];
				c.tipo = std::clamp(int(obs_data_get_int(um, "tipo")), 0, int(BWOverlay::TotalDeTipos) - 1);
				c.uuid = QT_UTF8(obs_data_get_string(um, "uuid"));
				c.nome = QT_UTF8(obs_data_get_string(um, "nome"));
				c.entra.Ler(um, "entra");
				c.sai.Ler(um, "sai");
				c.segundos = std::clamp(int(obs_data_get_int(um, "segundos")), 0, 3600);
			}
		};
		lista("numeros", casas, 1, BWOverlay::ULTIMO);
		lista("pecas", pecas, BWOverlay::Nome, BWOverlay::TotalDeTipos - 1);
	} else {
		/* evento salvo antes de 28/12: o 1 era o nome e o 2 era o logo. Quem usava continua com eles; evento sem nome e sem
		 * logo (e evento novo) começa vazio. */
		OBSDataAutoRelease camadas = obs_data_get_obj(dados, "bw_camadas");
		if (camadas) {
			OBSDataArrayAutoRelease pessoas = obs_data_get_array(camadas, "pessoas");
			if (pessoas && obs_data_array_count(pessoas) > 0) {
				casas[1].tipo = BWOverlay::Nome;
			}
			if (*obs_data_get_string(camadas, "logo")) {
				casas[2].tipo = BWOverlay::Logo;
			}
			const int entrada = int(obs_data_get_int(camadas, "entrada"));
			BWOverlay::Casa &nome = pecas[BWOverlay::Nome];
			nome.entra.tipo = nome.sai.tipo =
				entrada == 1 ? BWEntrada::Fusao : (entrada == 2 ? BWEntrada::Corte : BWEntrada::Deslizar);
			nome.segundos = std::clamp(int(obs_data_get_int(camadas, "tempo_no_ar")), 0, 3600);
		}
	}
	Avisar();
}

/* os números de 3 a 8 dos eventos antigos moram nas fontes, que só existem com o evento inteiro aberto */
void TrazerAntigos()
{
	if (!eventoAntigo) {
		return;
	}
	eventoAntigo = false;
	int quantos = 0;
	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		obs_source_t *f = lista.sources.array[i];
		OBSDataAutoRelease guardado = obs_source_get_private_settings(f);
		const int n = int(obs_data_get_int(guardado, kChaveAntiga));
		if (n >= 3 && n <= BWOverlay::ULTIMO && casas[n].tipo == BWOverlay::Vazio) {
			casas[n].tipo = BWOverlay::Fonte;
			casas[n].uuid = QT_UTF8(obs_source_get_uuid(f));
			casas[n].nome = QT_UTF8(obs_source_get_name(f));
			quantos++;
		}
	}
	obs_frontend_source_list_free(&lista);
	blog(LOG_INFO, "[BW overlay] evento de antes de 28/12: %d fonte(s) com numero trazidas; 1 = %s, 2 = %s", quantos,
	     QT_TO_UTF8(BWOverlay::NomeDaCasa(1)), QT_TO_UTF8(BWOverlay::NomeDaCasa(2)));
}

void Evento(enum obs_frontend_event evento, void *)
{
	switch (evento) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_EXIT:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		BWOverlay::TirarTodos();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		TrazerAntigos();
		Avisar();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		for (int n = 1; n <= BWOverlay::ULTIMO; n++) {
			if (casas[n].tipo == BWOverlay::Fonte && doNumero[n].porta && doNumero[n].porta->NaTela() && !Achar(casas[n])) {
				blog(LOG_WARNING, "[BW overlay] a fonte do %d nao existe mais: fora do ar", n);
				doNumero[n].prazo->stop();
				doNumero[n].porta->Soltar();
			}
		}
		Avisar();
		break;
	default:
		break;
	}
}

/* saiu sozinho no tempo marcado, ou terminou de sair */
void Criar(Porta &p, uint32_t canal, std::function<int()> tipo, std::function<void()> tirar)
{
	p.porta = new BWPorta(canal, sinais);
	p.prazo = new QTimer(p.porta);
	p.prazo->setSingleShot(true);
	QObject::connect(p.prazo, &QTimer::timeout, sinais, tirar);
	QObject::connect(p.porta, &BWPorta::Saiu, sinais, [tipo]() {
		const int t = tipo();
		if (EPeca(t) && ligadas[t].aoMudar) {
			ligadas[t].aoMudar(false);
		}
		Avisar();
	});
}

bool Entrar(Porta &p, const BWOverlay::Casa &como, obs_source_t *imagem, const QRectF &onde)
{
	if (!p.porta || !p.porta->Por(imagem, como.entra, onde)) {
		return false;
	}
	p.prazo->stop();
	if (como.segundos > 0) {
		p.prazo->start(como.segundos * 1000);
	}
	return true;
}

void SairDe(Porta &p, const BWOverlay::Casa &como)
{
	p.prazo->stop();
	p.porta->Tirar(como.sai);
}

QString EntradaPorExtenso(const BWEntrada &e)
{
	static const char *const nomes[] = {"corte", "fusao", "deslizar"};
	return e.tipo == BWEntrada::Corte ? QString(nomes[0]) : QString("%1 de %2 ms").arg(nomes[e.tipo]).arg(e.ms);
}
} // namespace

void BWOverlay::Instalar(QObject *dono)
{
	if (sinais) {
		return;
	}
	DeFabrica();
	sinais = new BWOverlaySinais(dono);
	QObject::connect(sinais, &QObject::destroyed, qApp, []() {
		obs_frontend_remove_event_callback(Evento, nullptr);
		obs_frontend_remove_save_callback(Guardar, nullptr);
		sinais = nullptr;
		for (Porta &p : doNumero) {
			p = Porta();
		}
		for (Porta &p : daPeca) {
			p = Porta();
		}
	});
	for (int n = 1; n <= ULTIMO; n++) {
		Criar(doNumero[n], uint32_t(20 + n), [n]() { return casas[n].tipo; },
		      [n]() {
			      if (NoAr(n)) {
				      blog(LOG_INFO, "[BW overlay] %d: acabou o tempo no ar (%d s)", n, LerCasa(n).segundos);
				      Alternar(n);
			      }
		      });
	}
	const uint32_t canais[TotalDeTipos] = {0, 0, 19, 18, 17, 20};
	for (int t = Nome; t < TotalDeTipos; t++) {
		Criar(daPeca[t], canais[t], [t]() { return t; }, [t]() { PorPeca(t, false); });
	}
	obs_frontend_add_event_callback(Evento, nullptr);
	obs_frontend_add_save_callback(Guardar, nullptr);
}

BWOverlaySinais *BWOverlay::Sinais()
{
	return sinais;
}

void BWOverlay::Registrar(int tipo, const Peca &peca)
{
	if (EPeca(tipo)) {
		ligadas[tipo] = peca;
	}
}

int BWOverlay::NumeroDaPeca(int tipo)
{
	for (int n = 1; EPeca(tipo) && n <= ULTIMO; n++) {
		if (casas[n].tipo == tipo) {
			return n;
		}
	}
	return 0;
}

bool BWOverlay::PecaNoAr(int tipo)
{
	if (!EPeca(tipo)) {
		return false;
	}
	const Porta &p = PortaDaPeca(tipo);
	return p.porta && p.porta->NoAr();
}

bool BWOverlay::PorPeca(int tipo, bool sim)
{
	if (!EPeca(tipo) || !sinais) {
		return false;
	}
	Porta &p = PortaDaPeca(tipo);
	if (p.porta->NoAr() == sim) {
		return true;
	}
	if (sim) {
		if (ligadas[tipo].aoMudar) {
			ligadas[tipo].aoMudar(true);
		}
		OBSSource imagem = ligadas[tipo].imagem ? ligadas[tipo].imagem() : OBSSource();
		if (!Entrar(p, pecas[tipo], imagem, ligadas[tipo].onde ? ligadas[tipo].onde() : QRectF(0, 0, 100, 100))) {
			if (ligadas[tipo].aoMudar) {
				ligadas[tipo].aoMudar(false);
			}
			return false;
		}
	} else {
		SairDe(p, pecas[tipo]);
	}
	const int n = NumeroDaPeca(tipo);
	const char *nomes[] = {"", "", "nome", "logo", "cronometro", "pip"};
	blog(LOG_INFO, "[BW overlay] %s %s (numero %d, %s)", nomes[tipo], sim ? "NO AR" : "saindo do ar", n,
	     QT_TO_UTF8(EntradaPorExtenso(sim ? pecas[tipo].entra : pecas[tipo].sai)));
	Avisar();
	return true;
}

BWOverlay::Casa BWOverlay::LerCasa(int numero)
{
	if (!Valido(numero)) {
		return Casa();
	}
	return EPeca(casas[numero].tipo) ? pecas[casas[numero].tipo] : casas[numero];
}

BWOverlay::Casa BWOverlay::LerPeca(int tipo)
{
	return EPeca(tipo) ? pecas[tipo] : Casa();
}

void BWOverlay::AcertarPeca(int tipo, const BWEntrada &entra, const BWEntrada &sai, int segundos)
{
	if (!EPeca(tipo)) {
		return;
	}
	pecas[tipo].entra = entra;
	pecas[tipo].sai = sai;
	pecas[tipo].segundos = segundos;
	Avisar();
}

void BWOverlay::Acertar(int numero, const BWEntrada &entra, const BWEntrada &sai, int segundos)
{
	if (!Valido(numero)) {
		return;
	}
	if (EPeca(casas[numero].tipo)) {
		AcertarPeca(casas[numero].tipo, entra, sai, segundos);
		return;
	}
	casas[numero].entra = entra;
	casas[numero].sai = sai;
	casas[numero].segundos = segundos;
	Avisar();
}

bool BWOverlay::PorNaCasa(int numero, int tipo, obs_source_t *fonte, QString *porque)
{
	const auto recusar = [porque](const QString &texto) {
		if (porque) {
			*porque = texto;
		}
		return false;
	};
	if (!Valido(numero) || tipo < 0 || tipo >= TotalDeTipos || (tipo == Fonte && !fonte)) {
		return false;
	}
	if (tipo == Fonte ? NumeroDa(fonte) == numero : casas[numero].tipo == tipo) {
		return true;
	}
	if (doNumero[numero].porta && doNumero[numero].porta->NaTela()) {
		return recusar(T("O overlay %1 está no ar. Tire do ar antes de trocar.").arg(numero));
	}
	const int antes = tipo == Fonte ? NumeroDa(fonte) : NumeroDaPeca(tipo);
	if (antes && NoAr(antes)) {
		return recusar(tipo == Fonte ? T("Esta fonte está no ar no overlay %1. Tire do ar antes de trocar o número.").arg(antes)
					     : T("%1 está no ar no overlay %2. Tire do ar antes de trocar.").arg(NomeDoTipo(tipo)).arg(antes));
	}
	if (EPeca(tipo) && PecaNoAr(tipo)) {
		return recusar(T("%1 está no ar. Tire do ar antes de dar um número.").arg(NomeDoTipo(tipo)));
	}
	if (antes) {
		casas[antes] = Casa();
	}
	/* a entrada, a saída e o tempo que o operador deu a este número continuam valendo para a fonte nova */
	const Casa era = casas[numero];
	casas[numero] = Casa();
	casas[numero].tipo = tipo;
	if (tipo == Fonte) {
		casas[numero].uuid = QT_UTF8(obs_source_get_uuid(fonte));
		casas[numero].nome = QT_UTF8(obs_source_get_name(fonte));
		if (era.tipo == Fonte) {
			casas[numero].entra = era.entra;
			casas[numero].sai = era.sai;
			casas[numero].segundos = era.segundos;
		}
	}
	antesDeZerar.clear();
	blog(LOG_INFO, "[BW overlay] numero %d: %s", numero, QT_TO_UTF8((tipo == Vazio ? T("vazio") : NomeDaCasa(numero))));
	Avisar();
	return true;
}

bool BWOverlay::Mover(int de, int para, QString *porque)
{
	if (!Valido(de) || !Valido(para) || de == para) {
		return false;
	}
	for (int n = std::min(de, para); n <= std::max(de, para); n++) {
		if (doNumero[n].porta && doNumero[n].porta->NaTela()) {
			if (porque) {
				*porque = T("O overlay %1 está no ar. Tire do ar antes de mudar a ordem.").arg(n);
			}
			return false;
		}
	}
	const Casa levada = casas[de];
	const int passo = de < para ? 1 : -1;
	for (int n = de; n != para; n += passo) {
		casas[n] = casas[n + passo];
	}
	casas[para] = levada;
	antesDeZerar.clear();
	blog(LOG_INFO, "[BW overlay] ordem: o %d foi para o %d", de, para);
	Avisar();
	return true;
}

int BWOverlay::Zerar()
{
	antesDeZerar.assign(casas, casas + ULTIMO + 1);
	int ficaram = 0, sairam = 0;
	for (int n = 1; n <= ULTIMO; n++) {
		if (doNumero[n].porta && doNumero[n].porta->NaTela()) {
			ficaram++;
		} else {
			sairam += casas[n].tipo != Vazio;
			casas[n] = Casa();
		}
	}
	blog(LOG_INFO, "[BW overlay] zerar: %d numero(s) esvaziado(s), %d no ar ficaram", sairam, ficaram);
	if (!sairam) {
		antesDeZerar.clear();
	}
	Avisar();
	return ficaram;
}

bool BWOverlay::PodeDesfazer()
{
	return !antesDeZerar.empty();
}

void BWOverlay::Desfazer()
{
	if (antesDeZerar.empty()) {
		return;
	}
	for (int n = 1; n <= ULTIMO; n++) {
		const Casa &c = antesDeZerar[size_t(n)];
		/* o que foi para o ar depois de zerar não é mexido */
		if (casas[n].tipo == Vazio && !(EPeca(c.tipo) && PecaNoAr(c.tipo))) {
			casas[n] = c;
		}
	}
	antesDeZerar.clear();
	blog(LOG_INFO, "[BW overlay] zerar desfeito");
	Avisar();
}

QString BWOverlay::NomeDoTipo(int tipo)
{
	switch (tipo) {
	case Fonte:
		return T("Fonte");
	case Nome:
		return T("Nome");
	case Logo:
		return T("Logo");
	case Crono:
		return T("Cronômetro");
	case Pip:
		return T("PIP");
	default:
		return T("Livre");
	}
}

QString BWOverlay::NomeDaCasa(int numero)
{
	if (!Valido(numero)) {
		return QString();
	}
	if (casas[numero].tipo == Fonte) {
		OBSSource fonte = Achar(casas[numero]);
		return fonte ? QT_UTF8(obs_source_get_name(fonte)) : T("Livre");
	}
	return NomeDoTipo(casas[numero].tipo);
}

bool BWOverlay::Ocupada(int numero)
{
	return Valido(numero) && (EPeca(casas[numero].tipo) || Achar(casas[numero]));
}

OBSSource BWOverlay::ImagemDa(int numero)
{
	if (!Valido(numero)) {
		return nullptr;
	}
	const int tipo = casas[numero].tipo;
	if (EPeca(tipo)) {
		return ligadas[tipo].imagem ? ligadas[tipo].imagem() : OBSSource();
	}
	return Achar(casas[numero]);
}

QRectF BWOverlay::OndeFica(int numero)
{
	const int tipo = Valido(numero) ? casas[numero].tipo : 0;
	return EPeca(tipo) && ligadas[tipo].onde ? ligadas[tipo].onde() : QRectF(0, 0, 100, 100);
}

int BWOverlay::NumeroDa(obs_source_t *fonte)
{
	if (!fonte) {
		return 0;
	}
	const QString uuid = QT_UTF8(obs_source_get_uuid(fonte)), nome = QT_UTF8(obs_source_get_name(fonte));
	for (int n = 1; n <= ULTIMO; n++) {
		if (casas[n].tipo == Fonte && (casas[n].uuid == uuid || (casas[n].uuid.isEmpty() && casas[n].nome == nome))) {
			return n;
		}
	}
	return 0;
}

OBSSource BWOverlay::FonteDo(int numero)
{
	return Valido(numero) ? Achar(casas[numero]) : OBSSource();
}

bool BWOverlay::NoAr(int numero)
{
	return Valido(numero) && doNumero[numero].porta && doNumero[numero].porta->NoAr();
}

bool BWOverlay::Definir(obs_source_t *fonte, int numero, QString *porque)
{
	if (!fonte || (numero != 0 && !Valido(numero))) {
		return false;
	}
	if (numero) {
		return PorNaCasa(numero, Fonte, fonte, porque);
	}
	const int atual = NumeroDa(fonte);
	return !atual || PorNaCasa(atual, Vazio, nullptr, porque);
}

bool BWOverlay::Alternar(int numero, QString *porque)
{
	if (!Valido(numero) || !sinais) {
		return false;
	}
	if (EPeca(casas[numero].tipo)) {
		PorPeca(casas[numero].tipo, !NoAr(numero));
		return NoAr(numero);
	}
	Porta &p = doNumero[numero];
	if (p.porta->NoAr()) {
		SairDe(p, casas[numero]);
		blog(LOG_INFO, "[BW overlay] %d saiu do ar (%s)", numero, QT_TO_UTF8(EntradaPorExtenso(casas[numero].sai)));
		Avisar();
		return false;
	}
	OBSSource fonte = Achar(casas[numero]);
	if (!fonte) {
		if (porque) {
			*porque = T("O overlay %1 está livre: escolha o que ele põe no ar.").arg(numero);
		}
		return false;
	}
	if (!p.porta->NaTela()) {
		BWTocador::AntesDeEntrar(fonte); /* D1: overlay com vídeo que já está no ar recomeça */
	}
	if (!Entrar(p, casas[numero], fonte, QRectF(0, 0, 100, 100))) {
		return false;
	}
	blog(LOG_INFO, "[BW overlay] %d NO AR por cima do programa: '%s' (canal %d, %s)", numero, obs_source_get_name(fonte), 20 + numero,
	     QT_TO_UTF8(EntradaPorExtenso(casas[numero].entra)));
	Avisar();
	return true;
}

void BWOverlay::TirarTodos()
{
	bool algum = false;
	const auto tirar = [&algum](Porta &p, int tipo) {
		if (!p.porta) {
			return;
		}
		p.prazo->stop();
		if (p.porta->NaTela()) {
			algum = true;
			p.porta->Soltar();
			if (EPeca(tipo) && ligadas[tipo].aoMudar) {
				ligadas[tipo].aoMudar(false);
			}
		}
	};
	for (int n = 1; n <= ULTIMO; n++) {
		tirar(doNumero[n], casas[n].tipo);
	}
	for (int t = Nome; t < TotalDeTipos; t++) {
		tirar(daPeca[t], t);
	}
	if (algum) {
		blog(LOG_INFO, "[BW overlay] tudo fora do ar, sem animacao");
		Avisar();
	}
}

void BWOverlay::TirarTudoDoAr()
{
	for (int t = Nome; t < TotalDeTipos; t++) {
		PorPeca(t, false);
	}
	for (int n = 1; n <= ULTIMO; n++) {
		if (NoAr(n)) {
			Alternar(n);
		}
	}
}
