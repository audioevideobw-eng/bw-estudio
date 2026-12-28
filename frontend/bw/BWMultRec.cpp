/******************************************************************************
    BW Estúdio ao vivo: MULT REC (ver BWMultRec.hpp).
******************************************************************************/
#include "BWMultRec.hpp"
#include "BWCena.hpp"
#include "BWEstilo.hpp"
#include "BWJanela.hpp"
#include "BWMidia.hpp"
#include "BWRec.hpp"

#include <media-io/audio-io.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace {
const char *const kSecao = "BWEstudio";
BWMultRec *gMotor = nullptr;
QPointer<BWJanela> gJanela;

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

QString Tempo(qint64 ms)
{
	const qint64 s = ms / 1000;
	return QString("%1:%2:%3").arg(s / 3600, 2, 10, QChar('0')).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

QString Tamanho(qint64 bytes)
{
	const double mb = double(bytes) / 1048576.0;
	return (mb >= 1024.0 ? QString::number(mb / 1024.0, 'f', 1) + " GB" : QString::number(mb, 'f', mb < 10 ? 1 : 0) + " MB").replace('.', ',');
}

QString NomeDeArquivo(QString nome)
{
	nome.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1F]"), " ");
	nome = nome.simplified().left(80);
	while (nome.endsWith('.')) {
		nome.chop(1);
	}
	return nome.isEmpty() ? QString("Input") : nome;
}

double LivreGB(const QString &pasta)
{
	QStorageInfo disco(pasta);
	return disco.isValid() && disco.isReady() ? double(disco.bytesAvailable()) / 1073741824.0 : -1.0;
}

/* ------------------------------------------------------------------------- *
 * O som original de um input: cada pedaço que as fontes de som dele entregam é posto na sua hora numa fita de 4 s; uma
 * linha de som própria lê a fita 400 ms atrasada (tempo para o som atrasado chegar) e entrega com a hora certa. O
 * codificador casa pela hora, então o atraso não aparece no arquivo. */
class SomDoInput {
public:
	~SomDoInput() { Fechar(); }

	bool Abrir(const std::vector<OBSSource> &fontes, const char *nome)
	{
		audio_t *principal = obs_get_audio();
		if (!principal) {
			return false;
		}
		taxa = audio_output_get_sample_rate(principal);
		canais = std::clamp<size_t>(audio_output_get_channels(principal), 1, MAX_AUDIO_CHANNELS);
		fita.assign(canais, std::vector<float>(size_t(taxa) * 4, 0.0f));
		for (const OBSSource &f : fontes) {
			auto t = std::make_unique<Tomada>();
			t->dono = this;
			t->fonte = f;
			tomadas.push_back(std::move(t));
		}
		for (auto &t : tomadas) {
			obs_source_add_audio_capture_callback(t->fonte, Chegou, t.get());
		}
		struct audio_output_info info = {};
		info.name = nome;
		info.samples_per_sec = taxa;
		info.format = AUDIO_FORMAT_FLOAT_PLANAR;
		info.speakers = audio_output_get_info(principal)->speakers;
		info.input_callback = Pedido;
		info.input_param = this;
		return audio_output_open(&linha, &info) == AUDIO_OUTPUT_SUCCESS;
	}
	void Fechar()
	{
		for (auto &t : tomadas) {
			obs_source_remove_audio_capture_callback(t->fonte, Chegou, t.get());
		}
		if (linha) {
			audio_output_close(linha);
			linha = nullptr;
		}
		tomadas.clear();
	}
	audio_t *Linha() const { return linha; }
	uint32_t Taxa() const { return taxa; }
	size_t Canais() const { return canais; }
	uint64_t Tarde() const { return tarde.load(); }

private:
	struct Tomada {
		SomDoInput *dono = nullptr;
		OBSSource fonte;
		int64_t proximo = 0; /* amostra em que o pedaço seguinte entra */
		int64_t ajuste = 0;  /* ns: relógio da fonte para o do programa */
		bool comecou = false;
	};
	int64_t Amostra(uint64_t ns) const { return int64_t(util_mul_div64(ns, taxa, 1000000000ULL)); }

	static void Chegou(void *param, obs_source_t *fonte, const struct audio_data *dados, bool)
	{
		Tomada *t = static_cast<Tomada *>(param);
		SomDoInput *eu = t->dono;
		if (!dados || !dados->frames) {
			return;
		}
		const int64_t agora = int64_t(os_gettime_ns());
		int64_t hora = int64_t(dados->timestamp) + t->ajuste;
		/* No primeiro pedaço (e num salto de mais de 2 s) pergunta ao motor onde ELE pôs este som na mistura do REC, e parte
		 * dali: o OBS aceita até 70 ms de folga entre o relógio da fonte e o lugar do som, então a hora crua não basta
		 * (medido em 28/12: 21 a 45 ms adiantado do REC). Depois segue contínuo e não copia escorregão nenhum do REC. */
		if (!t->comecou || std::llabs(hora - agora) > 2000000000LL) {
			const int64_t duracao = int64_t(util_mul_div64(dados->frames, 1000000000ULL, eu->taxa));
			const int64_t noRec = int64_t(obs_source_bw_fim_do_som(fonte)) - duracao;
			if (std::llabs(noRec - agora) < 2000000000LL) {
				hora = noRec;
			} else { /* fora da mistura (só fone, por exemplo): a hora da fonte, se fizer sentido, ou agora */
				const int64_t daFonte = int64_t(dados->timestamp);
				hora = (std::llabs(daFonte - agora) > 2000000000LL ? agora : daFonte) + obs_source_get_sync_offset(fonte);
			}
			t->ajuste = hora - int64_t(dados->timestamp);
			t->comecou = false;
		}
		std::lock_guard<std::mutex> guarda(eu->trava);
		int64_t onde = eu->Amostra(uint64_t(std::max<int64_t>(0, hora)));
		/* até 70 ms de diferença é tremida do relógio: emenda no pedaço anterior, sem buraco nem estalo (a regra do OBS) */
		if (t->comecou && std::llabs(onde - t->proximo) < int64_t(eu->taxa) * 70 / 1000) {
			onde = t->proximo;
		}
		t->comecou = true;
		t->proximo = onde + dados->frames;
		const int64_t tamanho = int64_t(eu->fita[0].size());
		int64_t pula = std::max<int64_t>(0, eu->lida - onde);
		if (pula > 0) {
			eu->tarde += uint64_t(std::min<int64_t>(pula, dados->frames));
		}
		const int64_t fim = std::min<int64_t>(dados->frames, eu->lida + tamanho - onde);
		for (size_t c = 0; c < eu->canais; c++) {
			const float *de = reinterpret_cast<const float *>(dados->data[c]);
			if (!de) {
				continue;
			}
			std::vector<float> &para = eu->fita[c];
			for (int64_t i = pula; i < fim; i++) {
				para[size_t((onde + i) % tamanho)] += de[i];
			}
		}
	}

	static bool Pedido(void *param, uint64_t inicio, uint64_t, uint64_t *hora, uint32_t, struct audio_output_data *misturas)
	{
		SomDoInput *eu = static_cast<SomDoInput *>(param);
		const uint64_t atras = inicio - 400000000ULL;
		*hora = atras;
		std::lock_guard<std::mutex> guarda(eu->trava);
		int64_t de = eu->Amostra(atras);
		/* a conta de ns para amostra pode andar uma para lá ou para cá: segue contínua */
		if (eu->lida && std::llabs(de - eu->lida) <= 2) {
			de = eu->lida;
		}
		const int64_t tamanho = int64_t(eu->fita[0].size());
		for (size_t c = 0; c < eu->canais; c++) {
			std::vector<float> &fita = eu->fita[c];
			float *para = misturas[0].data[c];
			for (int64_t i = 0; i < AUDIO_OUTPUT_FRAMES; i++) {
				float &ponto = fita[size_t((de + i) % tamanho)];
				if (para) {
					para[i] = ponto;
				}
				ponto = 0.0f;
			}
		}
		eu->lida = de + AUDIO_OUTPUT_FRAMES;
		return true;
	}

	std::mutex trava;
	std::vector<std::vector<float>> fita;
	int64_t lida = 0;
	uint32_t taxa = 48000;
	size_t canais = 2;
	audio_t *linha = nullptr;
	std::vector<std::unique_ptr<Tomada>> tomadas;
	std::atomic<uint64_t> tarde{0};
};

/* WAV de 24 bits. O cabeçalho é acertado a cada 2 s: se a luz cair, o arquivo abre com o que já foi gravado. */
class ArquivoWav {
public:
	bool Abrir(const QString &caminho, uint32_t taxa_, size_t canais_)
	{
		taxa = taxa_;
		canais = canais_;
		arquivo.setFileName(caminho);
		if (!arquivo.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
			return false;
		}
		dados = 0;
		return Cabecalho();
	}
	bool Escrever(const struct audio_data *som)
	{
		bloco.resize(qsizetype(som->frames * canais * 3));
		char *p = bloco.data();
		for (uint32_t i = 0; i < som->frames; i++) {
			for (size_t c = 0; c < canais; c++) {
				const float v = som->data[c] ? reinterpret_cast<const float *>(som->data[c])[i] : 0.0f;
				const int32_t n = int32_t(std::lround(std::clamp(double(v), -1.0, 1.0) * 8388607.0));
				*p++ = char(n & 0xFF);
				*p++ = char((n >> 8) & 0xFF);
				*p++ = char((n >> 16) & 0xFF);
			}
		}
		if (arquivo.write(bloco) != bloco.size()) {
			return false;
		}
		dados += bloco.size();
		if (++voltas % 94 == 0) {
			return Cabecalho() && arquivo.flush();
		}
		return true;
	}
	void Fechar()
	{
		if (arquivo.isOpen()) {
			Cabecalho();
			arquivo.close();
		}
	}
	qint64 Bytes() const { return dados + 44; }

private:
	bool Cabecalho()
	{
		QByteArray h;
		const auto n = [&h](uint32_t v, int bytes) {
			for (int i = 0; i < bytes; i++) {
				h.append(char((v >> (8 * i)) & 0xFF));
			}
		};
		const uint32_t cheio = uint32_t(std::min<qint64>(dados, 0xFFFFFF00LL));
		h.append("RIFF");
		n(cheio + 36, 4);
		h.append("WAVEfmt ");
		n(16, 4);
		n(1, 2);
		n(uint32_t(canais), 2);
		n(taxa, 4);
		n(uint32_t(taxa * canais * 3), 4);
		n(uint32_t(canais * 3), 2);
		n(24, 2);
		h.append("data");
		n(cheio, 4);
		const qint64 onde = arquivo.pos();
		const bool deu = arquivo.seek(0) && arquivo.write(h) == h.size();
		return deu && (onde <= 44 || arquivo.seek(onde));
	}
	QFile arquivo;
	QByteArray bloco;
	uint32_t taxa = 48000;
	size_t canais = 2;
	qint64 dados = 0;
	int voltas = 0;
};
} // namespace

/* ------------------------------------------------------------------------- */

class BWGravadorDeInput {
public:
	~BWGravadorDeInput() { Desmontar(); }

	bool Comecar(const BWMultRec::Input &input, const QString &arquivo, bool comORec, int qualidade, QString &erro)
	{
		nome = input.nome;
		fonte = input.fonte;
		caminho = arquivo;
		std::vector<OBSSource> sons;
		if (input.soSom) {
			sons.push_back(input.fonte);
		} else {
			obs_source_enum_full_tree(input.fonte, Juntar, &sons);
		}
		const QByteArray nomeDaLinha = ("BW MULT REC " + nome).toUtf8();
		if (!som.Abrir(sons, nomeDaLinha.constData())) {
			erro = T("%1: não consegui abrir o som.").arg(nome);
			return false;
		}
		if (input.soSom) {
			if (!wav.Abrir(caminho, som.Taxa(), som.Canais())) {
				erro = T("%1: não consegui criar o arquivo na pasta.").arg(nome);
				return false;
			}
			soSom = true;
			inicioDoWav = os_gettime_ns();
			if (!audio_output_connect(som.Linha(), 0, nullptr, EscreverWav, this)) {
				erro = T("%1: não consegui abrir o som.").arg(nome);
				return false;
			}
			comecou = QDateTime::currentMSecsSinceEpoch();
			blog(LOG_INFO, "[BW mult rec] gravando '%s' (so som, WAV 24 bits)", nome.toUtf8().constData());
			return true;
		}

		vista = obs_view_create();
		obs_view_set_source(vista, 0, fonte);
		video_t *video = obs_view_add(vista);
		if (!video) {
			erro = T("%1: não consegui abrir a imagem para gravar.").arg(nome);
			return false;
		}
		naLista = true;
		OBSDataAutoRelease doSom = obs_data_create();
		obs_data_set_int(doSom, "bitrate", 256);
		som1 = obs_audio_encoder_create("ffmpeg_aac", "BW MULT REC som do input", doSom, 0, nullptr);
		obs_encoder_set_audio(som1, som.Linha());
		if (comORec) {
			som2 = obs_audio_encoder_create("ffmpeg_aac", "BW MULT REC som do REC", doSom, 0, nullptr);
			obs_encoder_set_audio(som2, obs_get_audio());
		}
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_string(ajustes, "path", caminho.toUtf8().constData());
		obs_data_set_bool(ajustes, "allow_overwrite", false);

		/* o melhor H.264 da placa; se ela recusar mais um (há placa com limite de gravações ao mesmo tempo), o seguinte da
		 * lista, até o processador */
		BWReceita receita;
		receita.qualidade = qualidade == 0 ? BWReceita::Alta : BWReceita::Boa;
		for (const BWRec::Codificador &c : BWRec::Codificadores()) {
			if (c.codec != "h264") {
				continue;
			}
			OBSData doVideo = BWRec::AjustesDoCodificador(receita, c);
			imagem = obs_video_encoder_create(c.id.toUtf8().constData(), "BW MULT REC imagem", doVideo, nullptr);
			if (!imagem) {
				continue;
			}
			obs_encoder_set_video(imagem, video);
			saida = obs_output_create("mp4_output", "BW MULT REC", ajustes, nullptr);
			if (!saida) {
				break;
			}
			obs_output_set_video_encoder(saida, imagem);
			obs_output_set_audio_encoder(saida, som1, 0);
			if (som2) {
				obs_output_set_audio_encoder(saida, som2, 1);
			}
			if (obs_output_start(saida)) {
				comecou = QDateTime::currentMSecsSinceEpoch();
				blog(LOG_INFO, "[BW mult rec] gravando '%s' com %s (%d som(ns) do input%s)", nome.toUtf8().constData(),
				     c.nome.toUtf8().constData(), int(sons.size()), comORec ? ", mais o som do REC" : "");
				return true;
			}
			blog(LOG_WARNING, "[BW mult rec] '%s': %s recusou (%s)", nome.toUtf8().constData(), c.id.toUtf8().constData(),
			     obs_output_get_last_error(saida) ? obs_output_get_last_error(saida) : "sem motivo dito");
			saida = nullptr;
			imagem = nullptr;
			QFile::remove(caminho);
		}
		erro = T("%1: o computador não aceitou mais uma gravação.").arg(nome);
		return false;
	}

	void PedirParar()
	{
		parou = QDateTime::currentMSecsSinceEpoch();
		if (soSom) {
			/* a linha de som anda 400 ms atrás: ela mesma fecha o arquivo quando chega neste instante */
			fimDoWav = os_gettime_ns();
		} else if (saida) {
			obs_output_stop(saida);
		}
	}
	bool Ativo() const { return soSom ? !fechado.load() : (saida && obs_output_active(saida)); }
	void Forcar()
	{
		if (!soSom && saida && obs_output_active(saida)) {
			obs_output_force_stop(saida);
		}
	}
	bool Falhou() const { return falhou.load(); }
	qint64 Ms() const { return comecou ? QDateTime::currentMSecsSinceEpoch() - comecou : 0; }
	qint64 ParandoHa() const { return parou ? QDateTime::currentMSecsSinceEpoch() - parou : 0; }
	qint64 Bytes() const
	{
		if (soSom) {
			std::lock_guard<std::mutex> guarda(travaDoWav);
			return wav.Bytes();
		}
		return saida ? qint64(obs_output_get_total_bytes(saida)) : 0;
	}

	QString nome, caminho;
	OBSSource fonte;
	bool avisado = false;

private:
	static void Juntar(obs_source_t *, obs_source_t *filho, void *param)
	{
		std::vector<OBSSource> *sons = static_cast<std::vector<OBSSource> *>(param);
		if ((obs_source_get_output_flags(filho) & OBS_SOURCE_AUDIO) && !(obs_source_get_output_flags(filho) & OBS_SOURCE_COMPOSITE) &&
		    std::none_of(sons->begin(), sons->end(), [filho](const OBSSource &s) { return s.Get() == filho; })) {
			sons->push_back(filho);
		}
	}
	static void EscreverWav(void *param, size_t, struct audio_data *dados)
	{
		BWGravadorDeInput *eu = static_cast<BWGravadorDeInput *>(param);
		std::lock_guard<std::mutex> guarda(eu->travaDoWav);
		if (eu->fechado || eu->falhou) {
			return;
		}
		/* 4 GB é o limite do WAV: umas 4 horas. Continua noutro arquivo, sem perder nada. */
		if (eu->wav.Bytes() > 4000000000LL) {
			eu->wav.Fechar();
			const QString parte = QString(eu->caminho).replace(QRegularExpression("\\.wav$"), QString(" parte %1.wav").arg(++eu->parte));
			if (!eu->wav.Abrir(parte, eu->som.Taxa(), eu->som.Canais())) {
				eu->falhou = true;
				eu->fechado = true;
				return;
			}
		}
		/* só o que aconteceu entre ligar e parar: assim o WAV tem o mesmo começo e o mesmo fim dos MP4 */
		const uint64_t hora = dados->timestamp, taxa = eu->som.Taxa(), fim = eu->fimDoWav;
		const uint64_t antes = hora < eu->inicioDoWav ? (eu->inicioDoWav - hora) * taxa / 1000000000ULL : 0;
		uint64_t ate = dados->frames;
		if (fim) {
			ate = std::min<uint64_t>(ate, fim > hora ? (fim - hora) * taxa / 1000000000ULL : 0);
		}
		if (antes < ate) {
			struct audio_data parte = *dados;
			parte.frames = uint32_t(ate - antes);
			for (size_t c = 0; c < eu->som.Canais(); c++) {
				if (parte.data[c]) {
					parte.data[c] += antes * sizeof(float);
				}
			}
			if (!eu->wav.Escrever(&parte)) {
				eu->falhou = true;
			}
		}
		if (eu->falhou || (fim && ate < dados->frames)) {
			eu->wav.Fechar();
			eu->fechado = true;
		}
	}
	void Desmontar()
	{
		if (soSom && som.Linha()) {
			audio_output_disconnect(som.Linha(), 0, EscreverWav, this);
			wav.Fechar();
		}
		if (som.Tarde()) {
			blog(LOG_WARNING, "[BW mult rec] '%s': %llu amostras de som chegaram tarde demais", nome.toUtf8().constData(),
			     (unsigned long long)som.Tarde());
		}
		saida = nullptr;
		imagem = nullptr;
		som1 = nullptr;
		som2 = nullptr;
		if (vista) {
			obs_view_set_source(vista, 0, nullptr);
			if (naLista) {
				obs_view_remove(vista);
			}
			obs_view_destroy(vista);
			vista = nullptr;
		}
		som.Fechar();
	}

	obs_view_t *vista = nullptr;
	bool naLista = false;
	SomDoInput som;
	OBSEncoderAutoRelease imagem, som1, som2;
	OBSOutputAutoRelease saida;
	bool soSom = false;
	mutable std::mutex travaDoWav;
	ArquivoWav wav;
	std::atomic<bool> fechado{false}, falhou{false};
	uint64_t inicioDoWav = 0;
	std::atomic<uint64_t> fimDoWav{0};
	int parte = 1;
	qint64 comecou = 0, parou = 0;
};

/* ------------------------------------------------------------------------- */

BWMultRec *BWMultRec::Instalar(QObject *dono)
{
	if (!gMotor) {
		gMotor = new BWMultRec(dono);
	}
	return gMotor;
}

BWMultRec *BWMultRec::Motor()
{
	return gMotor;
}

BWMultRec::BWMultRec(QObject *dono) : QObject(dono)
{
	obs_frontend_add_event_callback(Evento, this);
	obs_frontend_add_save_callback(GuardarOuCarregar, this);
	vigia = new QTimer(this);
	vigia->setInterval(250);
	connect(vigia, &QTimer::timeout, this, &BWMultRec::Vigiar);
}

BWMultRec::~BWMultRec()
{
	PararTudoEEsperar();
	obs_frontend_remove_event_callback(Evento, this);
	obs_frontend_remove_save_callback(GuardarOuCarregar, this);
	gMotor = nullptr;
}

void BWMultRec::Evento(enum obs_frontend_event evento, void *dados)
{
	BWMultRec *eu = static_cast<BWMultRec *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		if (eu->JuntoComOREC() && !eu->ligado && eu->Marcados() > 0) {
			QString erro;
			eu->peloREC = eu->Ligar(erro);
		}
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		if (eu->peloREC) {
			eu->Desligar();
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		/* os inputs vão embora: os arquivos fecham inteiros antes */
		eu->PararTudoEEsperar();
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		eu->saindo = true;
		eu->PararTudoEEsperar();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		emit eu->Mudou();
		break;
	default:
		break;
	}
}

void BWMultRec::GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *dados)
{
	BWMultRec *eu = static_cast<BWMultRec *>(dados);
	if (guardando) {
		OBSDataAutoRelease d = obs_data_create();
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const QString &uuid : eu->marcados) {
			OBSSourceAutoRelease f = obs_get_source_by_uuid(uuid.toUtf8().constData());
			OBSDataAutoRelease um = obs_data_create();
			obs_data_set_string(um, "uuid", uuid.toUtf8().constData());
			obs_data_set_string(um, "nome", f ? obs_source_get_name(f) : "");
			obs_data_array_push_back(lista, um);
		}
		obs_data_set_array(d, "inputs", lista);
		obs_data_set_obj(modulos, "bw_mult_rec", d);
		return;
	}
	eu->marcados.clear();
	OBSDataAutoRelease d = obs_data_get_obj(modulos, "bw_mult_rec");
	OBSDataArrayAutoRelease lista = d ? obs_data_get_array(d, "inputs") : nullptr;
	for (size_t i = 0; lista && i < obs_data_array_count(lista); i++) {
		OBSDataAutoRelease um = obs_data_array_item(lista, i);
		OBSSourceAutoRelease f = obs_get_source_by_uuid(obs_data_get_string(um, "uuid"));
		if (!f) { /* evento aberto em outro computador */
			f = obs_get_source_by_name(obs_data_get_string(um, "nome"));
		}
		if (f) {
			eu->marcados.push_back(QString::fromUtf8(obs_source_get_uuid(f)));
		}
	}
	emit eu->Mudou();
}

std::vector<BWMultRec::Input> BWMultRec::Inputs() const
{
	std::vector<Input> lista;
	const auto por = [&](obs_source_t *f, bool soSom) {
		Input i;
		i.fonte = f;
		i.uuid = QString::fromUtf8(obs_source_get_uuid(f));
		i.nome = QString::fromUtf8(obs_source_get_name(f));
		i.soSom = soSom;
		i.marcado = std::find(marcados.begin(), marcados.end(), i.uuid) != marcados.end();
		const auto g = gravadores.find(i.uuid);
		if (g != gravadores.end()) {
			i.gravando = true;
			i.ms = g->second->Ms();
			i.bytes = g->second->Bytes();
		}
		lista.push_back(i);
	};
	for (const OBSSource &f : BWCena::FontesDaMesa()) {
		if (!obs_source_removed(f)) {
			por(f, false);
		}
	}
	/* interface, microfone e som do computador: moram nos canais de som do programa */
	for (uint32_t canal = 1; canal <= 6; canal++) {
		OBSSourceAutoRelease f = obs_get_output_source(canal);
		if (f && (obs_source_get_output_flags(f) & OBS_SOURCE_AUDIO) && obs_source_get_type(f) == OBS_SOURCE_TYPE_INPUT) {
			por(f, true);
		}
	}
	return lista;
}

int BWMultRec::Marcados() const
{
	int n = 0;
	for (const Input &i : Inputs()) {
		n += i.marcado;
	}
	return n;
}

void BWMultRec::Marcar(const QString &uuid, bool marcar)
{
	const auto onde = std::find(marcados.begin(), marcados.end(), uuid);
	if (marcar == (onde != marcados.end())) {
		return;
	}
	if (marcar) {
		marcados.push_back(uuid);
	} else {
		marcados.erase(onde);
	}
	if (ligado) {
		if (!marcar) {
			Parar(uuid);
			if (gravadores.empty()) {
				Desligar();
			}
		} else {
			for (const Input &i : Inputs()) {
				QString erro;
				if (i.uuid == uuid && !Comecar(i, erro)) {
					emit Aviso(erro);
				}
			}
		}
	}
	obs_frontend_save();
	emit Mudou();
}

int BWMultRec::ProximoNumero() const
{
	static const QRegularExpression padrao("^MULT (\\d+) ");
	int maior = 0;
	for (const QString &nome : QDir(Pasta()).entryList({"MULT *"}, QDir::Files)) {
		const QRegularExpressionMatch m = padrao.match(nome);
		if (m.hasMatch()) {
			maior = std::max(maior, m.captured(1).toInt());
		}
	}
	return std::max(maior, numero) + 1;
}

bool BWMultRec::Comecar(const Input &input, QString &erro)
{
	if (gravadores.count(input.uuid)) {
		return true;
	}
	const QString base = QString("%1/MULT %2 - %3 - %4")
				     .arg(Pasta())
				     .arg(numero, 3, 10, QChar('0'))
				     .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss"), NomeDeArquivo(input.nome));
	const QString fim = input.soSom ? ".wav" : ".mp4";
	QString arquivo = base + fim;
	for (int i = 2; QFileInfo::exists(arquivo); i++) {
		arquivo = base + QString(" (%1)").arg(i) + fim;
	}
	auto g = std::make_unique<BWGravadorDeInput>();
	if (!g->Comecar(input, arquivo, SegundaFaixa(), Qualidade(), erro)) {
		blog(LOG_ERROR, "[BW mult rec] '%s' nao comecou", input.nome.toUtf8().constData());
		return false;
	}
	gravadores[input.uuid] = std::move(g);
	return true;
}

bool BWMultRec::Ligar(QString &erro)
{
	if (ligado) {
		return true;
	}
	if (saindo) {
		return false;
	}
	const std::vector<Input> todos = Inputs();
	if (std::none_of(todos.begin(), todos.end(), [](const Input &i) { return i.marcado; })) {
		erro = T("Marque pelo menos um input para o MULT REC.");
		return false;
	}
	if (!QDir().mkpath(Pasta())) {
		erro = T("Não consegui criar a pasta do MULT REC. Escolha outra.");
		return false;
	}
	const double livre = LivreGB(Pasta());
	if (livre >= 0.0 && livre < 3.0) {
		erro = T("Disco com menos de 3 GB livres: o MULT REC não começou.");
		return false;
	}
	numero = ProximoNumero();
	QString falhas;
	for (const Input &i : todos) {
		QString um;
		if (i.marcado && !Comecar(i, um)) {
			falhas = um;
		}
	}
	if (gravadores.empty()) {
		erro = falhas;
		return false;
	}
	if (!falhas.isEmpty()) {
		emit Aviso(falhas);
	}
	ligado = true;
	desde = QDateTime::currentMSecsSinceEpoch();
	vigia->start();
	blog(LOG_INFO, "[BW mult rec] LIGADO, rodada %d: %d input(s)", numero, int(gravadores.size()));
	emit Mudou();
	return true;
}

void BWMultRec::Parar(const QString &uuid)
{
	const auto g = gravadores.find(uuid);
	if (g == gravadores.end()) {
		return;
	}
	g->second->PedirParar();
	parando.push_back(std::move(g->second));
	gravadores.erase(g);
}

void BWMultRec::Desligar()
{
	if (!ligado) {
		return;
	}
	const int quantos = int(gravadores.size());
	while (!gravadores.empty()) {
		Parar(gravadores.begin()->first);
	}
	ligado = peloREC = false;
	blog(LOG_INFO, "[BW mult rec] DESLIGADO, rodada %d, depois de %lld s", numero, (long long)(QDateTime::currentMSecsSinceEpoch() - desde) / 1000);
	if (quantos) {
		emit Aviso(T("MULT REC %1 salvo: %2 arquivo(s).").arg(numero, 3, 10, QChar('0')).arg(quantos));
	}
	emit Mudou();
}

void BWMultRec::PararTudoEEsperar()
{
	Desligar();
	for (int i = 0; i < 300 && std::any_of(parando.begin(), parando.end(), [](const auto &g) { return g->Ativo(); }); i++) {
		os_sleep_ms(20);
	}
	for (auto &g : parando) {
		g->Forcar();
	}
	parando.clear();
	vigia->stop();
}

void BWMultRec::Vigiar()
{
	/* os arquivos fechados saem da memória; um que não fecha em 10 s é forçado (o MP4 abre mesmo assim) */
	for (auto g = parando.begin(); g != parando.end();) {
		if ((*g)->Ativo() && (*g)->ParandoHa() > 10000) {
			blog(LOG_WARNING, "[BW mult rec] '%s' nao fechou em 10 s: forcado", (*g)->nome.toUtf8().constData());
			(*g)->Forcar();
		}
		g = (*g)->Ativo() ? g + 1 : parando.erase(g);
	}
	if (!ligado) {
		if (parando.empty()) {
			vigia->stop();
		}
		return;
	}
	QString fora, motivo;
	for (const auto &g : gravadores) {
		if (obs_source_removed(g.second->fonte)) {
			fora = g.first;
			motivo = T("%1 saiu da mesa: a gravação dele foi fechada e salva.").arg(g.second->nome);
		} else if (g.second->Falhou() || (g.second->Ms() > 1500 && !g.second->Ativo())) {
			fora = g.first;
			motivo = T("MULT REC: a gravação de %1 parou. Confira o disco.").arg(g.second->nome);
			blog(LOG_ERROR, "[BW mult rec] '%s' parou sozinha", g.second->nome.toUtf8().constData());
		}
	}
	if (!fora.isEmpty()) {
		Parar(fora);
		emit Aviso(motivo);
		if (gravadores.empty()) {
			Desligar();
		}
		emit Mudou();
	}
	const double livre = LivreGB(Pasta());
	if (ligado && livre >= 0.0 && livre < 1.0) {
		Desligar();
		emit Aviso(T("Disco quase cheio: o MULT REC parou e salvou, para não derrubar o REC."));
	}
}

qint64 BWMultRec::HaQuantoMs() const
{
	return ligado ? QDateTime::currentMSecsSinceEpoch() - desde : 0;
}

QString BWMultRec::Pasta() const
{
	const char *guardada = config_get_string(obs_frontend_get_user_config(), kSecao, "MultRecPasta");
	if (guardada && *guardada) {
		return QString::fromUtf8(guardada);
	}
	QString doRec = BWRec::Motor() ? BWRec::Motor()->Pasta() : QString();
	if (doRec.isEmpty()) {
		doRec = QDir::homePath() + "/Videos";
	}
	return QDir::cleanPath(doRec + "/MULT REC");
}

bool BWMultRec::DefinirPasta(const QString &pasta, QString &erro)
{
	if (ligado) {
		erro = T("MULT REC gravando: pare para mudar a pasta.");
		return false;
	}
	if (!QDir().mkpath(pasta) || !QFileInfo(pasta).isWritable()) {
		erro = T("Não consigo gravar nessa pasta. Escolha outra.");
		return false;
	}
	config_set_string(obs_frontend_get_user_config(), kSecao, "MultRecPasta", pasta.toUtf8().constData());
	config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
	emit Mudou();
	return true;
}

bool BWMultRec::SegundaFaixa() const
{
	config_set_default_bool(obs_frontend_get_user_config(), kSecao, "MultRecSegundaFaixa", true);
	return config_get_bool(obs_frontend_get_user_config(), kSecao, "MultRecSegundaFaixa");
}

void BWMultRec::DefinirSegundaFaixa(bool sim)
{
	config_set_bool(obs_frontend_get_user_config(), kSecao, "MultRecSegundaFaixa", sim);
	config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
	emit Mudou();
}

bool BWMultRec::JuntoComOREC() const
{
	return config_get_bool(obs_frontend_get_user_config(), kSecao, "MultRecJunto");
}

void BWMultRec::DefinirJuntoComOREC(bool sim)
{
	config_set_bool(obs_frontend_get_user_config(), kSecao, "MultRecJunto", sim);
	config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
	emit Mudou();
}

int BWMultRec::Qualidade() const
{
	return std::clamp(int(config_get_int(obs_frontend_get_user_config(), kSecao, "MultRecQualidade")), 0, 1);
}

void BWMultRec::DefinirQualidade(int qual)
{
	config_set_int(obs_frontend_get_user_config(), kSecao, "MultRecQualidade", qual);
	config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
	emit Mudou();
}

/* ===================== a janela ===================== */

BWMultRecTela::BWMultRecTela(QWidget *pai) : QWidget(pai)
{
	setObjectName("bwMultRecTela");
	setAccessibleName(T("Janela MULT REC"));
	setStyleSheet(BWEstilos::Folha("bwMultRecTela"));
	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);

	QLabel *titulo = new QLabel(T("MULT REC"), this);
	titulo->setObjectName("bwTituloDaTela");
	tudo->addWidget(titulo);
	QLabel *apoio = new QLabel(T("Marque os inputs. Cada um vira um arquivo limpo, sem GC nem overlay. Ligue e desligue quando quiser, com ou sem o REC."), this);
	apoio->setObjectName("bwNota");
	apoio->setWordWrap(true);
	tudo->addWidget(apoio);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setAccessibleName(T("Inputs do MULT REC"));
	QWidget *miolo = new QWidget(rolagem);
	coluna = new QVBoxLayout(miolo);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(6);
	vazio = new QLabel(T("A mesa está vazia. Toque em + Input."), miolo);
	vazio->setObjectName("bwNota");
	coluna->addWidget(vazio);
	coluna->addStretch(1);
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	const auto botao = [this](const char *texto, const char *dica, bool marca) {
		QPushButton *b = new QPushButton(T(texto), this);
		b->setFocusPolicy(Qt::NoFocus);
		b->setCheckable(marca);
		b->setToolTip(T(dica));
		return b;
	};
	const auto rotulo = [this](const char *texto) {
		QLabel *r = new QLabel(T(texto), this);
		r->setObjectName("bwNota");
		r->setFixedWidth(70);
		return r;
	};
	QHBoxLayout *l1 = new QHBoxLayout();
	l1->setSpacing(6);
	l1->addWidget(rotulo("Pasta"));
	pasta = new QLabel(this);
	pasta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	l1->addWidget(pasta, 1);
	mudarPasta = botao("Mudar", "Escolher outra pasta", false);
	mudarPasta->setAccessibleName(T("Mudar a pasta do MULT REC"));
	QPushButton *abrir = botao("Abrir pasta", "Mostra os arquivos", false);
	l1->addWidget(mudarPasta);
	l1->addWidget(abrir);
	tudo->addLayout(l1);
	QHBoxLayout *l2 = new QHBoxLayout();
	l2->setSpacing(6);
	l2->addWidget(rotulo("Qualidade"));
	alta = botao("Alta", "Boa para editar. Arquivos maiores.", true);
	leve = botao("Leve", "Arquivos menores e menos peso na placa", true);
	l2->addWidget(alta);
	l2->addWidget(leve);
	l2->addSpacing(12);
	faixa = botao("Som do REC na 2ª faixa", "O som original do input fica na faixa 1. O do REC, na faixa 2, ajuda a sincronizar na edição.", true);
	junto = botao("Começar junto com o REC", "Liga e desliga junto com o GRAVAR", true);
	l2->addWidget(faixa);
	l2->addWidget(junto);
	l2->addStretch(1);
	tudo->addLayout(l2);

	QHBoxLayout *l3 = new QHBoxLayout();
	recado = new QLabel(this);
	recado->setObjectName("bwRecado");
	recado->setWordWrap(true);
	l3->addWidget(recado, 1);
	ligar = new QPushButton(this);
	ligar->setObjectName("bwAoVivo");
	ligar->setFocusPolicy(Qt::NoFocus);
	ligar->setMinimumWidth(200);
	l3->addWidget(ligar);
	tudo->addLayout(l3);

	BWMultRec *motor = BWMultRec::Motor();
	connect(ligar, &QPushButton::clicked, this, [this, motor]() {
		QString erro;
		if (motor->Ligado()) {
			motor->Desligar();
		} else if (!motor->Ligar(erro)) {
			recado->setProperty("erro", erro);
			QTimer::singleShot(6000, this, [this]() { recado->setProperty("erro", QString()); });
		}
		Acertar();
	});
	connect(mudarPasta, &QPushButton::clicked, this, [this, motor]() {
		const QString nova = QFileDialog::getExistingDirectory(this, T("Pasta do MULT REC"), motor->Pasta());
		QString erro;
		if (!nova.isEmpty() && !motor->DefinirPasta(nova, erro)) {
			recado->setProperty("erro", erro);
			QTimer::singleShot(6000, this, [this]() { recado->setProperty("erro", QString()); });
		}
		Acertar();
	});
	connect(abrir, &QPushButton::clicked, this, [motor]() {
		QDir().mkpath(motor->Pasta());
		QDesktopServices::openUrl(QUrl::fromLocalFile(motor->Pasta()));
	});
	connect(alta, &QPushButton::clicked, this, [motor]() { motor->DefinirQualidade(0); });
	connect(leve, &QPushButton::clicked, this, [motor]() { motor->DefinirQualidade(1); });
	connect(faixa, &QPushButton::clicked, this, [motor](bool sim) { motor->DefinirSegundaFaixa(sim); });
	connect(junto, &QPushButton::clicked, this, [motor](bool sim) { motor->DefinirJuntoComOREC(sim); });
	connect(motor, &BWMultRec::Mudou, this, &BWMultRecTela::Acertar);
	relogio = new QTimer(this);
	relogio->setInterval(500);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (isVisible()) {
			Acertar();
		}
	});
	relogio->start();
	setMinimumSize(700, 380);
	Acertar();
}

void BWMultRecTela::Abrir(QWidget *perto)
{
	if (!BWMultRec::Motor()) {
		return;
	}
	if (!gJanela) {
		gJanela = new BWJanela("multrec", T("MULT REC"), new BWMultRecTela(), perto ? perto->window() : nullptr);
	}
	gJanela->Mostrar();
	gJanela->raise();
	gJanela->activateWindow();
}

void BWMultRecTela::Acertar()
{
	BWMultRec *motor = BWMultRec::Motor();
	if (!motor) {
		return;
	}
	const std::vector<BWMultRec::Input> inputs = motor->Inputs();
	bool igual = inputs.size() == linhas.size();
	for (size_t i = 0; igual && i < inputs.size(); i++) {
		igual = inputs[i].uuid == linhas[i].uuid;
	}
	if (!igual) {
		for (Linha &l : linhas) {
			l.quadro->hide();
			l.quadro->deleteLater();
		}
		linhas.clear();
		for (const BWMultRec::Input &i : inputs) {
			Linha l;
			l.uuid = i.uuid;
			l.quadro = new QWidget(this);
			l.quadro->setObjectName("bwLado");
			l.quadro->setAttribute(Qt::WA_StyledBackground, true);
			QHBoxLayout *deitado = new QHBoxLayout(l.quadro);
			deitado->setContentsMargins(8, 6, 12, 6);
			deitado->setSpacing(10);
			l.marca = new QPushButton(l.quadro);
			l.marca->setCheckable(true);
			l.marca->setFocusPolicy(Qt::NoFocus);
			l.marca->setFixedWidth(96);
			const QString uuid = i.uuid;
			connect(l.marca, &QPushButton::toggled, this, [uuid](bool sim) { /* toggled: vale também pelo leitor de tela */
				if (BWMultRec::Motor()) {
					BWMultRec::Motor()->Marcar(uuid, sim);
				}
			});
			deitado->addWidget(l.marca);
			l.nome = new QLabel(l.quadro);
			deitado->addWidget(l.nome, 1);
			l.estado = new QLabel(l.quadro);
			l.estado->setObjectName("bwNota");
			deitado->addWidget(l.estado);
			coluna->insertWidget(coluna->count() - 1, l.quadro);
			linhas.push_back(l);
		}
	}
	vazio->setVisible(inputs.empty());
	int marcados = 0;
	const auto texto = [](auto *w, const QString &t) {
		if (w->text() != t) {
			w->setText(t);
		}
	};
	for (size_t i = 0; i < inputs.size(); i++) {
		const BWMultRec::Input &in = inputs[i];
		Linha &l = linhas[i];
		marcados += in.marcado;
		texto(l.nome, in.nome);
		l.marca->setChecked(in.marcado);
		texto(l.marca, in.marcado ? T("Grava") : T("Fora"));
		const QString dito = T("%1: %2 MULT REC").arg(in.nome, in.marcado ? T("entra no") : T("fora do"));
		if (l.marca->accessibleName() != dito) {
			l.marca->setAccessibleName(dito);
		}
		texto(l.estado, in.gravando ? T("● gravando  %1  %2").arg(Tempo(in.ms), Tamanho(in.bytes)) : (in.soSom ? T("só som, WAV") : T("imagem e som, MP4")));
		l.estado->setStyleSheet(in.gravando ? "color: #FF6B6B; font-weight: 700;" : "");
	}
	const bool ligado = motor->Ligado();
	const QString onde = QDir::toNativeSeparators(motor->Pasta());
	texto(pasta, pasta->fontMetrics().elidedText(onde, Qt::ElideMiddle, std::max(120, pasta->width())));
	pasta->setToolTip(onde);
	for (QPushButton *b : {mudarPasta, alta, leve, faixa}) {
		b->setEnabled(!ligado);
	}
	alta->setChecked(motor->Qualidade() == 0);
	leve->setChecked(motor->Qualidade() == 1);
	faixa->setChecked(motor->SegundaFaixa());
	junto->setChecked(motor->JuntoComOREC());
	texto(ligar, ligado ? T("PARAR MULT REC") : T("LIGAR MULT REC"));
	ligar->setEnabled(ligado || marcados > 0);
	if (ligar->property("ar").toBool() != ligado) {
		ligar->setProperty("ar", ligado);
		ligar->style()->unpolish(ligar);
		ligar->style()->polish(ligar);
	}
	QString frase = recado->property("erro").toString();
	if (frase.isEmpty()) {
		const double livre = LivreGB(QFileInfo::exists(motor->Pasta()) ? motor->Pasta() : QFileInfo(motor->Pasta()).path());
		const QString disco = livre >= 0 ? T(" Disco: %1 GB livres.").arg(int(livre)) : QString();
		frase = (ligado ? T("GRAVANDO %1 input(s) há %2.").arg(motor->Gravando()).arg(Tempo(motor->HaQuantoMs()))
				: (marcados ? T("%1 input(s) marcado(s).").arg(marcados) : T("Nenhum input marcado."))) +
			disco + (marcados > 4 ? T(" Mais de 4 pesa: olhe os Quadros perdidos na mesa.") : QString());
	}
	texto(recado, frase);
}
