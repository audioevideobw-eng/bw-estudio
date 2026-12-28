/******************************************************************************
    BW Estúdio ao vivo: a tela de arrastar (ver BWArraste.hpp).
******************************************************************************/
#include "BWArraste.hpp"

#include <widgets/OBSQTDisplay.hpp>
#include <graphics/vec4.h>
#include <util/base.h>

#include <QMouseEvent>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
const double kIma = 0.8;       /* % de distância em que a peça gruda numa linha */
const double kAlcaPontos = 11; /* o quanto se erra a ponta e ainda pega */
const double kMargem = 3.0;    /* margem de segurança, em % da largura */

QSize Base()
{
	struct obs_video_info ovi = {};
	return obs_get_video_info(&ovi) && ovi.base_width ? QSize(int(ovi.base_width), int(ovi.base_height)) : QSize(1920, 1080);
}
} // namespace

BWArraste::BWArraste(QWidget *pai) : QWidget(pai)
{
	setMinimumSize(320, 180);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	tela = new OBSQTDisplay(this);
	tela->setMouseTracking(true);
	tela->installEventFilter(this);
	tela->setAccessibleName(QString::fromUtf8("Como vai ficar"));
	tela->SetDisplayBackgroundColor(QColor("#11141B"));
	connect(tela, &OBSQTDisplay::DisplayCreated, this,
		[this](OBSQTDisplay *w) { obs_display_add_draw_callback(w->GetDisplay(), BWArraste::Desenhar, this); });
	conferencia = new QTimer(this);
	conferencia->setInterval(700);
	connect(conferencia, &QTimer::timeout, this, &BWArraste::Conferir);
}

BWArraste::~BWArraste()
{
	if (tela->GetDisplay()) {
		obs_display_remove_draw_callback(tela->GetDisplay(), BWArraste::Desenhar, this);
	}
	AMostra(false);
}

/* Tela branca (dono, 28/12 00h23): a imagem ao vivo às vezes não nasce, porque a janela ainda não estava na tela quando ela
 * tentou. Aqui se confere que está mesmo desenhando; se não estiver, ela é refeita. */
void BWArraste::Conferir()
{
	const uint32_t agora = desenhos.load();
	if (agora != vistos) {
		vistos = agora;
		if (refeitas) {
			blog(LOG_INFO, "[BW arraste] a imagem voltou depois de refeita %d vez(es)", refeitas);
			refeitas = 0;
		}
		return;
	}
	if (window()->isMinimized() || refeitas >= 10) {
		return;
	}
	refeitas++;
	blog(LOG_WARNING, "[BW arraste] a imagem nao esta sendo desenhada (tela de video: %s, %d x %d); refazendo",
	     tela->GetDisplay() ? "existe" : "nao nasceu", tela->width(), tela->height());
	RefazerTela();
}

bool BWArraste::TemTela() const
{
	return tela->GetDisplay() != nullptr;
}

void BWArraste::RefazerTela()
{
	tela->hide();
	tela->show();
	tela->update();
}

void BWArraste::AMostra(bool sim)
{
	std::vector<OBSSource> soltar, pegar;
	{
		std::lock_guard<std::mutex> guarda(trava);
		aVista = sim;
		soltar = mostradas;
		pegar = sim ? imagens : std::vector<OBSSource>();
		mostradas = pegar;
	}
	/* primeiro pega as novas: uma fonte que continua não pisca */
	for (OBSSource &f : pegar) {
		obs_source_inc_showing(f);
	}
	for (OBSSource &f : soltar) {
		obs_source_dec_showing(f);
	}
}

void BWArraste::DefinirImagens(const std::vector<OBSSource> &novas)
{
	bool vista = false;
	{
		std::lock_guard<std::mutex> guarda(trava);
		if (imagens.size() == novas.size() &&
		    std::equal(imagens.begin(), imagens.end(), novas.begin(), [](const OBSSource &a, const OBSSource &b) { return a.Get() == b.Get(); })) {
			return;
		}
		imagens.clear();
		for (const OBSSource &f : novas) {
			if (f) {
				imagens.push_back(f);
			}
		}
		vista = aVista;
	}
	AMostra(vista);
}

void BWArraste::DefinirPecas(const std::vector<Peca> &novas, int qual)
{
	pecas = novas;
	escolhida = qual >= 0 && qual < int(pecas.size()) ? qual : -1;
	std::lock_guard<std::mutex> guarda(trava);
	temMarca = escolhida >= 0 && !soOlhar;
	if (temMarca) {
		marca = pecas[size_t(escolhida)].caixa;
		marcaPresa = !pecas[size_t(escolhida)].pega;
	}
}

void BWArraste::SoOlhar(bool sim)
{
	soOlhar = sim;
	DefinirPecas(std::vector<Peca>(pecas), escolhida);
}

void BWArraste::PedirPonto(bool sim)
{
	pedePonto = sim;
	tela->setCursor(sim ? Qt::CrossCursor : Qt::ArrowCursor);
}

void BWArraste::Marcar(double gx, double gy)
{
	std::lock_guard<std::mutex> guarda(trava);
	guiaX = gx;
	guiaY = gy;
}

void BWArraste::showEvent(QShowEvent *evento)
{
	QWidget::showEvent(evento);
	AMostra(true);
	vistos = desenhos.load();
	refeitas = 0;
	conferencia->start();
}

void BWArraste::hideEvent(QHideEvent *evento)
{
	QWidget::hideEvent(evento);
	conferencia->stop();
	AMostra(false);
}

void BWArraste::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	const QSize cabe = Base().scaled(size(), Qt::KeepAspectRatio);
	tela->setGeometry((width() - cabe.width()) / 2, (height() - cabe.height()) / 2, cabe.width(), cabe.height());
}

void BWArraste::Desenhar(void *dados, uint32_t cx, uint32_t cy)
{
	BWArraste *eu = static_cast<BWArraste *>(dados);
	eu->desenhos.fetch_add(1);
	std::vector<OBSSource> imagens;
	QRectF r;
	bool marca = false, presa = false;
	double gx = -1, gy = -1;
	{
		std::lock_guard<std::mutex> guarda(eu->trava);
		imagens = eu->imagens;
		marca = eu->temMarca;
		presa = eu->marcaPresa;
		r = eu->marca;
		gx = eu->guiaX;
		gy = eu->guiaY;
	}
	struct obs_video_info ovi = {};
	if (!cx || !cy || !obs_get_video_info(&ovi)) {
		return;
	}
	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport(0, 0, int(cx), int(cy));
	gs_ortho(0.0f, float(ovi.base_width), 0.0f, float(ovi.base_height), -100.0f, 100.0f);
	for (OBSSource &f : imagens) {
		const uint32_t l = obs_source_get_width(f), a = obs_source_get_height(f);
		if (!l || !a) {
			continue;
		}
		if (l == ovi.base_width && a == ovi.base_height) {
			obs_source_video_render(f);
			continue;
		}
		const float escala = std::min(float(ovi.base_width) / float(l), float(ovi.base_height) / float(a));
		gs_matrix_push();
		gs_matrix_translate3f((float(ovi.base_width) - float(l) * escala) / 2, (float(ovi.base_height) - float(a) * escala) / 2, 0.0f);
		gs_matrix_scale3f(escala, escala, 1.0f);
		obs_source_video_render(f);
		gs_matrix_pop();
	}

	gs_ortho(0.0f, float(cx), 0.0f, float(cy), -100.0f, 100.0f);
	gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *cor = gs_effect_get_param_by_name(solido, "color");
	const auto faixa = [](double fx, double fy, double fl, double fa) {
		gs_matrix_push();
		gs_matrix_translate3f(float(fx), float(fy), 0.0f);
		gs_draw_sprite(nullptr, 0, uint32_t(std::max(1.0, fl)), uint32_t(std::max(1.0, fa)));
		gs_matrix_pop();
	};
	struct vec4 ambar, azul, cinza, preto;
	vec4_from_rgba(&ambar, 0xFF47B5FF);
	vec4_from_rgba(&azul, 0xFFE0D03F);
	vec4_from_rgba(&cinza, 0xFFA0908A);
	vec4_from_rgba(&preto, 0xFF0D0806);
	const double L = double(cx) / 100.0, A = double(cy) / 100.0;
	if (gx >= 0 || gy >= 0) {
		gs_effect_set_vec4(cor, &azul);
		while (gs_effect_loop(solido, "Solid")) {
			if (gx >= 0) {
				faixa(gx * L - 1, 0, 2, cy);
			}
			if (gy >= 0) {
				faixa(0, gy * A - 1, cx, 2);
			}
		}
	}
	if (marca) {
		const double x0 = std::floor(r.left() * L), y0 = std::floor(r.top() * A), x1 = std::ceil(r.right() * L),
			     y1 = std::ceil(r.bottom() * A), f = 2;
		gs_effect_set_vec4(cor, presa ? &cinza : &ambar);
		while (gs_effect_loop(solido, "Solid")) {
			faixa(x0, y0, x1 - x0, f);
			faixa(x0, y1 - f, x1 - x0, f);
			faixa(x0, y0, f, y1 - y0);
			faixa(x1 - f, y0, f, y1 - y0);
		}
		if (!presa) {
			const double xs[3] = {x0, (x0 + x1) / 2, x1}, ys[3] = {y0, (y0 + y1) / 2, y1};
			for (int passada = 0; passada < 2; passada++) {
				const double t = passada ? 9 : 13;
				gs_effect_set_vec4(cor, passada ? &ambar : &preto);
				while (gs_effect_loop(solido, "Solid")) {
					for (int i = 0; i < 9; i++) {
						if (i != 4) {
							const double px = std::clamp(xs[i % 3], 7.0, double(cx) - 7);
							const double py = std::clamp(ys[i / 3], 7.0, double(cy) - 7);
							faixa(px - t / 2, py - t / 2, t, t);
						}
					}
				}
			}
		}
	}
	gs_viewport_pop();
	gs_projection_pop();
}

QPointF BWArraste::Ponto(const QMouseEvent *evento) const
{
	const QPointF p = evento->position();
	return QPointF(p.x() * 100.0 / std::max(1, tela->width()), p.y() * 100.0 / std::max(1, tela->height()));
}

int BWArraste::AlcaEm(const QPointF &onde) const
{
	if (soOlhar || escolhida < 0 || !pecas[size_t(escolhida)].pega) {
		return Nada;
	}
	const QRectF r = pecas[size_t(escolhida)].caixa;
	/* peça pequena: a área de pegar encolhe, para sobrar meio por onde mover */
	const double px = std::min(kAlcaPontos * 100.0 / std::max(1, tela->width()), r.width() / 4);
	const double py = std::min(kAlcaPontos * 100.0 / std::max(1, tela->height()), r.height() / 4);
	const double xs[3] = {std::clamp(r.left(), 0.0, 100.0), r.center().x(), std::clamp(r.right(), 0.0, 100.0)};
	const double ys[3] = {std::clamp(r.top(), 0.0, 100.0), r.center().y(), std::clamp(r.bottom(), 0.0, 100.0)};
	static const int cada[9] = {Esq | Cima, Cima, Dir | Cima, Esq, Nada, Dir, Esq | Baixo, Baixo, Dir | Baixo};
	for (int i = 0; i < 9; i++) {
		if (cada[i] != Nada && std::fabs(onde.x() - xs[i % 3]) <= px && std::fabs(onde.y() - ys[i / 3]) <= py) {
			return cada[i];
		}
	}
	return Nada;
}

int BWArraste::PecaEm(const QPointF &onde) const
{
	for (int i = int(pecas.size()) - 1; i >= 0; i--) {
		if (pecas[size_t(i)].caixa.contains(onde)) {
			return i;
		}
	}
	return -1;
}

void BWArraste::Cursor(const QPointF &onde)
{
	const int qual = alca != Nada ? alca : AlcaEm(onde);
	Qt::CursorShape forma = Qt::ArrowCursor;
	if (qual == (Esq | Cima) || qual == (Dir | Baixo)) {
		forma = Qt::SizeFDiagCursor;
	} else if (qual == (Dir | Cima) || qual == (Esq | Baixo)) {
		forma = Qt::SizeBDiagCursor;
	} else if (qual == Esq || qual == Dir) {
		forma = Qt::SizeHorCursor;
	} else if (qual == Cima || qual == Baixo) {
		forma = Qt::SizeVerCursor;
	} else {
		const int i = PecaEm(onde);
		if (i >= 0 && !soOlhar && pecas[size_t(i)].pega) {
			forma = Qt::SizeAllCursor;
		}
	}
	tela->setCursor(forma);
}

void BWArraste::Arrastar(const QPointF &onde, bool semIma)
{
	const Peca &peca = pecas[size_t(escolhida)];
	const double dx = onde.x() - pegou.x(), dy = onde.y() - pegou.y();
	double x0 = comoEra.left(), y0 = comoEra.top(), x1 = comoEra.right(), y1 = comoEra.bottom();
	double gx = -1, gy = -1;

	const QSize base = Base();
	const double margemY = kMargem * base.width() / std::max(1, base.height());
	std::vector<double> linhasX = {0, kMargem, 50, 100 - kMargem, 100}, linhasY = {0, margemY, 50, 100 - margemY, 100};
	for (int i = 0; i < int(pecas.size()); i++) {
		if (i != escolhida) {
			const QRectF &o = pecas[size_t(i)].caixa;
			linhasX.insert(linhasX.end(), {o.left(), o.right()});
			linhasY.insert(linhasY.end(), {o.top(), o.bottom()});
		}
	}
	const auto gruda = [semIma](const std::vector<double> &linhas, std::initializer_list<double> pontos, double &guia) {
		double melhor = kIma, anda = 0;
		for (double p : pontos) {
			for (double linha : linhas) {
				if (!semIma && std::fabs(linha - p) < melhor) {
					melhor = std::fabs(linha - p);
					anda = linha - p;
					guia = linha;
				}
			}
		}
		return anda;
	};

	if (alca == Mover) {
		x0 += dx;
		x1 += dx;
		y0 += dy;
		y1 += dy;
		const double ax = gruda(linhasX, {x0, (x0 + x1) / 2, x1}, gx), ay = gruda(linhasY, {y0, (y0 + y1) / 2, y1}, gy);
		/* nunca some da tela: uma ponta fica sempre à vista para pegar de volta */
		const double fx = std::clamp(x0 + ax, 4.0 - comoEra.width(), 96.0) - x0;
		const double fy = std::clamp(y0 + ay, 4.0 - comoEra.height(), 96.0) - y0;
		x0 += fx;
		x1 += fx;
		y0 += fy;
		y1 += fy;
	} else {
		if (alca & Esq) {
			x0 += dx;
			x0 = std::min(x0 + gruda(linhasX, {x0}, gx), x1 - 2);
		}
		if (alca & Dir) {
			x1 += dx;
			x1 = std::max(x1 + gruda(linhasX, {x1}, gx), x0 + 2);
		}
		if (alca & Cima) {
			y0 += dy;
			y0 = std::min(y0 + gruda(linhasY, {y0}, gy), y1 - 2);
		}
		if (alca & Baixo) {
			y1 += dy;
			y1 = std::max(y1 + gruda(linhasY, {y1}, gy), y0 + 2);
		}
		const bool ponta = (alca & (Esq | Dir)) && (alca & (Cima | Baixo));
		if ((ponta && peca.proporcao) || peca.sempre) {
			const double proporcao = comoEra.height() / std::max(0.1, comoEra.width());
			const bool pelaAltura = !(alca & (Esq | Dir));
			const double l = std::max(2.0, pelaAltura ? (y1 - y0) / proporcao : x1 - x0), a = l * proporcao;
			(alca & Esq ? x0 : x1) = alca & Esq ? x1 - l : x0 + l;
			(alca & Cima ? y0 : y1) = alca & Cima ? y1 - a : y0 + a;
			(pelaAltura ? gx : gy) = -1;
		}
	}
	Marcar(gx, gy);
	emit Mexeu(escolhida, QRectF(QPointF(x0, y0), QPointF(x1, y1)));
}

bool BWArraste::eventFilter(QObject *alvo, QEvent *evento)
{
	if (alvo != tela) {
		return QWidget::eventFilter(alvo, evento);
	}
	switch (evento->type()) {
	case QEvent::MouseButtonPress: {
		QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
		if (rato->button() != Qt::LeftButton) {
			break;
		}
		const QPointF onde = Ponto(rato);
		if (pedePonto) {
			PedirPonto(false);
			emit Tocou(std::clamp(onde.x() / 100, 0.0, 1.0), std::clamp(onde.y() / 100, 0.0, 1.0));
			return true;
		}
		if (soOlhar) {
			return true;
		}
		int qual = AlcaEm(onde);
		if (qual == Nada) {
			const int i = PecaEm(onde);
			if (i < 0) {
				return true;
			}
			if (i != escolhida) {
				emit Escolheu(i);
			}
			if (escolhida != i || !pecas[size_t(i)].pega) {
				return true;
			}
			qual = Mover;
		}
		alca = qual;
		pegou = onde;
		comoEra = pecas[size_t(escolhida)].caixa;
		return true;
	}
	case QEvent::MouseMove: {
		QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
		if (alca != Nada && (rato->buttons() & Qt::LeftButton) && escolhida >= 0) {
			Arrastar(Ponto(rato), rato->modifiers() & Qt::AltModifier);
		} else if (!pedePonto) {
			Cursor(Ponto(rato));
		}
		return true;
	}
	case QEvent::MouseButtonRelease:
		if (alca != Nada) {
			alca = Nada;
			Marcar();
			emit Parou(escolhida);
		}
		return true;
	default:
		break;
	}
	return QWidget::eventFilter(alvo, evento);
}
