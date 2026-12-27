/* BW Estúdio ao vivo: mídia na mesa (3.12b). Ver BWMidia.hpp. */
#include "BWMidia.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace {

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kVideos[] = {"mp4", "mov", "mkv", "avi", "webm", "ts", "m4v", "mpg", "mpeg", "wmv", "flv", "mts", "m2ts", "mxf"};
const char *const kImagens[] = {"png", "jpg", "jpeg", "bmp", "gif", "webp", "tga"};
const char *const kAudios[] = {"mp3", "wav", "m4a", "aac", "ogg", "flac", "wma", "opus", "aif", "aiff"};

QString NomeLivre(const QString &base)
{
	QString nome = base;
	for (int n = 2; n < 500; n++) {
		OBSSourceAutoRelease existente = obs_get_source_by_name(QT_TO_UTF8(nome));
		if (!existente) {
			break;
		}
		nome = QString("%1 %2").arg(base).arg(n);
	}
	return nome;
}

/* o quadro inteiro, sem cortar borda, no meio da tela */
void Encaixar(obs_sceneitem_t *peca)
{
	struct obs_video_info video = {};
	if (peca && obs_get_video_info(&video)) {
		struct vec2 caixa;
		vec2_set(&caixa, float(video.base_width), float(video.base_height));
		obs_sceneitem_set_bounds_type(peca, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(peca, OBS_ALIGN_CENTER);
		obs_sceneitem_set_bounds(peca, &caixa);
	}
}

struct Pecas {
	int total = 0;
	obs_sceneitem_t *primeira = nullptr;
};

bool ContarPecas(obs_scene_t *, obs_sceneitem_t *peca, void *dados)
{
	Pecas *pecas = static_cast<Pecas *>(dados);
	if (!pecas->primeira) {
		pecas->primeira = peca;
	}
	pecas->total++;
	return true;
}

/* a entrada aparece em alguma OUTRA cena? */
bool UsadaEmOutraCena(obs_source_t *entrada, obs_source_t *menosEsta)
{
	struct Procura {
		obs_source_t *entrada;
		obs_source_t *menosEsta;
		bool achou;
	} procura = {entrada, menosEsta, false};

	obs_enum_scenes(
		[](void *dados, obs_source_t *cena) {
			Procura *p = static_cast<Procura *>(dados);
			if (cena == p->menosEsta) {
				return true;
			}
			obs_scene_t *c = obs_scene_from_source(cena);
			if (c && obs_scene_find_source_recursive(c, obs_source_get_name(p->entrada))) {
				p->achou = true;
				return false;
			}
			return true;
		},
		&procura);
	return procura.achou;
}

/* ---------- capa: só ffmpeg e Qt, sem tocar em nada do programa; roda fora da linha da tela ---------- */

bool Escura(const QImage &imagem)
{
	if (imagem.isNull()) {
		return true;
	}
	qint64 soma = 0;
	qint64 pontos = 0;
	for (int y = 0; y < imagem.height(); y += 4) {
		const QRgb *linha = reinterpret_cast<const QRgb *>(imagem.constScanLine(y));
		for (int x = 0; x < imagem.width(); x += 4) {
			soma += qGray(linha[x]);
			pontos++;
		}
	}
	return pontos == 0 || (soma / pontos) < 18;
}

/* devolve false se o arquivo não abriu. Sem imagem (áudio) devolve true com a imagem vazia. */
bool QuadroDoVideo(const QString &caminho, QImage &saida, qint64 &duracaoMs)
{
	AVFormatContext *formato = nullptr;
	if (avformat_open_input(&formato, caminho.toUtf8().constData(), nullptr, nullptr) < 0) {
		return false;
	}
	if (avformat_find_stream_info(formato, nullptr) < 0) {
		avformat_close_input(&formato);
		return false;
	}
	duracaoMs = formato->duration > 0 ? qint64(formato->duration / (AV_TIME_BASE / 1000)) : 0;

	const int indice = av_find_best_stream(formato, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
	if (indice < 0) {
		avformat_close_input(&formato);
		return true;
	}

	AVStream *faixa = formato->streams[indice];
	const AVCodec *codec = avcodec_find_decoder(faixa->codecpar->codec_id);
	AVCodecContext *contexto = codec ? avcodec_alloc_context3(codec) : nullptr;
	if (!contexto || avcodec_parameters_to_context(contexto, faixa->codecpar) < 0) {
		avcodec_free_context(&contexto);
		avformat_close_input(&formato);
		return true;
	}
	contexto->thread_count = 2;
	if (avcodec_open2(contexto, codec, nullptr) < 0) {
		avcodec_free_context(&contexto);
		avformat_close_input(&formato);
		return true;
	}

	AVFrame *quadro = av_frame_alloc();
	AVPacket *pacote = av_packet_alloc();
	QElapsedTimer relogio;
	relogio.start();
	QImage reserva;

	/* perto de 10% da duração; se der escuro, 30%, 50% e por fim o começo. No máximo 4 s de trabalho por arquivo. */
	const double pontos[] = {0.10, 0.30, 0.50, 0.0};
	for (double ponto : pontos) {
		if (relogio.elapsed() > 4000) {
			break;
		}
		if (formato->duration > 0) {
			av_seek_frame(formato, -1, int64_t(double(formato->duration) * ponto), AVSEEK_FLAG_BACKWARD);
		} else if (ponto > 0.0) {
			continue;
		}
		avcodec_flush_buffers(contexto);

		bool achou = false;
		for (int lidos = 0; lidos < 600 && !achou && relogio.elapsed() < 4000; lidos++) {
			if (av_read_frame(formato, pacote) < 0) {
				break;
			}
			if (pacote->stream_index == indice && avcodec_send_packet(contexto, pacote) >= 0) {
				if (avcodec_receive_frame(contexto, quadro) >= 0) {
					achou = true;
				}
			}
			av_packet_unref(pacote);
		}
		if (!achou || quadro->width <= 0 || quadro->height <= 0) {
			continue;
		}

		const int largura = std::min(480, quadro->width);
		const int altura = std::max(2, int(qint64(quadro->height) * largura / quadro->width));
		SwsContext *escala = sws_getContext(quadro->width, quadro->height, AVPixelFormat(quadro->format), largura, altura,
						    AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
		if (!escala) {
			av_frame_unref(quadro);
			continue;
		}
		QImage imagem(largura, altura, QImage::Format_RGB32);
		uint8_t *destino[4] = {imagem.bits(), nullptr, nullptr, nullptr};
		int passo[4] = {int(imagem.bytesPerLine()), 0, 0, 0};
		sws_scale(escala, quadro->data, quadro->linesize, 0, quadro->height, destino, passo);
		sws_freeContext(escala);
		av_frame_unref(quadro);

		if (!Escura(imagem)) {
			saida = imagem;
			break;
		}
		if (reserva.isNull()) {
			reserva = imagem;
		}
	}
	if (saida.isNull()) {
		saida = reserva;
	}

	av_packet_free(&pacote);
	av_frame_free(&quadro);
	avcodec_free_context(&contexto);
	avformat_close_input(&formato);
	return true;
}

QString PastaDasCapas()
{
	const QString pasta = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/bw-capas";
	QDir().mkpath(pasta);
	return pasta;
}

} // namespace

/* ------------------------------------------------------------------------- */

namespace BWMidia {

Tipo TipoDoArquivo(const QString &caminho)
{
	const QByteArray fim = QFileInfo(caminho).suffix().toLower().toUtf8();
	for (const char *e : kVideos) {
		if (fim == e) {
			return Video;
		}
	}
	for (const char *e : kImagens) {
		if (fim == e) {
			return Imagem;
		}
	}
	for (const char *e : kAudios) {
		if (fim == e) {
			return Audio;
		}
	}
	return Nenhum;
}

QString NomeDoTipo(Tipo tipo)
{
	switch (tipo) {
	case Video:
		return T("VÍDEO");
	case Imagem:
		return T("IMAGEM");
	case Audio:
		return T("ÁUDIO");
	default:
		return QString();
	}
}

QString Tempo(qint64 ms)
{
	const qint64 s = (ms + 500) / 1000;
	if (s >= 3600) {
		return QString("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
	}
	return QString("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

DaCena Ler(obs_source_t *cena)
{
	DaCena lida;
	obs_scene_t *c = cena ? obs_scene_from_source(cena) : nullptr;
	if (!c) {
		return lida;
	}

	/* a fonte "Vídeos" (lista) tem o seu próprio motor e o seu próprio quadro: não é tratada aqui */
	OBSDataAutoRelease marcas = obs_source_get_private_settings(cena);
	const char *tipoDaMesa = obs_data_get_string(marcas, "bw_fonte_tipo");
	if (tipoDaMesa && *tipoDaMesa && strcmp(tipoDaMesa, "ffmpeg_source") != 0 && strcmp(tipoDaMesa, "image_source") != 0) {
		return lida;
	}

	Pecas pecas;
	obs_scene_enum_items(c, ContarPecas, &pecas);
	if (pecas.total != 1 || !pecas.primeira) {
		return lida;
	}

	obs_source_t *entrada = obs_sceneitem_get_source(pecas.primeira);
	const char *tipo = entrada ? obs_source_get_unversioned_id(entrada) : nullptr;
	if (!tipo) {
		return lida;
	}

	OBSDataAutoRelease ajustes = obs_source_get_settings(entrada);
	if (strcmp(tipo, "ffmpeg_source") == 0 && obs_data_get_bool(ajustes, "is_local_file")) {
		lida.caminho = QString::fromUtf8(obs_data_get_string(ajustes, "local_file"));
		lida.tipo = TipoDoArquivo(lida.caminho) == Audio ? Audio : Video;
	} else if (strcmp(tipo, "image_source") == 0) {
		lida.caminho = QString::fromUtf8(obs_data_get_string(ajustes, "file"));
		lida.tipo = Imagem;
	} else {
		return lida;
	}
	if (lida.caminho.isEmpty()) {
		lida.tipo = Nenhum;
		return lida;
	}

	lida.entrada = entrada;
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *nomeDaEntrada = obs_data_get_string(guardado, "bw_fonte_entrada");
	lida.daMesa = nomeDaEntrada && *nomeDaEntrada && strcmp(nomeDaEntrada, obs_source_get_name(entrada)) == 0;
	return lida;
}

OBSSource Criar(const QString &caminho, QString *erro)
{
	const Tipo tipo = TipoDoArquivo(caminho);
	const QString nomeDoArquivo = QFileInfo(caminho).fileName();
	if (tipo == Nenhum) {
		if (erro) {
			*erro = T("%1: formato não aceito.").arg(nomeDoArquivo);
		}
		return nullptr;
	}

	const bool imagem = tipo == Imagem;
	const char *id = obs_get_latest_input_type_id(imagem ? "image_source" : "ffmpeg_source");
	if (!id) {
		if (erro) {
			*erro = T("Este tipo de fonte não existe nesta versão do programa.");
		}
		return nullptr;
	}

	const QString base = QFileInfo(caminho).completeBaseName();
	const QString nomeCena = NomeLivre(base);
	const QString nomeEntrada = NomeLivre(T("%1 (entrada)").arg(nomeCena));

	OBSDataAutoRelease ajustes = obs_data_create();
	if (imagem) {
		obs_data_set_string(ajustes, "file", QT_TO_UTF8(caminho));
	} else {
		/* toca do começo na hora em que entra no ar, e não fica repetindo */
		obs_data_set_string(ajustes, "local_file", QT_TO_UTF8(caminho));
		obs_data_set_bool(ajustes, "is_local_file", true);
		obs_data_set_bool(ajustes, "looping", false);
		obs_data_set_bool(ajustes, "restart_on_activate", true);
	}

	OBSSourceAutoRelease entrada = obs_source_create(id, QT_TO_UTF8(nomeEntrada), ajustes, nullptr);
	if (!entrada) {
		if (erro) {
			*erro = T("Não consegui abrir %1.").arg(nomeDoArquivo);
		}
		return nullptr;
	}

	OBSSceneAutoRelease cena = obs_scene_create(QT_TO_UTF8(nomeCena));
	if (!cena) {
		obs_source_remove(entrada);
		if (erro) {
			*erro = T("Não consegui criar a fonte na mesa.");
		}
		return nullptr;
	}

	obs_source_t *fonteDaCena = obs_scene_get_source(cena);
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonteDaCena);
	obs_data_set_string(guardado, "bw_fonte_tipo", imagem ? "image_source" : "ffmpeg_source");
	obs_data_set_string(guardado, "bw_fonte_chave", QT_TO_UTF8(caminho));
	obs_data_set_string(guardado, "bw_fonte_entrada", QT_TO_UTF8(nomeEntrada));
	obs_data_set_int(guardado, "bw_fonte_ordem", QDateTime::currentMSecsSinceEpoch());

	Encaixar(obs_scene_add(cena, entrada));

	blog(LOG_INFO, "[BW midia] fonte nova na mesa: '%s' (%s)", QT_TO_UTF8(nomeCena),
	     tipo == Video ? "video" : (tipo == Imagem ? "imagem" : "audio"));
	return OBSSource(fonteDaCena);
}

OBSSource Duplicar(obs_source_t *cena, QString *erro)
{
	obs_scene_t *original = cena ? obs_scene_from_source(cena) : nullptr;
	if (!original) {
		return nullptr;
	}

	const QString nomeCena = NomeLivre(QString::fromUtf8(obs_source_get_name(cena)));
	OBSDataAutoRelease guardadoOriginal = obs_source_get_private_settings(cena);
	OBSSourceAutoRelease entradaOriginal = obs_get_source_by_name(obs_data_get_string(guardadoOriginal, "bw_fonte_entrada"));

	Pecas pecas;
	obs_scene_enum_items(original, ContarPecas, &pecas);

	OBSSource nova;
	if (entradaOriginal && pecas.total == 1 && obs_sceneitem_get_source(pecas.primeira) == entradaOriginal.Get()) {
		/* fonte criada pela mesa: a cópia ganha uma entrada só dela (mesmo arquivo ou aparelho, mesmos ajustes) */
		const QString nomeEntrada = NomeLivre(T("%1 (entrada)").arg(nomeCena));
		OBSSourceAutoRelease entrada = obs_source_duplicate(entradaOriginal, QT_TO_UTF8(nomeEntrada), false);
		/* vídeo, áudio e imagem em arquivo: o programa não duplica esse tipo sozinho (devolve a mesma fonte).
		 * Aqui a cópia precisa ser independente (tocar, repetir e trocar de arquivo sem mexer na original),
		 * então nasce uma entrada nova com os mesmos ajustes, filtros, volume e rotas de som.
		 * Câmera e placa continuam divididas entre as duas (o aparelho só abre uma vez). */
		const char *tipoDaEntrada = obs_source_get_unversioned_id(entradaOriginal);
		const bool deArquivo = tipoDaEntrada && (strcmp(tipoDaEntrada, "ffmpeg_source") == 0 || strcmp(tipoDaEntrada, "image_source") == 0);
		if (entrada && entrada.Get() == entradaOriginal.Get() && deArquivo) {
			OBSDataAutoRelease ajustesOriginais = obs_source_get_settings(entradaOriginal);
			OBSDataAutoRelease ajustesDaCopia = obs_data_create();
			obs_data_apply(ajustesDaCopia, ajustesOriginais);
			entrada = obs_source_create(obs_source_get_id(entradaOriginal), QT_TO_UTF8(nomeEntrada), ajustesDaCopia, nullptr);
			if (entrada) {
				obs_source_copy_filters(entrada, entradaOriginal);
				obs_source_set_volume(entrada, obs_source_get_volume(entradaOriginal));
				obs_source_set_muted(entrada, obs_source_muted(entradaOriginal));
				obs_source_set_audio_mixers(entrada, obs_source_get_audio_mixers(entradaOriginal));
			}
		}
		const bool dividida = entrada && entrada.Get() == entradaOriginal.Get();
		OBSSceneAutoRelease copia = entrada ? obs_scene_create(QT_TO_UTF8(nomeCena)) : nullptr;
		if (!copia) {
			if (entrada && !dividida) {
				obs_source_remove(entrada);
			}
			if (erro) {
				*erro = T("Não consegui duplicar a fonte.");
			}
			return nullptr;
		}
		obs_sceneitem_t *peca = obs_scene_add(copia, entrada);
		if (peca) {
			struct obs_transform_info lugar = {};
			struct obs_sceneitem_crop corte = {};
			obs_sceneitem_get_info2(pecas.primeira, &lugar);
			obs_sceneitem_get_crop(pecas.primeira, &corte);
			obs_sceneitem_set_info2(peca, &lugar);
			obs_sceneitem_set_crop(peca, &corte);
		}
		nova = obs_scene_get_source(copia);
		OBSDataAutoRelease guardado = obs_source_get_private_settings(nova);
		obs_data_set_string(guardado, "bw_fonte_tipo", obs_data_get_string(guardadoOriginal, "bw_fonte_tipo"));
		obs_data_set_string(guardado, "bw_fonte_chave", obs_data_get_string(guardadoOriginal, "bw_fonte_chave"));
		obs_data_set_string(guardado, "bw_fonte_entrada", dividida ? obs_source_get_name(entradaOriginal) : QT_TO_UTF8(nomeEntrada));
	} else {
		/* cena montada à mão: a cópia aponta para as mesmas entradas */
		OBSSceneAutoRelease copia = obs_scene_duplicate(original, QT_TO_UTF8(nomeCena), OBS_SCENE_DUP_REFS);
		if (!copia) {
			if (erro) {
				*erro = T("Não consegui duplicar a fonte.");
			}
			return nullptr;
		}
		nova = obs_scene_get_source(copia);
	}

	OBSDataAutoRelease guardado = obs_source_get_private_settings(nova);
	obs_data_set_int(guardado, "bw_fonte_ordem", QDateTime::currentMSecsSinceEpoch());
	blog(LOG_INFO, "[BW midia] fonte duplicada: '%s' -> '%s'", obs_source_get_name(cena), QT_TO_UTF8(nomeCena));
	return nova;
}

OBSData Guardar(obs_source_t *cena)
{
	OBSDataAutoRelease tudo = obs_data_create();
	OBSDataAutoRelease dadosDaCena = obs_save_source(cena);
	obs_data_set_obj(tudo, "cena", dadosDaCena);

	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSSourceAutoRelease entrada = obs_get_source_by_name(obs_data_get_string(guardado, "bw_fonte_entrada"));
	if (entrada && !UsadaEmOutraCena(entrada, cena)) {
		OBSDataAutoRelease dadosDaEntrada = obs_save_source(entrada);
		obs_data_set_obj(tudo, "entrada", dadosDaEntrada);
	}
	return OBSData(tudo.Get());
}

void Remover(obs_source_t *cena)
{
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSSourceAutoRelease entrada = obs_get_source_by_name(obs_data_get_string(guardado, "bw_fonte_entrada"));
	const bool levarEntrada = entrada && !UsadaEmOutraCena(entrada, cena);

	blog(LOG_INFO, "[BW midia] fonte removida da mesa: '%s' (o arquivo no disco nao foi tocado)", obs_source_get_name(cena));
	obs_source_remove(cena);
	if (levarEntrada) {
		obs_source_remove(entrada);
	}
}

OBSSource Devolver(obs_data_t *guardado)
{
	OBSDataAutoRelease dadosDaEntrada = obs_data_get_obj(guardado, "entrada");
	OBSDataAutoRelease dadosDaCena = obs_data_get_obj(guardado, "cena");
	if (!dadosDaCena) {
		return nullptr;
	}

	/* outro com o mesmo nome entrou depois? então não dá para devolver sem atropelar */
	OBSSourceAutoRelease jaExiste = obs_get_source_by_name(obs_data_get_string(dadosDaCena, "name"));
	if (jaExiste) {
		return nullptr;
	}

	OBSSourceAutoRelease entrada;
	if (dadosDaEntrada) {
		OBSSourceAutoRelease mesmoNome = obs_get_source_by_name(obs_data_get_string(dadosDaEntrada, "name"));
		if (!mesmoNome) {
			entrada = obs_load_source(dadosDaEntrada);
		}
	}
	OBSSourceAutoRelease cena = obs_load_source(dadosDaCena);
	if (entrada) {
		obs_source_load2(entrada);
	}
	if (cena) {
		obs_source_load2(cena);
		blog(LOG_INFO, "[BW midia] remocao desfeita: '%s' voltou para a mesa", obs_source_get_name(cena));
	}
	return OBSSource(cena.Get());
}

bool TrocarArquivo(obs_source_t *cena, const QString &novo)
{
	DaCena lida = Ler(cena);
	const Tipo tipoNovo = TipoDoArquivo(novo);
	if (lida.tipo == Nenhum || !lida.entrada || tipoNovo == Nenhum) {
		return false;
	}
	/* vídeo e áudio usam a mesma entrada; imagem usa outra: não se troca um pelo outro */
	if ((lida.tipo == Imagem) != (tipoNovo == Imagem)) {
		return false;
	}

	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_string(ajustes, lida.tipo == Imagem ? "file" : "local_file", QT_TO_UTF8(novo));
	obs_source_update(lida.entrada, ajustes);

	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	if (lida.daMesa) {
		obs_data_set_string(guardado, "bw_fonte_chave", QT_TO_UTF8(novo));
	}
	blog(LOG_INFO, "[BW midia] arquivo trocado em '%s'", obs_source_get_name(cena));
	return true;
}

bool Repete(obs_source_t *cena)
{
	DaCena lida = Ler(cena);
	if (!lida.entrada || lida.tipo == Imagem) {
		return false;
	}
	OBSDataAutoRelease ajustes = obs_source_get_settings(lida.entrada);
	return obs_data_get_bool(ajustes, "looping");
}

void DefinirRepetir(obs_source_t *cena, bool repetir)
{
	DaCena lida = Ler(cena);
	if (!lida.entrada || lida.tipo == Imagem || lida.tipo == Nenhum) {
		return;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "looping", repetir);
	obs_source_update(lida.entrada, ajustes);
	blog(LOG_INFO, "[BW midia] repetir %s em '%s'", repetir ? "ligado" : "desligado", obs_source_get_name(cena));
}

} // namespace BWMidia

/* ------------------------------------------------------------------------- */

BWCapas::BWCapas(QObject *dono) : QObject(dono)
{
	linha = new QThreadPool(this);
	linha->setMaxThreadCount(1);
	linha->setThreadPriority(QThread::LowPriority);
}

BWCapas *BWCapas::Motor()
{
	static QPointer<BWCapas> motor;
	if (!motor) {
		motor = new BWCapas(static_cast<QObject *>(obs_frontend_get_main_window()));
	}
	return motor;
}

BWCapas::Capa BWCapas::Pedir(const QString &caminho, BWMidia::Tipo tipo)
{
	Guardada &g = guardadas[caminho];
	const qint64 agora = QDateTime::currentMSecsSinceEpoch();

	/* o arquivo continua lá? confere de 5 em 5 s, sempre fora da linha da tela (disco de rede pode demorar) */
	if (!g.trabalhando && (g.conferidaEm == 0 || agora - g.conferidaEm >= 5000)) {
		g.trabalhando = true;
		Trabalhar(caminho, tipo, g.capa.pronta ? g.tamanho : -1, g.capa.pronta ? g.mudadoEm : -1);
	}
	return g.capa;
}

void BWCapas::Trabalhar(const QString &caminho, BWMidia::Tipo tipo, qint64 tamanhoSabido, qint64 mudadoSabido)
{
	QPointer<BWCapas> eu(this);
	linha->start([eu, caminho, tipo, tamanhoSabido, mudadoSabido]() {
		Capa capa;
		QFileInfo info(caminho);
		capa.existe = info.exists() && info.isFile();
		const qint64 tamanho = capa.existe ? info.size() : -1;
		const qint64 mudadoEm = capa.existe ? info.lastModified().toMSecsSinceEpoch() : -1;
		const bool igual = capa.existe && tamanho == tamanhoSabido && mudadoEm == mudadoSabido;
		bool abriu = false;

		if (capa.existe && !igual) {
			const QByteArray chave =
				QCryptographicHash::hash((caminho + '|' + QString::number(tamanho) + '|' + QString::number(mudadoEm)).toUtf8(),
							 QCryptographicHash::Sha1)
					.toHex();
			const QString base = PastaDasCapas() + '/' + QString::fromLatin1(chave);
			QFile tempo(base + ".ms");
			if (tempo.open(QIODevice::ReadOnly)) {
				/* já tirada numa outra vez: vem do disco, o arquivo de mídia não é aberto */
				capa.duracaoMs = tempo.readAll().trimmed().toLongLong();
				capa.imagem.load(base + ".jpg");
			} else {
				abriu = true;
				if (tipo == BWMidia::Imagem) {
					QImageReader leitor(caminho);
					leitor.setAutoTransform(true);
					const QSize inteiro = leitor.size();
					if (inteiro.isValid() && inteiro.width() > 480) {
						leitor.setScaledSize(QSize(480, std::max(2, inteiro.height() * 480 / inteiro.width())));
					}
					capa.imagem = leitor.read();
				} else {
					QuadroDoVideo(caminho, capa.imagem, capa.duracaoMs);
				}
				if (!capa.imagem.isNull()) {
					capa.imagem.save(base + ".jpg", "JPG", 82);
				}
				QFile grava(base + ".ms");
				if (grava.open(QIODevice::WriteOnly)) {
					grava.write(QByteArray::number(capa.duracaoMs));
				}
			}
		}
		capa.pronta = true;
		/* pelo aplicativo, e não pelo objeto: ele pode sumir entre a conferência e a entrega */
		if (!QCoreApplication::instance()) {
			return;
		}

		QMetaObject::invokeMethod(
			qApp,
			[eu, caminho, capa, tamanho, mudadoEm, igual, abriu]() {
				if (!eu) {
					return;
				}
				Guardada &g = eu->guardadas[caminho];
				const bool mudou = !g.capa.pronta || g.capa.existe != capa.existe || !igual;
				if (igual || !capa.existe) {
					/* mesma capa de antes; só o "existe" pode ter mudado */
					g.capa.existe = capa.existe;
					g.capa.pronta = true;
				} else {
					g.capa = capa;
				}
				if (capa.existe) {
					g.tamanho = tamanho;
					g.mudadoEm = mudadoEm;
				}
				g.conferidaEm = QDateTime::currentMSecsSinceEpoch();
				g.trabalhando = false;
				if (abriu) {
					eu->abertos++;
					blog(LOG_INFO, "[BW midia] capa tirada (arquivo aberto %d vez(es) nesta sessao, somando todos)", eu->abertos);
				}
				if (mudou) {
					emit eu->Pronta(caminho);
				}
			},
			Qt::QueuedConnection);
	});
}

/* ------------------------------------------------------------------------- */

BWCapa::BWCapa(QWidget *parent) : QWidget(parent)
{
	setAttribute(Qt::WA_OpaquePaintEvent, true);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	setMinimumSize(16, 9);
}

void BWCapa::Definir(BWMidia::Tipo novoTipo, const BWCapas::Capa &nova, const QString &nomeDoArquivo)
{
	const bool igual = tipo == novoTipo && arquivo == nomeDoArquivo && capa.pronta == nova.pronta && capa.existe == nova.existe &&
			   capa.duracaoMs == nova.duracaoMs && capa.imagem.cacheKey() == nova.imagem.cacheKey();
	if (igual) {
		return;
	}
	tipo = novoTipo;
	capa = nova;
	arquivo = nomeDoArquivo;

	QString dito = BWMidia::NomeDoTipo(tipo);
	if (!capa.pronta) {
		dito += T(", abrindo");
	} else if (!capa.existe) {
		dito += T(": arquivo não encontrado (%1)").arg(arquivo);
	} else if (capa.duracaoMs > 0 && tipo != BWMidia::Imagem) {
		dito += ' ' + BWMidia::Tempo(capa.duracaoMs);
	}
	setAccessibleName(T("Capa: %1").arg(dito));
	update();
}

void BWCapa::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.fillRect(rect(), QColor(0x06, 0x08, 0x0D));

	const QColor ambar(0xFF, 0xB5, 0x47);
	const QColor claro(0xF5, 0xF1, 0xEA);
	QFont letra("Inter");

	if (capa.pronta && !capa.existe) {
		letra.setPixelSize(std::max(11, std::min(16, height() / 8)));
		letra.setWeight(QFont::Bold);
		p.setFont(letra);
		p.setPen(ambar);
		p.drawText(rect().adjusted(8, 4, -8, -4), Qt::AlignCenter | Qt::TextWordWrap,
			   T("Arquivo não encontrado\n%1").arg(arquivo));
		return;
	}

	if (!capa.imagem.isNull()) {
		const QSize cabe = capa.imagem.size().scaled(size(), Qt::KeepAspectRatio);
		const QRect onde((width() - cabe.width()) / 2, (height() - cabe.height()) / 2, cabe.width(), cabe.height());
		p.drawImage(onde, capa.imagem);
	} else {
		/* sem imagem (áudio, ou capa ainda abrindo): só o desenho do tipo, grande, no meio */
		const int lado = std::max(18, std::min(width(), height()) / 3);
		const QRectF meio((width() - lado) / 2.0, (height() - lado) / 2.0, lado, lado);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x2A, 0x2F, 0x3A));
		if (tipo == BWMidia::Audio) {
			const double barra = lado / 7.0;
			const double alturas[] = {0.45, 0.85, 0.60, 1.0};
			for (int i = 0; i < 4; i++) {
				const double h = lado * alturas[i];
				p.drawRoundedRect(QRectF(meio.left() + i * 2 * barra, meio.center().y() - h / 2, barra, h), 2, 2);
			}
		} else {
			QPainterPath seta;
			seta.moveTo(meio.left() + lado * 0.2, meio.top());
			seta.lineTo(meio.right(), meio.center().y());
			seta.lineTo(meio.left() + lado * 0.2, meio.bottom());
			seta.closeSubpath();
			p.drawPath(seta);
		}
	}

	/* etiqueta: desenho do tipo + duração (ou "abrindo") */
	QString texto = BWMidia::NomeDoTipo(tipo);
	if (!capa.pronta) {
		texto = T("abrindo…");
	} else if (capa.duracaoMs > 0 && tipo != BWMidia::Imagem) {
		texto = BWMidia::Tempo(capa.duracaoMs);
	}
	letra.setPixelSize(12);
	letra.setWeight(QFont::Bold);
	letra.setFeature("tnum", 1);
	p.setFont(letra);
	const int larguraTexto = p.fontMetrics().horizontalAdvance(texto);
	const QRectF etiqueta(6, height() - 26, larguraTexto + 34, 20);
	if (height() >= 40 && width() >= etiqueta.width() + 12) {
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(6, 8, 13, 215));
		p.drawRoundedRect(etiqueta, 4, 4);
		p.setBrush(ambar);
		const QRectF d(etiqueta.left() + 7, etiqueta.top() + 5, 11, 10);
		if (tipo == BWMidia::Audio) {
			p.drawRect(QRectF(d.left(), d.top() + 4, 2.5, 6));
			p.drawRect(QRectF(d.left() + 4, d.top(), 2.5, 10));
			p.drawRect(QRectF(d.left() + 8, d.top() + 2, 2.5, 8));
		} else if (tipo == BWMidia::Imagem) {
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(ambar, 1.5));
			p.drawRect(d);
			p.drawLine(QPointF(d.left() + 1, d.bottom() - 1), QPointF(d.center().x(), d.top() + 4));
			p.drawLine(QPointF(d.center().x(), d.top() + 4), QPointF(d.right() - 1, d.bottom() - 1));
		} else {
			QPainterPath seta;
			seta.moveTo(d.left() + 1, d.top());
			seta.lineTo(d.right(), d.center().y());
			seta.lineTo(d.left() + 1, d.bottom());
			seta.closeSubpath();
			p.drawPath(seta);
		}
		p.setPen(claro);
		p.drawText(etiqueta.adjusted(24, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, texto);
	}
}

bool BWMidia::TocarDoComeco(obs_source_t *cena)
{
	if (!cena) {
		return false;
	}
	const DaCena midia = Ler(cena);
	if (!midia.entrada || midia.tipo == Nenhum || midia.tipo == Imagem) {
		return false;
	}
	if (!obs_source_active(midia.entrada)) {
		return false; /* fora do ar: recomeça sozinha ao entrar */
	}
	obs_source_media_restart(midia.entrada);
	blog(LOG_INFO, "[BW midia] '%s' ja estava no ar: recomeca do inicio com o corte", obs_source_get_name(cena));
	return true;
}
