/******************************************************************************
    BW Estúdio ao vivo: PIP (ver BWPip.hpp).
******************************************************************************/
#include "BWPip.hpp"

#include <qt-wrappers.hpp>
#include <widgets/OBSQTDisplay.hpp>

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <mutex>

namespace {

BWPip *motorDoPip = nullptr;

/* Canal de saída da camada do PIP. O programa usa o 0 para a mesa e do 1 ao 6 para os sons gerais; os canais
 * são desenhados em ordem, então um número maior fica por cima. */
const uint32_t CANAL_DO_PIP = 20;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

/* ---- fonte particular "espelho": desenha a IMAGEM de outra fonte e mais nada.
 * Pôr a própria fonte dentro da camada faria o som dela entrar no ar junto; o espelho não tem som. */
struct Espelho {
	std::mutex trava;
	obs_weak_source_t *alvo = nullptr;
};

const char *EspelhoNome(void *)
{
	return "Imagem de outra fonte (BW)";
}

void *EspelhoCriar(obs_data_t *, obs_source_t *)
{
	return new Espelho();
}

void EspelhoDestruir(void *dados)
{
	Espelho *e = static_cast<Espelho *>(dados);
	obs_weak_source_release(e->alvo);
	delete e;
}

obs_source_t *EspelhoAlvo(Espelho *e)
{
	std::lock_guard<std::mutex> guarda(e->trava);
	return e->alvo ? obs_weak_source_get_source(e->alvo) : nullptr;
}

uint32_t EspelhoLargura(void *dados)
{
	OBSSourceAutoRelease alvo = EspelhoAlvo(static_cast<Espelho *>(dados));
	return alvo ? obs_source_get_width(alvo) : 0;
}

uint32_t EspelhoAltura(void *dados)
{
	OBSSourceAutoRelease alvo = EspelhoAlvo(static_cast<Espelho *>(dados));
	return alvo ? obs_source_get_height(alvo) : 0;
}

void EspelhoDesenhar(void *dados, gs_effect_t *)
{
	OBSSourceAutoRelease alvo = EspelhoAlvo(static_cast<Espelho *>(dados));
	if (alvo) {
		obs_source_video_render(alvo);
	}
}

void RegistrarEspelho()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;

	static struct obs_source_info info = {};
	info.id = "bw_espelho";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED;
	info.get_name = EspelhoNome;
	info.create = EspelhoCriar;
	info.destroy = EspelhoDestruir;
	info.get_width = EspelhoLargura;
	info.get_height = EspelhoAltura;
	info.video_render = EspelhoDesenhar;
	info.icon_type = OBS_ICON_TYPE_CUSTOM;
	obs_register_source(&info);
}

QStringList FontesDaMesa()
{
	QStringList nomes;
	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		nomes << QT_UTF8(obs_source_get_name(lista.sources.array[i]));
	}
	obs_frontend_source_list_free(&lista);
	return nomes;
}

} // namespace

BWPip *BWPip::Instalar(QObject *dono)
{
	if (!motorDoPip) {
		motorDoPip = new BWPip(dono);
	}
	return motorDoPip;
}

BWPip *BWPip::Motor()
{
	return motorDoPip;
}

BWPip::BWPip(QObject *dono) : QObject(dono)
{
	RegistrarEspelho();
	obs_frontend_add_event_callback(BWPip::Evento, this);
}

BWPip::~BWPip()
{
	obs_frontend_remove_event_callback(BWPip::Evento, this);
	if (motorDoPip == this) {
		motorDoPip = nullptr;
	}
}

QString BWPip::NomeDoCanto(Canto qual)
{
	switch (qual) {
	case EmCimaEsquerda:
		return T("em cima, à esquerda");
	case EmCimaDireita:
		return T("em cima, à direita");
	case EmbaixoEsquerda:
		return T("embaixo, à esquerda");
	default:
		return T("embaixo, à direita");
	}
}

void BWPip::Evento(enum obs_frontend_event evento, void *dados)
{
	BWPip *eu = static_cast<BWPip *>(dados);

	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		/* as fontes do evento vão ser destruídas: a camada sai do ar e solta tudo antes */
		eu->Desmontar();
		eu->fonte.clear();
		emit eu->Mudou();
	} else if (evento == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		/* mudou o que está no ar: o aviso de "mesma fonte grande e pequena" pode ter mudado */
		emit eu->Mudou();
	} else if (evento == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED || evento == OBS_FRONTEND_EVENT_FINISHED_LOADING ||
		   evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		/* abriu um evento, ou a fonte do PIP foi apagada ou trocou de nome */
		eu->Ler();
		if (eu->noAr) {
			if (!eu->FonteExiste()) {
				blog(LOG_WARNING, "[BW pip] a fonte do PIP nao existe mais: PIP fora do ar");
				eu->PorNoAr(false);
			} else {
				eu->Apontar();
			}
		}
		emit eu->Mudou();
	}
}

/* A escolha fica salva com o evento, na própria fonte escolhida (marca particular): qual fonte, canto e tamanho.
 * Assim acompanha a fonte se ela trocar de nome. O PIP NUNCA volta no ar sozinho ao abrir o evento. */
void BWPip::Ler()
{
	QString achada;
	Canto cantoLido = canto;
	int tamanhoLido = tamanho;
	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		obs_source_t *f = lista.sources.array[i];
		OBSDataAutoRelease guardado = obs_source_get_private_settings(f);
		if (achada.isEmpty() && obs_data_get_bool(guardado, "bw_pip")) {
			achada = QT_UTF8(obs_source_get_name(f));
			const long long c = obs_data_get_int(guardado, "bw_pip_canto");
			cantoLido = obs_data_has_user_value(guardado, "bw_pip_canto") && c >= 0 && c <= 3 ? Canto(c) : EmbaixoDireita;
			const long long t = obs_data_get_int(guardado, "bw_pip_tamanho");
			tamanhoLido = (t == 33 || t == 40) ? int(t) : 25;
		}
	}
	obs_frontend_source_list_free(&lista);
	if (achada.isEmpty() && !noAr) {
		/* evento sem PIP escolhido: volta ao de fábrica */
		cantoLido = EmbaixoDireita;
		tamanhoLido = 25;
	}
	fonte = achada;
	canto = cantoLido;
	tamanho = tamanhoLido;
	if (!noAr && previa) {
		Montar();
		Apontar();
	}
	Arrumar();
}

void BWPip::Marcar()
{
	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		obs_source_t *f = lista.sources.array[i];
		OBSDataAutoRelease guardado = obs_source_get_private_settings(f);
		const bool ela = !fonte.isEmpty() && fonte == QT_UTF8(obs_source_get_name(f));
		if (ela) {
			obs_data_set_bool(guardado, "bw_pip", true);
			obs_data_set_int(guardado, "bw_pip_canto", int(canto));
			obs_data_set_int(guardado, "bw_pip_tamanho", tamanho);
		} else if (obs_data_get_bool(guardado, "bw_pip")) {
			obs_data_set_bool(guardado, "bw_pip", false);
		}
	}
	obs_frontend_source_list_free(&lista);
}

bool BWPip::FonteExiste() const
{
	if (fonte.isEmpty()) {
		return false;
	}
	OBSSourceAutoRelease alvo = obs_get_source_by_name(QT_TO_UTF8(fonte));
	return !!alvo;
}

/* cria a cena particular e o espelho na primeira vez */
void BWPip::Montar()
{
	if (cena && espelho && item) {
		return;
	}
	OBSSceneAutoRelease nova = obs_scene_create_private("BW PIP");
	OBSSourceAutoRelease imagem = obs_source_create_private("bw_espelho", "BW PIP (imagem)", nullptr);
	if (!nova || !imagem) {
		blog(LOG_ERROR, "[BW pip] nao consegui criar a camada do PIP");
		return;
	}
	{
		std::lock_guard<std::mutex> guarda(travaDaCena);
		cena = obs_scene_get_source(nova);
	}
	espelho = imagem.Get();
	item = obs_scene_add(nova, imagem);
	/* Com filtro de escala a cena desenha a peça primeiro numa imagem do tamanho da fonte e só depois reduz.
	 * Sem isso, o que passa da borda da fonte pequena (uma peça maior que a tela dentro dela) vazaria para fora
	 * da caixa do PIP. De quebra, a redução por área é a mais limpa para imagem pequena. */
	if (item) {
		obs_sceneitem_set_scale_filter(item, OBS_SCALE_AREA);
	}
}

/* Aponta o espelho para a fonte escolhida.
 * NO AR a fonte fica ATIVA: é o que faz a lista de vídeos tocar e a câmera abrir. Ativa não quer dizer som no ar:
 * o som só entra pela árvore de fontes dos canais de saída, e o espelho não mostra filhos para essa árvore.
 * Só na telinha da janela (fora do ar) ela fica apenas "à mostra", que não dispara nada. */
void BWPip::Apontar()
{
	OBSSourceAutoRelease alvo = fonte.isEmpty() ? nullptr : obs_get_source_by_name(QT_TO_UTF8(fonte));
	OBSSource querAtiva = noAr ? OBSSource(alvo.Get()) : OBSSource();
	OBSSource querAMostra = (previa && !noAr) ? OBSSource(alvo.Get()) : OBSSource();

	if (querAtiva != ativa) {
		if (querAtiva) {
			obs_source_inc_active(querAtiva);
		}
		if (ativa) {
			obs_source_dec_active(ativa);
		}
		ativa = querAtiva;
	}
	if (querAMostra != mostrando) {
		if (querAMostra) {
			obs_source_inc_showing(querAMostra);
		}
		if (mostrando) {
			obs_source_dec_showing(mostrando);
		}
		mostrando = querAMostra;
	}

	if (espelho) {
		Espelho *e = static_cast<Espelho *>(obs_obj_get_data(espelho));
		if (e) {
			obs_weak_source_t *fraco = alvo ? obs_source_get_weak_source(alvo) : nullptr;
			obs_weak_source_t *velho = nullptr;
			{
				std::lock_guard<std::mutex> guarda(e->trava);
				velho = e->alvo;
				e->alvo = fraco;
			}
			obs_weak_source_release(velho);
		}
	}
}

/* põe a imagem pequena no canto, no tamanho escolhido, com margem de 3% da largura */
void BWPip::Arrumar()
{
	if (!item) {
		return;
	}
	struct obs_video_info tela = {};
	if (!obs_get_video_info(&tela) || !tela.base_width || !tela.base_height) {
		return;
	}
	const float largura = float(tela.base_width);
	const float altura = float(tela.base_height);
	const float margem = largura * 0.03f;
	struct vec2 caixa;
	vec2_set(&caixa, largura * float(tamanho) / 100.0f, altura * float(tamanho) / 100.0f);
	const bool esquerda = canto == EmCimaEsquerda || canto == EmbaixoEsquerda;
	const bool emCima = canto == EmCimaEsquerda || canto == EmCimaDireita;
	struct vec2 lugar;
	vec2_set(&lugar, esquerda ? margem : largura - margem - caixa.x, emCima ? margem : altura - margem - caixa.y);

	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds(item, &caixa);
	obs_sceneitem_set_pos(item, &lugar);
	obs_sceneitem_defer_update_end(item);
}

void BWPip::Desmontar()
{
	if (noAr) {
		obs_set_output_source(CANAL_DO_PIP, nullptr);
		noAr = false;
		noArVisto = false;
		blog(LOG_INFO, "[BW pip] fora do ar (evento fechando)");
	}
	const bool previaDeAntes = previa;
	previa = false;
	Apontar();
	previa = previaDeAntes;
	if (espelho) {
		Espelho *e = static_cast<Espelho *>(obs_obj_get_data(espelho));
		if (e) {
			obs_weak_source_t *velho = nullptr;
			{
				std::lock_guard<std::mutex> guarda(e->trava);
				velho = e->alvo;
				e->alvo = nullptr;
			}
			obs_weak_source_release(velho);
		}
	}
	item = nullptr;
	espelho = nullptr;
	{
		std::lock_guard<std::mutex> guarda(travaDaCena);
		cena = nullptr;
	}
}

bool BWPip::MesmaDoAr() const
{
	if (fonte.isEmpty()) {
		return false;
	}
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	return doAr && fonte == QT_UTF8(obs_source_get_name(doAr));
}

void BWPip::Previa(bool sim)
{
	previa = sim;
	if (sim) {
		Montar();
	}
	Apontar();
	Arrumar();
}

/* Telinha da janela: o programa como está saindo e, com o PIP ainda fora do ar, a camada do PIP por cima,
 * para o operador ver como vai ficar antes de pôr no ar. Com o PIP no ar, o programa já vem com ele. */
void BWPip::DesenharPrevia(void *dados, uint32_t cx, uint32_t cy)
{
	BWPip *eu = static_cast<BWPip *>(dados);
	struct obs_video_info tela = {};
	if (!eu || !obs_get_video_info(&tela) || !tela.base_width || !tela.base_height || !cx || !cy) {
		return;
	}
	const float largura = float(tela.base_width);
	const float altura = float(tela.base_height);
	const float escala = std::min(float(cx) / largura, float(cy) / altura);
	const int novaLargura = std::max(1, int(largura * escala));
	const int novaAltura = std::max(1, int(altura * escala));

	OBSSource camada;
	{
		std::lock_guard<std::mutex> guarda(eu->travaDaCena);
		camada = eu->cena;
	}

	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport((int(cx) - novaLargura) / 2, (int(cy) - novaAltura) / 2, novaLargura, novaAltura);
	gs_ortho(0.0f, largura, 0.0f, altura, -100.0f, 100.0f);
	obs_render_main_texture();
	if (camada && !eu->noArVisto) {
		obs_source_video_render(camada);
	}
	gs_viewport_pop();
	gs_projection_pop();
}

bool BWPip::PorNoAr(bool sim)
{
	if (sim == noAr) {
		return true;
	}
	if (sim) {
		if (!FonteExiste()) {
			blog(LOG_WARNING, "[BW pip] sem fonte escolhida (ou ela nao existe mais): PIP nao foi para o ar");
			return false;
		}
		Montar();
		if (!cena) {
			return false;
		}
		noAr = true;
		Apontar();
		Arrumar();
		obs_set_output_source(CANAL_DO_PIP, cena);
		noArVisto = true;
		blog(LOG_INFO, "[BW pip] NO AR: '%s', %s, %d%% da tela", QT_TO_UTF8(fonte), QT_TO_UTF8(NomeDoCanto(canto)), tamanho);
	} else {
		obs_set_output_source(CANAL_DO_PIP, nullptr);
		noAr = false;
		noArVisto = false;
		Apontar();
		blog(LOG_INFO, "[BW pip] fora do ar");
	}
	emit Mudou();
	return true;
}

void BWPip::DefinirFonte(const QString &nome)
{
	if (nome == fonte) {
		return;
	}
	if (!nome.isEmpty()) {
		/* só vale nome de fonte que existe na mesa */
		OBSSourceAutoRelease existe = obs_get_source_by_name(QT_TO_UTF8(nome));
		if (!existe || !obs_source_is_scene(existe)) {
			return;
		}
	}
	fonte = nome;
	Marcar();
	if (!noAr) {
		Apontar();
	}
	if (noAr) {
		if (!FonteExiste()) {
			PorNoAr(false);
		} else {
			Apontar();
			blog(LOG_INFO, "[BW pip] fonte trocada com o PIP no ar: '%s'", QT_TO_UTF8(fonte));
		}
	}
	emit Mudou();
}

void BWPip::DefinirCanto(Canto novo)
{
	if (novo == canto) {
		return;
	}
	canto = novo;
	Marcar();
	Arrumar();
	if (noAr) {
		blog(LOG_INFO, "[BW pip] canto trocado com o PIP no ar: %s", QT_TO_UTF8(NomeDoCanto(canto)));
	}
	emit Mudou();
}

void BWPip::DefinirTamanho(int porCento)
{
	if (porCento != 25 && porCento != 33 && porCento != 40) {
		return;
	}
	if (porCento == tamanho) {
		return;
	}
	tamanho = porCento;
	Marcar();
	Arrumar();
	if (noAr) {
		blog(LOG_INFO, "[BW pip] tamanho trocado com o PIP no ar: %d%%", tamanho);
	}
	emit Mudou();
}

/* ------------------------------------------------------------------ janela */

BWPipPainel::BWPipPainel(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(T("PIP"));
	setObjectName("bwPip");
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setMinimumWidth(460);

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(16, 16, 16, 16);
	tudo->setSpacing(10);

	/* como vai ficar: o programa com a imagem pequena por cima, antes de ir para o ar */
	tela = new OBSQTDisplay(this);
	tela->setObjectName("bwPipTela");
	tela->setAccessibleName(T("Como vai ficar"));
	tela->setMinimumSize(428, 240);
	tela->SetDisplayBackgroundColor(QColor(6, 8, 13));
	connect(tela, &OBSQTDisplay::DisplayCreated, this, [](OBSQTDisplay *janela) {
		if (BWPip *motor = BWPip::Motor()) {
			obs_display_add_draw_callback(janela->GetDisplay(), BWPip::DesenharPrevia, motor);
		}
	});
	tudo->addWidget(tela, 1);

	estado = new QLabel(this);
	estado->setObjectName("bwPipEstado");
	estado->setWordWrap(true);
	tudo->addWidget(estado);

	QLabel *sobreOSom = new QLabel(T("O PIP leva só a imagem. O som dessa fonte não entra no ar por causa dele."), this);
	sobreOSom->setObjectName("bwPipSobreOSom");
	sobreOSom->setWordWrap(true);
	tudo->addWidget(sobreOSom);

	QLabel *rotuloFonte = new QLabel(T("Fonte que aparece pequena"), this);
	tudo->addWidget(rotuloFonte);
	fontes = new QComboBox(this);
	fontes->setAccessibleName(T("Fonte que aparece pequena"));
	tudo->addWidget(fontes);

	tudo->addWidget(new QLabel(T("Canto"), this));
	QHBoxLayout *linhaCantos = new QHBoxLayout();
	const char *nomesDosCantos[4] = {"Em cima, à esquerda", "Em cima, à direita", "Embaixo, à esquerda", "Embaixo, à direita"};
	for (int i = 0; i < 4; i++) {
		cantos[i] = new QPushButton(T(nomesDosCantos[i]), this);
		cantos[i]->setCheckable(true);
		linhaCantos->addWidget(cantos[i]);
		connect(cantos[i], &QPushButton::clicked, this, [i]() {
			if (BWPip *motor = BWPip::Motor()) {
				motor->DefinirCanto(BWPip::Canto(i));
			}
		});
	}
	tudo->addLayout(linhaCantos);

	tudo->addWidget(new QLabel(T("Tamanho"), this));
	QHBoxLayout *linhaTamanhos = new QHBoxLayout();
	const char *nomesDosTamanhos[3] = {"Pequeno", "Médio", "Grande"};
	const int valores[3] = {25, 33, 40};
	for (int i = 0; i < 3; i++) {
		tamanhos[i] = new QPushButton(T(nomesDosTamanhos[i]), this);
		tamanhos[i]->setCheckable(true);
		tamanhos[i]->setToolTip(T("%1% da largura da tela").arg(valores[i]));
		linhaTamanhos->addWidget(tamanhos[i]);
		const int valor = valores[i];
		connect(tamanhos[i], &QPushButton::clicked, this, [valor]() {
			if (BWPip *motor = BWPip::Motor()) {
				motor->DefinirTamanho(valor);
			}
		});
	}
	tudo->addLayout(linhaTamanhos);

	noAr = new QPushButton(this);
	noAr->setObjectName("bwPipNoAr");
	noAr->setMinimumHeight(44);
	tudo->addWidget(noAr);

	connect(fontes, &QComboBox::currentTextChanged, this, [this](const QString &nome) {
		if (montando) {
			return;
		}
		if (BWPip *motor = BWPip::Motor()) {
			motor->DefinirFonte(nome);
		}
	});
	connect(noAr, &QPushButton::clicked, this, [this]() {
		BWPip *motor = BWPip::Motor();
		if (!motor) {
			return;
		}
		motor->PorNoAr(!motor->NoAr());
		Atualizar();
	});
	if (BWPip *motor = BWPip::Motor()) {
		connect(motor, &BWPip::Mudou, this, [this]() {
			if (isVisible()) {
				Atualizar();
			}
		});
	}
}

BWPipPainel::~BWPipPainel()
{
	if (BWPip *motor = BWPip::Motor()) {
		if (tela && tela->GetDisplay()) {
			obs_display_remove_draw_callback(tela->GetDisplay(), BWPip::DesenharPrevia, motor);
		}
		motor->Previa(false);
	}
}

void BWPipPainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	if (BWPip *motor = BWPip::Motor()) {
		motor->Previa(true);
	}
	Atualizar();
}

void BWPipPainel::hideEvent(QHideEvent *evento)
{
	QDialog::hideEvent(evento);
	if (BWPip *motor = BWPip::Motor()) {
		motor->Previa(false);
	}
}

void BWPipPainel::Atualizar()
{
	BWPip *motor = BWPip::Motor();
	if (!motor) {
		return;
	}

	montando = true;
	const QStringList nomes = FontesDaMesa();
	QStringList naCaixa;
	for (int i = 0; i < fontes->count(); i++) {
		naCaixa << fontes->itemText(i);
	}
	QStringList queria = nomes;
	const bool semEscolha = motor->Fonte().isEmpty() || !nomes.contains(motor->Fonte());
	if (semEscolha) {
		queria.prepend(T("Escolha a fonte"));
	}
	if (naCaixa != queria) {
		fontes->clear();
		fontes->addItems(queria);
	}
	fontes->setCurrentIndex(semEscolha ? 0 : queria.indexOf(motor->Fonte()));
	montando = false;

	for (int i = 0; i < 4; i++) {
		cantos[i]->setChecked(int(motor->OndeFica()) == i);
	}
	const int valores[3] = {25, 33, 40};
	for (int i = 0; i < 3; i++) {
		tamanhos[i]->setChecked(motor->Tamanho() == valores[i]);
	}

	const bool existe = motor->FonteExiste();
	QString frase;
	if (motor->NoAr()) {
		frase = T("PIP NO AR: %1, %2").arg(motor->Fonte(), BWPip::NomeDoCanto(motor->OndeFica()));
	} else if (!existe) {
		frase = T("PIP fora do ar. Escolha a fonte que aparece pequena.");
	} else {
		frase = T("PIP fora do ar. Pronto: %1, %2").arg(motor->Fonte(), BWPip::NomeDoCanto(motor->OndeFica()));
	}
	if (existe && motor->MesmaDoAr()) {
		frase += T(" · ATENÇÃO: essa também é a fonte que está no ar em tela cheia.");
	}
	if (estado->text() != frase) {
		estado->setText(frase);
		estado->setAccessibleName(frase);
	}
	const QString rotulo = motor->NoAr() ? T("Tirar o PIP do ar") : T("Pôr o PIP no ar");
	if (noAr->text() != rotulo) {
		noAr->setText(rotulo);
	}
	noAr->setEnabled(motor->NoAr() || existe);
	noAr->setToolTip(motor->NoAr() ? T("Tira a imagem pequena do ar na hora")
				       : T("Põe a imagem pequena por cima do que está no ar, na hora. Só a imagem; o som não muda."));
}
