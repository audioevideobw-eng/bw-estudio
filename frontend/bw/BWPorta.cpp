/******************************************************************************
    BW Estúdio ao vivo: a pintura e a porta (ver BWPorta.hpp).
******************************************************************************/
#include "BWPorta.hpp"

#include <graphics/vec2.h>
#include <util/base.h>

#include <QTimer>

#include <algorithm>
#include <atomic>
#include <mutex>

namespace {

struct Pintura {
	std::mutex trava;
	QImage imagem;
	QPoint lugar;
	bool nova = false;
	std::atomic<uint32_t> largura{0}, altura{0}; /* 0 = o tamanho da tela do evento */
	/* só na linha de vídeo */
	gs_texture_t *textura = nullptr;
	QPoint onde;
};

const char *PinturaNome(void *)
{
	return "Pintura (BW)";
}

void *PinturaCriar(obs_data_t *, obs_source_t *)
{
	return new Pintura();
}

void PinturaDestruir(void *dados)
{
	Pintura *p = static_cast<Pintura *>(dados);
	obs_enter_graphics();
	gs_texture_destroy(p->textura);
	obs_leave_graphics();
	delete p;
}

uint32_t PinturaLargura(void *dados)
{
	if (const uint32_t minha = static_cast<Pintura *>(dados)->largura.load()) {
		return minha;
	}
	struct obs_video_info ovi = {};
	return obs_get_video_info(&ovi) ? ovi.base_width : 0;
}

uint32_t PinturaAltura(void *dados)
{
	if (const uint32_t minha = static_cast<Pintura *>(dados)->altura.load()) {
		return minha;
	}
	struct obs_video_info ovi = {};
	return obs_get_video_info(&ovi) ? ovi.base_height : 0;
}

void PinturaDesenhar(void *dados, gs_effect_t *)
{
	Pintura *p = static_cast<Pintura *>(dados);
	QImage nova;
	bool trocar = false;
	{
		std::lock_guard<std::mutex> guarda(p->trava);
		trocar = p->nova;
		if (trocar) {
			nova = p->imagem;
			p->onde = p->lugar;
			p->nova = false;
		}
	}
	if (trocar) {
		const bool cabe = p->textura && !nova.isNull() && gs_texture_get_width(p->textura) == uint32_t(nova.width()) &&
				  gs_texture_get_height(p->textura) == uint32_t(nova.height());
		if (cabe) {
			gs_texture_set_image(p->textura, nova.constBits(), uint32_t(nova.bytesPerLine()), false);
		} else {
			gs_texture_destroy(p->textura);
			const uint8_t *linhas = nova.constBits();
			p->textura = nova.isNull() ? nullptr
						   : gs_texture_create(uint32_t(nova.width()), uint32_t(nova.height()), GS_BGRA, 1,
								       &linhas, GS_DYNAMIC);
		}
	}
	if (!p->textura) {
		return;
	}
	const bool antes = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_effect_t *comum = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(comum, "image"), p->textura);
	gs_matrix_push();
	gs_matrix_translate3f(float(p->onde.x()), float(p->onde.y()), 0.0f);
	while (gs_effect_loop(comum, "Draw")) {
		gs_draw_sprite(p->textura, 0, 0, 0);
	}
	gs_matrix_pop();
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(antes);
}

void Registrar()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = "bw_pintura";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED;
	info.get_name = PinturaNome;
	info.create = PinturaCriar;
	info.destroy = PinturaDestruir;
	info.get_width = PinturaLargura;
	info.get_height = PinturaAltura;
	info.video_render = PinturaDesenhar;
	info.icon_type = OBS_ICON_TYPE_CUSTOM;
	obs_register_source(&info);
}

} // namespace

OBSSource BWPintura::Criar(const char *nome)
{
	Registrar();
	OBSSourceAutoRelease nova = obs_source_create_private("bw_pintura", nome, nullptr);
	return nova.Get();
}

void BWPintura::Por(obs_source_t *pintura, const QImage &imagem, const QPoint &lugar)
{
	Pintura *p = pintura ? static_cast<Pintura *>(obs_obj_get_data(pintura)) : nullptr;
	if (!p) {
		return;
	}
	QImage pronta = imagem.isNull() ? QImage() : imagem.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	std::lock_guard<std::mutex> guarda(p->trava);
	p->imagem = pronta;
	p->lugar = lugar;
	p->nova = true;
}

void BWPintura::PorInteira(obs_source_t *pintura, const QImage &imagem)
{
	Pintura *p = pintura ? static_cast<Pintura *>(obs_obj_get_data(pintura)) : nullptr;
	if (p && !imagem.isNull()) {
		p->largura = uint32_t(imagem.width());
		p->altura = uint32_t(imagem.height());
		Por(pintura, imagem, QPoint(0, 0));
	}
}

/* ------------------------------------------------------------------------- */

void BWEntrada::Escrever(obs_data_t *dados, const char *chave) const
{
	OBSDataAutoRelease um = obs_data_create();
	obs_data_set_int(um, "tipo", tipo);
	obs_data_set_int(um, "lado", lado);
	obs_data_set_int(um, "ms", ms);
	obs_data_set_obj(dados, chave, um);
}

void BWEntrada::Ler(obs_data_t *dados, const char *chave)
{
	OBSDataAutoRelease um = obs_data_get_obj(dados, chave);
	if (um) {
		tipo = std::clamp(int(obs_data_get_int(um, "tipo")), 0, int(TotalDeTipos) - 1);
		lado = std::clamp(int(obs_data_get_int(um, "lado")), 0, int(TotalDeLados) - 1);
		ms = std::clamp(int(obs_data_get_int(um, "ms")), 100, 3000);
	}
}

BWPorta::BWPorta(uint32_t canal_, QObject *dono) : QObject(dono), canal(canal_)
{
	tempo = new QTimer(this);
	tempo->setTimerType(Qt::PreciseTimer);
	tempo->setInterval(12);
	connect(tempo, &QTimer::timeout, this, &BWPorta::Passo);
}

BWPorta::~BWPorta()
{
	Soltar();
}

bool BWPorta::Por(obs_source_t *fonte, const BWEntrada &como, const QRectF &onde)
{
	if (!fonte) {
		return false;
	}
	const bool voltando = caixa && !noAr && item && obs_sceneitem_get_source(item) == fonte;
	if (!voltando) {
		Soltar();
		OBSSceneAutoRelease cena = obs_scene_create_private("BW camada por cima");
		item = cena ? obs_scene_add(cena, fonte) : nullptr;
		if (!item) {
			blog(LOG_ERROR, "[BW porta] nao consegui montar a camada do canal %u", canal);
			return false;
		}
		caixa = obs_scene_get_source(cena);
		fora = como.tipo == BWEntrada::Corte ? 0.0 : 1.0;
	}
	/* tocou de novo com ela ainda saindo: volta de onde está, sem pulo */
	andando = como;
	lugar = onde;
	noAr = true;
	if (como.tipo == BWEntrada::Corte) {
		fora = 0.0;
	}
	/* fica pronta (fora da tela, ou transparente) antes de o canal ligar: nenhum quadro no lugar final antes da hora */
	Pintar();
	if (!voltando && canal != kSemSaida) {
		obs_set_output_source(canal, caixa);
	}
	if (fora > 0.0) {
		relogio.start();
		tempo->start();
	}
	return true;
}

void BWPorta::Tirar(const BWEntrada &como)
{
	if (!noAr) {
		return;
	}
	noAr = false;
	andando = como;
	if (como.tipo == BWEntrada::Corte) {
		Soltar();
		emit Saiu();
		return;
	}
	relogio.start();
	tempo->start();
}

void BWPorta::Soltar()
{
	tempo->stop();
	noAr = false;
	if (caixa && canal != kSemSaida) {
		obs_set_output_source(canal, nullptr);
	}
	item = nullptr;
	fusao = nullptr;
	caixa = nullptr;
	fora = 0.0;
}

void BWPorta::Passo()
{
	const double andou = double(relogio.nsecsElapsed()) / 1.0e6 / std::max(1, andando.ms);
	relogio.start();
	fora = std::clamp(fora + (noAr ? -andou : andou), 0.0, 1.0);
	if (!noAr && fora >= 1.0) {
		Soltar();
		emit Saiu();
		return;
	}
	Pintar();
	if (noAr && fora <= 0.0) {
		tempo->stop();
	}
}

void BWPorta::Pintar()
{
	if (!item) {
		return;
	}
	const bool desliza = andando.tipo == BWEntrada::Deslizar;
	/* deslizar: chega desacelerando e sai acelerando (as duas são a mesma curva); fusão: reta */
	const double f = desliza ? fora * fora : 0.0;
	struct obs_video_info ovi = {};
	obs_get_video_info(&ovi);
	const double L = ovi.base_width, A = ovi.base_height;
	struct vec2 onde;
	vec2_zero(&onde);
	switch (andando.lado) {
	case BWEntrada::Baixo:
		onde.y = float(f * A * (100.0 - lugar.top()) / 100.0);
		break;
	case BWEntrada::Cima:
		onde.y = float(-f * A * lugar.bottom() / 100.0);
		break;
	case BWEntrada::Esquerda:
		onde.x = float(-f * L * lugar.right() / 100.0);
		break;
	default:
		onde.x = float(f * L * (100.0 - lugar.left()) / 100.0);
		break;
	}
	obs_sceneitem_set_pos(item, &onde);

	const double opacidade = andando.tipo == BWEntrada::Fusao ? 1.0 - fora : 1.0;
	if (!fusao && opacidade < 1.0) {
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_double(ajustes, "opacity", opacidade);
		OBSSourceAutoRelease nova =
			obs_source_create_private(obs_get_latest_input_type_id("color_filter"), "BW fusao da camada", ajustes);
		if (nova) {
			obs_source_filter_add(caixa, nova);
			fusao = nova.Get();
		}
	} else if (fusao && opacidade >= 1.0) {
		/* no lugar, sem filtro nenhum: a imagem no ar não passa por conta à toa */
		obs_source_filter_remove(caixa, fusao);
		fusao = nullptr;
	} else if (fusao) {
		OBSDataAutoRelease ajustes = obs_data_create();
		obs_data_set_double(ajustes, "opacity", opacidade);
		obs_source_update(fusao, ajustes);
	}
}
