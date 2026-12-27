/******************************************************************************
    BW Estúdio ao vivo: ajustes da gravação. Veja BWRec.hpp.
******************************************************************************/
#include "BWRec.hpp"

#include <utility/FFmpegCodec.hpp>

#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMainWindow>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

BWRec *motorDoRec = nullptr;
const char *const kSecao = "BWEstudio";

config_t *Perfil()
{
	return obs_frontend_get_profile_config();
}

QString Ler_(const char *secao, const char *nome)
{
	const char *v = Perfil() ? config_get_string(Perfil(), secao, nome) : nullptr;
	return QString::fromUtf8(v ? v : "");
}

void Escreve(const char *secao, const char *nome, const QString &valor)
{
	config_set_string(Perfil(), secao, nome, valor.toUtf8().constData());
}

void Salvar()
{
	config_save_safe(Perfil(), "tmp", nullptr);
}

QString FormatoDe(const QString &recipiente)
{
	/* os híbridos não perdem o arquivo se faltar luz, e abrem como MP4 e MOV comuns */
	return recipiente == "mov" ? "hybrid_mov" : (recipiente == "mkv" ? "mkv" : "hybrid_mp4");
}

QString CodificadorDoSom(const QString &codec)
{
	size_t i = 0;
	const char *id = nullptr;
	QString achado;
	while (obs_enum_encoder_types(i++, &id)) {
		if (obs_get_encoder_type(id) != OBS_ENCODER_AUDIO || codec != QString::fromUtf8(obs_get_encoder_codec(id)) ||
		    (obs_get_encoder_caps(id) & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL))) {
			continue;
		}
		if (achado.isEmpty() || QString(id).startsWith("ffmpeg_")) {
			achado = id;
		}
	}
	return achado;
}

struct Quadros {
	const char *nome;
	int tipo;
	const char *comum;
	int inteiro;
	double valor;
};
/* FPSType 0 = valores comuns do programa; 1 = inteiro */
const Quadros kQuadros[] = {{"24", 1, "", 24, 24.0},       {"25", 0, "25 PAL", 0, 25.0},    {"29.97", 0, "29.97", 0, 29.97},
			    {"30", 0, "30", 0, 30.0},      {"50", 0, "50 PAL", 0, 50.0},    {"59.94", 0, "59.94", 0, 59.94},
			    {"60", 0, "60", 0, 60.0}};

const Quadros &DosQuadros(const QString &nome)
{
	for (const Quadros &q : kQuadros) {
		if (nome == q.nome) {
			return q;
		}
	}
	return kQuadros[3];
}

QSize TamanhoDe(const BWReceita &r)
{
	obs_video_info v = {};
	if (!obs_get_video_info(&v) || !v.output_height) {
		return QSize(1920, 1080);
	}
	if (r.altura <= 0 || r.altura >= int(v.output_height)) {
		return QSize(int(v.output_width), int(v.output_height));
	}
	const int l = int(std::lround(double(v.output_width) * r.altura / v.output_height));
	return QSize(l & ~1, r.altura & ~1);
}
} // namespace

QJsonObject BWReceita::Json() const
{
	return QJsonObject{{"recipiente", recipiente}, {"video", video},           {"altura", altura},
			   {"quadros", quadros},       {"bits", bits},             {"qualidade", qualidade},
			   {"taxaMbps", taxaMbps},     {"som", som},               {"somKbps", somKbps},
			   {"dividirMin", dividirMin}, {"dividirMB", dividirMB},   {"comTransmissao", comTransmissao}};
}

BWReceita BWReceita::De(const QJsonObject &j)
{
	BWReceita r;
	r.recipiente = j["recipiente"].toString(r.recipiente);
	r.video = j["video"].toString();
	r.altura = j["altura"].toInt();
	r.quadros = j["quadros"].toString(r.quadros);
	r.bits = j["bits"].toInt(8) == 10 ? 10 : 8;
	r.qualidade = std::clamp(j["qualidade"].toInt(Alta), 0, 3);
	r.taxaMbps = std::clamp(j["taxaMbps"].toInt(30), 1, 400);
	r.som = j["som"].toString(r.som);
	r.somKbps = std::clamp(j["somKbps"].toInt(320), 64, 512);
	r.dividirMin = std::max(0, j["dividirMin"].toInt());
	r.dividirMB = std::max(0, j["dividirMB"].toInt());
	r.comTransmissao = j["comTransmissao"].toBool();
	return r;
}

/* ------------------------------------------------------------------------- */

BWRec *BWRec::Instalar(QObject *dono)
{
	if (!motorDoRec) {
		motorDoRec = new BWRec(dono);
	}
	return motorDoRec;
}

BWRec *BWRec::Motor()
{
	return motorDoRec;
}

BWRec::BWRec(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(BWRec::Evento, this);
}

BWRec::~BWRec()
{
	obs_frontend_remove_event_callback(BWRec::Evento, this);
	if (motorDoRec == this) {
		motorDoRec = nullptr;
	}
}

/* O programa só registra NVENC, QuickSync e AMF depois de testar a placa; por isso a lista já é a deste computador. */
std::vector<BWRec::Codificador> BWRec::Codificadores()
{
	std::vector<Codificador> lista;
	size_t i = 0;
	const char *bruto = nullptr;
	while (obs_enum_encoder_types(i++, &bruto)) {
		const QString id = QString::fromUtf8(bruto);
		if (obs_get_encoder_type(bruto) != OBS_ENCODER_VIDEO ||
		    (obs_get_encoder_caps(bruto) & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL))) {
			continue;
		}
		Codificador c;
		c.id = id;
		c.codec = QString::fromUtf8(obs_get_encoder_codec(bruto));
		const QString nomeDoCodec = c.codec == "h264" ? "H.264" : (c.codec == "hevc" ? "HEVC" : (c.codec == "av1" ? "AV1" : QString()));
		if (nomeDoCodec.isEmpty() || id.contains("soft") || id.contains("fallback")) {
			continue;
		}
		if (id.contains("nvenc")) {
			c.familia = "nvidia";
			c.nome = T("%1, placa NVIDIA").arg(nomeDoCodec);
			c.ordem = 0;
		} else if (id.contains("amf")) {
			c.familia = "amd";
			c.nome = T("%1, placa AMD").arg(nomeDoCodec);
			c.ordem = 10;
		} else if (id.contains("qsv")) {
			c.familia = "intel";
			c.nome = T("%1, vídeo Intel").arg(nomeDoCodec);
			c.ordem = 20;
		} else if (id == "obs_x264") {
			c.familia = "x264";
			c.nome = T("H.264, processador");
			c.ordem = 30;
		} else if (id == "ffmpeg_svt_av1") {
			c.familia = "svt";
			c.nome = T("AV1, processador (pesado)");
			c.ordem = 40;
		} else {
			continue;
		}
		c.ordem += c.codec == "h264" ? 0 : (c.codec == "hevc" ? 1 : 2);
		c.dezBits = c.codec != "h264";
		const bool repetido = std::any_of(lista.begin(), lista.end(), [&](const Codificador &o) { return o.nome == c.nome; });
		if (!repetido) {
			lista.push_back(c);
		}
	}
	std::sort(lista.begin(), lista.end(), [](const Codificador &a, const Codificador &b) { return a.ordem < b.ordem; });
	return lista;
}

BWRec::Codificador BWRec::Qual(const QString &id)
{
	for (const Codificador &c : Codificadores()) {
		if (c.id == id) {
			return c;
		}
	}
	return Codificador();
}

BWReceita BWRec::Receita(Pronta qual)
{
	const std::vector<Codificador> lista = Codificadores();
	/* o primeiro por placa daquele codec; senão, o H.264 que houver */
	const auto achar = [&](const char *codec) {
		for (const Codificador &c : lista) {
			if (c.codec == codec && c.ordem < 30) {
				return c.id;
			}
		}
		for (const Codificador &c : lista) {
			if (c.codec == "h264") {
				return c.id;
			}
		}
		return QString("obs_x264");
	};
	BWReceita r;
	obs_video_info v = {};
	if (obs_get_video_info(&v) && v.fps_den) {
		const double fps = double(v.fps_num) / v.fps_den;
		for (const Quadros &q : kQuadros) {
			if (std::fabs(q.valor - fps) < 0.02) {
				r.quadros = q.nome;
			}
		}
	}
	if (qual == MaiorQualidade) {
		r.recipiente = "mov";
		r.video = achar("hevc");
		r.qualidade = BWReceita::MuitoAlta;
		r.som = "pcm_s24le";
	} else if (qual == Leve) {
		r.video = achar("hevc");
		r.qualidade = BWReceita::Boa;
		r.somKbps = 192;
	} else {
		r.video = achar("h264");
	}
	return r;
}

bool BWRec::Combina(const BWReceita &r, QString *motivo)
{
	const auto nao = [&](const QString &texto) {
		if (motivo) {
			*motivo = texto;
		}
		return false;
	};
	const Codificador c = Qual(r.video);
	if (c.id.isEmpty()) {
		return nao(T("Este computador não tem esse codificador."));
	}
	const std::string formato = FormatoDe(r.recipiente).toStdString();
	if (!ContainerSupportsCodec(formato, c.codec.toStdString())) {
		return nao(T("%1 não aceita %2.").arg(r.recipiente.toUpper(), c.nome.section(',', 0, 0)));
	}
	if (!ContainerSupportsCodec(formato, r.som.toStdString())) {
		return nao(T("%1 não aceita esse som.").arg(r.recipiente.toUpper()));
	}
	if (r.recipiente == "mp4" && r.som.startsWith("pcm")) {
		return nao(T("PCM em MP4 não abre em vários programas. Use MOV ou MKV."));
	}
	if (CodificadorDoSom(r.som).isEmpty()) {
		return nao(T("Este programa não tem esse som."));
	}
	if (r.bits == 10 && !c.dezBits) {
		return nao(T("10 bits só com HEVC ou AV1."));
	}
	return true;
}

/* Números de partida: qualidade constante. O tamanho real de cada um é medido a cada gravação (Medir). */
OBSData BWRec::AjustesDoCodificador(const BWReceita &r, const Codificador &c)
{
	OBSDataAutoRelease a = obs_data_create();
	const int q = std::clamp(r.qualidade, 0, 2);
	const bool h264 = c.codec == "h264";
	/* quadro-chave a cada 1 s na maior qualidade (o editor anda mais leve); 2 s nas outras */
	obs_data_set_int(a, "keyint_sec", r.qualidade == BWReceita::MuitoAlta ? 1 : 2);
	if (r.qualidade == BWReceita::PelaTaxa) {
		obs_data_set_string(a, "rate_control", "VBR");
		obs_data_set_int(a, "bitrate", r.taxaMbps * 1000);
		obs_data_set_int(a, "max_bitrate", r.taxaMbps * 1500);
	}
	const bool constante = r.qualidade != BWReceita::PelaTaxa;
	if (c.familia == "x264") {
		static const int crf[] = {14, 18, 22};
		if (constante) {
			obs_data_set_string(a, "rate_control", "CRF");
			obs_data_set_int(a, "crf", crf[q]);
		}
		obs_data_set_string(a, "preset", "veryfast");
		obs_data_set_string(a, "profile", "high");
	} else if (c.familia == "svt") {
		static const int cqp[] = {22, 28, 35};
		if (constante) {
			obs_data_set_string(a, "rate_control", "CQP");
			obs_data_set_int(a, "cqp", cqp[q]);
		}
		obs_data_set_int(a, "preset", 10);
	} else {
		static const int avc[] = {16, 20, 24};
		static const int novo[] = {18, 22, 26};
		const int valor = h264 ? avc[q] : novo[q];
		if (constante) {
			obs_data_set_string(a, "rate_control", c.familia == "intel" ? "ICQ" : "CQP");
			obs_data_set_int(a, "cqp", valor);
			obs_data_set_int(a, "icq_quality", valor);
		}
		if (c.familia == "nvidia") {
			obs_data_set_string(a, "preset", "p5");
			obs_data_set_string(a, "tune", "hq");
			obs_data_set_string(a, "multipass", "qres");
		} else if (c.familia == "amd") {
			obs_data_set_string(a, "preset", "quality");
		}
		if (h264) {
			obs_data_set_string(a, "profile", "high");
		} else if (c.codec == "hevc" && c.familia != "amd") {
			obs_data_set_string(a, "profile", r.bits == 10 ? "main10" : "main");
		}
	}
	return OBSData(a.Get());
}

BWReceita BWRec::Atual() const
{
	const QString guardada = Ler_(kSecao, "Receita");
	if (!guardada.isEmpty()) {
		BWReceita r = BWReceita::De(QJsonDocument::fromJson(guardada.toUtf8()).object());
		if (Combina(r)) {
			return r;
		}
	}
	return Receita(Media);
}

bool BWRec::TemReceita() const
{
	return !Ler_(kSecao, "Receita").isEmpty() && Ler_("Output", "Mode") == "Advanced";
}

bool BWRec::Ocupado()
{
	return obs_frontend_recording_active() || obs_frontend_streaming_active() || obs_frontend_replay_buffer_active();
}

bool BWRec::Aplicar(const BWReceita &r, QString &erro)
{
	if (Ocupado()) {
		erro = T("Gravando ou transmitindo: pare para mudar a gravação.");
		return false;
	}
	if (!Combina(r, &erro)) {
		return false;
	}
	char *pastaDoPerfil = obs_frontend_get_current_profile_path();
	const QString perfil = QString::fromUtf8(pastaDoPerfil ? pastaDoPerfil : "");
	bfree(pastaDoPerfil);
	if (!Perfil() || perfil.isEmpty()) {
		erro = T("Não achei o perfil do programa.");
		return false;
	}
	const auto gravarJson = [&](const char *arquivo, obs_data_t *dados) {
		QSaveFile f(perfil + "/" + arquivo);
		return f.open(QIODevice::WriteOnly) && f.write(obs_data_get_json(dados)) > 0 && f.commit();
	};

	/* 1. tamanho do quadro no tempo e cor: valem para o programa inteiro. Se a placa recusar, volta tudo. */
	const Quadros &fps = DosQuadros(r.quadros);
	const char *const chavesDeVideo[] = {"FPSType", "FPSCommon", "FPSInt", "ColorFormat"};
	QString antes[4];
	for (int i = 0; i < 4; i++) {
		antes[i] = Ler_("Video", chavesDeVideo[i]);
	}
	const QString cor = r.bits == 10 ? "P010" : (antes[3] == "P010" ? QString("NV12") : antes[3]);
	const QString depois[4] = {QString::number(fps.tipo), fps.tipo == 0 ? QString(fps.comum) : antes[1],
				   fps.tipo == 1 ? QString::number(fps.inteiro) : antes[2], cor};
	bool mudouVideo = false;
	for (int i = 0; i < 4; i++) {
		if (antes[i] != depois[i]) {
			Escreve("Video", chavesDeVideo[i], depois[i]);
			mudouVideo = true;
		}
	}
	if (mudouVideo) {
		obs_frontend_reset_video();
		obs_video_info v = {};
		const bool certo = obs_get_video_info(&v) && v.fps_den && std::fabs(double(v.fps_num) / v.fps_den - fps.valor) < 0.02 &&
				   (r.bits != 10 || v.output_format == VIDEO_FORMAT_P010);
		if (!certo) {
			for (int i = 0; i < 4; i++) {
				Escreve("Video", chavesDeVideo[i], antes[i]);
			}
			obs_frontend_reset_video();
			erro = T("Este computador não aceitou esses quadros por segundo ou essa cor. Voltou como estava.");
			return false;
		}
	}

	/* 2. a primeira vez sai do modo simples: a transmissão leva junto os ajustes que tinha */
	if (Ler_("Output", "Mode") != "Advanced") {
		const struct {
			const char *simples;
			const char *id;
		} troca[] = {{"nvenc_hevc", "obs_nvenc_hevc_tex"}, {"nvenc_av1", "obs_nvenc_av1_tex"}, {"nvenc", "obs_nvenc_h264_tex"},
			     {"qsv_av1", "obs_qsv11_av1"},         {"qsv", "obs_qsv11_v2"},             {"amd_hevc", "h265_texture_amf"},
			     {"amd_av1", "av1_texture_amf"},       {"amd", "h264_texture_amf"}};
		const QString doSimples = Ler_("SimpleOutput", "StreamEncoder");
		QString daTransmissao = "obs_x264";
		for (const auto &t : troca) {
			if (doSimples == t.simples && !Qual(t.id).id.isEmpty()) {
				daTransmissao = t.id;
				break;
			}
		}
		Escreve("AdvOut", "Encoder", daTransmissao);
		if (!QFileInfo::exists(perfil + "/streamEncoder.json")) {
			OBSDataAutoRelease s = obs_data_create();
			obs_data_set_string(s, "rate_control", "CBR");
			obs_data_set_int(s, "bitrate", int64_t(config_get_uint(Perfil(), "SimpleOutput", "VBitrate")));
			obs_data_set_int(s, "keyint_sec", 2);
			if (daTransmissao == "obs_x264") {
				obs_data_set_string(s, "preset", Ler_("SimpleOutput", "Preset").toUtf8().constData());
			}
			gravarJson("streamEncoder.json", s);
		}
		config_set_uint(Perfil(), "AdvOut", "Track2Bitrate", config_get_uint(Perfil(), "SimpleOutput", "ABitrate"));
		Escreve("AdvOut", "RecFilePath", Ler_("SimpleOutput", "FilePath"));
		Escreve("Output", "Mode", "Advanced");
		blog(LOG_INFO, "[BW rec] saida passou do modo simples para o completo; transmissao com %s", daTransmissao.toUtf8().constData());
	}

	/* 3. a gravação */
	const Codificador c = Qual(r.video);
	Escreve("AdvOut", "RecType", "Standard");
	Escreve("AdvOut", "RecEncoder", c.id);
	Escreve("AdvOut", "RecFormat2", FormatoDe(r.recipiente));
	Escreve("AdvOut", "RecAudioEncoder", CodificadorDoSom(r.som));
	config_set_uint(Perfil(), "AdvOut", "RecTracks", r.comTransmissao ? 3 : 1);
	config_set_uint(Perfil(), "AdvOut", "Track1Bitrate", uint64_t(r.somKbps));
	const QSize tamanho = TamanhoDe(r);
	obs_video_info v = {};
	const bool igual = !obs_get_video_info(&v) || (tamanho.width() == int(v.output_width) && tamanho.height() == int(v.output_height));
	Escreve("AdvOut", "RecRescaleRes", igual ? QString() : QString("%1x%2").arg(tamanho.width()).arg(tamanho.height()));
	config_set_int(Perfil(), "AdvOut", "RecRescaleFilter", igual ? OBS_SCALE_DISABLE : OBS_SCALE_LANCZOS);
	config_set_bool(Perfil(), "AdvOut", "RecSplitFile", r.dividirMin > 0 || r.dividirMB > 0);
	Escreve("AdvOut", "RecSplitFileType", r.dividirMin > 0 ? "Time" : "Size");
	if (r.dividirMin > 0) {
		config_set_int(Perfil(), "AdvOut", "RecSplitFileTime", r.dividirMin);
	} else if (r.dividirMB > 0) {
		config_set_int(Perfil(), "AdvOut", "RecSplitFileSize", r.dividirMB);
	}
	OBSData ajustes = AjustesDoCodificador(r, c);
	if (!gravarJson("recordEncoder.json", ajustes)) {
		erro = T("Não consegui guardar os ajustes da gravação.");
		return false;
	}
	Escreve(kSecao, "Receita", QString::fromUtf8(QJsonDocument(r.Json()).toJson(QJsonDocument::Compact)));
	Salvar();
	QMainWindow *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!QMetaObject::invokeMethod(janela, "ResetOutputs", Qt::DirectConnection)) {
		blog(LOG_ERROR, "[BW rec] o programa nao refez as saidas");
		erro = T("Os ajustes ficam guardados, mas só valem quando abrir o programa de novo.");
		return false;
	}
	blog(LOG_INFO, "[BW rec] gravacao: %s, %s, %d x %d, %s quadros, %d bits, qualidade %d, som %s", c.id.toUtf8().constData(),
	     FormatoDe(r.recipiente).toUtf8().constData(), tamanho.width(), tamanho.height(), r.quadros.toUtf8().constData(), r.bits, r.qualidade,
	     r.som.toUtf8().constData());
	emit Mudou();
	return true;
}

/* ----- pasta, cópia e nome ----- */

static bool PastaServe(const QString &pasta, QString &erro)
{
	if (!QFileInfo(pasta).isDir()) {
		erro = T("Essa pasta não existe.");
		return false;
	}
	/* disco cheio ou só de leitura aparece agora, e não na hora do evento */
	QFile teste(pasta + "/.bw-teste-de-gravacao");
	const bool foi = teste.open(QIODevice::WriteOnly) && teste.write("bw") == 2;
	teste.close();
	teste.remove();
	if (!foi) {
		erro = T("Não consigo gravar nessa pasta.");
	}
	return foi;
}

QString BWRec::Pasta() const
{
	return Ler_("Output", "Mode") == "Advanced" ? Ler_("AdvOut", "RecFilePath") : Ler_("SimpleOutput", "FilePath");
}

bool BWRec::DefinirPasta(const QString &pasta, QString &erro)
{
	if (Ocupado()) {
		erro = T("Gravando ou transmitindo: pare para mudar a pasta.");
		return false;
	}
	if (!PastaServe(pasta, erro)) {
		return false;
	}
	if (QDir(pasta) == QDir(PastaDaCopia())) {
		erro = T("A cópia já vai para essa pasta. Escolha outra.");
		return false;
	}
	Escreve("AdvOut", "RecFilePath", pasta);
	Escreve("SimpleOutput", "FilePath", pasta);
	Salvar();
	emit Mudou();
	return true;
}

QString BWRec::PastaDaCopia() const
{
	return Ler_(kSecao, "RecCopia");
}

bool BWRec::DefinirPastaDaCopia(const QString &pasta, QString &erro)
{
	if (Ocupado()) {
		erro = T("Gravando ou transmitindo: pare para mudar a cópia.");
		return false;
	}
	if (!pasta.isEmpty()) {
		if (!PastaServe(pasta, erro)) {
			return false;
		}
		if (QDir(pasta) == QDir(Pasta())) {
			erro = T("É a mesma pasta da gravação. Para proteger, a cópia tem de ir para outro disco.");
			return false;
		}
	}
	Escreve(kSecao, "RecCopia", pasta);
	Salvar();
	emit Mudou();
	return true;
}

static const char *const kData = "%CCYY-%MM-%DD %hh-%mm-%ss";

QString BWRec::Nome() const
{
	QString formato = Ler_("Output", "FilenameFormatting");
	if (!formato.endsWith(kData)) {
		return formato.contains('%') ? QString() : formato;
	}
	formato.chop(int(strlen(kData)));
	return formato.trimmed().replace("%%", "%");
}

void BWRec::DefinirNome(const QString &nome)
{
	QString limpo = nome;
	limpo.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]"), " ");
	limpo = limpo.simplified().left(80).replace("%", "%%");
	Escreve("Output", "FilenameFormatting", limpo.isEmpty() ? QString(kData) : limpo + " " + kData);
	Salvar();
	emit Mudou();
}

/* ----- quanto cabe ----- */

QString BWRec::Chave(const BWReceita &r) const
{
	const QSize t = TamanhoDe(r);
	return QString("%1|%2x%3|%4|%5|%6").arg(r.video).arg(t.width()).arg(t.height()).arg(r.quadros).arg(r.bits).arg(r.qualidade);
}

double BWRec::Som(const BWReceita &r)
{
	double som = r.somKbps / 1000.0;
	if (r.som == "pcm_s24le") {
		som = 2.3;
	} else if (r.som == "pcm_f32le") {
		som = 3.1;
	} else if (r.som == "pcm_s16le") {
		som = 1.5;
	} else if (r.som == "flac" || r.som == "alac") {
		som = 1.2;
	}
	return som * (r.comTransmissao ? 2.0 : 1.0);
}

double BWRec::Taxa(const BWReceita &r, bool *medida) const
{
	const double som = Som(r);
	if (medida) {
		*medida = false;
	}
	if (r.qualidade == BWReceita::PelaTaxa) {
		return r.taxaMbps + som;
	}
	static const double base[3][3] = {{60.0, 28.0, 12.0}, {45.0, 18.0, 8.0}, {35.0, 14.0, 6.0}};
	const QString codec = Qual(r.video).codec;
	const int qual = codec == "hevc" ? 1 : (codec == "av1" ? 2 : 0);
	const QSize t = TamanhoDe(r);
	const double pontos = double(t.width()) * t.height() * DosQuadros(r.quadros).valor / (1920.0 * 1080.0 * 30.0);
	const double estimada = base[qual][std::clamp(r.qualidade, 0, 2)] * std::pow(pontos, 0.8);
	const QJsonObject medidas = QJsonDocument::fromJson(Ler_(kSecao, "RecMedidas").toUtf8()).object();
	const double jaMedida = medidas[Chave(r)].toDouble();
	if (jaMedida > 0.1) {
		if (medida) {
			*medida = true;
		}
		/* uma gravação de slide parado gasta quase nada; o evento seguinte pode não ser assim */
		return std::max(jaMedida, estimada * 0.3) + som;
	}
	return estimada + som;
}

/* Ao parar, guarda quanto a imagem ocupou de verdade com esta receita: a próxima estimativa sai daqui */
void BWRec::Medir()
{
	OBSOutputAutoRelease saida = obs_frontend_get_recording_output();
	const BWReceita r = Atual();
	if (!saida || r.qualidade == BWReceita::PelaTaxa || Ler_(kSecao, "Receita").isEmpty()) {
		return;
	}
	const double segundos = obs_output_get_total_frames(saida) / DosQuadros(r.quadros).valor;
	const double mb = double(obs_output_get_total_bytes(saida)) * 8.0 / 1000000.0;
	if (segundos < 20.0 || mb <= 0.0) {
		return;
	}
	const double video = std::max(0.2, mb / segundos - Som(r));
	QJsonObject medidas = QJsonDocument::fromJson(Ler_(kSecao, "RecMedidas").toUtf8()).object();
	/* sobe na hora e desce devagar: é melhor sobrar disco */
	medidas[Chave(r)] = std::round(std::max(video, medidas[Chave(r)].toDouble() * 0.7) * 10.0) / 10.0;
	Escreve(kSecao, "RecMedidas", QString::fromUtf8(QJsonDocument(medidas).toJson(QJsonDocument::Compact)));
	Salvar();
	blog(LOG_INFO, "[BW rec] medido: %.1f Mb/s em %.0f s", mb / segundos, segundos);
}

BWRec::Agora BWRec::Ler() const
{
	Agora a;
	a.gravando = obs_frontend_recording_active();
	OBSOutputAutoRelease saida = a.gravando ? obs_frontend_get_recording_output() : nullptr;
	if (saida) {
		video_t *video = obs_get_video();
		const double ns = video ? double(video_output_get_frame_time(video)) : 0.0;
		a.ms = qint64(obs_output_get_total_frames(saida) * ns / 1000000.0);
		a.bytes = qint64(obs_output_get_total_bytes(saida));
	}
	a.copiando = copia && obs_output_active(copia);
	return a;
}

/* ----- receitas guardadas ----- */

QJsonObject BWRec::Guardadas() const
{
	const char *texto = config_get_string(obs_frontend_get_user_config(), kSecao, "RecReceitas");
	return QJsonDocument::fromJson(QByteArray(texto ? texto : "")).object();
}

void BWRec::Guardar(const QString &nome, const BWReceita &r)
{
	QJsonObject todas = Guardadas();
	todas[nome] = r.Json();
	config_t *c = obs_frontend_get_user_config();
	config_set_string(c, kSecao, "RecReceitas", QJsonDocument(todas).toJson(QJsonDocument::Compact).constData());
	config_save_safe(c, "tmp", nullptr);
	emit Mudou();
}

void BWRec::Apagar(const QString &nome)
{
	QJsonObject todas = Guardadas();
	todas.remove(nome);
	config_t *c = obs_frontend_get_user_config();
	config_set_string(c, kSecao, "RecReceitas", QJsonDocument(todas).toJson(QJsonDocument::Compact).constData());
	config_save_safe(c, "tmp", nullptr);
	emit Mudou();
}

/* ----- a cópia em outro disco ----- */

void BWRec::Evento(enum obs_frontend_event evento, void *dados)
{
	BWRec *eu = static_cast<BWRec *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		eu->ComecarCopia();
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPING:
		eu->PararCopia();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		eu->PararCopia();
		eu->Medir();
		emit eu->Mudou();
		break;
	/* pausar não passa por aqui: quem para é o codificador, e ele é o mesmo das duas saídas */
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		emit eu->Mudou();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		if (eu->copia) {
			signal_handler_disconnect(obs_output_get_signal_handler(eu->copia), "stop", BWRec::CopiaParou, eu);
			/* parar à força uma saída já parada trava quem a solta depois */
			if (obs_output_active(eu->copia)) {
				obs_output_force_stop(eu->copia);
			}
			eu->copia = nullptr;
		}
		break;
	default:
		break;
	}
}

void BWRec::ComecarCopia()
{
	const QString pasta = PastaDaCopia();
	if (pasta.isEmpty()) {
		return;
	}
	OBSOutputAutoRelease principal = obs_frontend_get_recording_output();
	if (!principal) {
		return;
	}
	if (!QFileInfo(pasta).isDir()) {
		emit Aviso(T("A cópia não começou: o outro disco não está ligado. A gravação principal segue normal."));
		return;
	}
	OBSDataAutoRelease dela = obs_output_get_settings(principal);
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_apply(ajustes, dela);
	const QString nome = QFileInfo(QString::fromUtf8(obs_data_get_string(dela, "path"))).fileName();
	obs_data_set_string(ajustes, "path", (pasta + "/" + nome).toUtf8().constData());
	obs_data_set_string(ajustes, "directory", pasta.toUtf8().constData());

	copia = obs_output_create(obs_output_get_id(principal), "bw_copia_da_gravacao", ajustes, nullptr);
	if (!copia) {
		emit Aviso(T("A cópia no outro disco não começou. A gravação principal segue normal."));
		return;
	}
	/* os mesmos codificadores: a imagem é codificada uma vez só */
	obs_output_set_video_encoder(copia, obs_output_get_video_encoder(principal));
	for (size_t i = 0; i < MAX_OUTPUT_AUDIO_ENCODERS; i++) {
		if (obs_encoder_t *som = obs_output_get_audio_encoder(principal, i)) {
			obs_output_set_audio_encoder(copia, som, i);
		}
	}
	parandoCopia = false;
	signal_handler_connect(obs_output_get_signal_handler(copia), "stop", BWRec::CopiaParou, this);
	if (!obs_output_start(copia)) {
		const char *porque = obs_output_get_last_error(copia);
		blog(LOG_WARNING, "[BW rec] a copia nao comecou: %s", porque ? porque : "sem motivo");
		emit Aviso(T("A cópia no outro disco não começou. A gravação principal segue normal."));
		return;
	}
	blog(LOG_INFO, "[BW rec] copia em outro disco comecou");
}

void BWRec::PararCopia()
{
	if (copia && obs_output_active(copia) && !parandoCopia) {
		parandoCopia = true;
		obs_output_stop(copia);
		blog(LOG_INFO, "[BW rec] copia: parada pedida junto com a gravacao");
	}
}

void BWRec::CopiaParou(void *dados, calldata_t *chamada)
{
	BWRec *eu = static_cast<BWRec *>(dados);
	const int codigo = int(calldata_int(chamada, "code"));
	QMetaObject::invokeMethod(
		eu,
		[eu, codigo]() {
			blog(codigo == OBS_OUTPUT_SUCCESS ? LOG_INFO : LOG_WARNING, "[BW rec] copia terminou (codigo %d)", codigo);
			if (codigo != OBS_OUTPUT_SUCCESS) {
				emit eu->Aviso(codigo == OBS_OUTPUT_NO_SPACE
						       ? T("O disco da cópia encheu: a cópia parou. A gravação principal segue normal.")
						       : T("A cópia no outro disco parou sozinha. A gravação principal segue normal."));
			}
			emit eu->Mudou();
		},
		Qt::QueuedConnection);
}
