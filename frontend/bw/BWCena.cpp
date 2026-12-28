/******************************************************************************
    BW Estúdio ao vivo: Montar cena, o motor (ver BWCena.hpp).
******************************************************************************/
#include "BWCena.hpp"

#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <qt-wrappers.hpp>

#include <QDateTime>
#include <QFileInfo>
#include <QPainterPath>
#include <QPolygonF>
#include <qfloat16.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <set>

namespace {

BWCena *motorDaCena = nullptr;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

/* ---- a janela: imagem de uma fonte com máscara, borda e sombra ---- */

const char *const kEfeito = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d distancias;
uniform float2 total;
uniform float2 caixa;
uniform float margem;
uniform float raio;
uniform float borda;
uniform float4 cor_borda;
uniform float sombra;
uniform float sombra_tam;
uniform float sombra_desce;
uniform float2 uv_ini;
uniform float2 uv_tam;
uniform float opacidade;
uniform float suave;

sampler_state ponto {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertData {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertData VSDefault(VertData v)
{
	VertData o;
	o.pos = mul(float4(v.pos.xyz, 1.0), ViewProj);
	o.uv = v.uv;
	return o;
}

float Distancia(float2 p, float r)
{
	float2 q = abs(p) - caixa * 0.5 + float2(r, r);
	return length(max(q, float2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - r;
}

/* d: distância até a beirada (negativa por dentro); ds: a mesma, para a sombra, que fica mais embaixo */
float4 Acabar(float4 img, float d, float ds)
{
	float dentro = clamp(0.5 - d, 0.0, 1.0);
	if (suave > 0.5) {
		dentro = smoothstep(0.0, 1.0, clamp(-d / suave, 0.0, 1.0));
	}
	float4 cor = img;
	if (borda > 0.0) {
		cor = lerp(cor_borda, img, clamp(0.5 - (d + borda), 0.0, 1.0));
	}
	cor = cor * dentro;
	if (sombra > 0.0) {
		float s = sombra * (1.0 - smoothstep(-0.35 * sombra_tam, sombra_tam, ds));
		cor.a = cor.a + s * (1.0 - cor.a);
	}
	return cor * opacidade;
}

float4 Compor(float4 img, float2 p)
{
	return Acabar(img, Distancia(p, raio), Distancia(p - float2(0.0, sombra_desce), raio));
}

/* os desenhos (triângulo, estrela...): a distância vem pronta numa textura */
float4 ComporForma(float4 img, float2 uv)
{
	return Acabar(img, distancias.Sample(ponto, uv).x, distancias.Sample(ponto, uv - float2(0.0, sombra_desce / total.y)).x);
}

float2 Lugar(float2 uv)
{
	return uv_ini + ((uv * total - float2(margem, margem)) / caixa) * uv_tam;
}

float4 PSForma(VertData v) : TARGET
{
	return ComporForma(image.Sample(ponto, Lugar(v.uv)), v.uv);
}

float4 PSUm(VertData v) : TARGET
{
	return Compor(image.Sample(ponto, Lugar(v.uv)), v.uv * total - total * 0.5);
}

/* janela reta, sem borda nem sombra: só a imagem */
float4 PSReto(VertData v) : TARGET
{
	return image.Sample(ponto, Lugar(v.uv));
}

/* imagem até umas três vezes maior que a janela: 4 pontos bastam, porque cada um já é a média de 4 */
float4 Quatro(float2 uv)
{
	float2 q = uv_tam / caixa * 0.25;
	float2 l = Lugar(uv);
	return (image.Sample(ponto, l + float2(-q.x, -q.y)) + image.Sample(ponto, l + float2(q.x, -q.y)) +
		image.Sample(ponto, l + float2(-q.x, q.y)) + image.Sample(ponto, l + float2(q.x, q.y))) * 0.25;
}

float4 PSRetoQuatro(VertData v) : TARGET
{
	return Quatro(v.uv);
}

float4 PSQuatro(VertData v) : TARGET
{
	return Compor(Quatro(v.uv), v.uv * total - total * 0.5);
}

/* imagem muito maior que a janela: média de 16 pontos, senão letra pequena e listra ficam piscando */
float4 Dezesseis(float2 uv)
{
	float2 passo = uv_tam / caixa * 0.25;
	float2 base = Lugar(uv) - passo * 1.5;
	float4 soma = float4(0.0, 0.0, 0.0, 0.0);
	for (int y = 0; y < 4; y++) {
		for (int x = 0; x < 4; x++) {
			soma += image.Sample(ponto, base + passo * float2(x, y));
		}
	}
	return soma * 0.0625;
}

float4 PSMuitos(VertData v) : TARGET
{
	return Compor(Dezesseis(v.uv), v.uv * total - total * 0.5);
}

float4 PSFormaQuatro(VertData v) : TARGET
{
	return ComporForma(Quatro(v.uv), v.uv);
}

float4 PSFormaMuitos(VertData v) : TARGET
{
	return ComporForma(Dezesseis(v.uv), v.uv);
}

technique Um
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSUm(v);
	}
}

technique Reto
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSReto(v);
	}
}

technique RetoQuatro
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSRetoQuatro(v);
	}
}

technique Quatro
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSQuatro(v);
	}
}

technique Forma
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSForma(v);
	}
}

technique FormaQuatro
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSFormaQuatro(v);
	}
}

technique FormaMuitos
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSFormaMuitos(v);
	}
}

technique Muitos
{
	pass
	{
		vertex_shader = VSDefault(v);
		pixel_shader  = PSMuitos(v);
	}
}
)";

struct Desenho {
	int l = 16, a = 16; /* a janela, em pontos da tela, sem a sombra */
	int margem = 0;
	float raio = 0;
	float borda = 0;
	struct vec4 corDaBorda = {};
	bool sombra = false;
	float sombraTam = 0, sombraDesce = 0, sombraForca = 0;
	float opacidade = 1, suave = 0;
	bool espelhar = false;
	/* desenho livre: a distância até a beirada, em meia precisão, numa grade menor que a janela */
	QByteArray distancias;
	QSize grade;
	float focoX = 0.5f, focoY = 0.5f, zoom = 1.0f;
	float corte[4] = {0, 0, 0, 0};
	bool eArte = false;
	QImage arte;
	QImage etiqueta;
};

struct Janela {
	std::mutex trava;
	Desenho d;
	bool texturasVelhas = true;
	bool distanciasVelhas = false;
	obs_weak_source_t *alvo = nullptr;
	OBSSource propria; /* vídeo do fundo: só existe para esta janela */

	std::mutex travaDaConta;
	bool aMostra = false, ativa = false;
	OBSSource contaMostra, contaAtiva;

	gs_texture_t *texArte = nullptr;
	gs_texture_t *texEtiqueta = nullptr;
	gs_texture_t *texDistancias = nullptr;
	gs_texrender_t *captura = nullptr;
	bool capturada = false;

	/* só a linha da tela mexe nestes */
	QString dona;
	QString assinatura;
	QString assinaturaDaForma;
	QString arquivoDoVideo;
};

std::mutex travaDaLista;
std::set<Janela *> todasAsJanelas;
gs_effect_t *efeito = nullptr;
int quantasUsam = 0;
bool efeitoFalhou = false;

obs_source_t *AlvoDe(Janela *j)
{
	std::lock_guard<std::mutex> guarda(j->trava);
	return j->alvo ? obs_weak_source_get_source(j->alvo) : nullptr;
}

/* A fonte mostrada precisa ficar aberta (câmera) e tocando (vídeo) enquanto a janela aparece.
 * "Ativa" não põe o som dela no ar: o som só entra pela árvore de fontes, e a janela não mostra filhos. */
void Contar(Janela *j)
{
	OBSSourceAutoRelease alvo = AlvoDe(j);
	OBSSource soltarMostra, soltarAtiva;
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		OBSSource querMostra = j->aMostra ? OBSSource(alvo.Get()) : OBSSource();
		OBSSource querAtiva = j->ativa ? OBSSource(alvo.Get()) : OBSSource();
		if (querAtiva != j->contaAtiva) {
			if (querAtiva) {
				obs_source_inc_active(querAtiva);
			}
			soltarAtiva = j->contaAtiva;
			j->contaAtiva = querAtiva;
		}
		if (querMostra != j->contaMostra) {
			if (querMostra) {
				obs_source_inc_showing(querMostra);
			}
			soltarMostra = j->contaMostra;
			j->contaMostra = querMostra;
		}
	}
	if (soltarAtiva) {
		obs_source_dec_active(soltarAtiva);
	}
	if (soltarMostra) {
		obs_source_dec_showing(soltarMostra);
	}
}

void Apontar(Janela *j, obs_source_t *alvo)
{
	obs_weak_source_t *fraco = alvo ? obs_source_get_weak_source(alvo) : nullptr;
	obs_weak_source_t *velho = nullptr;
	{
		std::lock_guard<std::mutex> guarda(j->trava);
		velho = j->alvo;
		j->alvo = fraco;
	}
	obs_weak_source_release(velho);
	Contar(j);
}

const char *JanelaNome(void *)
{
	return "Janela da cena (BW)";
}

void *JanelaCriar(obs_data_t *, obs_source_t *)
{
	Janela *j = new Janela();
	std::lock_guard<std::mutex> guarda(travaDaLista);
	todasAsJanelas.insert(j);
	obs_enter_graphics();
	if (quantasUsam++ == 0 && !efeito && !efeitoFalhou) {
		char *erro = nullptr;
		efeito = gs_effect_create(kEfeito, "bw_janela.effect", &erro);
		if (!efeito) {
			efeitoFalhou = true;
			blog(LOG_ERROR, "[BW cena] o desenho das janelas nao abriu: %s", erro ? erro : "sem detalhe");
		}
		bfree(erro);
	}
	obs_leave_graphics();
	return j;
}

void JanelaDestruir(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		j->aMostra = false;
		j->ativa = false;
	}
	Apontar(j, nullptr);
	std::lock_guard<std::mutex> guarda(travaDaLista);
	todasAsJanelas.erase(j);
	obs_enter_graphics();
	gs_texture_destroy(j->texArte);
	gs_texture_destroy(j->texEtiqueta);
	gs_texture_destroy(j->texDistancias);
	gs_texrender_destroy(j->captura);
	if (--quantasUsam == 0) {
		gs_effect_destroy(efeito);
		efeito = nullptr;
	}
	obs_leave_graphics();
	delete j;
}

uint32_t JanelaLargura(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	std::lock_guard<std::mutex> guarda(j->trava);
	return uint32_t(j->d.l + 2 * j->d.margem);
}

uint32_t JanelaAltura(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	std::lock_guard<std::mutex> guarda(j->trava);
	return uint32_t(j->d.a + 2 * j->d.margem);
}

void JanelaMostrar(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		j->aMostra = true;
	}
	Contar(j);
}

void JanelaEsconder(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		j->aMostra = false;
	}
	Contar(j);
}

void JanelaAtivar(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		j->ativa = true;
	}
	Contar(j);
}

void JanelaDesativar(void *dados)
{
	Janela *j = static_cast<Janela *>(dados);
	{
		std::lock_guard<std::mutex> guarda(j->travaDaConta);
		j->ativa = false;
	}
	Contar(j);
}

void JanelaPassar(void *dados, float)
{
	static_cast<Janela *>(dados)->capturada = false;
}

gs_texture_t *Subir(const QImage &origem)
{
	if (origem.isNull()) {
		return nullptr;
	}
	const QImage img = origem.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	const uint8_t *linhas = img.constBits();
	if (img.bytesPerLine() != img.width() * 4) {
		return nullptr;
	}
	return gs_texture_create(uint32_t(img.width()), uint32_t(img.height()), GS_BGRA, 1, &linhas, 0);
}

void PorNumero(const char *nome, float valor)
{
	gs_effect_set_float(gs_effect_get_param_by_name(efeito, nome), valor);
}

void PorPar(const char *nome, float x, float y)
{
	struct vec2 v;
	vec2_set(&v, x, y);
	gs_effect_set_vec2(gs_effect_get_param_by_name(efeito, nome), &v);
}

/* A mesma cena aparece no quadro da mesa, na prévia e no ar. A imagem da fonte é tirada uma vez por quadro de vídeo
 * e serve para os três. */
gs_texture_t *Capturar(Janela *j, obs_source_t *alvo, uint32_t l, uint32_t a)
{
	if (j->capturada && j->captura) {
		return gs_texrender_get_texture(j->captura);
	}
	if (!j->captura) {
		j->captura = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	}
	gs_texrender_reset(j->captura);
	if (!gs_texrender_begin(j->captura, l, a)) {
		return nullptr;
	}
	struct vec4 limpo;
	vec4_zero(&limpo);
	gs_clear(GS_CLEAR_COLOR, &limpo, 0.0f, 0);
	gs_ortho(0.0f, float(l), 0.0f, float(a), -100.0f, 100.0f);
	gs_blend_state_push();
	gs_reset_blend_state();
	obs_source_video_render(alvo);
	gs_blend_state_pop();
	gs_texrender_end(j->captura);
	j->capturada = true;
	return gs_texrender_get_texture(j->captura);
}

void JanelaDesenhar(void *dados, gs_effect_t *)
{
	Janela *j = static_cast<Janela *>(dados);
	/* cena dentro de cena dentro de cena: passou de 6, para */
	static thread_local int fundura = 0;
	if (!efeito || fundura > 6) {
		return;
	}
	Desenho d;
	bool velhas = false, distanciasVelhas = false;
	{
		std::lock_guard<std::mutex> guarda(j->trava);
		d = j->d;
		velhas = j->texturasVelhas;
		j->texturasVelhas = false;
		distanciasVelhas = j->distanciasVelhas;
		j->distanciasVelhas = false;
	}
	if (distanciasVelhas) {
		gs_texture_destroy(j->texDistancias);
		const uint8_t *linhas = reinterpret_cast<const uint8_t *>(d.distancias.constData());
		j->texDistancias = d.distancias.isEmpty() ? nullptr
							  : gs_texture_create(uint32_t(d.grade.width()), uint32_t(d.grade.height()),
									      GS_R16F, 1, &linhas, 0);
	}
	if (velhas) {
		gs_texture_destroy(j->texArte);
		gs_texture_destroy(j->texEtiqueta);
		j->texArte = Subir(d.arte);
		j->texEtiqueta = Subir(d.etiqueta);
	}

	gs_texture_t *imagem = nullptr;
	float uvL = 1, uvA = 1, uvX = 0, uvY = 0;
	float escala = 1.0f;

	OBSSourceAutoRelease alvo = d.eArte ? nullptr : AlvoDe(j);
	const uint32_t fl = alvo ? obs_source_get_width(alvo) : 0;
	const uint32_t fa = alvo ? obs_source_get_height(alvo) : 0;
	if (fl && fa) {
		fundura++;
		imagem = Capturar(j, alvo, fl, fa);
		fundura--;
		/* cobre a janela inteira sem esticar: o que sobra fica de fora, pela parte escolhida */
		const float vistoL = std::max(0.04f, 1.0f - d.corte[0] - d.corte[2]), vistoA = std::max(0.04f, 1.0f - d.corte[1] - d.corte[3]);
		const float util = float(fl) * vistoL, alto = float(fa) * vistoA;
		escala = std::max(float(d.l) / util, float(d.a) / alto) * std::max(1.0f, d.zoom);
		uvL = std::min(1.0f, float(d.l) / (util * escala)) * vistoL;
		uvA = std::min(1.0f, float(d.a) / (alto * escala)) * vistoA;
		uvX = d.corte[0] + (vistoL - uvL) * d.focoX;
		uvY = d.corte[1] + (vistoA - uvA) * d.focoY;
	} else {
		imagem = j->texArte;
	}
	if (!imagem) {
		return;
	}

	if (d.espelhar) {
		uvX += uvL;
		uvL = -uvL;
	}

	const bool antes = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	const float fio = std::round(d.borda);
	const bool porForma = j->texDistancias != nullptr;
	const bool simples = d.raio < 0.5f && !d.sombra && !porForma && d.opacidade > 0.999f && d.suave <= 0.5f;
	if (simples) {
		/* o caso mais comum (janela reta, com ou sem borda): a borda são quatro faixas lisas e a imagem vai só por
		 * dentro. Pesa uma fração do desenho com máscara, e isso conta em notebook com vídeo integrado. */
		const float L = float(d.l), A = float(d.a);
		if (fio > 0.0f) {
			gs_effect_t *liso = obs_get_base_effect(OBS_EFFECT_SOLID);
			gs_effect_set_vec4(gs_effect_get_param_by_name(liso, "color"), &d.corDaBorda);
			const float faixas[4][4] = {
				{0, 0, L, fio}, {0, A - fio, L, fio}, {0, fio, fio, A - 2 * fio}, {L - fio, fio, fio, A - 2 * fio}};
			while (gs_effect_loop(liso, "Solid")) {
				for (const float *f : faixas) {
					gs_matrix_push();
					gs_matrix_translate3f(f[0], f[1], 0.0f);
					gs_draw_sprite(nullptr, 0, uint32_t(f[2]), uint32_t(f[3]));
					gs_matrix_pop();
				}
			}
		}
		const float dl = L - 2 * fio, da = A - 2 * fio;
		gs_effect_set_texture(gs_effect_get_param_by_name(efeito, "image"), imagem);
		PorPar("total", dl, da);
		PorPar("caixa", dl, da);
		PorNumero("margem", 0.0f);
		PorPar("uv_ini", uvX + uvL * fio / L, uvY + uvA * fio / A);
		PorPar("uv_tam", uvL * dl / L, uvA * da / A);
		const char *como = escala < 0.3f ? "Muitos" : (escala < 0.95f ? "RetoQuatro" : "Reto");
		if (escala < 0.3f) {
			/* "Muitos" usa todos os valores: no Windows, um que nunca foi posto faz a placa recusar o desenho inteiro */
			PorNumero("raio", 0.0f);
			PorNumero("borda", 0.0f);
			gs_effect_set_vec4(gs_effect_get_param_by_name(efeito, "cor_borda"), &d.corDaBorda);
			PorNumero("sombra", 0.0f);
			PorNumero("sombra_tam", 1.0f);
			PorNumero("sombra_desce", 0.0f);
			PorNumero("suave", 0.0f);
			PorNumero("opacidade", 1.0f);
		}
		gs_matrix_push();
		gs_matrix_translate3f(fio, fio, 0.0f);
		while (gs_effect_loop(efeito, como)) {
			gs_draw_sprite(nullptr, 0, uint32_t(dl), uint32_t(da));
		}
		gs_matrix_pop();
	} else {
		const float totalL = float(d.l + 2 * d.margem), totalA = float(d.a + 2 * d.margem);
		gs_effect_set_texture(gs_effect_get_param_by_name(efeito, "image"), imagem);
		PorPar("total", totalL, totalA);
		PorPar("caixa", float(d.l), float(d.a));
		PorNumero("margem", float(d.margem));
		PorNumero("raio", d.raio);
		PorNumero("borda", d.borda);
		gs_effect_set_vec4(gs_effect_get_param_by_name(efeito, "cor_borda"), &d.corDaBorda);
		PorNumero("sombra", d.sombra ? d.sombraForca : 0.0f);
		PorNumero("sombra_tam", std::max(1.0f, d.sombraTam));
		PorNumero("sombra_desce", d.sombraDesce);
		PorNumero("opacidade", d.opacidade);
		PorNumero("suave", d.suave);
		if (porForma) {
			gs_effect_set_texture(gs_effect_get_param_by_name(efeito, "distancias"), j->texDistancias);
		}
		PorPar("uv_ini", uvX, uvY);
		PorPar("uv_tam", uvL, uvA);
		const char *como = escala < 0.3f ? (porForma ? "FormaMuitos" : "Muitos")
					       : (escala < 0.95f ? (porForma ? "FormaQuatro" : "Quatro") : (porForma ? "Forma" : "Um"));
		while (gs_effect_loop(efeito, como)) {
			gs_draw_sprite(nullptr, 0, uint32_t(totalL), uint32_t(totalA));
		}
	}

	if (j->texEtiqueta) {
		gs_effect_t *comum = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(comum, "image"), j->texEtiqueta);
		gs_matrix_push();
		gs_matrix_translate3f(float(d.margem), float(d.margem + d.a) - float(gs_texture_get_height(j->texEtiqueta)), 0.0f);
		while (gs_effect_loop(comum, "Draw")) {
			gs_draw_sprite(j->texEtiqueta, 0, 0, 0);
		}
		gs_matrix_pop();
	}

	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(antes);
}

void RegistrarJanela()
{
	static bool feito = false;
	if (feito) {
		return;
	}
	feito = true;
	static struct obs_source_info info = {};
	info.id = "bw_janela";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED;
	info.get_name = JanelaNome;
	info.create = JanelaCriar;
	info.destroy = JanelaDestruir;
	info.get_width = JanelaLargura;
	info.get_height = JanelaAltura;
	info.show = JanelaMostrar;
	info.hide = JanelaEsconder;
	info.activate = JanelaAtivar;
	info.deactivate = JanelaDesativar;
	info.video_tick = JanelaPassar;
	info.video_render = JanelaDesenhar;
	info.icon_type = OBS_ICON_TYPE_CUSTOM;
	obs_register_source(&info);
}

bool EJanela(obs_source_t *fonte)
{
	const char *id = fonte ? obs_source_get_id(fonte) : nullptr;
	return id && strcmp(id, "bw_janela") == 0;
}

Janela *DadosDa(obs_source_t *fonte)
{
	return EJanela(fonte) ? static_cast<Janela *>(obs_obj_get_data(fonte)) : nullptr;
}

QString Uuid(obs_source_t *fonte)
{
	return fonte ? QT_UTF8(obs_source_get_uuid(fonte)) : QString();
}

/* O MOVER casa as peças das duas cenas pelo nome. A câmera em tela cheia tem o nome da entrada, então a janela
 * da câmera leva o mesmo nome: assim a imagem grande vira a pequena, em vez de uma sumir e a outra aparecer. */
QByteArray NomeParaOMover(obs_source_t *alvo)
{
	struct Achado {
		QByteArray nome;
		int quantas = 0;
	} achado;
	obs_scene_t *cena = obs_scene_from_source(alvo);
	if (cena) {
		obs_scene_enum_items(
			cena,
			[](obs_scene_t *, obs_sceneitem_t *item, void *dados) {
				Achado *a = static_cast<Achado *>(dados);
				if (obs_sceneitem_visible(item)) {
					a->nome = obs_source_get_name(obs_sceneitem_get_source(item));
					a->quantas++;
				}
				return true;
			},
			&achado);
	}
	return achado.quantas == 1 ? achado.nome : QByteArray(obs_source_get_name(alvo));
}

OBSSource FonteDa(const BWCamada &c)
{
	OBSSource achada;
	if (!c.fonteUuid.isEmpty()) {
		OBSSourceAutoRelease f = obs_get_source_by_uuid(QT_TO_UTF8(c.fonteUuid));
		achada = f.Get();
	}
	if (!achada && !c.fonte.isEmpty()) {
		OBSSourceAutoRelease f = obs_get_source_by_name(QT_TO_UTF8(c.fonte));
		achada = f.Get();
	}
	if (achada && (obs_source_removed(achada) || !obs_source_is_scene(achada))) {
		achada = nullptr;
	}
	return achada;
}

bool Contem(obs_source_t *onde, obs_source_t *procurada, int fundura)
{
	if (!onde || fundura > 12) {
		return false;
	}
	if (onde == procurada) {
		return true;
	}
	if (EJanela(onde)) {
		OBSSourceAutoRelease alvo = AlvoDe(DadosDa(onde));
		return Contem(alvo, procurada, fundura + 1);
	}
	obs_scene_t *cena = obs_scene_from_source(onde);
	if (!cena) {
		cena = obs_group_from_source(onde);
	}
	if (!cena) {
		return false;
	}
	std::vector<OBSSource> filhas;
	obs_scene_enum_items(
		cena,
		[](obs_scene_t *, obs_sceneitem_t *item, void *dados) {
			static_cast<std::vector<OBSSource> *>(dados)->push_back(obs_sceneitem_get_source(item));
			return true;
		},
		&filhas);
	for (OBSSource &filha : filhas) {
		if (Contem(filha, procurada, fundura + 1)) {
			return true;
		}
	}
	return false;
}

/* uma peça pronta para entrar na cena */
struct Peca {
	QString id;
	OBSSource fonte;
	OBSSceneItem item;
	float x = 0, y = 0;
	float l = 0, a = 0;
	bool visivel = true;
	bool som = false;
};

struct Troca {
	std::vector<Peca> pecas;
};

QString IdDaPeca(obs_sceneitem_t *item)
{
	OBSDataAutoRelease guardado = obs_sceneitem_get_private_settings(item);
	return QT_UTF8(obs_data_get_string(guardado, "bw_id"));
}

/* roda com a cena trancada: o próximo quadro de vídeo já sai com tudo no lugar */
/* as cópias desta cena que o programa pôs no ar (uma; durante uma transição, até duas) */
std::vector<OBSSource> CopiasNoAr(obs_source_t *cena)
{
	std::vector<OBSSource> achadas;
	OBSSourceAutoRelease saida = obs_get_output_source(0);
	if (!saida || obs_source_get_type(saida) != OBS_SOURCE_TYPE_TRANSITION) {
		return achadas;
	}
	for (const auto lado : {OBS_TRANSITION_SOURCE_A, OBS_TRANSITION_SOURCE_B}) {
		OBSSourceAutoRelease f = obs_transition_get_source(saida, lado);
		if (!f || f.Get() == cena || !obs_scene_from_source(f) ||
		    strcmp(obs_source_get_name(f), obs_source_get_name(cena)) != 0) {
			continue;
		}
		if (std::none_of(achadas.begin(), achadas.end(), [&](const OBSSource &a) { return a.Get() == f.Get(); })) {
			achadas.push_back(f.Get());
		}
	}
	return achadas;
}

void Trocar(void *dados, obs_scene_t *cena)
{
	Troca *troca = static_cast<Troca *>(dados);

	std::vector<OBSSceneItem> velhas;
	obs_scene_enum_items(
		cena,
		[](obs_scene_t *, obs_sceneitem_t *item, void *d) {
			static_cast<std::vector<OBSSceneItem> *>(d)->push_back(item);
			return true;
		},
		&velhas);
	for (OBSSceneItem &item : velhas) {
		const QString id = IdDaPeca(item);
		bool fica = false;
		for (Peca &peca : troca->pecas) {
			if (!peca.item && peca.id == id && obs_sceneitem_get_source(item) == peca.fonte.Get()) {
				peca.item = item;
				fica = true;
				break;
			}
		}
		if (!fica) {
			obs_sceneitem_remove(item);
		}
	}

	int lugar = 0;
	for (Peca &peca : troca->pecas) {
		if (!peca.item) {
			peca.item = obs_scene_add(cena, peca.fonte);
			if (!peca.item) {
				blog(LOG_ERROR, "[BW cena] uma peca nao entrou na cena");
				continue;
			}
			OBSDataAutoRelease guardado = obs_sceneitem_get_private_settings(peca.item);
			obs_data_set_string(guardado, "bw_id", QT_TO_UTF8(peca.id));
		}
		struct vec2 onde, inteiro;
		vec2_set(&onde, peca.x, peca.y);
		vec2_set(&inteiro, 1.0f, 1.0f);
		obs_sceneitem_defer_update_begin(peca.item);
		obs_sceneitem_set_alignment(peca.item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		/* a medida vai na peça, do mesmo tamanho da janela: na tela dá no mesmo, e é por ela que o MOVER
		 * encolhe ou cresce a câmera aos poucos em vez de trocar de tamanho de repente */
		const bool comMedida = !peca.som && peca.l > 0 && peca.a > 0;
		obs_sceneitem_set_bounds_type(peca.item, comMedida ? OBS_BOUNDS_STRETCH : OBS_BOUNDS_NONE);
		if (comMedida) {
			struct vec2 medida;
			vec2_set(&medida, peca.l, peca.a);
			obs_sceneitem_set_bounds(peca.item, &medida);
		}
		obs_sceneitem_set_rot(peca.item, 0.0f);
		obs_sceneitem_set_scale(peca.item, &inteiro);
		obs_sceneitem_set_pos(peca.item, &onde);
		if (peca.som) {
			/* só pelo som: a imagem fica reduzida a nada e fora da tela */
			struct obs_sceneitem_crop corte = {1 << 20, 1 << 20, 0, 0};
			obs_sceneitem_set_crop(peca.item, &corte);
		}
		obs_sceneitem_defer_update_end(peca.item);
		if (obs_sceneitem_visible(peca.item) != peca.visivel) {
			obs_sceneitem_set_visible(peca.item, peca.visivel);
		}
		obs_sceneitem_set_locked(peca.item, true);
		obs_sceneitem_set_order_position(peca.item, lugar++);
	}
}

/* A distância de cada ponto da grade até a beirada do desenho, em pontos da tela: negativa por dentro.
 * Dela saem, na placa de vídeo, o recorte, a borda, a sombra e a beirada suave, todos lisos. */
void Medir(Desenho &d, const QPainterPath &forma)
{
	struct Lado {
		float x, y, dx, dy, um;
	};
	std::vector<Lado> lados;
	for (const QPolygonF &volta : forma.toSubpathPolygons()) {
		for (int i = 0; i + 1 < volta.size(); i++) {
			const float dx = float(volta[i + 1].x() - volta[i].x()), dy = float(volta[i + 1].y() - volta[i].y());
			const float quadrado = dx * dx + dy * dy;
			if (quadrado > 1e-6f) {
				lados.push_back({float(volta[i].x()), float(volta[i].y()), dx, dy, 1.0f / quadrado});
			}
		}
	}
	const float totalL = float(d.l + 2 * d.margem), totalA = float(d.a + 2 * d.margem);
	/* curva tem muitos lados e é lisa: grade menor basta. Desenho de pontas retas ganha a grade maior. */
	const float maior = lados.size() > 40 ? 320.0f : 512.0f;
	const float passo = std::max(1.0f, std::max(totalL, totalA) / maior);
	const int gl = std::max(2, int(std::ceil(totalL / passo))), ga = std::max(2, int(std::ceil(totalA / passo)));
	d.grade = QSize(gl, ga);
	d.distancias.resize(gl * ga * 2);
	qfloat16 *saida = reinterpret_cast<qfloat16 *>(d.distancias.data());
	for (int gy = 0; gy < ga; gy++) {
		const float y = (float(gy) + 0.5f) * totalA / float(ga) - float(d.margem);
		for (int gx = 0; gx < gl; gx++) {
			const float x = (float(gx) + 0.5f) * totalL / float(gl) - float(d.margem);
			float perto = 1e12f;
			bool dentro = false;
			for (const Lado &lado : lados) {
				const float px = x - lado.x, py = y - lado.y;
				const float t = std::clamp((px * lado.dx + py * lado.dy) * lado.um, 0.0f, 1.0f);
				const float ex = px - lado.dx * t, ey = py - lado.dy * t;
				perto = std::min(perto, ex * ex + ey * ey);
				if ((py < 0.0f) != (py - lado.dy < 0.0f) && px < lado.dx * py / lado.dy) {
					dentro = !dentro;
				}
			}
			*saida++ = qfloat16(dentro ? -std::sqrt(perto) : std::sqrt(perto));
		}
	}
}

Desenho DesenhoDa(const BWCamada &c, const QSize &tela, const QSize &caixa)
{
	Desenho d;
	const float um = float(tela.width()) / 1920.0f;
	d.l = caixa.width();
	d.a = caixa.height();
	const float menor = float(std::min(d.l, d.a));
	const bool contorno = c.TemContorno();
	if (contorno) {
		const bool reto = c.tipo == BWCamada::Forma && c.desenho == BWCamada::Retangulo;
		if (c.mascara == BWCamada::Redonda) {
			d.raio = menor / 2;
		} else if (c.mascara == BWCamada::Curva || reto) {
			d.raio = c.cantos >= 0 ? menor / 2 * float(c.cantos) / 100.0f : (reto ? 0.0f : std::min(48.0f * um, menor * 0.4f));
		}
		d.borda = std::min(float(c.espessura) * um, menor * 0.49f);
		d.suave = menor * 0.5f * float(c.suave) / 100.0f;
	}
	d.opacidade = float(c.opacidade) / 100.0f;
	d.espelhar = c.espelhar;
	const QColor cor(c.corDaBorda);
	vec4_set(&d.corDaBorda, float(cor.redF()), float(cor.greenF()), float(cor.blueF()), 1.0f);
	d.sombra = c.sombra && contorno;
	d.sombraForca = float(c.forcaDaSombra) / 100.0f;
	d.sombraTam = 44.0f * um;
	d.sombraDesce = 14.0f * um;
	d.margem = d.sombra ? int(std::ceil(d.sombraTam + d.sombraDesce)) : 0;
	d.focoX = float(c.focoX);
	d.focoY = float(c.focoY);
	d.zoom = float(c.zoom);
	for (int k = 0; k < 4; k++) {
		d.corte[k] = float(c.corte[k]) / 100.0f;
	}
	return d;
}

} // namespace

/* ------------------------------------------------------------------------- */

BWCena *BWCena::Instalar(QObject *dono)
{
	if (!motorDaCena) {
		motorDaCena = new BWCena(dono);
	}
	return motorDaCena;
}

BWCena *BWCena::Motor()
{
	return motorDaCena;
}

BWCena::BWCena(QObject *dono) : QObject(dono)
{
	RegistrarJanela();
	obs_frontend_add_event_callback(BWCena::Evento, this);
}

BWCena::~BWCena()
{
	obs_frontend_remove_event_callback(BWCena::Evento, this);
	if (motorDaCena == this) {
		motorDaCena = nullptr;
	}
}

QSize BWCena::TelaBase()
{
	struct obs_video_info tela = {};
	if (!obs_get_video_info(&tela) || !tela.base_width || !tela.base_height) {
		return QSize(1920, 1080);
	}
	return QSize(int(tela.base_width), int(tela.base_height));
}

bool BWCena::Ler(obs_source_t *cena, BWCenaDoc &saida)
{
	if (!cena || !obs_source_is_scene(cena)) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *texto = obs_data_get_string(guardado, "bw_cena");
	return texto && *texto && BWCenaDoc::DoTexto(QByteArray(texto), saida);
}

bool BWCena::Montada(obs_source_t *cena)
{
	if (!cena || !obs_source_is_scene(cena)) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *texto = obs_data_get_string(guardado, "bw_cena");
	return texto && *texto;
}

std::vector<OBSSource> BWCena::FontesDaMesa()
{
	std::vector<std::pair<long long, OBSSource>> ordenadas;
	obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(lista.sources.array[i]);
		ordenadas.emplace_back(obs_data_get_int(guardado, "bw_fonte_ordem"), OBSSource(lista.sources.array[i]));
	}
	obs_frontend_source_list_free(&lista);
	std::stable_sort(ordenadas.begin(), ordenadas.end(),
			 [](const auto &a, const auto &b) { return a.first < b.first; });
	std::vector<OBSSource> fontes;
	for (auto &par : ordenadas) {
		fontes.push_back(par.second);
	}
	return fontes;
}

bool BWCena::FariaVolta(obs_source_t *cena, obs_source_t *fonte)
{
	return cena && fonte && Contem(fonte, cena, 0);
}

void BWCena::MarcarPapel(obs_source_t *fonte, const QString &papel)
{
	if (!fonte || papel.isEmpty()) {
		return;
	}
	for (OBSSource &outra : FontesDaMesa()) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(outra);
		if (outra.Get() == fonte) {
			obs_data_set_string(guardado, "bw_papel", QT_TO_UTF8(papel));
		} else if (papel == QT_UTF8(obs_data_get_string(guardado, "bw_papel"))) {
			obs_data_erase(guardado, "bw_papel");
		}
	}
}

void BWCena::Resolver(BWCenaDoc &doc, obs_source_t *menosEsta)
{
	const std::vector<OBSSource> fontes = FontesDaMesa();
	for (BWCamada &c : doc.camadas) {
		if (c.tipo != BWCamada::Fonte) {
			continue;
		}
		OBSSource achada = FonteDa(c);
		if (!achada && !c.papel.isEmpty()) {
			/* primeiro quem já fez este papel neste evento; depois quem tem o mesmo nome */
			for (const OBSSource &f : fontes) {
				OBSDataAutoRelease guardado = obs_source_get_private_settings(f);
				if (c.papel == QT_UTF8(obs_data_get_string(guardado, "bw_papel"))) {
					achada = f;
					break;
				}
			}
			for (size_t i = 0; !achada && i < fontes.size(); i++) {
				if (c.papel.compare(QT_UTF8(obs_source_get_name(fontes[i])), Qt::CaseInsensitive) == 0) {
					achada = fontes[i];
				}
			}
		}
		if (achada && menosEsta && FariaVolta(menosEsta, achada)) {
			achada = nullptr;
		}
		if (achada) {
			c.fonte = QT_UTF8(obs_source_get_name(achada));
			c.fonteUuid = Uuid(achada);
		}
	}
}

bool BWCena::Aplicar(obs_source_t *fonteDaCena, BWCenaDoc doc, bool rascunho)
{
	OBSScene cena = obs_scene_from_source(fonteDaCena);
	if (!cena) {
		return false;
	}
	const QSize tela = TelaBase();
	const QString dona = Uuid(fonteDaCena);

	/* as janelas que esta cena já tem */
	std::vector<OBSSource> minhas;
	std::vector<QString> idsDelas;
	{
		struct Junta {
			std::vector<OBSSource> *fontes;
			std::vector<QString> *ids;
		} junta{&minhas, &idsDelas};
		obs_scene_enum_items(
			cena,
			[](obs_scene_t *, obs_sceneitem_t *item, void *dados) {
				Junta *j = static_cast<Junta *>(dados);
				j->fontes->push_back(obs_sceneitem_get_source(item));
				j->ids->push_back(IdDaPeca(item));
				return true;
			},
			&junta);
	}

	Troca troca;
	std::vector<Peca> sons;
	for (BWCamada &c : doc.camadas) {
		OBSSource alvo;
		if (c.tipo == BWCamada::Fonte) {
			alvo = FonteDa(c);
			if (alvo && FariaVolta(fonteDaCena, alvo)) {
				blog(LOG_WARNING, "[BW cena] '%s' nao pode ficar dentro dela mesma", obs_source_get_name(alvo));
				alvo = nullptr;
			}
			if (alvo) {
				c.fonte = QT_UTF8(obs_source_get_name(alvo));
				c.fonteUuid = Uuid(alvo);
			}
		}

		OBSSource janela;
		for (size_t i = 0; i < minhas.size(); i++) {
			Janela *j = DadosDa(minhas[i]);
			if (j && idsDelas[i] == c.id && j->dona == dona) {
				janela = minhas[i];
				break;
			}
		}
		const QByteArray nome = alvo ? NomeParaOMover(alvo) : c.Nome().toUtf8();
		if (!janela) {
			OBSSourceAutoRelease nova = obs_source_create_private("bw_janela", nome.constData(), nullptr);
			if (!nova) {
				blog(LOG_ERROR, "[BW cena] nao consegui criar uma janela");
				return false;
			}
			janela = nova.Get();
			DadosDa(janela)->dona = dona;
		} else if (nome != obs_source_get_name(janela)) {
			obs_source_set_name(janela, nome.constData());
		}
		Janela *j = DadosDa(janela);

		const QSize caixa(std::max(8, int(std::lround(c.l * tela.width() / 100.0))),
				  std::max(8, int(std::lround(c.a * tela.height() / 100.0))));
		Desenho d = DesenhoDa(c, tela, caixa);

		/* desenho livre: a medida só é refeita quando muda a forma ou o tamanho; arrastar não custa nada */
		QString assinaturaDaForma;
		if ((c.tipo == BWCamada::Fonte && c.mascara == BWCamada::PorDesenho) ||
		    (c.tipo == BWCamada::Forma && c.estilo == BWCamada::Cheia && c.desenho != BWCamada::Retangulo)) {
			assinaturaDaForma = QString("%1|%2|%3|%4|%5").arg(c.desenho).arg(c.cantos).arg(d.l).arg(d.a).arg(d.margem);
		}
		const bool outraForma = assinaturaDaForma != j->assinaturaDaForma;
		if (outraForma) {
			if (!assinaturaDaForma.isEmpty()) {
				Medir(d, BWCenaPintura::CaminhoDa(c, QSizeF(d.l, d.a)));
			}
			j->assinaturaDaForma = assinaturaDaForma;
		}

		/* vídeo do fundo: em volta, sem som, só desta janela */
		const bool video = c.tipo == BWCamada::Fundo && c.fundo == BWCamada::FundoVideo;
		if (video && (!j->propria || j->arquivoDoVideo != c.arquivo)) {
			OBSDataAutoRelease ajustes = obs_data_create();
			obs_data_set_bool(ajustes, "is_local_file", true);
			obs_data_set_string(ajustes, "local_file", QT_TO_UTF8(c.arquivo));
			obs_data_set_bool(ajustes, "looping", true);
			obs_data_set_bool(ajustes, "restart_on_activate", false);
			obs_data_set_bool(ajustes, "close_when_inactive", false);
			OBSSourceAutoRelease v = obs_source_create_private("ffmpeg_source", "BW fundo em video", ajustes);
			if (v) {
				obs_source_set_muted(v, true);
			}
			j->propria = v.Get();
			j->arquivoDoVideo = c.arquivo;
		} else if (!video && j->propria) {
			j->propria = nullptr;
			j->arquivoDoVideo.clear();
		}
		if (video) {
			alvo = j->propria;
		}

		/* pintura: só refaz quando muda alguma coisa que aparece nela */
		d.eArte = !c.TemImagemViva();
		const bool vazia = c.tipo == BWCamada::Fonte && !alvo;
		QString assinatura;
		if (d.eArte) {
			const QFileInfo arq(c.arquivo);
			assinatura = QStringList({QString::number(int(c.tipo)), QString::number(c.fundo), c.cor1, c.cor2, c.arquivo,
						  c.arquivo.isEmpty() ? QString() : arq.lastModified().toString(Qt::ISODate), c.texto1,
						  c.texto2, QString::number(c.focoX), QString::number(c.focoY), QString::number(c.zoom),
						  QString::number(caixa.width()), QString::number(caixa.height()),
						  rascunho ? "r" : "m", QString::number(c.estilo), QString::number(c.desenho),
						  QString::number(c.cantos), QString::number(c.furo), QString::number(c.espessura), c.corDaBorda})
					     .join('|');
		} else if (vazia && rascunho) {
			assinatura = QString("vazia|%1|%2|%3").arg(c.Nome()).arg(caixa.width()).arg(caixa.height());
		} else if (rascunho) {
			assinatura = "nome|" + c.Nome();
		}
		const bool mudou = assinatura != j->assinatura;
		if (mudou) {
			if (d.eArte) {
				BWCamada naTela = c;
				naTela.espessura = c.espessura * tela.width() / 1920.0;
				d.arte = BWCenaPintura::Arte(naTela, caixa, rascunho);
			} else if (vazia && rascunho) {
				d.arte = BWCenaPintura::Vazia(c, caixa);
			} else if (rascunho) {
				d.etiqueta = BWCenaPintura::Etiqueta(c.Nome(), tela.width() / 1920.0);
			}
			j->assinatura = assinatura;
		}
		{
			std::lock_guard<std::mutex> guarda(j->trava);
			if (!mudou) {
				d.arte = j->d.arte;
				d.etiqueta = j->d.etiqueta;
			}
			if (!outraForma) {
				d.distancias = j->d.distancias;
				d.grade = j->d.grade;
			}
			j->d = d;
			j->texturasVelhas = j->texturasVelhas || mudou;
			j->distanciasVelhas = j->distanciasVelhas || outraForma;
		}
		Apontar(j, alvo);

		Peca peca;
		peca.id = c.id;
		peca.fonte = janela;
		peca.x = float(std::lround(c.x * tela.width() / 100.0) - d.margem);
		peca.y = float(std::lround(c.y * tela.height() / 100.0) - d.margem);
		peca.l = float(caixa.width() + 2 * d.margem);
		peca.a = float(caixa.height() + 2 * d.margem);
		peca.visivel = !c.oculta;
		troca.pecas.push_back(peca);

		/* som desta cena: a fonte de verdade, uma vez só mesmo que apareça em duas janelas */
		if (!rascunho && doc.som == BWCenaDoc::SomDaCena && c.tipo == BWCamada::Fonte && alvo && c.som && !c.oculta) {
			const bool jaTem = std::any_of(sons.begin(), sons.end(),
						       [&](const Peca &p) { return p.fonte.Get() == alvo.Get(); });
			if (!jaTem) {
				Peca som;
				som.id = "som:" + c.fonteUuid;
				som.fonte = alvo;
				som.som = true;
				som.x = float(-4 * tela.width());
				som.y = float(-4 * tela.height());
				sons.push_back(som);
			}
		}
	}
	/* o som vem DEPOIS das janelas: o MOVER casa a primeira peça que tem a fonte, e tem de ser a que se vê */
	troca.pecas.insert(troca.pecas.end(), sons.begin(), sons.end());

	/* com PRÉVIA e NO AR separados, o que está no ar é uma cópia da cena: muda junto, senão a troca confirmada
	 * mexeria só na mesa e o público continuaria vendo a cena velha */
	std::vector<OBSSource> noAr;
	if (!rascunho) {
		noAr = CopiasNoAr(fonteDaCena);
	}
	for (OBSSource &copia : noAr) {
		Troca igual = troca;
		obs_scene_atomic_update(obs_scene_from_source(copia), Trocar, &igual);
	}
	obs_scene_atomic_update(cena, Trocar, &troca);

	if (!rascunho) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(fonteDaCena);
		obs_data_set_string(guardado, "bw_cena", doc.Texto().constData());
	}
	return true;
}

OBSSource BWCena::Criar(BWCenaDoc doc)
{
	const QString base = doc.nome.trimmed().isEmpty() ? T("Cena montada") : doc.nome.trimmed();
	QString nome = base;
	for (int n = 2; n < 1000; n++) {
		OBSSourceAutoRelease existe = obs_get_source_by_name(QT_TO_UTF8(nome));
		if (!existe) {
			break;
		}
		nome = QString("%1 %2").arg(base).arg(n);
	}
	doc.nome = nome;
	/* a cena nasce com o documento dentro e já montada: ninguém vê uma cena vazia passar */
	refazendo = true;
	OBSSceneAutoRelease cena = obs_scene_create(QT_TO_UTF8(nome));
	refazendo = false;
	if (!cena) {
		return nullptr;
	}
	obs_source_t *fonte = obs_scene_get_source(cena);
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonte);
	obs_data_set_int(guardado, "bw_fonte_ordem", QDateTime::currentMSecsSinceEpoch());
	if (!Aplicar(fonte, doc, false)) {
		obs_source_remove(fonte);
		return nullptr;
	}
	blog(LOG_INFO, "[BW cena] cena nova na mesa: '%s', %d camadas", QT_TO_UTF8(nome), int(doc.camadas.size()));
	return OBSSource(fonte);
}

/* Ao abrir o evento as janelas não existem (não são salvas): são refeitas do documento de cada cena.
 * Também quando uma fonte some, volta, troca de nome ou uma cena é duplicada. */
void BWCena::Refazer()
{
	if (refazendo || fechando) {
		return;
	}
	refazendo = true;
	int quantas = 0;
	for (OBSSource &cena : FontesDaMesa()) {
		BWCenaDoc doc;
		if (Ler(cena, doc)) {
			Resolver(doc, cena);
			Aplicar(cena, doc, false);
			quantas++;
		}
	}
	refazendo = false;
	if (quantas) {
		blog(LOG_INFO, "[BW cena] %d cena(s) montada(s) conferida(s)", quantas);
	}
}

void BWCena::Evento(enum obs_frontend_event evento, void *dados)
{
	BWCena *eu = static_cast<BWCena *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT: {
		/* as fontes do evento vão ser destruídas: as janelas soltam tudo antes */
		eu->fechando = true;
		std::lock_guard<std::mutex> guarda(travaDaLista);
		for (Janela *j : todasAsJanelas) {
			if (!j->propria) {
				Apontar(j, nullptr);
			}
		}
		break;
	}
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		eu->fechando = false;
		eu->Refazer();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		eu->Refazer();
		break;
	default:
		break;
	}
}
