/******************************************************************************
    BW Estúdio ao vivo: nome e cargo, logo e cronômetro (ver BWCamadas.hpp).
******************************************************************************/
#include "BWCamadas.hpp"

#include <qt-wrappers.hpp>
#include <widgets/OBSQTDisplay.hpp>

#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

BWCamadas *motorDasCamadas = nullptr;

/* Ordem das camadas (canais de saída): 0 programa · 20 PIP · 21 nome e cargo · 22 logo e cronômetro · 30 vinheta */
const uint32_t CANAL_DO_NOME = 21;
const uint32_t CANAL_DO_LOGO = 22;

/* cores no formato do programa (0xAABBGGRR) */
const long long COR_DA_BARRA = 0xFF1C1410LL; /* azul bem escuro (16, 20, 28) */
const long long COR_DA_FAIXA = 0xFF47B5FFLL; /* âmbar (255, 181, 71) */

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

OBSSource Cor(const char *nome, long long cor)
{
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_int(ajustes, "color", cor);
	obs_data_set_int(ajustes, "width", 16);
	obs_data_set_int(ajustes, "height", 16);
	OBSSourceAutoRelease nova = obs_source_create_private("color_source", nome, ajustes);
	return nova.Get();
}

OBSSource Texto(const char *nome, int tamanho, bool negrito)
{
	OBSDataAutoRelease ajustes = obs_data_create();
	OBSDataAutoRelease letra = obs_data_create();
	obs_data_set_string(letra, "face", "Segoe UI");
	obs_data_set_int(letra, "size", tamanho);
	obs_data_set_int(letra, "flags", negrito ? 1 : 0);
	obs_data_set_obj(ajustes, "font", letra);
	obs_data_set_string(ajustes, "text", " ");
	obs_data_set_int(ajustes, "color", 0xFFFFFF);
	obs_data_set_int(ajustes, "opacity", 100);
	const char *tipo = obs_get_latest_input_type_id("text_gdiplus");
	OBSSourceAutoRelease nova = obs_source_create_private(tipo ? tipo : "text_gdiplus", nome, ajustes);
	return nova.Get();
}

void Escreva(obs_source_t *texto, const QString &frase)
{
	if (!texto) {
		return;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_string(ajustes, "text", frase.isEmpty() ? " " : QT_TO_UTF8(frase));
	obs_source_update(texto, ajustes);
}

void Lugar(obs_sceneitem_t *item, float x, float y, float largura, float altura, bool esticar)
{
	if (!item) {
		return;
	}
	struct vec2 lugar, caixa;
	vec2_set(&lugar, x, y);
	vec2_set(&caixa, largura, altura);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds_type(item, esticar ? OBS_BOUNDS_STRETCH : OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(item, esticar ? OBS_ALIGN_CENTER : (OBS_ALIGN_LEFT | OBS_ALIGN_CENTER));
	obs_sceneitem_set_bounds(item, &caixa);
	obs_sceneitem_set_pos(item, &lugar);
	obs_sceneitem_defer_update_end(item);
}

} // namespace

BWCamadas *BWCamadas::Instalar(QObject *dono)
{
	if (!motorDasCamadas) {
		motorDasCamadas = new BWCamadas(dono);
	}
	return motorDasCamadas;
}

BWCamadas *BWCamadas::Motor()
{
	return motorDasCamadas;
}

BWCamadas::BWCamadas(QObject *dono) : QObject(dono)
{
	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (contando && RestamMs() <= 0) {
			/* chegou a zero: para em 00:00 */
			contando = false;
			restavam = 0;
			blog(LOG_INFO, "[BW camadas] cronometro chegou a zero");
			relogio->stop();
		}
		Escrever();
	});
	/* 3.16: entrada e saída animadas do nome (300 ms), e o prazo do "tempo no ar" */
	animacao = new QTimer(this);
	animacao->setInterval(16);
	connect(animacao, &QTimer::timeout, this, [this]() { PassoDaAnimacao(); });
	prazo = new QTimer(this);
	prazo->setSingleShot(true);
	connect(prazo, &QTimer::timeout, this, [this]() {
		if (nomeNoAr) {
			blog(LOG_INFO, "[BW camadas] tempo no ar do nome acabou (%d s): sai sozinho", tempoNoAr);
			PorNome(false);
		}
	});
	obs_frontend_add_event_callback(BWCamadas::Evento, this);
	obs_frontend_add_save_callback(BWCamadas::Guardar, this);
}

BWCamadas::~BWCamadas()
{
	obs_frontend_remove_event_callback(BWCamadas::Evento, this);
	obs_frontend_remove_save_callback(BWCamadas::Guardar, this);
	if (motorDasCamadas == this) {
		motorDasCamadas = nullptr;
	}
}

QString BWCamadas::NomeDoCanto(int canto)
{
	switch (canto) {
	case 0:
		return T("em cima, à esquerda");
	case 1:
		return T("em cima, à direita");
	case 2:
		return T("embaixo, à esquerda");
	default:
		return T("embaixo, à direita");
	}
}

void BWCamadas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWCamadas *eu = static_cast<BWCamadas *>(dados);
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		eu->Desmontar();
		emit eu->Mudou();
	}
}

/* Salvo com o evento: as pessoas, o logo e os minutos. Nada volta no ar sozinho ao abrir. */
void BWCamadas::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWCamadas *eu = static_cast<BWCamadas *>(ponteiro);
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const Pessoa &p : eu->pessoas) {
			OBSDataAutoRelease um = obs_data_create();
			obs_data_set_string(um, "nome", QT_TO_UTF8(p.nome));
			obs_data_set_string(um, "cargo", QT_TO_UTF8(p.cargo));
			obs_data_array_push_back(lista, um);
		}
		obs_data_set_array(meu, "pessoas", lista);
		obs_data_set_int(meu, "atual", eu->atual);
		obs_data_set_string(meu, "logo", QT_TO_UTF8(eu->logo));
		obs_data_set_int(meu, "canto_do_logo", eu->cantoDoLogo);
		obs_data_set_int(meu, "tamanho_do_logo", eu->tamanhoDoLogo);
		obs_data_set_int(meu, "minutos", eu->minutos);
		obs_data_set_int(meu, "modelo", eu->modelo);
		obs_data_set_int(meu, "entrada", eu->entrada);
		obs_data_set_int(meu, "tempo_no_ar", eu->tempoNoAr);
		obs_data_set_obj(dados, "bw_camadas", meu);
		return;
	}

	eu->Desmontar();
	eu->pessoas.clear();
	eu->atual = -1;
	eu->logo.clear();
	eu->cantoDoLogo = 1;
	eu->tamanhoDoLogo = 15;
	eu->minutos = 5;
	eu->modelo = 0;
	eu->entrada = 0;
	eu->tempoNoAr = 0;
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_camadas");
	if (meu) {
		OBSDataArrayAutoRelease lista = obs_data_get_array(meu, "pessoas");
		const size_t quantas = lista ? obs_data_array_count(lista) : 0;
		for (size_t i = 0; i < quantas; i++) {
			OBSDataAutoRelease um = obs_data_array_item(lista, i);
			eu->pessoas.append(Pessoa{QT_UTF8(obs_data_get_string(um, "nome")), QT_UTF8(obs_data_get_string(um, "cargo"))});
		}
		const int a = int(obs_data_get_int(meu, "atual"));
		eu->atual = a >= 0 && a < eu->pessoas.size() ? a : (eu->pessoas.isEmpty() ? -1 : 0);
		eu->logo = QT_UTF8(obs_data_get_string(meu, "logo"));
		const int c = int(obs_data_get_int(meu, "canto_do_logo"));
		eu->cantoDoLogo = obs_data_has_user_value(meu, "canto_do_logo") && c >= 0 && c <= 3 ? c : 1;
		const int t = int(obs_data_get_int(meu, "tamanho_do_logo"));
		eu->tamanhoDoLogo = (t == 10 || t == 20) ? t : 15;
		const int m = int(obs_data_get_int(meu, "minutos"));
		eu->minutos = m >= 1 && m <= 180 ? m : 5;
		eu->modelo = std::clamp(int(obs_data_get_int(meu, "modelo")), 0, 1);
		eu->entrada = std::clamp(int(obs_data_get_int(meu, "entrada")), 0, 2);
		const int tempo = int(obs_data_get_int(meu, "tempo_no_ar"));
		eu->tempoNoAr = (tempo == 8 || tempo == 15 || tempo == 30) ? tempo : 0;
	}
	eu->contando = false;
	eu->restavam = qint64(eu->minutos) * 60000;
	if (eu->previa) {
		eu->Montar();
	}
	emit eu->Mudou();
}

void BWCamadas::Montar()
{
	if (cenaNome && cenaLogo) {
		return;
	}
	struct obs_video_info tela = {};
	obs_get_video_info(&tela);
	const int altura = tela.base_height ? int(tela.base_height) : 720;

	OBSSceneAutoRelease c21 = obs_scene_create_private("BW nome e cargo");
	OBSSceneAutoRelease c22 = obs_scene_create_private("BW logo e cronometro");
	if (!c21 || !c22) {
		blog(LOG_ERROR, "[BW camadas] nao consegui criar as camadas");
		return;
	}
	barra = Cor("BW barra do nome", COR_DA_BARRA);
	faixa = Cor("BW faixa do nome", COR_DA_FAIXA);
	/* letra desenhada grande e reduzida pela caixa: nome comprido encolhe em vez de sair da barra */
	textoNome = Texto("BW nome", altura / 9, true);
	textoCargo = Texto("BW cargo", altura / 14, false);
	itemBarra = obs_scene_add(c21, barra);
	itemFaixa = obs_scene_add(c21, faixa);
	itemNome = obs_scene_add(c21, textoNome);
	itemCargo = obs_scene_add(c21, textoCargo);

	OBSDataAutoRelease ajustesDoLogo = obs_data_create();
	obs_data_set_string(ajustesDoLogo, "file", QT_TO_UTF8(logo));
	obs_data_set_bool(ajustesDoLogo, "unload", false);
	OBSSourceAutoRelease imagem = obs_source_create_private("image_source", "BW logo", ajustesDoLogo);
	imagemDoLogo = imagem.Get();
	fundoDoCrono = Cor("BW fundo do cronometro", COR_DA_BARRA);
	textoDoCrono = Texto("BW cronometro", altura / 9, true);
	itemLogo = imagemDoLogo ? obs_scene_add(c22, imagemDoLogo) : nullptr;
	itemFundo = obs_scene_add(c22, fundoDoCrono);
	itemCrono = obs_scene_add(c22, textoDoCrono);
	if (itemLogo) {
		obs_sceneitem_set_scale_filter(itemLogo, OBS_SCALE_AREA);
	}
	{
		std::lock_guard<std::mutex> guarda(trava);
		cenaNome = obs_scene_get_source(c21);
		cenaLogo = obs_scene_get_source(c22);
	}
	escrito.clear();
	Arrumar();
	Escrever();
}

void BWCamadas::Desmontar()
{
	obs_set_output_source(CANAL_DO_NOME, nullptr);
	obs_set_output_source(CANAL_DO_LOGO, nullptr);
	camada21NoAr = false;
	camada22NoAr = false;
	if (nomeNoAr || logoNoAr || cronoNoAr) {
		blog(LOG_INFO, "[BW camadas] tudo fora do ar (evento fechando)");
	}
	nomeNoAr = logoNoAr = cronoNoAr = false;
	contando = false;
	relogio->stop();
	animacao->stop();
	prazo->stop();
	fora = 0.0f;
	saindo = false;
	filtroDaFusao = nullptr;
	itemBarra = itemFaixa = itemNome = itemCargo = itemLogo = itemFundo = itemCrono = nullptr;
	barra = faixa = textoNome = textoCargo = imagemDoLogo = fundoDoCrono = textoDoCrono = nullptr;
	{
		std::lock_guard<std::mutex> guarda(trava);
		cenaNome = nullptr;
		cenaLogo = nullptr;
	}
}

/* Lugares, em pontos da tela do programa:
 * nome e cargo: barra de 46% da largura por 15% da altura, a 5% da esquerda e a 78% do alto, com uma faixa âmbar à esquerda;
 * logo: no canto escolhido, com margem de 3% da largura;
 * cronômetro: em cima, no meio, 16% da largura por 9% da altura. */
void BWCamadas::Arrumar()
{
	struct obs_video_info tela = {};
	if (!obs_get_video_info(&tela) || !tela.base_width || !tela.base_height) {
		return;
	}
	const float L = float(tela.base_width), A = float(tela.base_height);

	/* 3.16: dois modelos. Barra: 46% da largura, a 5% da esquerda. Faixa inteira: de um lado ao outro da tela.
	 * Na entrada e na saída por Deslizar, tudo desce junto ("fora" de 0 a 1 leva a barra para baixo da tela). */
	const bool inteira = modelo == 1;
	const float ba = A * (inteira ? 0.14f : 0.15f);
	/* todo fora = o alto da barra na beira de baixo da tela: a barra aparece no primeiro quadro da entrada e o
	 * caminho inteiro é visto (antes ela começava mais embaixo e quase metade do tempo se passava fora da tela) */
	const float lugar = A * (inteira ? 0.80f : 0.78f);
	const float desce = (entrada == 0) ? fora * (A - lugar) : 0.0f;
	const float bx = inteira ? 0.0f : L * 0.05f, by = lugar + desce, bl = inteira ? L : L * 0.46f;
	Lugar(itemBarra, bx, by, bl, ba, true);
	Lugar(itemFaixa, bx, by, L * (inteira ? 0.012f : 0.008f), ba, true);
	const bool temCargo = atual >= 0 && atual < pessoas.size() && !pessoas.at(atual).cargo.trimmed().isEmpty();
	const float tx = bx + L * (inteira ? 0.05f : 0.022f), tl = bl - L * (inteira ? 0.10f : 0.034f);
	if (temCargo) {
		Lugar(itemNome, tx, by + ba * 0.08f, tl, ba * 0.50f, false);
		Lugar(itemCargo, tx, by + ba * 0.58f, tl, ba * 0.34f, false);
	} else {
		Lugar(itemNome, tx, by + ba * 0.22f, tl, ba * 0.56f, false);
	}
	if (itemCargo) {
		obs_sceneitem_set_visible(itemCargo, temCargo);
	}

	const float margem = L * 0.03f, ll = L * float(tamanhoDoLogo) / 100.0f, la = A * float(tamanhoDoLogo) / 100.0f;
	const bool esquerda = cantoDoLogo == 0 || cantoDoLogo == 2, emCima = cantoDoLogo == 0 || cantoDoLogo == 1;
	if (itemLogo) {
		struct vec2 lugar, caixa;
		vec2_set(&lugar, esquerda ? margem : L - margem - ll, emCima ? margem : A - margem - la);
		vec2_set(&caixa, ll, la);
		obs_sceneitem_defer_update_begin(itemLogo);
		obs_sceneitem_set_alignment(itemLogo, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		obs_sceneitem_set_bounds_type(itemLogo, OBS_BOUNDS_SCALE_INNER);
		/* o logo encosta no canto escolhido, dentro da caixa */
		obs_sceneitem_set_bounds_alignment(itemLogo, (esquerda ? OBS_ALIGN_LEFT : OBS_ALIGN_RIGHT) |
								     (emCima ? OBS_ALIGN_TOP : OBS_ALIGN_BOTTOM));
		obs_sceneitem_set_bounds(itemLogo, &caixa);
		obs_sceneitem_set_pos(itemLogo, &lugar);
		obs_sceneitem_defer_update_end(itemLogo);
	}
	const float cl = L * 0.16f, ca = A * 0.09f, cx = (L - cl) / 2.0f, cy = A * 0.04f;
	Lugar(itemFundo, cx, cy, cl, ca, true);
	if (itemCrono) {
		struct vec2 lugar, caixa;
		vec2_set(&lugar, cx + cl * 0.10f, cy + ca * 0.10f);
		vec2_set(&caixa, cl * 0.80f, ca * 0.80f);
		obs_sceneitem_defer_update_begin(itemCrono);
		obs_sceneitem_set_alignment(itemCrono, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		obs_sceneitem_set_bounds_type(itemCrono, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(itemCrono, OBS_ALIGN_CENTER);
		obs_sceneitem_set_bounds(itemCrono, &caixa);
		obs_sceneitem_set_pos(itemCrono, &lugar);
		obs_sceneitem_defer_update_end(itemCrono);
	}

	/* Na camada 22 moram o logo e o cronômetro. Com um deles no ar, só aparece o que está ligado.
	 * Com os dois fora do ar, a telinha da janela mostra os dois, para ver como vai ficar. */
	const bool algumNoAr = logoNoAr || cronoNoAr;
	if (itemLogo) {
		obs_sceneitem_set_visible(itemLogo, algumNoAr ? logoNoAr : !logo.isEmpty());
	}
	if (itemFundo) {
		obs_sceneitem_set_visible(itemFundo, algumNoAr ? cronoNoAr : true);
	}
	if (itemCrono) {
		obs_sceneitem_set_visible(itemCrono, algumNoAr ? cronoNoAr : true);
	}
}

qint64 BWCamadas::RestamMs() const
{
	if (!contando) {
		return restavam;
	}
	const qint64 r = restavam - (QDateTime::currentMSecsSinceEpoch() - comecou);
	return r > 0 ? r : 0;
}

QString BWCamadas::Relogio() const
{
	/* arredonda para cima: mostra 05:00 até completar o primeiro segundo e só chega a 00:00 no fim */
	const qint64 segundos = (RestamMs() + 999) / 1000;
	return QString("%1:%2").arg(segundos / 60, 2, 10, QChar('0')).arg(segundos % 60, 2, 10, QChar('0'));
}

/* põe nos textos o que deve estar escrito agora (só mexe na fonte quando muda) */
void BWCamadas::Escrever()
{
	QString nome, cargo;
	if (atual >= 0 && atual < pessoas.size()) {
		nome = pessoas.at(atual).nome;
		cargo = pessoas.at(atual).cargo;
	}
	const QString hora = Relogio();
	const QString tudo = nome + '\n' + cargo + '\n' + hora;
	if (tudo == escrito) {
		return;
	}
	const QStringList antes = escrito.split('\n');
	if (antes.size() != 3 || antes.at(0) != nome) {
		Escreva(textoNome, nome);
	}
	if (antes.size() != 3 || antes.at(1) != cargo) {
		Escreva(textoCargo, cargo);
	}
	if (antes.size() != 3 || antes.at(2) != hora) {
		Escreva(textoDoCrono, hora);
	}
	escrito = tudo;
	emit Mudou();
}

/* liga e desliga os canais de saída conforme o que está no ar */
void BWCamadas::Canais()
{
	Arrumar();
	/* 3.16: enquanto o nome está saindo com animação, o canal continua ligado até ela terminar */
	const bool nomeNoCanal = nomeNoAr || (saindo && animacao->isActive());
	obs_set_output_source(CANAL_DO_NOME, nomeNoCanal ? cenaNome.Get() : nullptr);
	camada21NoAr = nomeNoCanal;
	const bool c22 = logoNoAr || cronoNoAr;
	obs_set_output_source(CANAL_DO_LOGO, c22 ? cenaLogo.Get() : nullptr);
	camada22NoAr = c22;
}

void BWCamadas::Adicionar(const QString &nome, const QString &cargo)
{
	if (nome.trimmed().isEmpty()) {
		return;
	}
	pessoas.append(Pessoa{nome.trimmed(), cargo.trimmed()});
	if (atual < 0) {
		atual = 0;
		Arrumar();
		Escrever();
	}
	blog(LOG_INFO, "[BW camadas] nome e cargo: %d na lista", int(pessoas.size()));
	emit Mudou();
}

void BWCamadas::Tirar(int indice)
{
	if (indice < 0 || indice >= pessoas.size()) {
		return;
	}
	if (indice == atual && nomeNoAr) {
		emit Aviso(T("Esse nome está no ar. Tire do ar antes de apagar da lista."));
		return;
	}
	pessoas.removeAt(indice);
	if (indice < atual) {
		atual--;
	} else if (indice == atual) {
		atual = pessoas.isEmpty() ? -1 : std::min(atual, int(pessoas.size()) - 1);
	}
	Arrumar();
	Escrever();
	emit Mudou();
}

void BWCamadas::Escolher(int indice)
{
	if (indice < 0 || indice >= pessoas.size() || indice == atual) {
		return;
	}
	atual = indice;
	if (nomeNoAr && itemNome && itemCargo) {
		/* 3.16: com o GC no ar, a troca não pode mostrar o nome novo com o cargo velho. Os dois textos somem, são
		 * escritos, e voltam juntos uns quadros depois (a barra continua no ar o tempo todo). */
		obs_sceneitem_set_visible(itemNome, false);
		obs_sceneitem_set_visible(itemCargo, false);
		Escrever();
		QTimer::singleShot(90, this, [this]() {
			if (itemNome) {
				obs_sceneitem_set_visible(itemNome, true);
			}
			Arrumar(); /* o cargo volta visível só se a pessoa tem cargo */
		});
		blog(LOG_INFO, "[BW camadas] nome trocado com o nome no ar: pessoa %d de %d (os dois textos trocados juntos)", atual + 1,
		     int(pessoas.size()));
		emit Mudou();
		return;
	}
	Arrumar();
	Escrever();
	if (nomeNoAr) {
		blog(LOG_INFO, "[BW camadas] nome trocado com o nome no ar: pessoa %d de %d", atual + 1, int(pessoas.size()));
	}
	emit Mudou();
}

bool BWCamadas::PorNome(bool sim)
{
	if (sim == nomeNoAr) {
		return true;
	}
	if (sim) {
		if (atual < 0 || atual >= pessoas.size()) {
			emit Aviso(T("Escreva um nome antes. Nada foi para o ar."));
			return false;
		}
		Montar();
		if (!cenaNome) {
			return false;
		}
	}
	nomeNoAr = sim;
	Escrever();
	/* 3.16: entrada e saída. Seco: liga e desliga o canal de uma vez. Deslizar e Fusão: 300 ms; na saída o canal só é
	 * desligado quando a animação termina. O estado "no ar" muda já: é o que os botões mostram. */
	prazo->stop();
	if (entrada == 2) {
		animacao->stop();
		fora = 0.0f;
		saindo = false;
		PorOpacidade(1.0f);
		Canais();
	} else {
		Animar(sim);
	}
	if (sim && tempoNoAr > 0) {
		prazo->start(tempoNoAr * 1000);
	}
	blog(LOG_INFO, "[BW camadas] nome e cargo %s%s", sim ? "NO AR" : "fora do ar",
	     sim ? QT_TO_UTF8(T(": pessoa %1 de %2").arg(atual + 1).arg(pessoas.size())) : "");
	emit Mudou();
	return true;
}

/* ---- 3.16: animação do nome ---- */

void BWCamadas::PorOpacidade(float quanto)
{
	if (!cenaNome) {
		return;
	}
	if (!filtroDaFusao) {
		if (quanto >= 1.0f) {
			return; /* sem fusão pedida, a cena nem ganha o filtro */
		}
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_double(ajustes, "opacity", double(quanto));
		OBSSourceAutoRelease novo = obs_source_create_private(obs_get_latest_input_type_id("color_filter"), "BW fusao do nome", ajustes);
		if (!novo) {
			return;
		}
		obs_source_filter_add(cenaNome, novo);
		filtroDaFusao = novo.Get();
		return;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_double(ajustes, "opacity", double(std::clamp(quanto, 0.0f, 1.0f)));
	obs_source_update(filtroDaFusao, ajustes);
}

void BWCamadas::Animar(bool entrando)
{
	saindo = !entrando;
	animacaoComecou = QDateTime::currentMSecsSinceEpoch();
	if (entrando) {
		/* começa todo fora, e só então o canal é ligado: nunca aparece um quadro no lugar final antes de entrar */
		fora = 1.0f;
		if (entrada == 1) {
			PorOpacidade(0.0f);
		} else {
			PorOpacidade(1.0f);
		}
		Arrumar();
		obs_set_output_source(CANAL_DO_NOME, cenaNome.Get());
		camada21NoAr = true;
	}
	animacao->start();
}

void BWCamadas::PassoDaAnimacao()
{
	const double parte = std::clamp(double(QDateTime::currentMSecsSinceEpoch() - animacaoComecou) / 300.0, 0.0, 1.0);
	/* Deslizar: chega desacelerando e sai acelerando. Fusão: reta (a transparência muda igual do começo ao fim). */
	double andado = parte;
	if (entrada == 0) {
		andado = saindo ? parte * parte : 1.0 - (1.0 - parte) * (1.0 - parte);
	}
	fora = float(saindo ? andado : 1.0 - andado);
	if (entrada == 1) {
		PorOpacidade(1.0f - fora);
	} else {
		Arrumar();
	}
	if (parte >= 1.0) {
		animacao->stop();
		if (saindo) {
			obs_set_output_source(CANAL_DO_NOME, nullptr);
			camada21NoAr = false;
			fora = 0.0f;
			PorOpacidade(1.0f);
			Arrumar();
		}
		saindo = false;
		blog(LOG_INFO, "[BW camadas] nome: %s terminou (%s)", nomeNoAr ? "entrada" : "saida", entrada == 1 ? "fusao" : "deslizar");
	}
}

void BWCamadas::DefinirModelo(int novo)
{
	novo = std::clamp(novo, 0, 1);
	if (novo == modelo) {
		return;
	}
	modelo = novo;
	Arrumar();
	blog(LOG_INFO, "[BW camadas] modelo do nome: %s", modelo == 1 ? "faixa inteira" : "barra");
	emit Mudou();
}

void BWCamadas::DefinirEntrada(int nova)
{
	nova = std::clamp(nova, 0, 2);
	if (nova == entrada || animacao->isActive()) {
		return;
	}
	entrada = nova;
	blog(LOG_INFO, "[BW camadas] entrada e saida do nome: %s", entrada == 0 ? "deslizar" : (entrada == 1 ? "fusao" : "seco"));
	emit Mudou();
}

void BWCamadas::DefinirTempoNoAr(int segundos)
{
	if (segundos != 8 && segundos != 15 && segundos != 30) {
		segundos = 0;
	}
	if (segundos == tempoNoAr) {
		return;
	}
	tempoNoAr = segundos;
	if (nomeNoAr) {
		prazo->stop();
		if (tempoNoAr > 0) {
			prazo->start(tempoNoAr * 1000);
		}
	}
	blog(LOG_INFO, "[BW camadas] tempo no ar do nome: %d s (0 = ate eu tirar)", tempoNoAr);
	emit Mudou();
}

OBSSource BWCamadas::CenaDoNome()
{
	Montar();
	return cenaNome;
}

/* Lista colada de planilha: uma pessoa por linha; nome e cargo separados por TAB, ponto e vírgula ou " - ".
 * A lista é dado de cliente: não vai para o registro (só a quantidade). */
int BWCamadas::TrazerLista(const QString &texto)
{
	QList<Pessoa> novas;
	for (QString linha : texto.split('\n')) {
		linha = linha.trimmed();
		if (linha.isEmpty()) {
			continue;
		}
		QString nome = linha, cargo;
		for (const QString &separador : {QString("\t"), QString(";"), QString(" - ")}) {
			const int onde = int(linha.indexOf(separador));
			if (onde > 0) {
				nome = linha.left(onde).trimmed();
				cargo = linha.mid(onde + separador.size()).trimmed();
				break;
			}
		}
		if (!nome.isEmpty() && novas.size() < 200) {
			novas.append(Pessoa{nome.left(80), cargo.left(80)});
		}
	}
	if (novas.isEmpty()) {
		return 0;
	}
	for (const Pessoa &p : novas) {
		pessoas.append(p);
	}
	if (atual < 0) {
		atual = 0;
		Arrumar();
		Escrever();
	}
	blog(LOG_INFO, "[BW camadas] lista de nomes trazida: %d pessoas a mais (%d na lista)", int(novas.size()), int(pessoas.size()));
	emit Mudou();
	return int(novas.size());
}

void BWCamadas::DefinirLogo(const QString &arquivo)
{
	if (arquivo == logo) {
		return;
	}
	logo = arquivo;
	if (imagemDoLogo) {
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_string(ajustes, "file", QT_TO_UTF8(logo));
		obs_source_update(imagemDoLogo, ajustes);
	}
	Arrumar();
	blog(LOG_INFO, "[BW camadas] logo escolhido: '%s'", QT_TO_UTF8(QFileInfo(logo).fileName()));
	emit Mudou();
}

void BWCamadas::DefinirCantoDoLogo(int canto)
{
	if (canto < 0 || canto > 3 || canto == cantoDoLogo) {
		return;
	}
	cantoDoLogo = canto;
	Arrumar();
	emit Mudou();
}

void BWCamadas::DefinirTamanhoDoLogo(int porCento)
{
	if ((porCento != 10 && porCento != 15 && porCento != 20) || porCento == tamanhoDoLogo) {
		return;
	}
	tamanhoDoLogo = porCento;
	Arrumar();
	emit Mudou();
}

bool BWCamadas::PorLogo(bool sim)
{
	if (sim == logoNoAr) {
		return true;
	}
	if (sim) {
		/* uma olhada no disco, só neste toque do operador */
		if (logo.isEmpty() || !QFileInfo::exists(logo)) {
			emit Aviso(logo.isEmpty() ? T("Escolha o arquivo do logo. Nada foi para o ar.")
						  : T("Não achei o arquivo do logo. Nada foi para o ar."));
			return false;
		}
		Montar();
		if (!cenaLogo) {
			return false;
		}
	}
	logoNoAr = sim;
	Canais();
	blog(LOG_INFO, "[BW camadas] logo %s", sim ? "NO AR" : "fora do ar");
	emit Mudou();
	return true;
}

void BWCamadas::DefinirMinutos(int quantos)
{
	quantos = std::max(1, std::min(180, quantos));
	if (quantos == minutos) {
		return;
	}
	minutos = quantos;
	if (!contando) {
		restavam = qint64(minutos) * 60000;
		Escrever();
	}
	emit Mudou();
}

void BWCamadas::Comecar()
{
	if (contando) {
		return;
	}
	if (restavam <= 0) {
		restavam = qint64(minutos) * 60000;
	}
	comecou = QDateTime::currentMSecsSinceEpoch();
	contando = true;
	relogio->start();
	blog(LOG_INFO, "[BW camadas] cronometro contando a partir de %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

void BWCamadas::Parar()
{
	if (!contando) {
		return;
	}
	restavam = RestamMs();
	contando = false;
	relogio->stop();
	Escrever();
	blog(LOG_INFO, "[BW camadas] cronometro parado em %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

void BWCamadas::Zerar()
{
	contando = false;
	relogio->stop();
	restavam = qint64(minutos) * 60000;
	Escrever();
	blog(LOG_INFO, "[BW camadas] cronometro de volta a %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

bool BWCamadas::PorCrono(bool sim)
{
	if (sim == cronoNoAr) {
		return true;
	}
	if (sim) {
		Montar();
		if (!cenaLogo) {
			return false;
		}
	}
	cronoNoAr = sim;
	Escrever();
	Canais();
	blog(LOG_INFO, "[BW camadas] cronometro %s", sim ? "NO AR" : "fora do ar");
	emit Mudou();
	return true;
}

void BWCamadas::Previa(bool sim)
{
	previa = sim;
	if (sim) {
		Montar();
		Arrumar();
		Escrever();
	}
}

/* Telinha da janela: o programa como está saindo e, por cima, as camadas que ainda estão FORA do ar,
 * para ver como vão ficar. As que já estão no ar vêm junto com o programa. */
void BWCamadas::DesenharPrevia(void *dados, uint32_t cx, uint32_t cy)
{
	BWCamadas *eu = static_cast<BWCamadas *>(dados);
	struct obs_video_info tela = {};
	if (!eu || !obs_get_video_info(&tela) || !tela.base_width || !tela.base_height || !cx || !cy) {
		return;
	}
	const float largura = float(tela.base_width), altura = float(tela.base_height);
	const float escala = std::min(float(cx) / largura, float(cy) / altura);
	const int nl = std::max(1, int(largura * escala)), na = std::max(1, int(altura * escala));
	OBSSource c21, c22;
	{
		std::lock_guard<std::mutex> guarda(eu->trava);
		c21 = eu->cenaNome;
		c22 = eu->cenaLogo;
	}
	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport((int(cx) - nl) / 2, (int(cy) - na) / 2, nl, na);
	gs_ortho(0.0f, largura, 0.0f, altura, -100.0f, 100.0f);
	obs_render_main_texture();
	if (c21 && !eu->camada21NoAr) {
		obs_source_video_render(c21);
	}
	if (c22 && !eu->camada22NoAr) {
		obs_source_video_render(c22);
	}
	gs_viewport_pop();
	gs_projection_pop();
}

/* ------------------------------------------------------------------ janela */

BWCamadasPainel::BWCamadasPainel(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(T("Nome, logo e cronômetro"));
	setObjectName("bwCamadas");
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setMinimumWidth(560);

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(16, 16, 16, 16);
	tudo->setSpacing(10);

	tela = new OBSQTDisplay(this);
	tela->setObjectName("bwCamadasTela");
	tela->setAccessibleName(T("Como vai ficar"));
	tela->setMinimumSize(428, 240);
	tela->SetDisplayBackgroundColor(QColor(6, 8, 13));
	connect(tela, &OBSQTDisplay::DisplayCreated, this, [](OBSQTDisplay *janela) {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			obs_display_add_draw_callback(janela->GetDisplay(), BWCamadas::DesenharPrevia, motor);
		}
	});
	tudo->addWidget(tela, 1);

	estado = new QLabel(this);
	estado->setObjectName("bwCamadasEstado");
	estado->setWordWrap(true);
	tudo->addWidget(estado);

	/* ---- nome e cargo */
	QGroupBox *caixaNome = new QGroupBox(T("Nome e cargo"), this);
	QVBoxLayout *vNome = new QVBoxLayout(caixaNome);
	lista = new QListWidget(caixaNome);
	lista->setAccessibleName(T("Nomes"));
	lista->setMaximumHeight(110);
	vNome->addWidget(lista);
	QHBoxLayout *linhaCampos = new QHBoxLayout();
	campoNome = new QLineEdit(caixaNome);
	campoNome->setPlaceholderText(T("Nome"));
	campoNome->setAccessibleName(T("Nome"));
	campoCargo = new QLineEdit(caixaNome);
	campoCargo->setPlaceholderText(T("Cargo (pode ficar vazio)"));
	campoCargo->setAccessibleName(T("Cargo"));
	QPushButton *guardar = new QPushButton(T("Pôr na lista"), caixaNome);
	QPushButton *apagar = new QPushButton(T("Apagar da lista"), caixaNome);
	linhaCampos->addWidget(campoNome, 2);
	linhaCampos->addWidget(campoCargo, 2);
	linhaCampos->addWidget(guardar);
	linhaCampos->addWidget(apagar);
	vNome->addLayout(linhaCampos);
	nomeNoAr = new QPushButton(caixaNome);
	nomeNoAr->setMinimumHeight(38);
	vNome->addWidget(nomeNoAr);
	tudo->addWidget(caixaNome);

	/* ---- logo */
	QGroupBox *caixaLogo = new QGroupBox(T("Logo"), this);
	QVBoxLayout *vLogo = new QVBoxLayout(caixaLogo);
	QHBoxLayout *linhaLogo = new QHBoxLayout();
	arquivoDoLogo = new QLabel(caixaLogo);
	QPushButton *escolherLogo = new QPushButton(T("Escolher logo"), caixaLogo);
	escolherLogo->setToolTip(T("Imagem do logo. PNG com fundo transparente fica melhor."));
	cantoDoLogo = new QComboBox(caixaLogo);
	cantoDoLogo->setAccessibleName(T("Canto do logo"));
	for (int i = 0; i < 4; i++) {
		QString nome = BWCamadas::NomeDoCanto(i);
		nome[0] = nome.at(0).toUpper();
		cantoDoLogo->addItem(nome);
	}
	tamanhoDoLogo = new QComboBox(caixaLogo);
	tamanhoDoLogo->setAccessibleName(T("Tamanho do logo"));
	tamanhoDoLogo->addItems({T("Pequeno"), T("Médio"), T("Grande")});
	linhaLogo->addWidget(arquivoDoLogo, 1);
	linhaLogo->addWidget(escolherLogo);
	linhaLogo->addWidget(cantoDoLogo);
	linhaLogo->addWidget(tamanhoDoLogo);
	vLogo->addLayout(linhaLogo);
	logoNoAr = new QPushButton(caixaLogo);
	logoNoAr->setMinimumHeight(38);
	vLogo->addWidget(logoNoAr);
	tudo->addWidget(caixaLogo);

	/* ---- cronômetro */
	QGroupBox *caixaCrono = new QGroupBox(T("Cronômetro"), this);
	QVBoxLayout *vCrono = new QVBoxLayout(caixaCrono);
	QHBoxLayout *linhaCrono = new QHBoxLayout();
	minutos = new QSpinBox(caixaCrono);
	minutos->setAccessibleName(T("Minutos do cronômetro"));
	minutos->setRange(1, 180);
	minutos->setSuffix(T(" min"));
	relogio = new QLabel(caixaCrono);
	relogio->setObjectName("bwCamadasRelogio");
	comecar = new QPushButton(caixaCrono);
	QPushButton *zerar = new QPushButton(T("Voltar ao começo"), caixaCrono);
	linhaCrono->addWidget(new QLabel(T("Contar"), caixaCrono));
	linhaCrono->addWidget(minutos);
	linhaCrono->addWidget(relogio, 1);
	linhaCrono->addWidget(comecar);
	linhaCrono->addWidget(zerar);
	vCrono->addLayout(linhaCrono);
	cronoNoAr = new QPushButton(caixaCrono);
	cronoNoAr->setMinimumHeight(38);
	vCrono->addWidget(cronoNoAr);
	tudo->addWidget(caixaCrono);

	connect(guardar, &QPushButton::clicked, this, [this]() {
		BWCamadas *motor = BWCamadas::Motor();
		if (motor && !campoNome->text().trimmed().isEmpty()) {
			motor->Adicionar(campoNome->text(), campoCargo->text());
			campoNome->clear();
			campoCargo->clear();
		}
	});
	connect(apagar, &QPushButton::clicked, this, [this]() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			const QModelIndexList escolhidas = lista->selectionModel()->selectedRows();
			motor->Tirar(escolhidas.isEmpty() ? lista->currentRow() : escolhidas.first().row());
		}
	});
	connect(lista, &QListWidget::itemSelectionChanged, this, [this]() {
		if (montando) {
			return;
		}
		if (BWCamadas *motor = BWCamadas::Motor()) {
			const QModelIndexList escolhidas = lista->selectionModel()->selectedRows();
			if (!escolhidas.isEmpty()) {
				motor->Escolher(escolhidas.first().row());
			}
		}
	});
	connect(nomeNoAr, &QPushButton::clicked, this, []() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			motor->PorNome(!motor->NomeNoAr());
		}
	});
	connect(escolherLogo, &QPushButton::clicked, this, [this]() {
		BWCamadas *motor = BWCamadas::Motor();
		if (!motor) {
			return;
		}
		const QString de = motor->Logo().isEmpty() ? QString() : QFileInfo(motor->Logo()).absolutePath();
		const QString escolhido = QFileDialog::getOpenFileName(this, T("Escolher o logo"), de,
									 T("Imagens (*.png *.jpg *.jpeg *.bmp *.webp);;Todos os arquivos (*.*)"));
		if (!escolhido.isEmpty()) {
			motor->DefinirLogo(escolhido);
		}
	});
	connect(cantoDoLogo, &QComboBox::currentIndexChanged, this, [this](int indice) {
		if (!montando) {
			if (BWCamadas *motor = BWCamadas::Motor()) {
				motor->DefinirCantoDoLogo(indice);
			}
		}
	});
	connect(tamanhoDoLogo, &QComboBox::currentIndexChanged, this, [this](int indice) {
		if (!montando) {
			if (BWCamadas *motor = BWCamadas::Motor()) {
				motor->DefinirTamanhoDoLogo(indice == 0 ? 10 : (indice == 2 ? 20 : 15));
			}
		}
	});
	connect(logoNoAr, &QPushButton::clicked, this, []() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			motor->PorLogo(!motor->LogoNoAr());
		}
	});
	connect(minutos, &QSpinBox::valueChanged, this, [this](int valor) {
		if (!montando) {
			if (BWCamadas *motor = BWCamadas::Motor()) {
				motor->DefinirMinutos(valor);
			}
		}
	});
	connect(comecar, &QPushButton::clicked, this, []() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			if (motor->Contando()) {
				motor->Parar();
			} else {
				motor->Comecar();
			}
		}
	});
	connect(zerar, &QPushButton::clicked, this, []() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			motor->Zerar();
		}
	});
	connect(cronoNoAr, &QPushButton::clicked, this, []() {
		if (BWCamadas *motor = BWCamadas::Motor()) {
			motor->PorCrono(!motor->CronoNoAr());
		}
	});
	if (BWCamadas *motor = BWCamadas::Motor()) {
		connect(motor, &BWCamadas::Mudou, this, [this]() {
			if (isVisible()) {
				Atualizar();
			}
		});
	}
}

BWCamadasPainel::~BWCamadasPainel()
{
	if (BWCamadas *motor = BWCamadas::Motor()) {
		if (tela && tela->GetDisplay()) {
			obs_display_remove_draw_callback(tela->GetDisplay(), BWCamadas::DesenharPrevia, motor);
		}
		motor->Previa(false);
	}
}

void BWCamadasPainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	if (BWCamadas *motor = BWCamadas::Motor()) {
		motor->Previa(true);
	}
	retrato.clear();
	Atualizar();
}

void BWCamadasPainel::hideEvent(QHideEvent *evento)
{
	QDialog::hideEvent(evento);
	if (BWCamadas *motor = BWCamadas::Motor()) {
		motor->Previa(false);
	}
}

void BWCamadasPainel::Atualizar()
{
	BWCamadas *motor = BWCamadas::Motor();
	if (!motor) {
		return;
	}
	montando = true;

	const QList<BWCamadas::Pessoa> pessoas = motor->Pessoas();
	QString agora = QString::number(motor->Atual());
	for (const BWCamadas::Pessoa &p : pessoas) {
		agora += '\n' + p.nome + '|' + p.cargo;
	}
	if (agora != retrato) {
		retrato = agora;
		lista->clear();
		for (const BWCamadas::Pessoa &p : pessoas) {
			lista->addItem(p.cargo.isEmpty() ? p.nome : T("%1 · %2").arg(p.nome, p.cargo));
		}
		if (motor->Atual() >= 0) {
			lista->setCurrentRow(motor->Atual());
		}
	}

	const QString nomeDoArquivo = motor->Logo().isEmpty() ? T("Nenhum logo escolhido") : QFileInfo(motor->Logo()).fileName();
	if (arquivoDoLogo->text() != nomeDoArquivo) {
		arquivoDoLogo->setText(nomeDoArquivo);
		arquivoDoLogo->setAccessibleName(nomeDoArquivo);
	}
	cantoDoLogo->setCurrentIndex(motor->CantoDoLogo());
	tamanhoDoLogo->setCurrentIndex(motor->TamanhoDoLogo() == 10 ? 0 : (motor->TamanhoDoLogo() == 20 ? 2 : 1));
	if (minutos->value() != motor->Minutos()) {
		minutos->setValue(motor->Minutos());
	}
	minutos->setEnabled(!motor->Contando());
	montando = false;

	const QString hora = T("Cronômetro %1").arg(motor->Relogio());
	if (relogio->text() != hora) {
		relogio->setText(hora);
		relogio->setAccessibleName(hora);
	}
	const QString rotuloContar = motor->Contando() ? T("Parar a contagem") : T("Começar a contar");
	if (comecar->text() != rotuloContar) {
		comecar->setText(rotuloContar);
	}
	const QString rn = motor->NomeNoAr() ? T("Tirar o nome do ar") : T("Pôr o nome no ar");
	const QString rl = motor->LogoNoAr() ? T("Tirar o logo do ar") : T("Pôr o logo no ar");
	const QString rc = motor->CronoNoAr() ? T("Tirar o cronômetro do ar") : T("Pôr o cronômetro no ar");
	if (nomeNoAr->text() != rn) {
		nomeNoAr->setText(rn);
	}
	if (logoNoAr->text() != rl) {
		logoNoAr->setText(rl);
	}
	if (cronoNoAr->text() != rc) {
		cronoNoAr->setText(rc);
	}
	nomeNoAr->setEnabled(motor->NomeNoAr() || motor->Atual() >= 0);
	logoNoAr->setEnabled(motor->LogoNoAr() || !motor->Logo().isEmpty());

	QStringList noAr;
	if (motor->NomeNoAr() && motor->Atual() >= 0 && motor->Atual() < pessoas.size()) {
		noAr << T("nome (%1)").arg(pessoas.at(motor->Atual()).nome);
	}
	if (motor->LogoNoAr()) {
		noAr << T("logo (%1)").arg(BWCamadas::NomeDoCanto(motor->CantoDoLogo()));
	}
	if (motor->CronoNoAr()) {
		noAr << T("cronômetro");
	}
	const QString frase = noAr.isEmpty() ? T("Nada no ar. A telinha mostra como vai ficar.") : T("NO AR: %1").arg(noAr.join(T(", ")));
	if (estado->text() != frase) {
		estado->setText(frase);
		estado->setAccessibleName(frase);
	}
}
