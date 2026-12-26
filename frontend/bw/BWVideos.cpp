/******************************************************************************
    BW Estúdio ao vivo: vídeos e playlist. Veja BWVideos.hpp.
******************************************************************************/
#include "BWVideos.hpp"
#include "BWAbertura.hpp"
#include "BWMesa.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QPointer>
#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cstring>
#include <thread>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

BWVideos *motorDosVideos = nullptr;
const char *const kTipo = "videos";

QString Relogio(int64_t ms)
{
	if (ms < 0) {
		ms = 0;
	}
	const int64_t segundos = ms / 1000;
	return QString("%1:%2").arg(segundos / 60, 2, 10, QChar('0')).arg(segundos % 60, 2, 10, QChar('0'));
}

const char *const kEstilo = R"(
QDialog#bwVideos { background: #11141B; }
#bwVideos QLabel#bwVideosTitulo { font-size: 16px; font-weight: 600; }
#bwVideos QLabel#bwVideosNota { color: #B4B8C2; font-size: 13px; }
#bwVideos QLabel#bwVideosTempo { font-size: 30px; font-weight: 700; }
#bwVideos QLabel#bwVideosEstado { color: #B4B8C2; font-size: 14px; }
#bwVideos QListWidget { background: #06080D; border: 1px solid #2A2F3A; font-size: 14px; }
#bwVideos QPushButton:checked { color: #0B0D12; background: #F3EEE6; border-color: #F3EEE6; }
)";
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
		/* antes de entrar no ar: a fonte foi para a prévia (ou acabou de ir para o ar) */
		if (!eu->Lista().isEmpty()) {
			eu->Conferir(nullptr);
		}
	} else if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT) {
		OBSSource antiga = OBSGetStrongRef(eu->ligada);
		if (antiga) {
			signal_handler_t *avisos = obs_source_get_signal_handler(antiga);
			signal_handler_disconnect(avisos, "media_ended", BWVideos::Acabou, eu);
			signal_handler_disconnect(avisos, "media_started", BWVideos::Comecou, eu);
			signal_handler_disconnect(avisos, "deactivate", BWVideos::SaiuDoAr, eu);
		}
		eu->ligada = nullptr;
	}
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
		signal_handler_t *avisos = obs_source_get_signal_handler(antiga);
		signal_handler_disconnect(avisos, "media_ended", BWVideos::Acabou, this);
		signal_handler_disconnect(avisos, "media_started", BWVideos::Comecou, this);
		signal_handler_disconnect(avisos, "deactivate", BWVideos::SaiuDoAr, this);
	}
	if (nova) {
		signal_handler_t *avisos = obs_source_get_signal_handler(nova);
		signal_handler_connect(avisos, "media_ended", BWVideos::Acabou, this);
		signal_handler_connect(avisos, "media_started", BWVideos::Comecou, this);
		signal_handler_connect(avisos, "deactivate", BWVideos::SaiuDoAr, this);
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
	obs_data_set_bool(ajustes, "clear_on_media_end", noAr ? !segurarNoFim : true);
	obs_source_update(entrada, ajustes);
}

/* O vídeo começou: decide o que acontece quando ELE acabar. Se depois dele entra outro sozinho, segura o último
 * quadro (a troca fica sem preto). Se a lista para nele, vale a escolha do operador: segurar ou tela preta. */
void BWVideos::AoComecar()
{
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
			blog(LOG_INFO, "[BW videos] evento abrindo com a fonte no ar: a lista fica pronta no primeiro quadro, sem tocar");
			emit Mudou();
		}
		return;
	}
	const int atual = Atual();
	const bool entraOutro = EmSequencia() && (Proximo_() >= 0 || SeguinteQueExiste(atual) >= 0);
	Segurar(entraOutro || !FimPreto());
}

/* A fonte saiu do ar: o vídeo marcado como próximo já pode ser posto (fora do ar ninguém vê a troca), e a fonte
 * volta a mostrar o primeiro quadro na hora quando entrar no ar de novo. */
void BWVideos::AoSairDoAr()
{
	if (NoAr()) {
		return;
	}
	const int marcado = Proximo_();
	const QStringList lista = Lista();
	if (marcado >= 0 && marcado < lista.size() && Existe(marcado)) {
		Guardar(lista, marcado);
		MarcarProximo(-1);
		blog(LOG_INFO, "[BW videos] a fonte saiu do ar: video %d de %d, que estava marcado, ficou pronto", marcado + 1,
		     int(lista.size()));
	}
	const int atual = Atual();
	OBSSource entrada = Entrada();
	if (entrada && atual >= 0 && atual < lista.size()) {
		Carregar(lista.at(atual));
		/* parar faz a fonte guardar de novo o primeiro quadro do vídeo, que é o que aparece no próximo corte */
		obs_source_media_stop(entrada);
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
		QMetaObject::invokeMethod(
			qApp,
			[eu, resultado, desta = std::move(desta)]() {
				if (!eu) {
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
				blog(LOG_WARNING, "[BW videos] video %d de %d nao encontrado: '%s'", i + 1, int(lista.size()),
				     QT_TO_UTF8(QFileInfo(lista.at(i)).fileName()));
			}
		}
		if (faltam > 0) {
			emit Aviso(faltam == 1
					   ? T("Vídeos: 1 arquivo da lista não foi encontrado. Abra Vídeos para ver qual.")
					   : T("Vídeos: %1 arquivos da lista não foram encontrados. Abra Vídeos para ver quais.").arg(faltam));
		}
	});
}


void BWVideos::AoAcabar()
{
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
			blog(LOG_WARNING, "[BW videos] a conferencia dos arquivos passou de 300 ms: seguindo com o ultimo resultado");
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

	/* o vídeo marcado pelo operador ("Deixar pronto" com a fonte no ar) entra agora */
	const int marcado = Proximo_();
	if (marcado >= 0 && marcado < lista.size()) {
		MarcarProximo(-1);
		if (Existe(marcado)) {
			if (EmSequencia()) {
				Escolher(marcado, true);
				return;
			}
			/* fora da sequência ele fica marcado de novo e entra quando a fonte sair do ar ou no Tocar */
			MarcarProximo(marcado);
		}
	} else if (EmSequencia() && !lista.isEmpty()) {
		const int proximo = SeguinteQueExiste(atual);
		if (proximo >= 0) {
			if (proximo != atual + 1 && !(proximo == 0 && atual == lista.size() - 1)) {
				blog(LOG_WARNING, "[BW videos] arquivo nao encontrado na sequencia: pulado ate o video %d", proximo + 1);
			}
			Escolher(proximo, true);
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
	OBSDataArrayAutoRelease itens = obs_data_array_create();
	for (const QString &arquivo : lista) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "arquivo", QT_TO_UTF8(arquivo));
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
	obs_data_set_bool(ajustes, "restart_on_activate", true);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	/* NO AR a troca não pode dar preto nem mostrar quadro de outro vídeo: a fonte não mexe na imagem ao começar e o
	 * quadro que está na tela fica até chegar o primeiro do vídeo novo. O fim deste vídeo é decidido em AoComecar.
	 * FORA DO AR fica o jeito de fábrica: o primeiro quadro aparece na hora do corte. */
	obs_data_set_bool(ajustes, "bw_segurar_quadro", noAr);
	obs_data_set_bool(ajustes, "clear_on_media_end", !noAr);
	obs_source_update(entrada, ajustes);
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
			Carregar(lista.first());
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
		emit Aviso(T("Esse vídeo está no ar. Corte para outra fonte antes de tirar da lista."));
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
		Carregar(lista.isEmpty() ? QString() : lista.at(atual));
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

void BWVideos::Escolher(int indice, bool tocar)
{
	const QStringList lista = Lista();
	if (indice < 0 || indice >= lista.size()) {
		return;
	}
	if (!ExisteArquivo(lista.at(indice))) {
		blog(LOG_WARNING, "[BW videos] video %d de %d nao encontrado: nao foi escolhido", indice + 1, int(lista.size()));
		emit Aviso(T("Arquivo não encontrado: %1").arg(QFileInfo(lista.at(indice)).fileName()));
		emit Mudou();
		return;
	}

	/* "Deixar pronto" com a fonte NO AR só marca: pôr o arquivo agora faria a fonte trocar de vídeo na frente do
	 * público. O marcado entra quando o atual acabar, no Próximo, no Tocar ou quando a fonte sair do ar. */
	if (!tocar && NoAr()) {
		MarcarProximo(indice == Atual() ? -1 : indice);
		blog(LOG_INFO, "[BW videos] video %d de %d marcado como proximo (a fonte esta no ar: nada muda agora)", indice + 1,
		     int(lista.size()));
		AoComecar(); /* o fim do vídeo atual passa a segurar o último quadro, porque agora entra outro depois */
		emit Mudou();
		return;
	}

	MarcarProximo(-1);
	Guardar(lista, indice);
	const bool jaComecou = Carregar(lista.at(indice));
	blog(LOG_INFO, "[BW videos] video %d de %d escolhido%s%s", indice + 1, int(lista.size()), tocar ? ", tocando do comeco" : "",
	     NoAr() ? " (a fonte esta no ar)" : "");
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
		QTimer::singleShot(1500, this, [this, arquivo]() {
			const QStringList agora = Lista();
			const int atual = Atual();
			if (atual < 0 || atual >= agora.size() || agora.at(atual) != arquivo) {
				return;
			}
			const enum obs_media_state situacao = Estado();
			if (situacao == OBS_MEDIA_STATE_PLAYING || situacao == OBS_MEDIA_STATE_PAUSED || situacao == OBS_MEDIA_STATE_ENDED) {
				return;
			}
			Conferir([this, arquivo]() {
				blog(LOG_WARNING, "[BW videos] o video nao comecou a tocar: '%s'%s", QT_TO_UTF8(QFileInfo(arquivo).fileName()),
				     ExisteArquivo(arquivo) ? "" : " (arquivo nao encontrado)");
				emit Aviso(ExisteArquivo(arquivo) ? T("O vídeo não começou a tocar: %1").arg(QFileInfo(arquivo).fileName())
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
		obs_source_media_restart(entrada);
		blog(LOG_INFO, "[BW videos] tocar do comeco%s", NoAr() ? " (a fonte esta no ar)" : "");
		emit Mudou();
	}
}

void BWVideos::Pausar(bool pausar)
{
	OBSSource entrada = Entrada();
	if (entrada) {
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
	const bool tocando = Estado() == OBS_MEDIA_STATE_PLAYING;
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
	/* Próximo é uma ordem do operador: com um vídeo tocando, troca agora e continua tocando */
	if (tocando || !NoAr()) {
		Escolher(proximo, tocando);
	} else {
		MarcarProximo(proximo);
		emit Mudou();
	}
}

bool BWVideos::EmSequencia() const
{
	OBSSource cena = Cena();
	if (!cena) {
		return true;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	obs_data_set_default_bool(guardado, "bw_videos_sequencia", true);
	return obs_data_get_bool(guardado, "bw_videos_sequencia");
}

void BWVideos::DefinirEmSequencia(bool sim)
{
	OBSSource cena = Cena();
	if (cena) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
		obs_data_set_bool(guardado, "bw_videos_sequencia", sim);
		blog(LOG_INFO, "[BW videos] em sequencia: %s", sim ? "sim" : "nao");
		if (Estado() == OBS_MEDIA_STATE_PLAYING || Estado() == OBS_MEDIA_STATE_PAUSED) {
			AoComecar();
		}
		emit Mudou();
	}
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

/* ------------------------------------------------------------------------- */

BWVideosPainel::BWVideosPainel(QWidget *parent) : QDialog(parent)
{
	setObjectName("bwVideos");
	setWindowTitle(T("Vídeos"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setStyleSheet(QString::fromUtf8(kEstilo));
	setMinimumSize(760, 460);
	resize(860, 520);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(18, 16, 18, 16);
	coluna->setSpacing(10);

	QLabel *titulo = new QLabel(T("Vídeos"), this);
	titulo->setObjectName("bwVideosTitulo");
	coluna->addWidget(titulo);
	QLabel *nota = new QLabel(
		T("A lista toca pela fonte Vídeos da mesa. Cortar para ela põe no ar o vídeo escolhido, do começo. Fica salva com o evento."),
		this);
	nota->setObjectName("bwVideosNota");
	nota->setWordWrap(true);
	coluna->addWidget(nota);

	QHBoxLayout *meio = new QHBoxLayout();
	meio->setSpacing(12);
	lista = new QListWidget(this);
	lista->setAccessibleName(T("Lista de vídeos"));
	connect(lista, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Escolher(Marcada(), false);
		}
	});
	meio->addWidget(lista, 1);

	QVBoxLayout *lado = new QVBoxLayout();
	lado->setSpacing(8);
	const auto botao = [this, lado](const char *texto, const char *dica) {
		QPushButton *b = new QPushButton(T(texto), this);
		b->setToolTip(T(dica));
		b->setMinimumWidth(170);
		lado->addWidget(b);
		return b;
	};
	QPushButton *adicionar = botao("Adicionar vídeos", "Escolhe um ou mais arquivos de vídeo para o fim da lista");
	QPushButton *escolher = botao("Deixar pronto", "Deixa o vídeo marcado pronto. Não começa a tocar. Com a fonte no ar, ele entra depois do vídeo atual.");
	QPushButton *subir = botao("Subir", "Sobe o vídeo marcado na lista");
	QPushButton *descer = botao("Descer", "Desce o vídeo marcado na lista");
	QPushButton *tirar = botao("Tirar da lista", "Tira o vídeo marcado da lista. O arquivo continua no computador.");
	lado->addStretch(1);
	sequencia = botao("Em sequência", "Quando um vídeo acaba, entra o próximo da lista");
	sequencia->setCheckable(true);
	repetir = botao("Repetir a lista", "Depois do último vídeo, volta ao primeiro");
	repetir->setCheckable(true);
	fimPreto = botao("Tela preta no fim", "Desligado, o último quadro do último vídeo fica na tela. Ligado, a tela fica preta.");
	fimPreto->setCheckable(true);
	meio->addLayout(lado);
	coluna->addLayout(meio, 1);

	connect(adicionar, &QPushButton::clicked, this, [this]() {
		const QStringList arquivos = QFileDialog::getOpenFileNames(
			this, T("Escolher vídeos"), QString(), T("Vídeos (*.mp4 *.mov *.mkv *.avi *.webm *.ts *.m4v *.mpg *.wmv);;Todos (*.*)"));
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Adicionar(arquivos);
		}
	});
	connect(escolher, &QPushButton::clicked, this, [this]() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Escolher(Marcada(), false);
		}
	});
	connect(subir, &QPushButton::clicked, this, [this]() {
		const int linha = Marcada();
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Mover(linha, -1);
			lista->setCurrentRow(qMax(0, linha - 1));
		}
	});
	connect(descer, &QPushButton::clicked, this, [this]() {
		const int linha = Marcada();
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Mover(linha, 1);
			lista->setCurrentRow(qMin(lista->count() - 1, linha + 1));
		}
	});
	connect(tirar, &QPushButton::clicked, this, [this]() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Tirar(Marcada());
		}
	});
	connect(sequencia, &QPushButton::clicked, this, [](bool marcado) {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->DefinirEmSequencia(marcado);
		}
	});
	connect(fimPreto, &QPushButton::clicked, this, [](bool marcado) {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->DefinirFimPreto(marcado);
		}
	});
	connect(repetir, &QPushButton::clicked, this, [](bool marcado) {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->DefinirRepetir(marcado);
		}
	});

	/* ---- embaixo: quanto falta, bem grande, e os comandos */
	QHBoxLayout *pe = new QHBoxLayout();
	pe->setSpacing(10);
	QVBoxLayout *textos = new QVBoxLayout();
	tempo = new QLabel(T("Faltam 00:00"), this);
	tempo->setObjectName("bwVideosTempo");
	estado = new QLabel(this);
	estado->setObjectName("bwVideosEstado");
	textos->addWidget(tempo);
	textos->addWidget(estado);
	pe->addLayout(textos, 1);

	const auto comando = [this, pe](const char *texto, const char *dica) {
		QPushButton *b = new QPushButton(T(texto), this);
		b->setToolTip(T(dica));
		b->setMinimumHeight(40);
		pe->addWidget(b);
		return b;
	};
	QPushButton *tocar = comando("Tocar do começo", "Começa o vídeo pronto do começo. Se a fonte Vídeos está no ar, o público vê.");
	pausar = comando("Pausar", "Pausa ou continua o vídeo");
	QPushButton *parar = comando("Parar", "Para o vídeo");
	QPushButton *proximo = comando("Próximo", "Passa para o próximo vídeo da lista");
	coluna->addLayout(pe);

	connect(tocar, &QPushButton::clicked, this, []() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Tocar();
		}
	});
	connect(pausar, &QPushButton::clicked, this, []() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Pausar(motor->Estado() == OBS_MEDIA_STATE_PLAYING);
		}
	});
	connect(parar, &QPushButton::clicked, this, []() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Parar();
		}
	});
	connect(proximo, &QPushButton::clicked, this, []() {
		if (BWVideos *motor = BWVideos::Motor()) {
			motor->Proximo();
		}
	});

	relogio = new QTimer(this);
	relogio->setInterval(250);
	connect(relogio, &QTimer::timeout, this, &BWVideosPainel::Atualizar);
	if (BWVideos *motor = BWVideos::Motor()) {
		connect(motor, &BWVideos::Mudou, this, [this]() {
			if (isVisible()) {
				Atualizar();
			}
		});
	}
}

void BWVideosPainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	retrato.clear();
	Atualizar();
	relogio->start();
}

void BWVideosPainel::hideEvent(QHideEvent *evento)
{
	relogio->stop();
	QDialog::hideEvent(evento);
}

/* A linha marcada na lista. Vale a SELEÇÃO (é o que o leitor de tela e outras ajudas de acessibilidade mudam,
 * sem mexer na linha corrente); sem seleção, a linha corrente. Com o mouse e o teclado as duas andam juntas. */
int BWVideosPainel::Marcada() const
{
	const QModelIndexList escolhidas = lista->selectionModel() ? lista->selectionModel()->selectedRows() : QModelIndexList();
	return escolhidas.isEmpty() ? lista->currentRow() : escolhidas.first().row();
}

void BWVideosPainel::Atualizar()
{
	BWVideos *motor = BWVideos::Motor();
	if (!motor) {
		return;
	}

	const QStringList arquivos = motor->Lista();
	const int atual = motor->Atual();
	const int marcado = motor->Proximo_();
	QString existem;
	for (int i = 0; i < arquivos.size(); i++) {
		existem += motor->Existe(i) ? '1' : '0';
	}
	const QString agora = arquivos.join('\n') + QString("|%1|%2|").arg(atual).arg(marcado) + existem;
	if (agora != retrato) {
		retrato = agora;
		const int marcada = Marcada();
		lista->clear();
		for (int i = 0; i < arquivos.size(); i++) {
			const QString nome = QFileInfo(arquivos.at(i)).fileName();
			QString marca;
			if (existem.at(i) == '0') {
				marca = T("   (não encontrado)");
			} else if (i == marcado) {
				marca = T("   ← próximo");
			} else if (i == atual) {
				marca = T("   ← pronto");
			}
			lista->addItem(T("%1  %2%3").arg(i + 1).arg(nome, marca));
		}
		lista->setCurrentRow(marcada >= 0 && marcada < arquivos.size() ? marcada : atual);
	}

	if (sequencia->isChecked() != motor->EmSequencia()) {
		sequencia->setChecked(motor->EmSequencia());
	}
	if (repetir->isChecked() != motor->Repetir()) {
		repetir->setChecked(motor->Repetir());
	}
	if (fimPreto->isChecked() != motor->FimPreto()) {
		fimPreto->setChecked(motor->FimPreto());
	}

	const enum obs_media_state situacao = motor->Estado();
	const int64_t duracao = motor->DuracaoMs();
	const int64_t passou = motor->TempoMs();
	const bool tocando = situacao == OBS_MEDIA_STATE_PLAYING;
	const bool pausado = situacao == OBS_MEDIA_STATE_PAUSED;

	const QString falta = (tocando || pausado) && duracao > 0 ? T("Faltam %1").arg(Relogio(duracao - passou))
								   : (duracao > 0 ? T("Duração %1").arg(Relogio(duracao)) : T("Sem vídeo"));
	/* faltando 10 s do vídeo que está NO AR, o tempo fica âmbar: é a hora de o operador cortar */
	const bool acabando = tocando && duracao > 0 && duracao - passou <= 10000 && motor->NoAr();
	const QString nomeDoTempo = acabando ? falta + T(" (menos de 10 segundos)") : falta;
	if (tempo->text() != falta || tempo->accessibleName() != nomeDoTempo) {
		tempo->setText(falta);
		tempo->setAccessibleName(nomeDoTempo);
		tempo->setStyleSheet(acabando ? "color: #FFB547;" : QString());
	}
	const QString palavra = pausado ? T("Continuar") : T("Pausar");
	if (pausar->text() != palavra) {
		pausar->setText(palavra);
	}

	QString frase;
	if (arquivos.isEmpty()) {
		frase = T("Lista vazia. Toque em Adicionar vídeos.");
	} else {
		const QString nome = atual >= 0 && atual < arquivos.size() ? QFileInfo(arquivos.at(atual)).fileName() : QString();
		const QString oQue = tocando ? T("Tocando") : (pausado ? T("Pausado") : T("Pronto"));
		frase = T("%1: %2 (%3 de %4) · %5")
				.arg(oQue, nome)
				.arg(atual + 1)
				.arg(arquivos.size())
				.arg(motor->NoAr() ? T("NO AR") : T("fora do ar"));
		const int faltando = motor->Faltando();
		if (faltando > 0) {
			frase += T(" · ATENÇÃO: %1 não encontrado(s)").arg(faltando);
		}
	}
	if (estado->text() != frase) {
		estado->setText(frase);
		estado->setAccessibleName(frase);
	}
}
