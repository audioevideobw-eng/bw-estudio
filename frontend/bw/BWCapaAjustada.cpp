/******************************************************************************
    BW Estúdio ao vivo: a capa com os ajustes (ver BWCapaAjustada.hpp).
******************************************************************************/
#include "BWCapaAjustada.hpp"
#include "BWAjustar.hpp"
#include "BWPorta.hpp"

#include <QApplication>
#include <QHash>
#include <QTimer>

#include <algorithm>

std::function<void()> BWCapaAjustada::aoFicarPronta;

namespace {
struct Guardada {
	QString chave;
	QImage imagem;
	bool trabalhando = false;
};
QHash<QString, Guardada> guardadas; /* por fonte */
bool soltas = false;

QImage Fotografar(obs_source_t *cena)
{
	const uint32_t L = obs_source_get_width(cena), A = obs_source_get_height(cena);
	if (L < 16 || A < 16) {
		return QImage();
	}
	const uint32_t l = std::min<uint32_t>(L, 960), a = std::max<uint32_t>(16, uint32_t(uint64_t(A) * l / L));
	QImage pronta;
	obs_enter_graphics();
	gs_texrender_t *trabalho = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_stagesurf_t *leitura = gs_stagesurface_create(l, a, GS_RGBA);
	if (trabalho && leitura && gs_texrender_begin(trabalho, l, a)) {
		struct vec4 preto;
		vec4_set(&preto, 0.0f, 0.0f, 0.0f, 1.0f);
		gs_clear(GS_CLEAR_COLOR, &preto, 0.0f, 0);
		gs_ortho(0.0f, float(L), 0.0f, float(A), -100.0f, 100.0f);
		obs_source_video_render(cena);
		gs_texrender_end(trabalho);
		gs_stage_texture(leitura, gs_texrender_get_texture(trabalho));
		uint8_t *dados = nullptr;
		uint32_t passo = 0;
		if (gs_stagesurface_map(leitura, &dados, &passo) && dados) {
			pronta = QImage(dados, int(l), int(a), int(passo), QImage::Format_RGBX8888).copy();
			gs_stagesurface_unmap(leitura);
		}
	}
	gs_stagesurface_destroy(leitura);
	gs_texrender_destroy(trabalho);
	obs_leave_graphics();
	return pronta;
}
} // namespace

QImage BWCapaAjustada::De(obs_source_t *cena, const QImage &capa)
{
	if (!cena || capa.isNull() || soltas) {
		return capa;
	}
	const BWAjuste ajuste = BWAjustar::Guardado(cena);
	const QString uuid = QString::fromUtf8(obs_source_get_uuid(cena));
	if (ajuste.Neutro()) {
		guardadas.remove(uuid);
		return capa;
	}
	OBSDataAutoRelease particular = obs_source_get_private_settings(cena);
	OBSDataAutoRelease dados = obs_data_get_obj(particular, "bw_ajuste");
	const QString chave = QString::number(capa.cacheKey()) + "|" + QString::fromUtf8(dados ? obs_data_get_json(dados) : "");
	Guardada &g = guardadas[uuid];
	if (g.chave == chave) {
		return g.imagem.isNull() ? capa : g.imagem;
	}
	if (g.trabalhando) {
		return g.imagem.isNull() ? capa : g.imagem;
	}
	/* a pintura tem o tamanho da capa: os cortes e o zoom são em partes da imagem, e saem iguais aos do vídeo */
	OBSSceneAutoRelease quadro = obs_scene_create_private("BW capa ajustada");
	OBSSource pintura = BWPintura::Criar("BW capa crua");
	obs_sceneitem_t *peca = quadro && pintura ? obs_scene_add(quadro, pintura) : nullptr;
	if (!peca) {
		return capa;
	}
	BWPintura::PorInteira(pintura, capa);
	struct obs_video_info video = {};
	obs_get_video_info(&video);
	struct vec2 caixa;
	vec2_set(&caixa, float(video.base_width), float(video.base_height));
	obs_sceneitem_set_bounds_type(peca, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(peca, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds(peca, &caixa);
	BWAjustar::Por(quadro, ajuste);
	g.trabalhando = true;
	/* uns quadros depois: a peça e os filtros já estão no lugar */
	const OBSScene dono = quadro.Get();
	QTimer::singleShot(150, qApp, [uuid, chave, dono]() {
		if (soltas || !guardadas.contains(uuid)) {
			return;
		}
		Guardada &nova = guardadas[uuid];
		nova.trabalhando = false;
		nova.imagem = Fotografar(obs_scene_get_source(dono));
		nova.chave = chave;
		blog(LOG_INFO, "[BW capa] capa com os ajustes: %s", nova.imagem.isNull() ? "NAO saiu" : "pronta");
		if (BWCapaAjustada::aoFicarPronta) {
			BWCapaAjustada::aoFicarPronta();
		}
	});
	return g.imagem.isNull() ? capa : g.imagem;
}

void BWCapaAjustada::Soltar()
{
	soltas = true;
	guardadas.clear();
}
