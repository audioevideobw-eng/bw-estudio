/******************************************************************************
    BW Estúdio ao vivo: vídeos e playlist. Veja BWVideos.hpp.
******************************************************************************/
#include "BWVideos.hpp"
#include "BWAbertura.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QPointer>
#include <QDateTime>
#include <QFileInfo>
#include <QTimer>

#include <algorithm>
#include <cstring>
#include <thread>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

BWVideos *motorDosVideos = nullptr;
const char *const kTipo = "videos";

const char *const kNoItem[] = {"entrar", "acabar", "som"};
const char *const kNaLista[] = {"bw_videos_entrar", "bw_videos_acabar", "bw_videos_som"};
} // namespace

/* ------------------------------------------------------------------------- */

BWVideos *BWVideos::Instalar(QObject *dono)
{
	if (!motorDosVideos) {
		motorDosVideos = new BWVideos(dono);
	}
	return motorDosVideos;
}

BWVideos *BWVideos::Motor()
{
	return motorDosVideos;
}

BWVideos::BWVideos(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(BWVideos::Evento, this);
	/* os arquivos são conferidos a cada 5 s, fora da linha da tela; a tela usa o último resultado */
	QTimer *relogioDosArquivos = new QTimer(this);
	relogioDosArquivos->setInterval(5000);
	connect(relogioDosArquivos, &QTimer::timeout, this, [this]() {
		if (!Lista().isEmpty()) {
			Conferir(nullptr);
		}
	});
	relogioDosArquivos->start();
}

BWVideos::~BWVideos()
{
	obs_frontend_remove_event_callback(BWVideos::Evento, this);
	if (motorDosVideos == this) {
		motorDosVideos = nullptr;
	}
}

void BWVideos::Evento(enum obs_frontend_event evento, void *dados)
{
	BWVideos *eu = static_cast<BWVideos *>(dados);

	if (evento == OBS_FRONTEND_EVENT_FINISHED_LOADING || evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		eu->Religar();
		eu->ConferirArquivos();
		/* o evento pode ter sido salvo com a fonte no ar: fora do ar ela volta ao jeito de fábrica */
		eu->AoSairDoAr();
		emit eu->Mudou();
	} else if (evento == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED || evento == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		if (evento == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
			/* quem estava no ar antes dos vídeos: é para lá que "Voltar para a câmera" volta */
			OBSSourceAutoRelease noArAgora = obs_frontend_get_current_scene();
			OBSSource dosVideos = eu->Cena();
			if (noArAgora && noArAgora.Get() != dosVideos.Get()) {
				eu->antesDosVideos = OBSGetWeakRef(noArAgora);
			}
		}
		/* antes de entrar no ar: a fonte foi para a prévia (ou acabou de ir para o ar) */
		if (!eu->Lista().isEmpty()) {
			eu->Conferir(nullptr);
		}
	} else if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT) {
		OBSSource antiga = OBSGetStrongRef(eu->ligada);
		if (antiga) {
			eu->Soltar(antiga);
		}
		eu->ligada = nullptr;
		eu->antesDosVideos = nullptr;
		if (evento == OBS_FRONTEND_EVENT_EXIT) {
			eu->fechando = true;
		}
	}
}

void BWVideos::Soltar(obs_source_t *entrada)
{
	signal_handler_t *avisos = obs_source_get_signal_handler(entrada);
	signal_handler_disconnect(avisos, "media_ended", BWVideos::Acabou, this);
	signal_handler_disconnect(avisos, "media_started", BWVideos::Comecou, this);
	signal_handler_disconnect(avisos, "deactivate", BWVideos::SaiuDoAr, this);
	signal_handler_disconnect(avisos, "activate", BWVideos::EntrouNoAr, this);
	obs_source_dec_showing(entrada);
}

OBSSource BWVideos::Cena() const
{
	OBSSource achada;
	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	for (size_t i = 0; i < cenas.sources.num && !achada; i++) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cenas.sources.array[i]);
		const char *tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
		if (tipo && strcmp(tipo, kTipo) == 0) {
			achada = cenas.sources.array[i];
		}
	}
	obs_frontend_source_list_free(&cenas);
	return achada;
}

OBSSource BWVideos::Entrada() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return nullptr;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSSourceAutoRelease entrada = obs_get_source_by_name(obs_data_get_string(guardado, "bw_fonte_entrada"));
	return entrada.Get();
}

/* o aviso de "acabou" fica ligado na fonte de mídia da lista; religa quando o evento muda */
void BWVideos::Religar()
{
	OBSSource nova = Entrada();
	OBSSource antiga = OBSGetStrongRef(ligada);
	if (antiga == nova) {
		return;
	}
	if (antiga) {
		Soltar(antiga);
	}
	if (nova) {
		signal_handler_t *avisos = obs_source_get_signal_handler(nova);
		signal_handler_connect(avisos, "media_ended", BWVideos::Acabou, this);
		signal_handler_connect(avisos, "media_started", BWVideos::Comecou, this);
		signal_handler_connect(avisos, "deactivate", BWVideos::SaiuDoAr, this);
		signal_handler_connect(avisos, "activate", BWVideos::EntrouNoAr, this);
		/* a mídia só abre e para num ponto se estiver "à mostra": com outra tela na frente da mesa ela não estaria */
		obs_source_inc_showing(nova);
	}
	if (nova) {
		/* Sincronia (medida na prova 3.6): tocado pela fonte de mídia, o som sai de 12 a 62 ms ADIANTADO em relação
		 * à imagem, sempre para o mesmo lado. O som desta fonte é atrasado num valor fixo, pelo ajuste de sincronia
		 * que toda fonte de som do programa já tem. 35 ms de fábrica; de 0 a 200 em VideosAtrasoDoSomMs. */
		config_t *config = obs_frontend_get_user_config();
		config_set_default_int(config, "BWEstudio", "VideosAtrasoDoSomMs", 35);
		const int pedido = int(config_get_int(config, "BWEstudio", "VideosAtrasoDoSomMs"));
		const int atraso = pedido < 0 ? 0 : (pedido > 200 ? 200 : pedido);
		obs_source_set_sync_offset(nova, int64_t(atraso) * 1000000LL);
		/* 3.14: esse atraso foi medido para a GRAVAÇÃO e a transmissão (a mistura do programa). Nas saídas físicas
		 * (Sala, Fone, Telão), que pegam o som direto da fonte, ele empurraria o som para fora dos 40 ms
		 * (medido: +31 a +57 ms com ele, -20 a +28 sem). A marca abaixo diz às tomadas para não aplicá-lo. */
		{
			OBSDataAutoRelease marcas = obs_source_get_private_settings(nova);
			obs_data_set_bool(marcas, "bw_atraso_so_na_mistura", true);
		}
		blog(LOG_INFO, "[BW videos] som da lista atrasado em %d ms (sincronia com a imagem)", atraso);
		ligada = OBSGetWeakRef(nova);
	} else {
		ligada = nullptr;
	}
}

/* chega da linha de trabalho do vídeo: só passa o recado para a linha da tela */
void BWVideos::Acabou(void *dados, calldata_t *)
{
	BWVideos *eu = static_cast<BWVideos *>(dados);
	QMetaObject::invokeMethod(eu, [eu]() { eu->AoAcabar(); }, Qt::QueuedConnection);
}

void BWVideos::Comecou(void *dados, calldata_t *)
{
	BWVideos *eu = static_cast<BWVideos *>(dados);
	QMetaObject::invokeMethod(eu, [eu]() { eu->AoComecar(); }, Qt::QueuedConnection);
}

void BWVideos::SaiuDoAr(void *dados, calldata_t *)
{
	BWVideos *eu = static_cast<BWVideos *>(dados);
	QMetaObject::invokeMethod(eu, [eu]() { eu->AoSairDoAr(); }, Qt::QueuedConnection);
}

void BWVideos::EntrouNoAr(void *dados, calldata_t *)
{
	BWVideos *eu = static_cast<BWVideos *>(dados);
	QMetaObject::invokeMethod(eu, [eu]() { eu->AoEntrarNoAr(); }, Qt::QueuedConnection);
}

/* "Tocar do começo" é a própria fonte que faz, no instante do corte. As outras duas são daqui: a mídia já está
 * parada no ponto certo (Preparar), e entra parada ou continua. */
void BWVideos::AoEntrarNoAr()
{
	if (fechando) {
		return;
	}
	OBSSource entrada = Entrada();
	const int entrar = Regra(Atual(), AoEntrar);
	if (!entrada || !NoAr() || entrar == TocarDoComeco || BWAbertura::Abrindo()) {
		return;
	}
	preparo++; /* um preparo no meio do caminho não pode mais pausar nada */
	const enum obs_media_state situacao = Estado();
	const qint64 ponto = entrar == ContinuarDeOndeParou ? Ponto(Atual()) : 0;
	if (entrar == EsperarToque) {
		if (situacao == OBS_MEDIA_STATE_PLAYING) {
			PararEm(0, true);
		} else if (situacao != OBS_MEDIA_STATE_PAUSED) {
			pausarAoComecar = true;
			AplicarSom(true);
			obs_source_media_restart(entrada);
		}
		blog(LOG_INFO, "[BW videos] no ar esperando o toque do operador");
	} else if (situacao == OBS_MEDIA_STATE_PAUSED) {
		obs_source_media_play_pause(entrada, false);
		blog(LOG_INFO, "[BW videos] no ar continuando de %lld ms", (long long)ponto);
	} else if (situacao != OBS_MEDIA_STATE_PLAYING) {
		irAoComecar = ponto;
		obs_source_media_restart(entrada);
	}
	emit Mudou();
}

/* Pausar e ir ao ponto, nesta ordem e com um respiro: pedidos no mesmo quadro, o leitor de mídia perde o segundo
 * (medido na bancada: o vídeo ficava em 33 ms em vez de 1.237, ou com a imagem do vídeo anterior). */
void BWVideos::PararEm(qint64 ms, bool devolverSom)
{
	OBSSource entrada = Entrada();
	if (!entrada) {
		return;
	}
	const quint64 vez = ++preparo;
	obs_source_media_play_pause(entrada, true);
	QTimer::singleShot(80, this, [this, vez, ms]() {
		OBSSource e = Entrada();
		if (vez == preparo && e && Estado() == OBS_MEDIA_STATE_PAUSED) {
			obs_source_media_set_time(e, ms);
		}
	});
	QTimer::singleShot(250, this, [this, vez, devolverSom]() {
		if (vez == preparo) {
			if (devolverSom) {
				AplicarSom();
			}
			emit Mudou();
		}
	});
}

bool BWVideos::Esperando() const
{
	return NoAr() && Regra(Atual(), AoEntrar) == EsperarToque && Estado() == OBS_MEDIA_STATE_PAUSED &&
	       TempoMs() < 500;
}

void BWVideos::Preparar()
{
	const QStringList lista = Lista();
	const int atual = Atual();
	OBSSource entrada = Entrada();
	const quint64 vez = ++preparo;
	pausarAoComecar = false;
	irAoComecar = 0;
	if (!entrada || NoAr() || atual < 0 || atual >= lista.size()) {
		return;
	}
	Carregar(lista.at(atual));
	const int entrar = Regra(atual, AoEntrar);
	if (entrar == TocarDoComeco) {
		/* parar faz a fonte guardar de novo o primeiro quadro do vídeo, que é o que aparece no próximo corte */
		obs_source_media_stop(entrada);
		return;
	}
	const qint64 ponto = entrar == ContinuarDeOndeParou ? Ponto(atual) : 0;
	obs_source_media_restart(entrada);
	/* as ações de mídia andam uma por quadro: o ponto é pedido um instante depois de abrir. Fora do ar, sem som. */
	QTimer::singleShot(220, this, [this, vez, ponto]() {
		OBSSource e = Entrada();
		if (vez != preparo || !e || NoAr()) {
			return;
		}
		PararEm(ponto, false);
	});
}

/* Só muda o que a fonte faz com a imagem; o arquivo é o mesmo, então a fonte NÃO recomeça.
 * NO AR: ao (re)começar ela não mexe na imagem (bw_segurar_quadro) e, quando o vídeo acaba, o último quadro fica
 * (segurarNoFim) ou a tela vai para preto.
 * FORA DO AR: volta ao jeito de fábrica, que mostra o primeiro quadro do vídeo na hora do corte. */
void BWVideos::Segurar(bool segurarNoFim)
{
	OBSSource entrada = Entrada();
	if (!entrada) {
		return;
	}
	const bool noAr = NoAr();
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "bw_segurar_quadro", noAr);
	obs_data_set_bool(ajustes, "clear_on_media_end",
			  noAr ? !segurarNoFim : Regra(Atual(), AoEntrar) == TocarDoComeco);
	obs_data_set_bool(ajustes, "looping", noAr && Regra(Atual(), AoAcabar_) == RepetirEste);
	obs_source_update(entrada, ajustes);
}

/* O vídeo começou: decide o que acontece quando ELE acabar. Se depois dele entra outro sozinho, segura o último
 * quadro (a troca fica sem preto). Se a lista para nele, vale a escolha do operador: segurar ou tela preta. */
void BWVideos::AoComecar()
{
	if (fechando) {
		return;
	}
	if (!NoAr()) {
		return;
	}
	/* Evento abrindo com a fonte Vídeos no ar: a lista NUNCA começa a tocar sozinha. Fica pausada no começo,
	 * com o primeiro quadro na tela; o operador toca em Continuar ou em Tocar do começo. */
	if (BWAbertura::Abrindo()) {
		OBSSource entrada = Entrada();
		if (entrada && obs_source_media_get_state(entrada) == OBS_MEDIA_STATE_PLAYING) {
			obs_source_media_play_pause(entrada, true);
			obs_source_media_set_time(entrada, 0);
			blog(LOG_INFO,
			     "[BW videos] evento abrindo com a fonte no ar: a lista fica pronta no primeiro quadro, sem tocar");
			emit Mudou();
		}
		return;
	}
	OBSSource tocando = Entrada();
	if (pausarAoComecar && tocando) {
		/* espera 4 quadros, muda, antes de parar: com menos, sobra na fila de imagem um quadro do vídeo anterior, e é
		 * ele que ficaria na tela (medido na bancada) */
		const quint64 vez = ++preparo;
		QTimer::singleShot(130, this, [this, vez]() {
			pausarAoComecar = false;
			if (vez == preparo) {
				PararEm(0, true);
			}
		});
	} else if (irAoComecar > 0 && tocando) {
		const qint64 ponto = irAoComecar;
		const quint64 vez = ++preparo;
		QTimer::singleShot(80, this, [this, vez, ponto]() {
			OBSSource e = Entrada();
			if (vez == preparo && e) {
				obs_source_media_set_time(e, ponto);
			}
		});
	}
	irAoComecar = 0;
	const int atual = Atual();
	const int acabar = Regra(atual, AoAcabar_);
	const bool entraOutro = acabar == IrParaOProximo && (Proximo_() >= 0 || SeguinteQueExiste(atual) >= 0);
	Segurar(entraOutro || !(acabar == TelaPreta || (acabar == IrParaOProximo && FimPreto())));
}

/* A fonte saiu do ar: o vídeo marcado como próximo já pode ser posto (fora do ar ninguém vê a troca), e a fonte
 * volta a mostrar o primeiro quadro na hora quando entrar no ar de novo. */
void BWVideos::AoSairDoAr()
{
	if (fechando) {
		return;
	}
	if (NoAr()) {
		return;
	}
	/* quem não recomeça sozinho continuaria tocando fora do ar: para já, e lembra o ponto de quem continua */
	bool noPonto = false;
	{
		const enum obs_media_state situacao = Estado();
		OBSSource deixou = Entrada();
		if (deixou && (situacao == OBS_MEDIA_STATE_PLAYING || situacao == OBS_MEDIA_STATE_PAUSED ||
			       situacao == OBS_MEDIA_STATE_ENDED)) {
			if (Regra(Atual(), AoEntrar) == ContinuarDeOndeParou) {
				GuardarPonto(situacao == OBS_MEDIA_STATE_ENDED ? 0 : qint64(TempoMs()));
				noPonto = situacao != OBS_MEDIA_STATE_ENDED;
			}
			if (situacao == OBS_MEDIA_STATE_PLAYING) {
				preparo++;
				obs_source_media_play_pause(deixou, true);
			}
		}
	}
	const int marcado = Proximo_();
	const QStringList lista = Lista();
	if (marcado >= 0 && marcado < lista.size() && Existe(marcado)) {
		Guardar(lista, marcado);
		MarcarProximo(-1);
		blog(LOG_INFO, "[BW videos] a fonte saiu do ar: video %d de %d, que estava marcado, ficou pronto",
		     marcado + 1, int(lista.size()));
	}
	/* quem continua de onde parou, e segue sendo o mesmo vídeo, fica parado exatamente no quadro em que saiu */
	if (marcado >= 0 || !noPonto) {
		Preparar();
	} else {
		Segurar(true);
	}
	emit Mudou();
}

int BWVideos::Proximo_() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return -1;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	obs_data_set_default_int(guardado, "bw_videos_proximo", -1);
	return int(obs_data_get_int(guardado, "bw_videos_proximo"));
}

void BWVideos::MarcarProximo(int indice)
{
	OBSSource cena = Cena();
	if (cena) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
		obs_data_set_int(guardado, "bw_videos_proximo", indice);
	}
}

/* Responde pelo ÚLTIMO resultado da conferência, sem ir ao disco: pasta de rede ou pendrive lento não podem
 * travar a tela. Arquivo que ainda não foi conferido conta como existente até a conferência dizer o contrário. */
bool BWVideos::ExisteArquivo(const QString &arquivo) const
{
	const auto achado = existe.constFind(arquivo);
	return achado == existe.constEnd() ? true : achado.value();
}

bool BWVideos::Existe(int indice) const
{
	const QStringList lista = Lista();
	return indice >= 0 && indice < lista.size() && ExisteArquivo(lista.at(indice));
}

/* Confere no disco, NUMA LINHA DE TRABALHO, se cada arquivo da lista existe; quando acaba, guarda o resultado,
 * avisa a tela e chama 'depois' (na linha da tela). Uma conferência por vez: pedido que chega no meio espera a
 * próxima rodada, que começa logo em seguida. */
void BWVideos::Conferir(std::function<void()> depois)
{
	if (fechando) {
		return;
	}
	if (depois) {
		esperando.push_back(std::move(depois));
	}
	if (conferindo) {
		refazer = true;
		return;
	}
	conferindo = true;
	refazer = false;
	std::vector<std::function<void()>> desta = std::move(esperando);
	esperando.clear();
	const QStringList lista = Lista();
	QPointer<BWVideos> eu(this);
	std::thread([eu, lista, desta = std::move(desta)]() mutable {
		QHash<QString, bool> resultado;
		for (const QString &arquivo : lista) {
			resultado.insert(arquivo, QFileInfo::exists(arquivo));
		}
		if (!QCoreApplication::instance()) {
			return;
		}
		QMetaObject::invokeMethod(
			qApp,
			[eu, resultado, desta = std::move(desta)]() {
				if (!eu || eu->fechando) {
					return;
				}
				const bool mudou = eu->existe != resultado;
				eu->existe = resultado;
				eu->conferindo = false;
				for (const auto &f : desta) {
					f();
				}
				if (mudou) {
					emit eu->Mudou();
				}
				if (eu->refazer || !eu->esperando.empty()) {
					eu->Conferir(nullptr);
				}
			},
			Qt::QueuedConnection);
	}).detach();
}

int BWVideos::Faltando() const
{
	int faltam = 0;
	for (const QString &arquivo : Lista()) {
		if (!ExisteArquivo(arquivo)) {
			faltam++;
		}
	}
	return faltam;
}

/* o próximo da lista cujo arquivo existe; no fim, volta ao começo só com Repetir; -1 se não há */
int BWVideos::SeguinteQueExiste(int depoisDe) const
{
	const QStringList lista = Lista();
	const int total = int(lista.size());
	for (int passo = 1; passo <= total; passo++) {
		int candidato = depoisDe + passo;
		if (candidato >= total) {
			if (!Repetir()) {
				return -1;
			}
			candidato -= total;
		}
		if (ExisteArquivo(lista.at(candidato))) {
			return candidato;
		}
	}
	return -1;
}

/* ao abrir o evento: arquivo que sumiu (pendrive, pasta mudada) é avisado antes de qualquer corte */
void BWVideos::ConferirArquivos()
{
	Conferir([this]() {
		const QStringList lista = Lista();
		int faltam = 0;
		for (int i = 0; i < lista.size(); i++) {
			if (!ExisteArquivo(lista.at(i))) {
				faltam++;
				blog(LOG_WARNING, "[BW videos] video %d de %d nao encontrado: '%s'", i + 1,
				     int(lista.size()), QT_TO_UTF8(QFileInfo(lista.at(i)).fileName()));
			}
		}
		if (faltam > 0) {
			emit Aviso(
				faltam == 1
					? T("Vídeos: 1 arquivo da lista não foi encontrado. Abra Vídeos para ver qual.")
					: T("Vídeos: %1 arquivos da lista não foram encontrados. Abra Vídeos para ver quais.")
						  .arg(faltam));
		}
	});
}

void BWVideos::AoAcabar()
{
	if (fechando) {
		return;
	}
	/* O programa dá o mesmo aviso quando o vídeo é parado ou trocado por outro. Só conta o fim de verdade:
	 * o vídeo tocou até o último quadro e ficou parado ali. */
	if (Estado() != OBS_MEDIA_STATE_ENDED) {
		return;
	}
	/* Quando a fonte sai do ar o programa para o vídeo e dá este mesmo aviso: não é fim de vídeo, e a lista
	 * não pode andar por causa disso. */
	if (!NoAr()) {
		return;
	}

	/* Logo depois de trocar de arquivo a fonte ainda diz "acabou" (é o fim do vídeo ANTERIOR): acreditar nisso fez a lista
	 * correr sozinha, dez vídeos por segundo (teste do dono, 28/12 16h07). Até meio segundo da troca, olha de novo depois. */
	const qint64 desdeATroca = QDateTime::currentMSecsSinceEpoch() - trocouEm;
	if (desdeATroca >= 0 && desdeATroca < 500) {
		const qint64 desta = trocouEm;
		QTimer::singleShot(int(520 - desdeATroca), this, [this, desta]() {
			if (desta == trocouEm) {
				AoAcabar();
			}
		});
		return;
	}

	blog(LOG_INFO, "[BW videos] acabou o video %d de %d", Atual() + 1, int(Lista().size()));
	/* Antes de escolher o próximo, confere os arquivos (fora da linha da tela). Enquanto isso o último quadro
	 * fica na tela; com disco normal são poucos milésimos. */
	const quint64 esteFim = ++fimEmCurso;
	fimResolvido = false;
	Conferir([this, esteFim]() {
		if (fimEmCurso == esteFim && !fimResolvido) {
			fimResolvido = true;
			DepoisDoFim();
		}
	});
	/* Caminho de rede morto pode demorar muito a responder. A sequência não espera: passados 300 ms, segue com
	 * o último resultado conhecido. */
	QTimer::singleShot(300, this, [this, esteFim]() {
		if (fimEmCurso == esteFim && !fimResolvido) {
			fimResolvido = true;
			blog(LOG_WARNING,
			     "[BW videos] a conferencia dos arquivos passou de 300 ms: seguindo com o ultimo resultado");
			DepoisDoFim();
		}
	});
}

void BWVideos::DepoisDoFim()
{
	/* entre o fim e a conferência o operador pode ter tocado outro vídeo ou cortado para outra fonte */
	if (Estado() != OBS_MEDIA_STATE_ENDED || !NoAr()) {
		return;
	}
	const QStringList lista = Lista();
	const int atual = Atual();

	const int acabar = Regra(atual, AoAcabar_);
	if (acabar == VoltarParaACamera) {
		OBSSource volta = OBSGetStrongRef(antesDosVideos);
		if (volta && !obs_source_removed(volta)) {
			blog(LOG_INFO, "[BW videos] acabou: volta para '%s'", obs_source_get_name(volta));
			emit VoltarPara(volta);
		} else {
			emit Aviso(T("O vídeo acabou e não há câmera para voltar. O último quadro ficou no ar."));
		}
		emit Mudou();
		return;
	}
	if (acabar == RepetirEste) {
		OBSSource entrada = Entrada();
		if (entrada) {
			obs_source_media_restart(entrada);
		}
		return;
	}
	const bool segue = acabar == IrParaOProximo;

	/* o vídeo marcado pelo operador ("Deixar pronto" com a fonte no ar) entra agora */
	const int marcado = Proximo_();
	if (marcado >= 0 && marcado < lista.size()) {
		MarcarProximo(-1);
		if (Existe(marcado)) {
			if (segue) {
				Escolher(marcado, true, true);
				return;
			}
			/* fora da sequência ele fica marcado de novo e entra quando a fonte sair do ar ou no Tocar */
			MarcarProximo(marcado);
		}
	} else if (segue && !lista.isEmpty()) {
		const int proximo = SeguinteQueExiste(atual);
		if (proximo >= 0) {
			if (proximo != atual + 1 && !(proximo == 0 && atual == lista.size() - 1)) {
				blog(LOG_WARNING,
				     "[BW videos] arquivo nao encontrado na sequencia: pulado ate o video %d",
				     proximo + 1);
			}
			Escolher(proximo, true, true);
			return;
		}
	}
	emit Mudou();
}

QStringList BWVideos::Lista() const
{
	QStringList lista;
	OBSSource cena = Cena();
	if (!cena) {
		return lista;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSDataArrayAutoRelease itens = obs_data_get_array(guardado, "bw_videos");
	const size_t total = itens ? obs_data_array_count(itens) : 0;
	for (size_t i = 0; i < total; i++) {
		OBSDataAutoRelease item = obs_data_array_item(itens, i);
		lista << QString::fromUtf8(obs_data_get_string(item, "arquivo"));
	}
	return lista;
}

int BWVideos::Atual() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return -1;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	return int(obs_data_get_int(guardado, "bw_videos_atual"));
}

void BWVideos::Guardar(const QStringList &lista, int atual)
{
	OBSSource cena = Cena();
	if (!cena) {
		return;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	/* cada vídeo leva a regra própria e o ponto em que parou: quem continua na lista continua com os dele */
	OBSDataArrayAutoRelease antigos = obs_data_get_array(guardado, "bw_videos");
	std::vector<OBSData> livres;
	for (size_t i = 0; antigos && i < obs_data_array_count(antigos); i++) {
		OBSDataAutoRelease item = obs_data_array_item(antigos, i);
		livres.push_back(item.Get());
	}
	OBSDataArrayAutoRelease itens = obs_data_array_create();
	for (int i = 0; i < lista.size(); i++) {
		const QByteArray arquivo = lista.at(i).toUtf8();
		const auto igual = [&](const OBSData &d) {
			return d && arquivo == obs_data_get_string(d, "arquivo");
		};
		/* o mesmo arquivo pode estar duas vezes na lista: primeiro o do mesmo lugar */
		auto dele = size_t(i) < livres.size() && igual(livres[size_t(i)])
				    ? livres.begin() + i
				    : std::find_if(livres.begin(), livres.end(), igual);
		OBSData item;
		if (dele != livres.end()) {
			item = *dele;
			*dele = nullptr;
		} else {
			OBSDataAutoRelease novo = obs_data_create();
			obs_data_set_string(novo, "arquivo", arquivo.constData());
			item = novo.Get();
		}
		obs_data_array_push_back(itens, item);
	}
	obs_data_set_array(guardado, "bw_videos", itens);
	obs_data_set_int(guardado, "bw_videos_atual", atual);
}

/* Põe o arquivo na fonte. Devolve true se a fonte já começou a tocar sozinha (ela está no ar e o arquivo mudou). */
bool BWVideos::Carregar(const QString &arquivo)
{
	OBSSource entrada = Entrada();
	if (!entrada) {
		return false;
	}
	const bool noAr = NoAr();
	OBSDataAutoRelease antes = obs_source_get_settings(entrada);
	const bool mudou = arquivo != QT_UTF8(obs_data_get_string(antes, "local_file"));

	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "is_local_file", true);
	obs_data_set_string(ajustes, "local_file", QT_TO_UTF8(arquivo));
	obs_data_set_bool(ajustes, "looping", false);
	/* cortar para a fonte começa o vídeo do começo */
	const bool tocaSozinho = Regra(Atual(), AoEntrar) == TocarDoComeco;
	obs_data_set_bool(ajustes, "restart_on_activate", tocaSozinho);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	/* NO AR a troca não pode dar preto nem mostrar quadro de outro vídeo: a fonte não mexe na imagem ao começar e o
	 * quadro que está na tela fica até chegar o primeiro do vídeo novo. O fim deste vídeo é decidido em AoComecar.
	 * FORA DO AR fica o jeito de fábrica: o primeiro quadro aparece na hora do corte. */
	obs_data_set_bool(ajustes, "bw_segurar_quadro", noAr);
	obs_data_set_bool(ajustes, "clear_on_media_end", !noAr && tocaSozinho);
	obs_source_update(entrada, ajustes);
	AplicarSom();
	return noAr && mudou && !arquivo.isEmpty();
}

/* cria a fonte "Vídeos" do mesmo jeito que a mesa cria as outras: uma cena com a fonte dentro, cabendo na tela */
bool BWVideos::Criar()
{
	if (Cena()) {
		return true;
	}

	QString nomeCena = T("Vídeos");
	for (int n = 2; n < 100; n++) {
		OBSSourceAutoRelease jaTem = obs_get_source_by_name(QT_TO_UTF8(nomeCena));
		if (!jaTem) {
			break;
		}
		nomeCena = T("Vídeos %1").arg(n);
	}
	const QString nomeEntrada = T("%1 (entrada)").arg(nomeCena);

	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "is_local_file", true);
	obs_data_set_bool(ajustes, "looping", false);
	obs_data_set_bool(ajustes, "restart_on_activate", true);
	OBSSourceAutoRelease entrada = obs_source_create("ffmpeg_source", QT_TO_UTF8(nomeEntrada), ajustes, nullptr);
	OBSSceneAutoRelease cena = entrada ? obs_scene_create(QT_TO_UTF8(nomeCena)) : nullptr;
	if (!entrada || !cena) {
		if (entrada) {
			obs_source_remove(entrada);
		}
		return false;
	}

	OBSDataAutoRelease guardado = obs_source_get_private_settings(obs_scene_get_source(cena));
	obs_data_set_string(guardado, "bw_fonte_tipo", kTipo);
	obs_data_set_string(guardado, "bw_fonte_chave", "bw-videos");
	obs_data_set_string(guardado, "bw_fonte_entrada", QT_TO_UTF8(nomeEntrada));
	obs_data_set_int(guardado, "bw_fonte_ordem", QDateTime::currentMSecsSinceEpoch());
	obs_data_set_bool(guardado, "bw_videos_sequencia", true);

	obs_sceneitem_t *peca = obs_scene_add(cena, entrada);
	struct obs_video_info video = {};
	if (peca && obs_get_video_info(&video)) {
		struct vec2 caixa;
		vec2_set(&caixa, float(video.base_width), float(video.base_height));
		obs_sceneitem_set_bounds_type(peca, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(peca, OBS_ALIGN_CENTER);
		obs_sceneitem_set_bounds(peca, &caixa);
	}

	blog(LOG_INFO, "[BW videos] fonte '%s' criada na mesa", QT_TO_UTF8(nomeCena));
	Religar();
	emit Criada();
	return true;
}

void BWVideos::Adicionar(const QStringList &arquivos)
{
	if (arquivos.isEmpty() || !Criar()) {
		return;
	}
	QStringList lista = Lista();
	const bool estavaVazia = lista.isEmpty();
	lista << arquivos;
	Guardar(lista, estavaVazia ? 0 : Atual());
	blog(LOG_INFO, "[BW videos] %d video(s) na lista (+%d)", int(lista.size()), int(arquivos.size()));
	Conferir(nullptr);
	if (estavaVazia) {
		if (NoAr()) {
			/* a fonte (vazia) está no ar: pôr o arquivo agora faria o vídeo começar para o público */
			MarcarProximo(0);
		} else {
			Preparar();
		}
	}
	emit Mudou();
}

void BWVideos::Tirar(int indice)
{
	QStringList lista = Lista();
	if (indice < 0 || indice >= lista.size()) {
		return;
	}
	int atual = Atual();
	/* o vídeo da fonte que está no ar (tocando, pausado ou parado) não sai da lista: tirar trocaria o que o público vê */
	if (indice == atual && NoAr()) {
		blog(LOG_INFO, "[BW videos] o video que esta no ar nao sai da lista");
		emit Aviso(T("Esse vídeo está no ar. Corte para outro input antes de tirar da lista."));
		return;
	}
	int marcado = Proximo_();
	if (marcado == indice) {
		marcado = -1;
	} else if (marcado > indice) {
		marcado--;
	}
	lista.removeAt(indice);
	if (indice < atual) {
		atual--;
	} else if (indice == atual) {
		atual = lista.isEmpty() ? 0 : qMin(atual, int(lista.size()) - 1);
		Guardar(lista, atual);
		MarcarProximo(marcado);
		if (lista.isEmpty()) {
			Carregar(QString());
		} else {
			Preparar();
		}
		emit Mudou();
		return;
	}
	Guardar(lista, atual);
	MarcarProximo(marcado);
	emit Mudou();
}

void BWVideos::Mover(int indice, int passo)
{
	QStringList lista = Lista();
	const int destino = indice + passo;
	if (indice < 0 || indice >= lista.size() || destino < 0 || destino >= lista.size()) {
		return;
	}
	int atual = Atual();
	lista.swapItemsAt(indice, destino);
	if (atual == indice) {
		atual = destino;
	} else if (atual == destino) {
		atual = indice;
	}
	int marcado = Proximo_();
	if (marcado == indice) {
		marcado = destino;
	} else if (marcado == destino) {
		marcado = indice;
	}
	MarcarProximo(marcado);
	Guardar(lista, atual);
	emit Mudou();
}

void BWVideos::MoverPara(int indice, int destino)
{
	const int total = int(Lista().size());
	if (indice < 0 || indice >= total || destino < 0 || destino >= total) {
		return;
	}
	while (indice != destino) {
		const int passo = destino > indice ? 1 : -1;
		Mover(indice, passo);
		indice += passo;
	}
}

int BWVideos::RegraPropria(int indice, Qual qual) const
{
	OBSSource cena = Cena();
	if (!cena || indice < 0) {
		return -1;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSDataArrayAutoRelease itens = obs_data_get_array(guardado, "bw_videos");
	if (!itens || size_t(indice) >= obs_data_array_count(itens)) {
		return -1;
	}
	OBSDataAutoRelease item = obs_data_array_item(itens, size_t(indice));
	return obs_data_has_user_value(item, kNoItem[qual]) ? int(obs_data_get_int(item, kNoItem[qual])) : -1;
}

int BWVideos::Regra(int indice, Qual qual) const
{
	static const int maior[] = {ContinuarDeOndeParou, TelaPreta, SemSom};
	const int propria = RegraPropria(indice, qual);
	if (propria >= 0 && propria <= maior[qual]) {
		return propria;
	}
	OBSSource cena = Cena();
	if (!cena) {
		return 0;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	if (obs_data_has_user_value(guardado, kNaLista[qual])) {
		const int geral = int(obs_data_get_int(guardado, kNaLista[qual]));
		return geral >= 0 && geral <= maior[qual] ? geral : 0;
	}
	/* evento de antes das regras: "Em sequência" desligado é segurar (ou tela preta) */
	if (qual == AoAcabar_ && obs_data_has_user_value(guardado, "bw_videos_sequencia") &&
	    !obs_data_get_bool(guardado, "bw_videos_sequencia")) {
		return obs_data_get_bool(guardado, "bw_videos_fim_preto") ? TelaPreta : SegurarOUltimo;
	}
	return 0;
}

void BWVideos::DefinirRegra(int indice, Qual qual, int valor)
{
	OBSSource cena = Cena();
	if (!cena) {
		return;
	}
	const int antes = Regra(Atual(), AoEntrar);
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	if (indice < 0) {
		obs_data_set_int(guardado, kNaLista[qual], valor < 0 ? 0 : valor);
	} else {
		OBSDataArrayAutoRelease itens = obs_data_get_array(guardado, "bw_videos");
		if (!itens || size_t(indice) >= obs_data_array_count(itens)) {
			return;
		}
		OBSDataAutoRelease item = obs_data_array_item(itens, size_t(indice));
		if (valor < 0) {
			obs_data_erase(item, kNoItem[qual]);
		} else {
			obs_data_set_int(item, kNoItem[qual], valor);
		}
	}
	blog(LOG_INFO, "[BW videos] regra %s de %s: %d", kNoItem[qual],
	     indice < 0 ? "todos" : QT_TO_UTF8(QString::number(indice + 1)), valor);
	AplicarSom();
	if (!NoAr()) {
		if (qual == AoEntrar && antes != Regra(Atual(), AoEntrar)) {
			Preparar();
		}
	} else {
		/* no ar: o vídeo continua como está; muda só o que ele fará no fim e na próxima entrada */
		OBSSource entrada = Entrada();
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_bool(ajustes, "restart_on_activate", Regra(Atual(), AoEntrar) == TocarDoComeco);
		obs_source_update(entrada, ajustes);
		AoComecar();
	}
	emit Mudou();
}

/* "Sem som" cala a fonte e lembra que foi a regra: só ela tira esse mudo; o Mudo do operador fica como está */
void BWVideos::AplicarSom(bool calarJa)
{
	OBSSource entrada = Entrada();
	if (!entrada) {
		return;
	}
	const bool calar = calarJa || pausarAoComecar || Regra(Atual(), SomNoAr) == SemSom;
	OBSDataAutoRelease marcas = obs_source_get_private_settings(entrada);
	const bool nosso = obs_data_get_bool(marcas, "bw_mudo_da_lista");
	if (calar && !obs_source_muted(entrada)) {
		obs_data_set_bool(marcas, "bw_mudo_da_lista", true);
		obs_source_set_muted(entrada, true);
	} else if (!calar && nosso) {
		obs_data_set_bool(marcas, "bw_mudo_da_lista", false);
		obs_source_set_muted(entrada, false);
	}
}

qint64 BWVideos::Ponto(int indice) const
{
	OBSSource cena = Cena();
	if (!cena || indice < 0) {
		return 0;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSDataArrayAutoRelease itens = obs_data_get_array(guardado, "bw_videos");
	if (!itens || size_t(indice) >= obs_data_array_count(itens)) {
		return 0;
	}
	OBSDataAutoRelease item = obs_data_array_item(itens, size_t(indice));
	return obs_data_get_int(item, "parou_ms");
}

void BWVideos::GuardarPonto(qint64 ms)
{
	OBSSource cena = Cena();
	const int indice = Atual();
	if (!cena || indice < 0) {
		return;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSDataArrayAutoRelease itens = obs_data_get_array(guardado, "bw_videos");
	if (itens && size_t(indice) < obs_data_array_count(itens)) {
		OBSDataAutoRelease item = obs_data_array_item(itens, size_t(indice));
		obs_data_set_int(item, "parou_ms", ms);
		blog(LOG_INFO, "[BW videos] video %d parou em %lld ms", indice + 1, (long long)ms);
	}
}

void BWVideos::Escolher(int indice, bool tocar, bool pelaRegra)
{
	const QStringList lista = Lista();
	if (indice < 0 || indice >= lista.size()) {
		return;
	}
	if (!ExisteArquivo(lista.at(indice))) {
		blog(LOG_WARNING, "[BW videos] video %d de %d nao encontrado: nao foi escolhido", indice + 1,
		     int(lista.size()));
		emit Aviso(T("Arquivo não encontrado: %1").arg(QFileInfo(lista.at(indice)).fileName()));
		emit Mudou();
		return;
	}

	/* "Deixar pronto" com a fonte NO AR só marca: pôr o arquivo agora faria a fonte trocar de vídeo na frente do
	 * público. O marcado entra quando o atual acabar, no Próximo, no Tocar ou quando a fonte sair do ar. */
	if (!tocar && NoAr()) {
		MarcarProximo(indice == Atual() ? -1 : indice);
		blog(LOG_INFO, "[BW videos] video %d de %d marcado como proximo (a fonte esta no ar: nada muda agora)",
		     indice + 1, int(lista.size()));
		AoComecar(); /* o fim do vídeo atual passa a segurar o último quadro, porque agora entra outro depois */
		emit Mudou();
		return;
	}

	MarcarProximo(-1);
	Guardar(lista, indice);
	preparo++;
	trocouEm = QDateTime::currentMSecsSinceEpoch();
	const int entrar = Regra(indice, AoEntrar);
	pausarAoComecar = tocar && pelaRegra && NoAr() && entrar == EsperarToque;
	irAoComecar = tocar && pelaRegra && entrar == ContinuarDeOndeParou ? Ponto(indice) : 0;
	const bool jaComecou = Carregar(lista.at(indice));
	if (!tocar && entrar != TocarDoComeco) {
		Preparar();
	}
	blog(LOG_INFO, "[BW videos] video %d de %d escolhido%s%s", indice + 1, int(lista.size()),
	     tocar ? ", tocando do comeco" : "", NoAr() ? " (a fonte esta no ar)" : "");
	if (tocar && !jaComecou) {
		OBSSource entrada = Entrada();
		if (entrada) {
			obs_source_media_restart(entrada);
		}
	}
	if (tocar) {
		/* a memória dos arquivos pode ter até 5 s: se este sumiu nesse meio tempo, a fonte não consegue abrir.
		 * Em vez de ficar calada, a lista confere de novo e avisa. */
		const QString arquivo = lista.at(indice);
		const bool estavaNoAr = NoAr();
		QTimer::singleShot(1500, this, [this, arquivo, estavaNoAr]() {
			if (estavaNoAr && !NoAr()) {
				return; /* saiu do ar nesse meio tempo: parado é o certo */
			}
			const QStringList agora = Lista();
			const int atual = Atual();
			if (atual < 0 || atual >= agora.size() || agora.at(atual) != arquivo) {
				return;
			}
			const enum obs_media_state situacao = Estado();
			if (situacao == OBS_MEDIA_STATE_PLAYING || situacao == OBS_MEDIA_STATE_PAUSED ||
			    situacao == OBS_MEDIA_STATE_ENDED) {
				return;
			}
			Conferir([this, arquivo]() {
				blog(LOG_WARNING, "[BW videos] o video nao comecou a tocar: '%s'%s",
				     QT_TO_UTF8(QFileInfo(arquivo).fileName()),
				     ExisteArquivo(arquivo) ? "" : " (arquivo nao encontrado)");
				emit Aviso(
					ExisteArquivo(arquivo)
						? T("O vídeo não começou a tocar: %1").arg(QFileInfo(arquivo).fileName())
						: T("Arquivo não encontrado: %1").arg(QFileInfo(arquivo).fileName()));
			});
		});
	}
	emit Mudou();
}

void BWVideos::Tocar()
{
	const int marcado = Proximo_();
	if (marcado >= 0) {
		Escolher(marcado, true);
		return;
	}
	OBSSource entrada = Entrada();
	if (entrada) {
		preparo++;
		pausarAoComecar = false;
		irAoComecar = 0;
		AplicarSom();
		obs_source_media_restart(entrada);
		blog(LOG_INFO, "[BW videos] tocar do comeco%s", NoAr() ? " (a fonte esta no ar)" : "");
		emit Mudou();
	}
}

void BWVideos::Pausar(bool pausar)
{
	OBSSource entrada = Entrada();
	if (entrada) {
		preparo++;
		AplicarSom();
		obs_source_media_play_pause(entrada, pausar);
		blog(LOG_INFO, "[BW videos] %s", pausar ? "pausado" : "continuando");
		emit Mudou();
	}
}

void BWVideos::Parar()
{
	OBSSource entrada = Entrada();
	if (entrada) {
		obs_source_media_stop(entrada);
		blog(LOG_INFO, "[BW videos] parado");
		emit Mudou();
	}
}

void BWVideos::Proximo()
{
	const QStringList lista = Lista();
	if (lista.isEmpty()) {
		return;
	}
	const int marcado = Proximo_();
	int proximo = marcado;
	if (proximo < 0 || !Existe(proximo)) {
		/* o seguinte que existe, dando a volta no fim da lista */
		const int total = int(lista.size());
		proximo = -1;
		for (int passo = 1; passo <= total && proximo < 0; passo++) {
			const int candidato = (Atual() + passo) % total;
			if (ExisteArquivo(lista.at(candidato))) {
				proximo = candidato;
			}
		}
	}
	if (proximo < 0) {
		return;
	}
	/* Próximo é uma ordem do operador: no ar, troca agora e já toca (ou espera, se for a regra do vídeo).
	 * Fora do ar, deixa pronto. */
	const bool noAr = NoAr();
	Escolher(proximo, noAr, noAr);
}

bool BWVideos::EmSequencia() const
{
	return Regra(-1, AoAcabar_) == IrParaOProximo;
}

void BWVideos::DefinirEmSequencia(bool sim)
{
	DefinirRegra(-1, AoAcabar_, sim ? IrParaOProximo : SegurarOUltimo);
}

bool BWVideos::Repetir() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	return obs_data_get_bool(guardado, "bw_videos_repetir");
}

bool BWVideos::FimPreto() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	return obs_data_get_bool(guardado, "bw_videos_fim_preto");
}

void BWVideos::DefinirFimPreto(bool sim)
{
	OBSSource cena = Cena();
	if (cena) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
		obs_data_set_bool(guardado, "bw_videos_fim_preto", sim);
		blog(LOG_INFO, "[BW videos] no fim: %s", sim ? "tela preta" : "segura o ultimo quadro");
		if (Estado() == OBS_MEDIA_STATE_PLAYING || Estado() == OBS_MEDIA_STATE_PAUSED) {
			AoComecar();
		}
		emit Mudou();
	}
}

void BWVideos::DefinirRepetir(bool sim)
{
	OBSSource cena = Cena();
	if (cena) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
		obs_data_set_bool(guardado, "bw_videos_repetir", sim);
		blog(LOG_INFO, "[BW videos] repetir a lista: %s", sim ? "sim" : "nao");
		if (Estado() == OBS_MEDIA_STATE_PLAYING || Estado() == OBS_MEDIA_STATE_PAUSED) {
			AoComecar();
		}
		emit Mudou();
	}
}

bool BWVideos::NoAr() const
{
	OBSSource entrada = Entrada();
	return entrada && obs_source_active(entrada);
}

enum obs_media_state BWVideos::Estado() const
{
	OBSSource entrada = Entrada();
	return entrada ? obs_source_media_get_state(entrada) : OBS_MEDIA_STATE_NONE;
}

int64_t BWVideos::TempoMs() const
{
	OBSSource entrada = Entrada();
	return entrada ? obs_source_media_get_time(entrada) : 0;
}

int64_t BWVideos::DuracaoMs() const
{
	OBSSource entrada = Entrada();
	return entrada ? obs_source_media_get_duration(entrada) : 0;
}
