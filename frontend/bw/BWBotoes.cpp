/******************************************************************************
    BW Estúdio ao vivo: o motor dos botões personalizados (ver BWBotoes.hpp).
******************************************************************************/
#include "BWBotoes.hpp"
#include "BWCenaPainel.hpp"
#include "BWMidia.hpp"

#include <qt-wrappers.hpp>
#include <utility/platform.hpp>

#include <util/dstr.hpp>

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>

#include <algorithm>
#include <thread>

namespace {
QPointer<BWBotoes> oMotor;
constexpr uint32_t kCanalDaImagem = 29;
constexpr uint32_t kCanalDoSom = 33;
constexpr int kSomNaMemoria = 30; /* segundos: acima disso o som toca direto do disco */

QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

QString ArquivoDosBotoes()
{
	const QString pasta = BWCenaPainel::Pasta();
	return pasta.isEmpty() ? QString() : pasta + "/modelos/botoes.json";
}

/* ---- "Tirar o preto": quanto mais escuro o ponto, mais transparente. Serve para fogo, fumaça, brilho e luz. ---- */
struct SemPreto {
	obs_source_t *fonte = nullptr;
	gs_effect_t *efeito = nullptr;
};

const char *const kEfeitoSemPreto = R"(
uniform float4x4 ViewProj;
uniform texture2d image;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	return vert_out;
}

float4 PSSemPreto(VertInOut vert_in) : TARGET
{
	float4 cor = image.Sample(def_sampler, vert_in.uv);
	/* o preto de vídeo nunca é zero: os primeiros 4% também somem */
	float3 luz = saturate((cor.rgb - 0.04) / 0.96);
	return float4(luz, max(luz.r, max(luz.g, luz.b)));
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSSemPreto(vert_in);
	}
}
)";

const char *SemPretoNome(void *)
{
	return "BW tirar o preto";
}
void *SemPretoCriar(obs_data_t *, obs_source_t *fonte)
{
	SemPreto *s = new SemPreto();
	s->fonte = fonte;
	obs_enter_graphics();
	char *erro = nullptr;
	s->efeito = gs_effect_create(kEfeitoSemPreto, "bw-sem-preto.effect", &erro);
	if (!s->efeito) {
		blog(LOG_WARNING, "[BW botoes] o desenho de tirar o preto nao pode ser montado: %s", erro ? erro : "sem motivo");
	}
	bfree(erro);
	obs_leave_graphics();
	return s;
}
void SemPretoDestruir(void *dados)
{
	SemPreto *s = static_cast<SemPreto *>(dados);
	obs_enter_graphics();
	gs_effect_destroy(s->efeito);
	obs_leave_graphics();
	delete s;
}
void SemPretoDesenhar(void *dados, gs_effect_t *)
{
	SemPreto *s = static_cast<SemPreto *>(dados);
	if (!s->efeito) {
		obs_source_skip_video_filter(s->fonte);
		return;
	}
	if (!obs_source_process_filter_begin(s->fonte, GS_RGBA, OBS_NO_DIRECT_RENDERING)) {
		return;
	}
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_end(s->fonte, s->efeito, 0, 0);
	gs_blend_state_pop();
}

void RegistrarSemPreto()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = "bw_sem_preto";
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED;
	info.get_name = SemPretoNome;
	info.create = SemPretoCriar;
	info.destroy = SemPretoDestruir;
	info.video_render = SemPretoDesenhar;
	obs_register_source(&info);
}
} // namespace

BWBotoes *BWBotoes::Instalar(QObject *dono)
{
	if (!oMotor) {
		oMotor = new BWBotoes(dono);
	}
	return oMotor;
}

BWBotoes *BWBotoes::Motor()
{
	return oMotor;
}

BWBotoes::BWBotoes(QObject *dono) : QObject(dono), vozes("Botões", kCanalDoSom)
{
	RegistrarSemPreto();
	relogio = new QTimer(this);
	relogio->setInterval(40);
	connect(relogio, &QTimer::timeout, this, &BWBotoes::Volta);
	for (int i = 0; i < MAXIMO; i++) {
		const QByteArray nome = QString("BW.Botao.%1").arg(i + 1).toUtf8();
		const QByteArray descricao = T("BW: botão %1").arg(i + 1).toUtf8();
		atalhos.push_back(obs_hotkey_register_frontend(nome.constData(), descricao.constData(), Apertou, this));
	}
	Carregar();
	obs_frontend_add_event_callback(Evento, this);
}

BWBotoes::~BWBotoes()
{
	obs_frontend_remove_event_callback(Evento, this);
	for (obs_hotkey_id id : atalhos) {
		obs_hotkey_unregister(id);
	}
}

void BWBotoes::Evento(enum obs_frontend_event evento, void *dados)
{
	BWBotoes *eu = static_cast<BWBotoes *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		if (!eu->fechando) {
			eu->Gravar(); /* o volume e as rotas moram na fonte: guarda antes de ela ir embora */
		}
		eu->fechando = true;
		eu->SoltarTudo();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		eu->fechando = false;
		if (!eu->vozes.Fonte()) {
			QFile f(ArquivoDosBotoes());
			if (f.open(QIODevice::ReadOnly)) {
				const QJsonObject tudo = QJsonDocument::fromJson(f.readAll()).object();
				OBSDataAutoRelease d = obs_data_create_from_json(QJsonDocument(tudo.value("som").toObject()).toJson().constData());
				if (d) {
					eu->vozes.Ler(d);
				}
			}
			/* a linha "Botões" só aparece em Som e em Rotas de áudio depois que o operador abre a janela uma vez */
			if (eu->vozes.Fonte()) {
				eu->vozes.Garantir();
			}
		}
		for (int i = 0; i < eu->Total(); i++) {
			eu->PreAbrir(i);
		}
		break;
	default:
		break;
	}
}

/* ----- guardar ----- */

std::vector<std::pair<QString, QString>> BWBotoes::Prontos(bool sons)
{
	if (sons) {
		return {{T("Aplausos"), "bw:aplausos.flac"}, {T("Buzina"), "bw:buzina.flac"}, {T("Tambor da piada"), "bw:tambor.flac"}, {T("Sino"), "bw:sino.flac"}};
	}
	return {{T("Corações"), "bw:coracoes.webm"}, {T("Risos"), "bw:risos.webm"}, {T("Palmas"), "bw:palmas.webm"}, {T("Confete"), "bw:confete.webm"}, {T("Fogo"), "bw:fogo.webm"}};
}

QString BWBotoes::Arquivo(const QString &guardado)
{
	if (guardado.startsWith("bw:")) {
		std::string achado;
		return GetDataFilePath(("bw/efeitos/" + guardado.mid(3)).toUtf8().constData(), achado) ? QString::fromStdString(achado) : QString();
	}
	return !guardado.isEmpty() && QFileInfo::exists(guardado) ? guardado : QString();
}

QString BWBotoes::NomeDoArquivo(const QString &guardado)
{
	for (bool sons : {true, false}) {
		for (const auto &p : Prontos(sons)) {
			if (p.second == guardado) {
				return p.first;
			}
		}
	}
	return QFileInfo(guardado).fileName();
}

void BWBotoes::DeFabrica()
{
	todos.clear();
	const auto por = [this](const char *nome, const char *cor, const char *som, const char *imagem, bool repetir = false) {
		BWPersonalizado b;
		b.nome = T(nome);
		b.cor = cor;
		b.som = som;
		b.imagem = imagem;
		b.repetir = repetir;
		todos.push_back(b);
	};
	por("Aplausos", "#B7791F", "bw:aplausos.flac", "bw:palmas.webm");
	por("Risos", "#A08410", "", "bw:risos.webm");
	por("Corações", "#B83263", "", "bw:coracoes.webm");
	por("Confete", "#6B46C1", "", "bw:confete.webm");
	por("Fogo", "#C2410C", "", "bw:fogo.webm", true);
	por("Buzina", "#1D6FA5", "bw:buzina.flac", "");
	por("Tambor da piada", "#0F766E", "bw:tambor.flac", "");
	por("Sino", "#2F7D4F", "bw:sino.flac", "");
	todos.resize(12);
}

void BWBotoes::Carregar()
{
	DeFabrica();
	QFile f(ArquivoDosBotoes());
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const QJsonObject tudo = QJsonDocument::fromJson(f.readAll()).object();
	const QJsonArray lista = tudo.value("botoes").toArray();
	if (lista.isEmpty()) {
		return;
	}
	todos.clear();
	for (const QJsonValue &v : lista) {
		if (Total() >= MAXIMO) {
			break;
		}
		const QJsonObject o = v.toObject();
		BWPersonalizado b;
		b.nome = o.value("nome").toString().left(40);
		if (QColor(o.value("cor").toString()).isValid()) {
			b.cor = o.value("cor").toString();
		}
		b.som = o.value("som").toString();
		b.imagem = o.value("imagem").toString();
		b.fundo = std::clamp(o.value("fundo").toInt(), 0, int(BWPersonalizado::TotalDeFundos) - 1);
		b.lugar = std::clamp(o.value("lugar").toInt(), 0, int(BWPersonalizado::TotalDeLugares) - 1);
		b.tamanho = std::clamp(o.value("tamanho").toInt(35), 5, 100);
		b.volume = std::clamp(o.value("volume").toInt(100), 0, 100);
		b.segundos = std::clamp(o.value("segundos").toInt(5), 1, 600);
		b.repetir = o.value("repetir").toBool();
		b.recomecar = o.value("recomecar").toBool();
		const size_t i = todos.size();
		todos.push_back(b);
		OBSDataAutoRelease d = obs_data_create_from_json(QJsonDocument(QJsonObject{{"t", o.value("atalho").toArray()}}).toJson().constData());
		OBSDataArrayAutoRelease teclas = d ? obs_data_get_array(d, "t") : nullptr;
		if (teclas && obs_data_array_count(teclas)) {
			obs_hotkey_load(atalhos[i], teclas);
		}
	}
}

void BWBotoes::Gravar()
{
	QJsonObject tudo;
	QJsonArray lista;
	for (int i = 0; i < Total(); i++) {
		const BWPersonalizado &b = todos[size_t(i)];
		QJsonObject o{{"nome", b.nome},       {"cor", b.cor},         {"som", b.som},           {"imagem", b.imagem},
			      {"fundo", b.fundo},     {"lugar", b.lugar},     {"tamanho", b.tamanho},   {"volume", b.volume},
			      {"segundos", b.segundos}, {"repetir", b.repetir}, {"recomecar", b.recomecar}};
		OBSDataAutoRelease d = obs_data_create();
		OBSDataArrayAutoRelease teclas = obs_hotkey_save(atalhos[size_t(i)]);
		if (teclas) {
			obs_data_set_array(d, "t", teclas);
			o["atalho"] = QJsonDocument::fromJson(obs_data_get_json(d)).object().value("t");
		}
		lista.append(o);
	}
	tudo["botoes"] = lista;
	const QString onde = ArquivoDosBotoes();
	if (vozes.Fonte()) {
		OBSDataAutoRelease d = obs_data_create();
		vozes.Escrever(d);
		tudo["som"] = QJsonDocument::fromJson(obs_data_get_json(d)).object();
	} else {
		QFile velho(onde);
		if (velho.open(QIODevice::ReadOnly)) {
			tudo["som"] = QJsonDocument::fromJson(velho.readAll()).object().value("som");
		}
	}
	QSaveFile f(onde);
	if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(tudo).toJson()) <= 0 || !f.commit()) {
		blog(LOG_WARNING, "[BW botoes] nao foi possivel guardar os botoes");
	}
}

/* sons curtos ficam abertos na memória: o toque sai na hora */
void BWBotoes::PreAbrir(int qual)
{
	const QString guardado = todos[size_t(qual)].som;
	const QString arquivo = Arquivo(guardado);
	if (arquivo.isEmpty() || prontos.contains(guardado)) {
		return;
	}
	prontos.insert(guardado, nullptr);
	QPointer<BWBotoes> eu(this);
	std::thread([eu, guardado, arquivo]() {
		std::shared_ptr<const BWSomPronto> som = BWVozes::Abrir(arquivo, kSomNaMemoria);
		QMetaObject::invokeMethod(qApp, [eu, guardado, som]() {
			if (eu) {
				eu->prontos.insert(guardado, som);
			}
		}, Qt::QueuedConnection);
	}).detach();
}

void BWBotoes::Mudar(int qual, const BWPersonalizado &novo)
{
	if (qual < 0 || qual >= Total()) {
		return;
	}
	const bool outroArquivo = todos[size_t(qual)].som != novo.som || todos[size_t(qual)].imagem != novo.imagem;
	if (outroArquivo) {
		Parar(qual);
	}
	todos[size_t(qual)] = novo;
	PreAbrir(qual);
	Gravar();
	emit Mudou();
}

void BWBotoes::Preparar()
{
	if (!fechando && vozes.Garantir()) {
		Gravar();
	}
}

bool BWBotoes::Acrescentar()
{
	if (Total() >= MAXIMO) {
		return false;
	}
	todos.push_back(BWPersonalizado());
	Gravar();
	emit Mudou();
	return true;
}

void BWBotoes::Trocar(int a, int b)
{
	if (a < 0 || b < 0 || a >= Total() || b >= Total() || a == b) {
		return;
	}
	Parar(a);
	Parar(b);
	std::swap(todos[size_t(a)], todos[size_t(b)]);
	Gravar();
	emit Mudou();
}

/* ----- atalhos ----- */

namespace {
struct Ligacao {
	obs_hotkey_id id;
	obs_key_combination_t teclas = {0, OBS_KEY_NONE};
	bool tem = false;
};
Ligacao TeclasDe(obs_hotkey_id id)
{
	Ligacao l = {id};
	obs_enum_hotkey_bindings(
		[](void *dados, size_t, obs_hotkey_binding_t *b) {
			Ligacao *l = static_cast<Ligacao *>(dados);
			if (obs_hotkey_binding_get_hotkey_id(b) == l->id) {
				l->teclas = obs_hotkey_binding_get_key_combination(b);
				l->tem = l->teclas.key != OBS_KEY_NONE;
				return !l->tem;
			}
			return true;
		},
		&l);
	return l;
}
} // namespace

QString BWBotoes::Atalho(int qual) const
{
	const Ligacao l = TeclasDe(atalhos[size_t(qual)]);
	if (!l.tem) {
		return QString();
	}
	DStr texto;
	obs_key_combination_to_str(l.teclas, texto);
	return QT_UTF8(texto->array ? texto->array : "");
}

int BWBotoes::DefinirAtalho(int qual, obs_key_combination_t teclas)
{
	const bool apagar = teclas.key == OBS_KEY_NONE;
	for (int i = 0; !apagar && i < Total(); i++) {
		const Ligacao l = TeclasDe(atalhos[size_t(i)]);
		if (i != qual && l.tem && l.teclas.key == teclas.key && l.teclas.modifiers == teclas.modifiers) {
			return i;
		}
	}
	obs_hotkey_load_bindings(atalhos[size_t(qual)], &teclas, apagar ? 0 : 1);
	Gravar();
	emit Mudou();
	return -1;
}

/* roda na linha dos atalhos: passa o pedido para a linha da tela */
void BWBotoes::Apertou(void *dados, obs_hotkey_id id, obs_hotkey_t *, bool apertado)
{
	if (!apertado) {
		return;
	}
	BWBotoes *eu = static_cast<BWBotoes *>(dados);
	QMetaObject::invokeMethod(eu, [eu, id]() {
		const auto achado = std::find(eu->atalhos.begin(), eu->atalhos.end(), id);
		const int qual = int(achado - eu->atalhos.begin());
		if (achado != eu->atalhos.end() && qual < eu->Total()) {
			eu->Tocar(qual);
		}
	}, Qt::QueuedConnection);
}

/* ----- tocar ----- */

OBSSource BWBotoes::Abrir(const BWPersonalizado &b, bool repetir)
{
	const QString arquivo = Arquivo(b.imagem);
	if (arquivo.isEmpty()) {
		return nullptr;
	}
	OBSSource nova;
	if (BWMidia::TipoDoArquivo(arquivo) == BWMidia::Imagem) {
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_string(ajustes, "file", QT_TO_UTF8(arquivo));
		OBSSourceAutoRelease figura = obs_source_create_private("image_source", "bw-botao", ajustes);
		nova = figura.Get();
	} else {
		nova = BWVozes::Tocadora(arquivo, repetir, true);
	}
	if (nova && b.fundo != BWPersonalizado::ComoEsta) {
		OBSSourceAutoRelease filtro =
			obs_source_create_private(b.fundo == BWPersonalizado::TirarPreto ? "bw_sem_preto" : "chroma_key_filter_v2", "bw-fundo", nullptr);
		if (filtro) {
			obs_source_filter_add(nova, filtro);
		}
	}
	return nova;
}

bool BWBotoes::PorNaTela(int qual, const BWPersonalizado &b)
{
	Ativo &a = ativos[qual];
	a.imagem = Abrir(b, b.repetir);
	if (!a.imagem) {
		return false;
	}
	a.figura = strcmp(obs_source_get_unversioned_id(a.imagem), "image_source") == 0;
	if (!cena) {
		OBSSceneAutoRelease nova = obs_scene_create_private("bw-botoes");
		cena = nova.Get();
	}
	struct obs_video_info video = {};
	obs_get_video_info(&video);
	const float w = float(video.base_width), h = float(video.base_height);
	obs_sceneitem_t *item = obs_scene_add(cena, a.imagem);
	if (!item) {
		return false;
	}
	a.item = item;
	const float parte = b.lugar == BWPersonalizado::TelaInteira ? 1.0f : float(b.tamanho) / 100.0f;
	const float margem = b.lugar >= BWPersonalizado::CimaEsquerda ? h * 0.03f : 0.0f;
	struct obs_transform_info onde = {};
	onde.scale.x = onde.scale.y = 1.0f;
	onde.bounds_type = OBS_BOUNDS_SCALE_INNER;
	onde.bounds.x = w * parte;
	onde.bounds.y = h * parte;
	const bool esquerda = b.lugar == BWPersonalizado::CimaEsquerda || b.lugar == BWPersonalizado::BaixoEsquerda;
	const bool direita = b.lugar == BWPersonalizado::CimaDireita || b.lugar == BWPersonalizado::BaixoDireita;
	const bool cima = b.lugar == BWPersonalizado::CimaEsquerda || b.lugar == BWPersonalizado::CimaDireita;
	const bool baixo = b.lugar == BWPersonalizado::BaixoEsquerda || b.lugar == BWPersonalizado::BaixoDireita;
	const uint32_t lado = (esquerda ? OBS_ALIGN_LEFT : (direita ? OBS_ALIGN_RIGHT : OBS_ALIGN_CENTER)) |
			      (cima ? OBS_ALIGN_TOP : (baixo ? OBS_ALIGN_BOTTOM : OBS_ALIGN_CENTER));
	onde.alignment = onde.bounds_alignment = lado;
	onde.pos.x = esquerda ? margem : (direita ? w - margem : w / 2);
	onde.pos.y = cima ? margem : (baixo ? h - margem : h / 2);
	obs_sceneitem_set_info2(item, &onde);
	obs_sceneitem_set_scale_filter(item, OBS_SCALE_BICUBIC);
	OBSSourceAutoRelease some = obs_source_create_private("fade_transition", "bw-some", nullptr);
	if (some) {
		obs_sceneitem_set_transition(item, false, some);
		obs_sceneitem_set_transition_duration(item, false, 250);
	}
	naTela++;
	obs_set_output_source(kCanalDaImagem, obs_scene_get_source(cena));
	return true;
}

void BWBotoes::TirarDaTela(OBSSceneItem item)
{
	if (!item) {
		return;
	}
	obs_sceneitem_set_visible(item, false);
	QTimer::singleShot(300, this, [this, item]() {
		if (!cena) {
			return;
		}
		obs_sceneitem_remove(item);
		if (--naTela <= 0) {
			naTela = 0;
			obs_set_output_source(kCanalDaImagem, nullptr);
			cena = nullptr;
		}
	});
}

void BWBotoes::Tocar(int qual)
{
	if (qual < 0 || qual >= Total() || fechando) {
		return;
	}
	const BWPersonalizado b = todos[size_t(qual)];
	if (Tocando(qual)) {
		Parar(qual);
		if (!b.recomecar) {
			return;
		}
	}
	if (b.Vazio()) {
		return;
	}
	Ativo &a = ativos[qual];
	a.comecou = QDateTime::currentMSecsSinceEpoch();
	const float volume = float(b.volume) / 100.0f;
	bool faltou = false;
	if (!b.imagem.isEmpty()) {
		if (PorNaTela(qual, b)) {
			if (!a.figura) {
				a.somDaImagem = vozes.Por(a.imagem, volume, 0);
			}
		} else {
			faltou = true;
		}
	}
	if (!b.som.isEmpty()) {
		const auto pronto = prontos.value(b.som);
		const QString arquivo = Arquivo(b.som);
		if (pronto) {
			a.som = vozes.Por(pronto, volume, b.repetir);
			a.duraMs = pronto->duracaoMs();
		} else if (!arquivo.isEmpty()) {
			a.som = vozes.Por(BWVozes::Tocadora(arquivo, b.repetir, true), volume, 0);
		} else {
			faltou = true;
		}
	}
	blog(LOG_INFO, "[BW botoes] botao %d: som %s, imagem %s", qual + 1, a.som ? "tocando" : "nao tem", a.item ? "na tela" : "nao tem");
	if (!a.som && !a.item) {
		ativos.remove(qual);
	}
	if (faltou) {
		emit Aviso(T("%1: o arquivo não está neste computador.").arg(b.nome));
	}
	relogio->start();
	emit Mudou();
}

void BWBotoes::Parar(int qual)
{
	if (!Tocando(qual)) {
		return;
	}
	Ativo a = ativos.take(qual);
	BWVozes::Tirar(a.som, 200);
	BWVozes::Tirar(a.somDaImagem, 200);
	TirarDaTela(a.item);
	blog(LOG_INFO, "[BW botoes] botao %d: parou", qual + 1);
	emit Mudou();
}

void BWBotoes::PararTudo()
{
	const QList<int> quais = ativos.keys();
	for (int q : quais) {
		Parar(q);
	}
}

double BWBotoes::Andamento(int qual) const
{
	const auto a = ativos.constFind(qual);
	if (a == ativos.constEnd()) {
		return -1;
	}
	const BWPersonalizado &b = todos[size_t(qual)];
	const qint64 ja = QDateTime::currentMSecsSinceEpoch() - a->comecou;
	qint64 total = a->duraMs;
	if (a->figura) {
		total = std::max<qint64>(total, qint64(b.segundos) * 1000);
	} else if (a->imagem) {
		total = std::max<qint64>(total, obs_source_media_get_duration(a->imagem));
	}
	if (!total && a->som) {
		total = obs_source_media_get_duration(BWVozes::Midia(a->som));
	}
	return total > 0 ? (b.repetir ? double(ja % total) / double(total) : std::min(1.0, double(ja) / double(total))) : -1;
}

/* o que acabou sozinho sai sozinho */
void BWBotoes::Volta()
{
	const qint64 agora = QDateTime::currentMSecsSinceEpoch();
	const QList<int> quais = ativos.keys();
	bool mudou = false;
	for (int q : quais) {
		Ativo &a = ativos[q];
		const BWPersonalizado &b = todos[size_t(q)];
		if (a.item && !b.repetir) {
			const obs_media_state estado = a.figura ? OBS_MEDIA_STATE_NONE : obs_source_media_get_state(a.imagem);
			a.viuTocar = a.viuTocar || estado == OBS_MEDIA_STATE_PLAYING;
			const bool acabou = a.figura ? agora - a.comecou >= qint64(b.segundos) * 1000
						     : (estado == OBS_MEDIA_STATE_ENDED && (a.viuTocar || agora - a.comecou > 5000));
			if (acabou) {
				TirarDaTela(a.item);
				a.item = nullptr;
			}
		}
		if (a.som && BWVozes::Acabou(a.som)) {
			a.som.reset();
		}
		if (!a.item && !a.som) {
			ativos.remove(q);
			mudou = true;
		}
	}
	if (ativos.isEmpty()) {
		relogio->stop();
	}
	if (mudou) {
		emit Mudou();
	}
}

void BWBotoes::SoltarTudo()
{
	relogio->stop();
	ativos.clear();
	OBSSourceAutoRelease la = obs_get_output_source(kCanalDaImagem);
	if (cena && la.Get() == obs_scene_get_source(cena)) {
		obs_set_output_source(kCanalDaImagem, nullptr);
	}
	cena = nullptr;
	naTela = 0;
	vozes.Soltar();
}
