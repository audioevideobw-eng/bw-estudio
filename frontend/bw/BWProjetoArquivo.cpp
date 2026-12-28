/******************************************************************************
    BW Estúdio ao vivo: Projeto do evento, o arquivo (ver BWProjetoArquivo.hpp).

    O arquivo: 8 letras "BWPROJ01", 8 bytes com o tamanho do texto, o texto
    (JSON) e as mídias, uma atrás da outra, na ordem da lista que está no texto.
    Cada mídia leva o tamanho e a conta SHA-256 do conteúdo.
******************************************************************************/
#include "BWProjetoArquivo.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QtEndian>

#include <algorithm>

namespace {

const char kMarca[] = "BWPROJ01";
const qint64 kMaiorTexto = 64LL * 1024 * 1024;
const qint64 kPedaco = 4LL * 1024 * 1024;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

/* ---- o que pode passar ---- */

struct Regra {
	const char *id;               /* tipo de fonte, sem versão */
	BWPapel::Tipo tipo;           /* só para aparelho */
	bool aparelho;                /* pede um aparelho em cada computador */
	const char *campoDoAparelho;  /* ajuste que recebe o aparelho */
	QStringList ajustes;          /* ajustes que passam */
	QStringList arquivos;         /* ajustes que são arquivo e viram mídia */
};

const std::vector<Regra> &Regras()
{
	static const std::vector<Regra> regras = {
		{"scene", BWPapel::Camera, false, "", {"items", "id_counter", "custom_size", "cx", "cy"}, {}},
		{"group", BWPapel::Camera, false, "", {"items", "id_counter", "custom_size", "cx", "cy"}, {}},
		{"color_source", BWPapel::Camera, false, "", {"color", "width", "height"}, {}},
		{"image_source", BWPapel::Camera, false, "", {"unload", "linear_alpha"}, {"file"}},
		{"slideshow",
		 BWPapel::Camera,
		 false,
		 "",
		 {"slide_time", "transition", "transition_speed", "loop", "hide", "randomize", "playback_behavior", "use_custom_size"},
		 {}},
		{"ffmpeg_source",
		 BWPapel::Camera,
		 false,
		 "",
		 {"looping", "restart_on_activate", "clear_on_media_end", "hw_decode", "close_when_inactive", "speed_percent", "color_range",
		  "linear_alpha", "is_local_file", "seekable", "buffering_mb", "reconnect_delay_sec"},
		 {"local_file"}},
		{"text_gdiplus",
		 BWPapel::Camera,
		 false,
		 "",
		 {"text", "font", "color", "opacity", "align", "valign", "outline", "outline_size", "outline_color", "outline_opacity",
		  "bk_color", "bk_opacity", "gradient", "gradient_color", "gradient_opacity", "gradient_dir", "extents", "extents_cx",
		  "extents_cy", "extents_wrap", "transform", "antialiasing", "vertical"},
		 {}},
		{"dshow_input",
		 BWPapel::Camera,
		 true,
		 "video_device_id",
		 {"res_type", "resolution", "frame_interval", "video_format", "color_space", "color_range", "buffering", "flip_vertically",
		  "audio_output_mode", "autorotation", "deactivate_when_not_showing", "hw_decode"},
		 {}},
		{"monitor_capture", BWPapel::Tela, true, "monitor_id", {"method", "capture_cursor", "force_sdr", "compatibility"}, {}},
		{"window_capture",
		 BWPapel::Janela,
		 true,
		 "window",
		 {"method", "cursor", "capture_audio", "client_area", "priority", "force_sdr", "compatibility"},
		 {}},
		{"wasapi_input_capture", BWPapel::Microfone, true, "device_id", {"use_device_timing"}, {}},
		{"wasapi_output_capture", BWPapel::SomDoPC, true, "device_id", {"use_device_timing"}, {}},
		{"wasapi_process_output_capture", BWPapel::Janela, true, "window", {"priority"}, {}},
	};
	return regras;
}

const Regra *RegraDe(const QString &id)
{
	for (const Regra &regra : Regras()) {
		const QString base = QLatin1String(regra.id);
		if (id == base || (id.startsWith(base + "_v") && QRegularExpression("^_v\\d+$").match(id.mid(base.size())).hasMatch())) {
			return &regra;
		}
	}
	return nullptr;
}

/* filtros: só os que mexem em cor, som e recorte, e só número, sim/não e escolha de lista */
const QSet<QString> kFiltros = {"chroma_key_filter",    "color_key_filter", "luma_key_filter",       "color_filter",
				"crop_filter",          "scale_filter",     "scroll_filter",         "sharpness_filter",
				"sharpness_filter_v2",  "gain_filter",      "noise_gate_filter",     "noise_suppress_filter",
				"noise_suppress_filter_v2", "expander_filter", "upward_compressor_filter", "compressor_filter",
				"limiter_filter",       "basic_eq_filter",  "invert_polarity_filter", "async_delay_filter",
				"gpu_delay",            "hdr_tonemap_filter", "chroma_key_filter_v2", "color_key_filter_v2",
				"luma_key_filter_v2",   "color_filter_v2",  "bw_chroma"};

/* o que é igual em todo tipo de fonte */
const QStringList kComuns = {"name",         "uuid",          "id",
			     "versioned_id", "mixers",        "sync",
			     "flags",        "volume",        "balance",
			     "enabled",      "muted",         "push-to-mute",
			     "push-to-mute-delay", "push-to-talk", "push-to-talk-delay",
			     "deinterlace_mode",   "deinterlace_field_order", "monitoring_type",
			     "prev_ver",     "canvas_uuid"};

const QStringList kSoDoSom = {"mixers", "sync", "volume", "balance", "muted", "monitoring_type"};

const QStringList kDoTopo = {"name",          "scene_order",         "current_scene",  "current_program_scene",
			     "current_transition", "transition_duration", "preview_locked", "scaling_enabled",
			     "scaling_level", "scaling_off_x",       "scaling_off_y",  "resolution",
			     "migration_resolution", "version"};

const QStringList kSonsGerais = {"DesktopAudioDevice1", "DesktopAudioDevice2", "AuxAudioDevice1",
				 "AuxAudioDevice2",     "AuxAudioDevice3",     "AuxAudioDevice4"};

/* texto que não pode ir: tira o valor inteiro, não só um pedaço */
QJsonValue SemCaminho(const QJsonValue &valor)
{
	if (valor.isString()) {
		return BWProjetoArquivo::PareceCaminho(valor.toString()) ? QJsonValue(QString()) : valor;
	}
	if (valor.isArray()) {
		QJsonArray lista;
		for (const QJsonValue &v : valor.toArray()) {
			lista.append(SemCaminho(v));
		}
		return lista;
	}
	if (valor.isObject()) {
		QJsonObject limpo;
		const QJsonObject o = valor.toObject();
		for (auto it = o.begin(); it != o.end(); ++it) {
			limpo[it.key()] = SemCaminho(it.value());
		}
		return limpo;
	}
	return valor;
}

class Limpeza {
public:
	Limpeza(const BWEscolhasDoProjeto &escolhas_, BWConteudoDoProjeto &saida_) : escolhas(escolhas_), saida(saida_) {}

	QString Midia(const QString &caminho)
	{
		if (caminho.isEmpty()) {
			return QString();
		}
		const QString inteiro = QDir::cleanPath(QString(caminho).replace('\\', '/'));
		for (size_t i = 0; i < saida.midias.size(); i++) {
			if (saida.midias[i].caminho.compare(inteiro, Qt::CaseInsensitive) == 0) {
				return QString("midia:%1").arg(i);
			}
		}
		const QFileInfo arq(inteiro);
		BWMidiaDoProjeto m;
		m.caminho = inteiro;
		m.nome = arq.fileName();
		m.existe = arq.isFile();
		m.tamanho = m.existe ? arq.size() : 0;
		if (!m.existe) {
			saida.avisos << T("Não achei neste computador: %1.").arg(m.nome);
		}
		saida.midias.push_back(m);
		return QString("midia:%1").arg(saida.midias.size() - 1);
	}

	/* o que os módulos nossos guardam na fonte: bw_* */
	QJsonObject Particular(const QJsonObject &dados, bool eAparelho)
	{
		QJsonObject limpo;
		for (auto it = dados.begin(); it != dados.end(); ++it) {
			const QString chave = it.key();
			if (!chave.startsWith("bw_")) {
				continue;
			}
			if (chave == "bw_fonte_chave") {
				const QString tipo = dados["bw_fonte_tipo"].toString();
				if (tipo == "image_source" || tipo == "ffmpeg_source") {
					limpo[chave] = Midia(it.value().toString());
				} else if (tipo == "videos") {
					limpo[chave] = it.value();
				}
				continue; /* de aparelho: fica de fora, é refeita ao abrir */
			}
			if (chave == "bw_videos") {
				QJsonArray lista;
				for (const QJsonValue &v : it.value().toArray()) {
					QJsonObject item = SemArquivo(v.toObject());
					item["arquivo"] = Midia(v.toObject()["arquivo"].toString());
					lista.append(item);
				}
				limpo[chave] = lista;
				continue;
			}
			if (chave == "bw_cena") {
				QJsonObject cena = QJsonDocument::fromJson(it.value().toString().toUtf8()).object();
				QJsonArray camadas;
				for (const QJsonValue &v : cena["camadas"].toArray()) {
					QJsonObject c = SemArquivo(v.toObject());
					c["arquivo"] = Midia(v.toObject()["arquivo"].toString());
					camadas.append(c);
				}
				cena["camadas"] = camadas;
				limpo[chave] = QString::fromUtf8(QJsonDocument(cena).toJson(QJsonDocument::Compact));
				continue;
			}
			limpo[chave] = SemCaminho(it.value());
		}
		Q_UNUSED(eAparelho);
		return limpo;
	}

	QJsonArray Filtros(const QJsonArray &filtros, const QString &dono)
	{
		QJsonArray limpos;
		for (const QJsonValue &v : filtros) {
			const QJsonObject f = v.toObject();
			if (!kFiltros.contains(f["id"].toString())) {
				saida.avisos << T("O filtro %1 de %2 não vai: refaça no outro computador.").arg(f["name"].toString(), dono);
				continue;
			}
			QJsonObject limpo;
			for (const QString &chave : kComuns) {
				if (f.contains(chave)) {
					limpo[chave] = f[chave];
				}
			}
			QJsonObject ajustes;
			const QJsonObject de = f["settings"].toObject();
			for (auto it = de.begin(); it != de.end(); ++it) {
				if (it.value().isDouble() || it.value().isBool()) {
					ajustes[it.key()] = it.value();
				} else if (it.value().isString() && it.value().toString().size() <= 24 &&
					   QRegularExpression("^[a-z0-9_]+$").match(it.value().toString()).hasMatch()) {
					ajustes[it.key()] = it.value(); /* nome de opção, como "green" ou "rnnoise" */
				}
			}
			limpo["settings"] = ajustes;
			limpo["private_settings"] = Particular(f["private_settings"].toObject(), false);
			limpos.append(limpo);
		}
		return limpos;
	}

	/* devolve vazio se a fonte não pode ir */
	QJsonObject Fonte(const QJsonObject &fonte, const QString &papelForcado = QString())
	{
		const QString id = fonte["id"].toString();
		const QString nome = fonte["name"].toString();
		const Regra *regra = RegraDe(id);
		if (!regra) {
			saida.avisos << T("%1 não vai: é um tipo de input que o projeto não sabe levar.").arg(nome);
			return QJsonObject();
		}
		QJsonObject limpo;
		for (const QString &chave : kComuns) {
			if (fonte.contains(chave) && (escolhas.som || !kSoDoSom.contains(chave))) {
				limpo[chave] = fonte[chave];
			}
		}
		const QJsonObject de = fonte["settings"].toObject();
		QJsonObject ajustes;
		for (const QString &chave : regra->ajustes) {
			if (de.contains(chave)) {
				ajustes[chave] = chave == "text" ? de[chave] : SemCaminho(de[chave]);
			}
		}
		for (const QString &chave : regra->arquivos) {
			if (de.contains(chave)) {
				ajustes[chave] = Midia(de[chave].toString());
			}
		}
		if (id.startsWith("ffmpeg_source") && de.contains("is_local_file") && !de["is_local_file"].toBool()) {
			ajustes.remove("local_file");
			saida.avisos << T("%1 vem da rede: o endereço não vai no arquivo, digite no outro computador.").arg(nome);
		}
		limpo["settings"] = ajustes;
		limpo["filters"] = Filtros(fonte["filters"].toArray(), nome);
		limpo["private_settings"] = Particular(fonte["private_settings"].toObject(), regra->aparelho);
		if (escolhas.saidas && fonte["hotkeys"].isObject()) {
			limpo["hotkeys"] = SemCaminho(fonte["hotkeys"]);
		}
		if (regra->aparelho) {
			BWPapel papel;
			papel.fonte = nome;
			papel.nome = papelForcado.isEmpty() ? nomeDoPapel.value(nome, nome) : papelForcado;
			papel.tipo = regra->tipo;
			saida.papeis.push_back(papel);
		}
		return limpo;
	}

	/* o papel de uma entrada é o da cena que a mostra: "Câmera principal (entrada)" faz o papel "Câmera principal" */
	void AcharPapeis(const QJsonArray &fontes)
	{
		for (const QJsonValue &v : fontes) {
			const QJsonObject f = v.toObject();
			if (f["id"].toString() != "scene" || f["private_settings"].toObject().contains("bw_cena")) {
				continue;
			}
			const QString marcado = f["private_settings"].toObject()["bw_papel"].toString();
			for (const QJsonValue &i : f["settings"].toObject()["items"].toArray()) {
				const QString dela = i.toObject()["name"].toString();
				if (!nomeDoPapel.contains(dela) || !marcado.isEmpty()) {
					nomeDoPapel[dela] = marcado.isEmpty() ? f["name"].toString() : marcado;
				}
			}
		}
	}

	QJsonObject SemArquivo(QJsonObject o)
	{
		o.remove("arquivo");
		return SemCaminho(o).toObject();
	}

	QMap<QString, QString> nomeDoPapel;
	const BWEscolhasDoProjeto &escolhas;
	BWConteudoDoProjeto &saida;
};

/* depois de tirar uma fonte, tira também as peças que apontavam para ela */
void SemPecasSoltas(QJsonArray &fontes, const QSet<QString> &nomes)
{
	for (int i = 0; i < fontes.size(); i++) {
		QJsonObject f = fontes[i].toObject();
		QJsonObject ajustes = f["settings"].toObject();
		if (!ajustes.contains("items")) {
			continue;
		}
		QJsonArray pecas;
		for (const QJsonValue &v : ajustes["items"].toArray()) {
			if (nomes.contains(v.toObject()["name"].toString())) {
				pecas.append(v);
			}
		}
		ajustes["items"] = pecas;
		f["settings"] = ajustes;
		fontes[i] = f;
	}
}

QByteArray Cabecalho(const BWConteudoDoProjeto &c, bool comMidias, const std::vector<QByteArray> &contas)
{
	QJsonObject o;
	o["bwProjeto"] = 1;
	o["nome"] = c.nome;
	o["colecao"] = c.colecao;
	if (!c.gravacao.isEmpty()) {
		o["gravacao"] = c.gravacao;
	}
	QJsonArray papeis;
	for (const BWPapel &p : c.papeis) {
		papeis.append(QJsonObject{{"nome", p.nome}, {"fonte", p.fonte}, {"tipo", int(p.tipo)}});
	}
	o["papeis"] = papeis;
	QJsonArray midias;
	for (size_t i = 0; i < c.midias.size(); i++) {
		const BWMidiaDoProjeto &m = c.midias[i];
		const bool vai = comMidias && m.existe;
		midias.append(QJsonObject{{"nome", m.nome},
					  {"tamanho", double(vai ? m.tamanho : 0)},
					  {"vai", vai},
					  {"sha256", i < contas.size() ? QString::fromLatin1(contas[i].toHex()) : QString()}});
	}
	o["midias"] = midias;
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QString NomeSeguro(const QString &nome)
{
	QString limpo = QFileInfo(QString(nome).replace('\\', '/')).fileName();
	limpo.replace(QRegularExpression("[<>:\"/\\\\|?*\\x00-\\x1f]"), "_");
	while (limpo.startsWith('.') || limpo.startsWith(' ')) {
		limpo.remove(0, 1);
	}
	while (limpo.endsWith('.') || limpo.endsWith(' ')) {
		limpo.chop(1);
	}
	return limpo.isEmpty() ? QString("arquivo") : limpo.right(120);
}

/* só vídeo, som e imagem saem de dentro do projeto: programa e atalho, nunca */
bool TipoAceito(const QString &nome)
{
	static const QSet<QString> aceitos = {"png", "jpg", "jpeg", "bmp", "gif", "webp", "tga", "mp4", "mov", "mkv", "avi", "webm", "m4v",
					      "ts",  "mpg", "wmv",  "mxf", "mp3", "wav",  "m4a", "aac", "ogg", "flac"};
	return aceitos.contains(QFileInfo(nome).suffix().toLower());
}

} // namespace

bool BWProjetoArquivo::PareceCaminho(const QString &texto)
{
	static const QRegularExpression jeitos("^[A-Za-z]:[\\\\/]|^\\\\\\\\|^//|^/[A-Za-z]|^file:|://|\\\\\\\\\\?\\\\|%[A-Z]+%",
					       QRegularExpression::CaseInsensitiveOption);
	return jeitos.match(texto).hasMatch();
}

BWConteudoDoProjeto BWProjetoArquivo::Limpar(const QJsonObject &colecao, const BWEscolhasDoProjeto &escolhas)
{
	BWConteudoDoProjeto saida;
	Limpeza limpeza(escolhas, saida);
	saida.nome = colecao["name"].toString();

	QJsonObject limpa;
	for (const QString &chave : kDoTopo) {
		if (colecao.contains(chave)) {
			limpa[chave] = SemCaminho(colecao[chave]);
		}
	}

	const QJsonArray fontes = colecao["sources"].toArray();
	limpeza.AcharPapeis(fontes);
	QJsonArray ficam;
	QSet<QString> nomes;
	for (const QJsonValue &v : fontes) {
		const QJsonObject f = limpeza.Fonte(v.toObject());
		if (!f.isEmpty()) {
			ficam.append(f);
			nomes.insert(f["name"].toString());
			saida.cenas += f["id"].toString() == "scene" ? 1 : 0;
		}
	}
	QJsonArray grupos;
	for (const QJsonValue &v : colecao["groups"].toArray()) {
		const QJsonObject f = limpeza.Fonte(v.toObject());
		if (!f.isEmpty()) {
			grupos.append(f);
			nomes.insert(f["name"].toString());
		}
	}
	SemPecasSoltas(ficam, nomes);
	SemPecasSoltas(grupos, nomes);
	limpa["sources"] = ficam;
	limpa["groups"] = grupos;

	/* passagens: só as que são ajuste, sem arquivo de vinheta */
	QJsonArray passagens;
	for (const QJsonValue &v : colecao["transitions"].toArray()) {
		const QJsonObject t = v.toObject();
		QJsonObject ajustes;
		const QJsonObject de = t["settings"].toObject();
		for (auto it = de.begin(); it != de.end(); ++it) {
			if (it.value().isDouble() || it.value().isBool()) {
				ajustes[it.key()] = it.value();
			}
		}
		if (t["id"].toString().startsWith("obs_stinger")) {
			saida.avisos << T("A passagem %1 usa um arquivo e não vai.").arg(t["name"].toString());
			continue;
		}
		passagens.append(QJsonObject{{"name", t["name"]}, {"id", t["id"]}, {"settings", ajustes}});
	}
	limpa["transitions"] = passagens;
	QJsonArray rapidas;
	for (const QJsonValue &v : colecao["quick_transitions"].toArray()) {
		const QJsonObject q = v.toObject();
		QJsonObject r{{"name", q["name"]}, {"duration", q["duration"]}, {"id", q["id"]}, {"fade_to_black", q["fade_to_black"]}};
		r["hotkeys"] = escolhas.saidas ? SemCaminho(q["hotkeys"]) : QJsonValue(QJsonArray());
		rapidas.append(r);
	}
	limpa["quick_transitions"] = rapidas;

	/* sons gerais: o papel vai, o aparelho não */
	if (escolhas.som) {
		static const char *const papeis[] = {"Som do computador", "Som do computador 2", "Som principal",
						     "Microfone 2",       "Microfone 3",         "Microfone 4"};
		for (int i = 0; i < kSonsGerais.size(); i++) {
			if (colecao[kSonsGerais[i]].isObject()) {
				const QJsonObject f = limpeza.Fonte(colecao[kSonsGerais[i]].toObject(), T(papeis[i]));
				if (!f.isEmpty()) {
					limpa[kSonsGerais[i]] = f;
				}
			}
		}
	}

	/* o que os nossos módulos guardam com o evento. De módulo de fora, nada. */
	const QJsonObject modulos = colecao["modules"].toObject();
	QJsonObject nossos;
	for (auto it = modulos.begin(); it != modulos.end(); ++it) {
		if (!it.key().startsWith("bw_")) {
			continue;
		}
		if (it.key() == "bw_camadas") {
			if (!escolhas.gc) {
				continue;
			}
			QJsonObject gc = it.value().toObject();
			saida.pessoas = gc["pessoas"].toArray().size();
			const QString logo = limpeza.Midia(gc["logo"].toString());
			saida.artes += logo.isEmpty() ? 0 : 1;
			gc = limpeza.SemArquivo(gc);
			gc["logo"] = logo;
			nossos[it.key()] = gc;
		} else if (it.key() == "bw_vinheta") {
			const QJsonObject v = it.value().toObject();
			QJsonObject limpo = limpeza.SemArquivo(v);
			limpo["arquivo"] = limpeza.Midia(v["arquivo"].toString());
			nossos[it.key()] = limpo;
		} else if (it.key() == "bw_musicas") {
			QJsonObject musicas = it.value().toObject();
			QJsonArray todas;
			for (const QJsonValue &uma : musicas["lista"].toArray()) {
				const QString arquivo = limpeza.Midia(uma.toObject()["arquivo"].toString());
				if (!arquivo.isEmpty()) {
					todas.append(QJsonObject{{"arquivo", arquivo}});
				}
			}
			musicas = limpeza.SemArquivo(musicas);
			musicas["lista"] = todas;
			nossos[it.key()] = musicas;
		} else if (it.key() == "bw_atalhos") {
			if (escolhas.saidas) {
				nossos[it.key()] = SemCaminho(it.value());
			}
		} else {
			nossos[it.key()] = SemCaminho(it.value());
		}
	}
	limpa["modules"] = nossos;
	saida.colecao = limpa;
	return saida;
}

QJsonObject BWProjetoArquivo::LimparGravacao(const QMap<QString, QString> &ini)
{
	static const QStringList passam = {"Video/BaseCX",       "Video/BaseCY",         "Video/OutputCX",        "Video/OutputCY",
					   "Video/FPSType",      "Video/FPSCommon",      "Video/FPSInt",          "Video/FPSNum",
					   "Video/FPSDen",       "Video/ScaleType",      "Audio/SampleRate",      "Audio/ChannelSetup",
					   "Output/Mode",        "SimpleOutput/RecQuality", "SimpleOutput/RecFormat2", "SimpleOutput/RecEncoder",
					   "SimpleOutput/RecTracks", "AdvOut/RecFormat2", "AdvOut/RecTracks",    "AdvOut/RecEncoder",
					   "AdvOut/RecAudioEncoder", "AdvOut/Track1Bitrate", "AdvOut/RecSplitFile"};
	static const QRegularExpression simples("^[A-Za-z0-9_.\\- ]{0,40}$");
	QJsonObject limpo;
	for (const QString &chave : passam) {
		if (ini.contains(chave) && simples.match(ini[chave]).hasMatch()) {
			limpo[chave] = ini[chave];
		}
	}
	return limpo;
}

qint64 BWProjetoArquivo::Tamanho(const BWConteudoDoProjeto &conteudo, bool comMidias)
{
	qint64 total = 16 + Cabecalho(conteudo, comMidias, {}).size();
	for (const BWMidiaDoProjeto &m : conteudo.midias) {
		total += comMidias && m.existe ? m.tamanho : 0;
	}
	return total;
}

bool BWProjetoArquivo::Gravar(const QString &arquivo, const BWConteudoDoProjeto &conteudo, bool comMidias, QString &erro,
			      const std::function<void(double)> &andou, const std::atomic<bool> &parar)
{
	double total = 1, feito = 0;
	for (const BWMidiaDoProjeto &m : conteudo.midias) {
		total += comMidias && m.existe ? 2.0 * double(m.tamanho) : 0;
	}
	/* uma volta para fazer a conta, outra para copiar: assim o texto do começo já sai com as contas certas */
	std::vector<QByteArray> contas(conteudo.midias.size());
	for (size_t i = 0; i < conteudo.midias.size(); i++) {
		const BWMidiaDoProjeto &m = conteudo.midias[i];
		if (!comMidias || !m.existe) {
			continue;
		}
		QFile arq(m.caminho);
		if (!arq.open(QIODevice::ReadOnly) || arq.size() != m.tamanho) {
			erro = T("Não consegui ler %1.").arg(m.nome);
			return false;
		}
		QCryptographicHash conta(QCryptographicHash::Sha256);
		while (!arq.atEnd()) {
			const QByteArray pedaco = arq.read(kPedaco);
			if (parar) {
				erro = T("Exportação cancelada. Nenhum arquivo ficou pela metade.");
				return false;
			}
			if (pedaco.isEmpty()) {
				erro = T("Não consegui ler %1 até o fim.").arg(m.nome);
				return false;
			}
			conta.addData(pedaco);
			feito += double(pedaco.size());
			andou(feito / total);
		}
		contas[i] = conta.result();
	}

	const QByteArray texto = Cabecalho(conteudo, comMidias, contas);
	QSaveFile saida(arquivo); /* só troca o arquivo de antes quando este estiver inteiro */
	uchar tamanho[8];
	qToLittleEndian<quint64>(quint64(texto.size()), tamanho);
	if (!saida.open(QIODevice::WriteOnly) || saida.write(kMarca, 8) != 8 ||
	    saida.write(reinterpret_cast<const char *>(tamanho), 8) != 8 || saida.write(texto) != texto.size()) {
		erro = T("Não consegui gravar nessa pasta.");
		return false;
	}
	for (size_t i = 0; i < conteudo.midias.size(); i++) {
		const BWMidiaDoProjeto &m = conteudo.midias[i];
		if (!comMidias || !m.existe) {
			continue;
		}
		QFile arq(m.caminho);
		qint64 copiado = 0;
		if (!arq.open(QIODevice::ReadOnly)) {
			erro = T("Não consegui ler %1.").arg(m.nome);
			return false;
		}
		while (copiado < m.tamanho) {
			const QByteArray pedaco = arq.read(std::min(kPedaco, m.tamanho - copiado));
			if (parar) {
				erro = T("Exportação cancelada. Nenhum arquivo ficou pela metade.");
				return false;
			}
			if (pedaco.isEmpty()) {
				erro = T("%1 mudou enquanto era copiado. Tente de novo.").arg(m.nome);
				return false;
			}
			if (saida.write(pedaco) != pedaco.size()) {
				erro = T("O disco encheu. Escolha outra pasta ou desmarque os vídeos.");
				return false;
			}
			copiado += pedaco.size();
			feito += double(pedaco.size());
			andou(std::min(1.0, feito / total));
		}
	}
	if (!saida.commit()) {
		erro = T("Não consegui terminar de gravar. Veja se o disco tem espaço.");
		return false;
	}
	andou(1.0);
	return true;
}

static bool Comeco(QFile &arq, QJsonObject &texto, QString &erro)
{
	const QString naoE = T("Este arquivo não é um projeto do BW Estúdio, ou veio pela metade.");
	if (!arq.open(QIODevice::ReadOnly)) {
		erro = T("Não consegui abrir o arquivo.");
		return false;
	}
	const QByteArray inicio = arq.read(16);
	if (inicio.size() != 16 || !inicio.startsWith(kMarca)) {
		erro = naoE;
		return false;
	}
	const quint64 tamanho = qFromLittleEndian<quint64>(reinterpret_cast<const uchar *>(inicio.constData()) + 8);
	if (tamanho < 2 || tamanho > quint64(kMaiorTexto) || qint64(tamanho) > arq.size() - 16) {
		erro = naoE;
		return false;
	}
	const QByteArray corpo = arq.read(qint64(tamanho));
	texto = QJsonDocument::fromJson(corpo).object();
	if (corpo.size() != qint64(tamanho) || texto["bwProjeto"].toInt() != 1 || !texto["colecao"].isObject()) {
		erro = naoE;
		return false;
	}
	/* a soma das mídias tem de bater com o que o arquivo tem: pela metade, avisa já, e não no meio do evento */
	qint64 soma = 0;
	const qint64 resto = arq.size() - 16 - qint64(tamanho);
	for (const QJsonValue &v : texto["midias"].toArray()) {
		const double t = v.toObject()["tamanho"].toDouble();
		if (t < 0 || t > double(resto) || v.toObject()["nome"].toString().size() > 400) {
			erro = naoE;
			return false;
		}
		soma += qint64(t);
	}
	if (soma != resto) {
		erro = T("O projeto está incompleto: a cópia parou no meio. Copie de novo.");
		return false;
	}
	return true;
}

bool BWProjetoArquivo::LerCabecalho(const QString &arquivo, BWConteudoDoProjeto &saida, QString &erro)
{
	QFile arq(arquivo);
	QJsonObject texto;
	if (!Comeco(arq, texto, erro)) {
		return false;
	}
	/* o arquivo pode ter vindo de outra pessoa: a coleção passa pela mesma limpeza de quem exporta */
	BWEscolhasDoProjeto tudo;
	const QJsonArray midias = texto["midias"].toArray();
	QJsonObject colecao = texto["colecao"].toObject();
	BWConteudoDoProjeto limpo = Limpar(colecao, tudo);
	saida = BWConteudoDoProjeto();
	saida.nome = texto["nome"].toString().simplified().left(80);
	saida.cenas = limpo.cenas;
	saida.pessoas = limpo.pessoas;
	saida.artes = limpo.artes;
	saida.papeis = limpo.papeis;
	saida.gravacao = LimparGravacao([&]() {
		QMap<QString, QString> m;
		const QJsonObject g = texto["gravacao"].toObject();
		for (auto it = g.begin(); it != g.end(); ++it) {
			m[it.key()] = it.value().toString();
		}
		return m;
	}());
	/* a limpeza numerou as mídias de novo; volta para os números do arquivo */
	QByteArray corpo = QJsonDocument(limpo.colecao).toJson(QJsonDocument::Compact);
	static const QRegularExpression marca("midia:(\\d+)");
	QString s = QString::fromUtf8(corpo), novo;
	qsizetype aqui = 0;
	auto it = marca.globalMatch(s);
	while (it.hasNext()) {
		const auto m = it.next();
		const size_t n = size_t(m.captured(1).toULongLong());
		novo += QStringView(s).mid(aqui, m.capturedStart() - aqui);
		const QString antes = n < limpo.midias.size() ? limpo.midias[n].nome : QString();
		novo += marca.match(antes).hasMatch() ? antes : QString();
		aqui = m.capturedEnd();
	}
	novo += QStringView(s).mid(aqui);
	saida.colecao = QJsonDocument::fromJson(novo.toUtf8()).object();
	for (const QJsonValue &v : midias) {
		BWMidiaDoProjeto m;
		m.nome = NomeSeguro(v.toObject()["nome"].toString());
		m.tamanho = qint64(v.toObject()["tamanho"].toDouble());
		m.existe = v.toObject()["vai"].toBool();
		saida.midias.push_back(m);
	}
	return true;
}

bool BWProjetoArquivo::Extrair(const QString &arquivo, const QString &pasta, QMap<QString, QString> &onde, QString &erro,
			       const std::function<void(double)> &andou, const std::atomic<bool> &parar)
{
	QFile arq(arquivo);
	QJsonObject texto;
	if (!Comeco(arq, texto, erro)) {
		return false;
	}
	if (!QDir().mkpath(pasta)) {
		erro = T("Não consegui criar a pasta do projeto.");
		return false;
	}
	const double total = std::max(1.0, double(arq.size() - arq.pos()));
	double feito = 0;
	const QJsonArray midias = texto["midias"].toArray();
	for (int i = 0; i < midias.size(); i++) {
		const QJsonObject m = midias[i].toObject();
		if (!m["vai"].toBool()) {
			continue;
		}
		const qint64 tamanho = qint64(m["tamanho"].toDouble());
		const QString nome = NomeSeguro(m["nome"].toString());
		if (!TipoAceito(nome)) {
			erro = T("O projeto traz um arquivo que não é vídeo, som nem imagem (%1). Não abri.").arg(nome);
			return false;
		}
		/* número na frente: dois arquivos de mesmo nome não se atropelam */
		const QString destino = QDir(pasta).filePath(QString("%1 - %2").arg(i + 1, 2, 10, QLatin1Char('0')).arg(nome));
		QSaveFile saida(destino);
		QCryptographicHash conta(QCryptographicHash::Sha256);
		if (!saida.open(QIODevice::WriteOnly)) {
			erro = T("Não consegui gravar %1.").arg(nome);
			return false;
		}
		qint64 falta = tamanho;
		while (falta > 0) {
			const QByteArray pedaco = arq.read(std::min(kPedaco, falta));
			if (parar) {
				erro = T("Abertura cancelada.");
				return false;
			}
			if (pedaco.isEmpty()) {
				erro = T("O projeto está incompleto: a cópia parou no meio. Copie de novo.");
				return false;
			}
			if (saida.write(pedaco) != pedaco.size()) {
				erro = T("O disco deste computador encheu.");
				return false;
			}
			conta.addData(pedaco);
			falta -= pedaco.size();
			feito += double(pedaco.size());
			andou(std::min(1.0, feito / total));
		}
		if (QString::fromLatin1(conta.result().toHex()) != m["sha256"].toString()) {
			erro = T("%1 chegou com defeito. Copie o projeto de novo.").arg(nome);
			return false;
		}
		if (!saida.commit()) {
			erro = T("Não consegui gravar %1.").arg(nome);
			return false;
		}
		onde[QString("midia:%1").arg(i)] = destino;
	}
	andou(1.0);
	return true;
}

/* troca "midia:N" pela pasta daqui, em qualquer profundidade, inclusive no texto do documento da cena */
static QJsonValue ComMidias(const QJsonValue &valor, const QMap<QString, QString> &midias)
{
	if (valor.isString()) {
		const QString s = valor.toString();
		if (s.startsWith("midia:") && s.size() < 16) {
			return midias.value(s);
		}
		if (s.contains("\"bwCena\"")) {
			const QJsonObject cena = QJsonDocument::fromJson(s.toUtf8()).object();
			if (!cena.isEmpty()) {
				return QString::fromUtf8(
					QJsonDocument(ComMidias(cena, midias).toObject()).toJson(QJsonDocument::Compact));
			}
		}
		return valor;
	}
	if (valor.isArray()) {
		QJsonArray lista;
		for (const QJsonValue &v : valor.toArray()) {
			lista.append(ComMidias(v, midias));
		}
		return lista;
	}
	if (valor.isObject()) {
		QJsonObject o = valor.toObject();
		for (auto it = o.begin(); it != o.end(); ++it) {
			it.value() = ComMidias(it.value(), midias);
		}
		return o;
	}
	return valor;
}

QJsonObject BWProjetoArquivo::Montar(const BWConteudoDoProjeto &conteudo, const QMap<QString, QString> &midias, const QString &nomeNovo)
{
	QJsonObject colecao = ComMidias(conteudo.colecao, midias).toObject();
	colecao["name"] = nomeNovo;
	QMap<QString, const BWPapel *> porFonte;
	for (const BWPapel &p : conteudo.papeis) {
		porFonte[p.fonte] = &p;
	}
	const auto por = [&](QJsonObject f) {
		const BWPapel *papel = porFonte.value(f["name"].toString());
		const Regra *regra = RegraDe(f["id"].toString());
		if (papel && regra && regra->aparelho && !papel->aparelho.isEmpty()) {
			QJsonObject ajustes = f["settings"].toObject();
			ajustes[QLatin1String(regra->campoDoAparelho)] = papel->aparelho;
			f["settings"] = ajustes;
		}
		return f;
	};
	QJsonArray fontes = colecao["sources"].toArray();
	for (int i = 0; i < fontes.size(); i++) {
		fontes[i] = por(fontes[i].toObject());
	}
	/* a tela Adicionar fonte reconhece o que já está na mesa pela chave do aparelho */
	for (int i = 0; i < fontes.size(); i++) {
		QJsonObject f = fontes[i].toObject();
		QJsonObject particular = f["private_settings"].toObject();
		const BWPapel *papel = porFonte.value(particular["bw_fonte_entrada"].toString());
		if (papel && !papel->aparelho.isEmpty() && !particular.contains("bw_fonte_chave")) {
			particular["bw_fonte_chave"] = papel->aparelho;
			f["private_settings"] = particular;
			fontes[i] = f;
		}
	}
	colecao["sources"] = fontes;
	for (const QString &chave : kSonsGerais) {
		if (colecao[chave].isObject()) {
			colecao[chave] = por(colecao[chave].toObject());
		}
	}
	return colecao;
}
