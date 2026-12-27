/******************************************************************************
    BW Estúdio ao vivo: Montar cena, a tela (ver BWCenaPainel.hpp).
******************************************************************************/
#include "BWCenaPainel.hpp"
#include "BWCena.hpp"

#include <OBSApp.hpp>
#include <components/FlowLayout.hpp>
#include <qt-wrappers.hpp>
#include <widgets/OBSQTDisplay.hpp>

#include <graphics/vec4.h>

#include <QButtonGroup>
#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

const char *const kEstiloDaCena = R"(
#bwMontar { background: #06080D; }
#bwMontar QWidget { font-family: 'Inter', 'Open Sans', 'Segoe UI', Arial, sans-serif; }
#bwMontar QLabel { color: #F5F1EA; background: transparent; font-size: 13px; }
#bwMontar QLabel#cenaTitulo { font-size: 24px; font-weight: 600; }
#bwMontar QLabel#cenaParte { font-size: 15px; font-weight: 600; }
#bwMontar QLabel#cenaRotulo { color: #B4B8C2; font-size: 13px; }
#bwMontar QLabel#cenaMedida { font-size: 13px; font-weight: 600; }
#bwMontar QLabel#cenaAviso { background: #11141B; border-radius: 6px; padding: 10px 16px; font-size: 15px; font-weight: 500; }
#bwMontar #cenaLado { background: #11141B; border-radius: 6px; }
#bwMontar QScrollArea, #bwMontar #cenaMiolo { background: transparent; border: none; }
#bwMontar QLineEdit {
	background: #11141B; color: #F5F1EA; border: 1px solid #4A5060; border-radius: 6px; padding: 0 10px; margin: 0; font-size: 14px;
	height: 32px; min-height: 32px; max-height: 32px;
}
#bwMontar QLineEdit:focus { border-color: #FFB547; }
#bwMontar QPushButton {
	background: transparent; color: #F5F1EA; border: 1px solid #4A5060; border-radius: 6px; padding: 0 12px; margin: 0;
	font-size: 13px; font-weight: 600; height: 30px; min-height: 30px; max-height: 30px;
}
#bwMontar QPushButton:hover { border-color: #8A90A0; }
#bwMontar QPushButton:focus { border-color: #3FD0E0; }
#bwMontar QPushButton:checked { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwMontar QPushButton:disabled { color: #5B6478; border-color: #2A2F3A; }
#bwMontar QPushButton#cenaTopo { height: 40px; min-height: 40px; max-height: 40px; padding: 0 16px; font-size: 14px; }
#bwMontar QPushButton#cenaPor { height: 42px; min-height: 42px; max-height: 42px; padding: 0 18px; font-size: 14px; font-weight: 700;
	background: #FFB547; color: #06080D; border: none; }
#bwMontar QPushButton#cenaPor[ar="true"] { background: #C4262E; color: #FFFFFF; }
#bwMontar QPushButton#cenaAmostra { padding: 0; height: 34px; min-height: 34px; max-height: 34px; min-width: 40px; border: 1px solid #4A5060; }
#bwMontar QPushButton#cenaAmostra:checked { border: 3px solid #FFB547; background: transparent; }
#bwMontar QPushButton#cenaCor { padding: 0; height: 26px; min-height: 26px; max-height: 26px; min-width: 26px; max-width: 26px; border: 1px solid #4A5060; }
#bwMontar QPushButton#cenaDesenho { padding: 0; min-width: 34px; max-width: 34px; }
#bwMontar QPushButton#cenaCor:checked { border: 3px solid #FFB547; }
#bwMontar #cenaCamada { border: 1px solid #4A5060; border-radius: 6px; background: transparent; }
#bwMontar #cenaCamada[escolhida="true"] { background: #F5F0E8; border-color: #F5F0E8; }
#bwMontar #cenaCamada[destino="true"] { border: 2px solid #3FD0E0; }
#bwMontar #cenaCamada QPushButton { border: none; background: transparent; padding: 0; height: 28px; min-height: 28px; max-height: 28px; }
#bwMontar #cenaCamada QPushButton:focus { background: rgba(63, 208, 224, 60); }
#bwMontar #cenaCamada[escolhida="true"] QPushButton { color: #11141B; }
#bwMontar #cenaCamada QPushButton#cenaNome { text-align: left; }
#bwMontar #cenaCamada[oculta="true"] QPushButton#cenaNome { color: #8A90A0; }
#bwMontar QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
#bwMontar QScrollBar::handle:vertical { background: #3A404D; border-radius: 4px; min-height: 28px; }
#bwMontar QScrollBar::add-line:vertical, #bwMontar QScrollBar::sub-line:vertical { height: 0; }
#bwMontar QScrollBar::add-page:vertical, #bwMontar QScrollBar::sub-page:vertical { background: transparent; }
#bwMontar QSlider { height: 20px; min-height: 20px; max-height: 20px; }
#bwMontar QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #3A404D; }
#bwMontar QSlider::sub-page:horizontal { height: 6px; border-radius: 3px; background: #FFB547; }
#bwMontar QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; background: #FFB547; }
#bwMontar QSlider::sub-page:horizontal:disabled, #bwMontar QSlider::handle:horizontal:disabled { background: #4A5060; }
)";

const double kIma = 0.8;       /* % de distância em que a janela gruda numa linha */
const double kAlcaPontos = 11; /* tamanho para pegar uma ponta, em pontos da tela do operador */
const size_t kMaximoDeVoltas = 100;

QString NomeDeArquivo(QString nome)
{
	nome.replace(QRegularExpression("[^\\w \\-\\.]", QRegularExpression::UseUnicodePropertiesOption), "");
	nome = nome.simplified().left(80);
	while (nome.startsWith('.')) {
		nome.remove(0, 1);
	}
	return nome.isEmpty() ? T("cena") : nome;
}

QIcon Olho(bool aberto, const QColor &cor)
{
	QPixmap img(34, 34);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.scale(1.7, 1.7);
	p.setPen(QPen(cor, 1.7));
	QPainterPath forma;
	forma.moveTo(1.5, 10);
	forma.cubicTo(4, 5.2, 7, 4.5, 10, 4.5);
	forma.cubicTo(13, 4.5, 16, 5.2, 18.5, 10);
	forma.cubicTo(16, 14.8, 13, 15.5, 10, 15.5);
	forma.cubicTo(7, 15.5, 4, 14.8, 1.5, 10);
	p.drawPath(forma);
	p.drawEllipse(QPointF(10, 10), 2.6, 2.6);
	if (!aberto) {
		p.drawLine(QPointF(3, 17), QPointF(17, 3));
	}
	return QIcon(img);
}

QIcon Cadeado(bool preso, const QColor &cor)
{
	QPixmap img(34, 34);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.scale(1.7, 1.7);
	p.setPen(QPen(cor, 1.8));
	p.setBrush(preso ? QBrush(cor) : Qt::NoBrush);
	p.drawRoundedRect(QRectF(4, 9, 12, 8.5), 1.5, 1.5);
	p.setBrush(Qt::NoBrush);
	QPainterPath arco;
	arco.moveTo(6.5, 9);
	arco.lineTo(6.5, 6.5);
	arco.arcTo(QRectF(6.5, 3, 7, 7), 180, -180);
	if (preso) {
		arco.lineTo(13.5, 9);
	}
	p.drawPath(arco);
	return QIcon(img);
}

QRectF Caixa(const BWCamada &c)
{
	return QRectF(c.x, c.y, c.l, c.a);
}

} // namespace

/* ---- a tela grande --------------------------------------------------------- */

BWCenaTela::BWCenaTela(QWidget *parent) : QWidget(parent)
{
	setMinimumSize(320, 180);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	tela = new OBSQTDisplay(this);
	tela->setMouseTracking(true);
	tela->installEventFilter(this);
	tela->setAccessibleName(T("Tela da cena"));
	tela->SetDisplayBackgroundColor(QColor("#11141B"));
	connect(tela, &OBSQTDisplay::DisplayCreated, this,
		[this](OBSQTDisplay *w) { obs_display_add_draw_callback(w->GetDisplay(), BWCenaTela::Desenhar, this); });
}

BWCenaTela::~BWCenaTela()
{
	if (tela->GetDisplay()) {
		obs_display_remove_draw_callback(tela->GetDisplay(), BWCenaTela::Desenhar, this);
	}
}

void BWCenaTela::DefinirCena(obs_source_t *nova)
{
	std::lock_guard<std::mutex> guarda(trava);
	cena = nova;
}

void BWCenaTela::DefinirDoc(const BWCenaDoc &novo, int qual)
{
	doc = novo;
	escolhida = qual;
	std::lock_guard<std::mutex> guarda(trava);
	temMarca = qual >= 0 && qual < int(doc.camadas.size());
	if (temMarca) {
		const BWCamada &c = doc.camadas[size_t(qual)];
		marcaTravada = c.travada;
		mx = c.x;
		my = c.y;
		ml = c.l;
		ma = c.a;
	}
}

/* sempre na proporção da tela do evento, no alto e no meio do espaço que houver */
void BWCenaTela::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	const QSize base = BWCena::TelaBase();
	QSize cabe = base.scaled(size(), Qt::KeepAspectRatio);
	tela->setGeometry((width() - cabe.width()) / 2, 0, cabe.width(), cabe.height());
}

void BWCenaTela::Desenhar(void *dados, uint32_t cx, uint32_t cy)
{
	BWCenaTela *eu = static_cast<BWCenaTela *>(dados);
	OBSSource cena;
	bool marca = false, presa = false;
	double x = 0, y = 0, l = 0, a = 0, gx = -1, gy = -1;
	{
		std::lock_guard<std::mutex> guarda(eu->trava);
		cena = eu->cena;
		marca = eu->temMarca;
		presa = eu->marcaTravada;
		x = eu->mx;
		y = eu->my;
		l = eu->ml;
		a = eu->ma;
		gx = eu->guiaX;
		gy = eu->guiaY;
	}
	struct obs_video_info ovi = {};
	if (!cena || !cx || !cy || !obs_get_video_info(&ovi)) {
		return;
	}
	gs_projection_push();
	gs_viewport_push();
	gs_set_viewport(0, 0, int(cx), int(cy));
	gs_ortho(0.0f, float(ovi.base_width), 0.0f, float(ovi.base_height), -100.0f, 100.0f);
	obs_source_video_render(cena);

	gs_ortho(0.0f, float(cx), 0.0f, float(cy), -100.0f, 100.0f);
	gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *cor = gs_effect_get_param_by_name(solido, "color");
	const auto faixa = [&](double fx, double fy, double fl, double fa) {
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
		const double x0 = std::floor(x * L), y0 = std::floor(y * A), x1 = std::ceil((x + l) * L), y1 = std::ceil((y + a) * A);
		const double f = 3;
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

QPointF BWCenaTela::Ponto(const QMouseEvent *evento) const
{
	const QPointF p = evento->position();
	return QPointF(p.x() * 100.0 / std::max(1, tela->width()), p.y() * 100.0 / std::max(1, tela->height()));
}

int BWCenaTela::AlcaEm(const QPointF &onde) const
{
	if (escolhida < 0 || escolhida >= int(doc.camadas.size()) || doc.camadas[size_t(escolhida)].travada) {
		return Nada;
	}
	const QRectF r = Caixa(doc.camadas[size_t(escolhida)]);
	const double px = kAlcaPontos * 100.0 / std::max(1, tela->width());
	const double py = kAlcaPontos * 100.0 / std::max(1, tela->height());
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

int BWCenaTela::JanelaEm(const QPointF &onde) const
{
	/* a escolhida ganha se o toque foi dentro dela e nada a cobre; senão, a de cima */
	for (int i = int(doc.camadas.size()) - 1; i >= 0; i--) {
		const BWCamada &c = doc.camadas[size_t(i)];
		if (!c.oculta && Caixa(c).contains(onde) &&
		    BWCenaPintura::Cobre(c, QPointF((onde.x() - c.x) / c.l, (onde.y() - c.y) / c.a),
					 QSizeF(c.l * 19.2, c.a * 10.8))) {
			return i;
		}
	}
	return -1;
}

void BWCenaTela::Cursor(const QPointF &onde)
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
		const int i = JanelaEm(onde);
		if (i >= 0 && !doc.camadas[size_t(i)].travada) {
			forma = Qt::SizeAllCursor;
		}
	}
	tela->setCursor(forma);
}

/* semIma: com Alt apertado a janela anda livre */
void BWCenaTela::Arrastar(const QPointF &onde, bool semIma)
{
	const double dx = onde.x() - pegou.x(), dy = onde.y() - pegou.y();
	const BWCamada &c = comoEra;
	double x0 = c.x, y0 = c.y, x1 = c.x + c.l, y1 = c.y + c.a;
	double gx = -1, gy = -1;

	std::vector<double> linhasX = {0, 50, 100}, linhasY = {0, 50, 100};
	for (int i = 0; i < int(doc.camadas.size()); i++) {
		const BWCamada &o = doc.camadas[size_t(i)];
		if (i != escolhida && !o.oculta) {
			linhasX.insert(linhasX.end(), {o.x, o.x + o.l});
			linhasY.insert(linhasY.end(), {o.y, o.y + o.a});
		}
	}
	const auto gruda = [&](const std::vector<double> &linhas, std::initializer_list<double> pontos, double &guia) {
		double melhor = kIma, anda = 0;
		for (double p : pontos) {
			for (double linha : linhas) {
				if (std::fabs(linha - p) < melhor) {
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
		if (!semIma) {
			const double ax = gruda(linhasX, {x0, (x0 + x1) / 2, x1}, gx);
			const double ay = gruda(linhasY, {y0, (y0 + y1) / 2, y1}, gy);
			x0 += ax;
			x1 += ax;
			y0 += ay;
			y1 += ay;
		}
		/* nunca some da tela: pelo menos uma ponta de 4% fica à vista para pegar de volta */
		const double fx = std::clamp(x0, 4.0 - c.l, 96.0) - x0, fy = std::clamp(y0, 4.0 - c.a, 96.0) - y0;
		x0 += fx;
		x1 += fx;
		y0 += fy;
		y1 += fy;
	} else {
		if (alca & Esq) {
			x0 += dx;
			x0 += semIma ? 0 : gruda(linhasX, {x0}, gx);
			x0 = std::min(x0, x1 - 3);
		}
		if (alca & Dir) {
			x1 += dx;
			x1 += semIma ? 0 : gruda(linhasX, {x1}, gx);
			x1 = std::max(x1, x0 + 3);
		}
		if (alca & Cima) {
			y0 += dy;
			y0 += semIma ? 0 : gruda(linhasY, {y0}, gy);
			y0 = std::min(y0, y1 - 3);
		}
		if (alca & Baixo) {
			y1 += dy;
			y1 += semIma ? 0 : gruda(linhasY, {y1}, gy);
			y1 = std::max(y1, y0 + 3);
		}
		/* círculo continua círculo; pela ponta, logo e imagem guardam a proporção */
		const QSize base = BWCena::TelaBase();
		const double tela16 = double(base.width()) / double(base.height());
		const bool ponta = (alca & (Esq | Dir)) && (alca & (Cima | Baixo));
		double proporcao = 0; /* altura% por largura% */
		if (c.mascara == BWCamada::Redonda) {
			proporcao = tela16;
		} else if (ponta && (c.tipo == BWCamada::Logo || c.tipo == BWCamada::Imagem)) {
			proporcao = c.a / c.l;
		}
		if (proporcao > 0) {
			const bool pelaAltura = !(alca & (Esq | Dir));
			const double l = pelaAltura ? (y1 - y0) / proporcao : x1 - x0;
			const double a = l * proporcao;
			(alca & Esq ? x0 : x1) = alca & Esq ? x1 - l : x0 + l;
			(alca & Cima ? y0 : y1) = alca & Cima ? y1 - a : y0 + a;
			gy = pelaAltura ? gy : -1;
			gx = pelaAltura ? -1 : gx;
		}
	}
	{
		std::lock_guard<std::mutex> guarda(trava);
		guiaX = gx;
		guiaY = gy;
	}
	emit Mexeu(escolhida, x0, y0, x1 - x0, y1 - y0);
}

bool BWCenaTela::eventFilter(QObject *alvo, QEvent *evento)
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
		int qual = AlcaEm(onde);
		if (qual == Nada) {
			const int i = JanelaEm(onde);
			emit Escolheu(i);
			if (i < 0) {
				return true;
			}
			if (doc.camadas[size_t(i)].travada) {
				/* tocar numa travada só escolhe; o aviso vem se tentar arrastar */
				presa = i;
				pegou = onde;
				return true;
			}
			qual = Mover;
		}
		alca = qual;
		pegou = onde;
		comoEra = doc.camadas[size_t(escolhida)];
		emit ComecouAMexer();
		return true;
	}
	case QEvent::MouseMove: {
		QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
		if (presa >= 0 && (rato->buttons() & Qt::LeftButton) && (Ponto(rato) - pegou).manhattanLength() > 1.5) {
			emit Travada(presa);
			presa = -1;
		}
		if (alca != Nada && (rato->buttons() & Qt::LeftButton)) {
			Arrastar(Ponto(rato), rato->modifiers() & Qt::AltModifier);
		} else {
			Cursor(Ponto(rato));
		}
		return true;
	}
	case QEvent::MouseButtonRelease:
		presa = -1;
		if (alca != Nada) {
			alca = Nada;
			{
				std::lock_guard<std::mutex> guarda(trava);
				guiaX = guiaY = -1;
			}
			emit ParouDeMexer();
		}
		return true;
	default:
		break;
	}
	return QWidget::eventFilter(alvo, evento);
}

/* ---- cartão do modelo ------------------------------------------------------- */

BWCenaModelo::BWCenaModelo(const QString &nome, const BWCenaDoc &cena_, QWidget *parent) : QAbstractButton(parent), cena(cena_)
{
	setText(nome);
	setAccessibleName(nome);
	setCheckable(true);
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BWCenaModelo::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor("#11141B"));
	p.drawRoundedRect(rect(), 6, 6);
	const int l = width() - 16, a = l * 9 / 16;
	const double dpr = devicePixelRatioF();
	QImage img = BWCenaPintura::Miniatura(cena, QSize(int(l * dpr), int(a * dpr)));
	p.drawImage(QRectF(8, 8, l, a), img);
	QFont letra = font();
	letra.setPixelSize(12);
	letra.setWeight(QFont::DemiBold);
	p.setFont(letra);
	p.setPen(QColor("#F5F1EA"));
	p.drawText(QRectF(8, 8 + a + 4, l, height() - a - 14), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text());
	if (isChecked() || hasFocus()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(isChecked() ? QColor("#FFB547") : QColor("#3FD0E0"), 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 6, 6);
	}
}

/* ---- a tela inteira --------------------------------------------------------- */

QString BWCenaPainel::Pasta()
{
	char caminho[1024];
	if (GetAppConfigPath(caminho, sizeof(caminho), "obs-studio/bw-cenas") <= 0) {
		return QString();
	}
	const QString pasta = QT_UTF8(caminho);
	QDir().mkpath(pasta + "/modelos");
	QDir().mkpath(pasta + "/imagens");
	return pasta;
}

QPushButton *BWCenaPainel::Botao(const QString &texto, const char *classe, QWidget *pai)
{
	QPushButton *botao = new QPushButton(texto, pai);
	if (classe) {
		botao->setObjectName(classe);
	}
	botao->setCursor(Qt::PointingHandCursor);
	return botao;
}

QWidget *BWCenaPainel::Linha(const QString &rotulo, QWidget *conteudo)
{
	QWidget *linha = new QWidget(conteudo->parentWidget());
	QHBoxLayout *caixa = new QHBoxLayout(linha);
	caixa->setContentsMargins(0, 0, 0, 0);
	caixa->setSpacing(8);
	QLabel *nomeDela = new QLabel(rotulo, linha);
	nomeDela->setObjectName("cenaRotulo");
	nomeDela->setFixedWidth(108);
	nomeDela->setMinimumHeight(32);
	rotulos.push_back(nomeDela);
	caixa->addWidget(nomeDela, 0, Qt::AlignTop);
	caixa->addWidget(conteudo, 1);
	return linha;
}

BWCenaPainel::BWCenaPainel(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwMontar");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstiloDaCena);
	setFocusPolicy(Qt::StrongFocus);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(12);
	coluna->setSizeConstraint(QLayout::SetNoConstraint);

	/* ----- topo ----- */
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(10);
	QLabel *titulo = new QLabel(T("Montar cena"), this);
	titulo->setObjectName("cenaTitulo");
	nome = new QLineEdit(this);
	nome->setAccessibleName(T("Nome da cena"));
	nome->setPlaceholderText(T("Nome da cena"));
	nome->setMaxLength(80);
	nome->setMaximumWidth(320);
	connect(nome, &QLineEdit::textEdited, this, [this](const QString &texto) {
		doc.nome = texto.simplified();
		nomeDele = !doc.nome.isEmpty();
		alterada = true;
	});
	connect(nome, &QLineEdit::returnPressed, this, [this]() { setFocus(); });
	topo->addWidget(titulo);
	topo->addSpacing(6);
	topo->addWidget(nome, 1);
	topo->addStretch(1);
	QPushButton *carregar = Botao(T("Carregar cena"), "cenaTopo", this);
	QPushButton *exportar = Botao(T("Exportar cena"), "cenaTopo", this);
	QPushButton *salvar = Botao(T("Salvar como modelo"), "cenaTopo", this);
	por = Botao(T("Pôr na mesa"), "cenaPor", this);
	QPushButton *voltar = Botao(T("Voltar para a mesa"), "cenaTopo", this);
	connect(carregar, &QPushButton::clicked, this, &BWCenaPainel::Carregar);
	connect(exportar, &QPushButton::clicked, this, &BWCenaPainel::Exportar);
	connect(salvar, &QPushButton::clicked, this, &BWCenaPainel::SalvarModelo);
	connect(por, &QPushButton::clicked, this, &BWCenaPainel::PorNaMesa);
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	for (QPushButton *botao : {carregar, exportar, salvar, por, voltar}) {
		topo->addWidget(botao);
	}
	botoesDoTopo = {carregar, exportar, salvar, voltar};
	coluna->addLayout(topo);

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(16);
	coluna->addLayout(corpo, 1);

	/* ----- modelos ----- */
	QVBoxLayout *esquerda = new QVBoxLayout();
	esquerda->setSpacing(8);
	QLabel *parte = new QLabel(T("Modelos prontos"), this);
	parte->setObjectName("cenaParte");
	esquerda->addWidget(parte);
	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagem->setFixedWidth(306);
	rolagemModelos = rolagem;
	mioloModelos = new QWidget(rolagem);
	mioloModelos->setObjectName("cenaMiolo");
	gradeModelos = new QGridLayout(mioloModelos);
	gradeModelos->setContentsMargins(0, 0, 6, 0);
	gradeModelos->setSpacing(8);
	rolagem->setWidget(mioloModelos);
	esquerda->addWidget(rolagem, 1);
	corpo->addLayout(esquerda);

	/* ----- meio: tela, entradas, artes e propriedades ----- */
	QVBoxLayout *meio = new QVBoxLayout();
	meio->setSpacing(8);
	tela = new BWCenaTela(this);
	meio->addWidget(tela, 1);

	QScrollArea *rolaEntradas = new QScrollArea(this);
	rolaEntradas->setWidgetResizable(true);
	rolaEntradas->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolaEntradas->setFixedHeight(32);
	mioloEntradas = new QWidget(rolaEntradas);
	mioloEntradas->setObjectName("cenaMiolo");
	new FlowLayout(mioloEntradas, 0, 6, 6);
	rolaEntradas->setWidget(mioloEntradas);
	rolagemEntradas = rolaEntradas;
	meio->addWidget(Linha(T("Entradas"), rolaEntradas));

	mioloArtes = new QWidget(this);
	meio->addWidget(Linha(T("Mídias e artes"), mioloArtes));
	MontarArtes();

	propriedades = new QStackedWidget(this);
	propriedades->setFixedHeight(118);
	MontarPropriedades();
	meio->addWidget(propriedades);
	corpo->addLayout(meio, 1);

	/* ----- lado: camadas, medidas e som ----- */
	rolagemDoLado = new QScrollArea(this);
	rolagemDoLado->setWidgetResizable(true);
	rolagemDoLado->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagemDoLado->setFixedWidth(330);
	QWidget *lado = new QWidget(rolagemDoLado);
	lado->setObjectName("cenaLado");
	lado->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *colunaDoLado = new QVBoxLayout(lado);
	colunaDoLado->setContentsMargins(14, 12, 14, 12);
	colunaDoLado->setSpacing(6);
	MontarLado(colunaDoLado);
	rolagemDoLado->setWidget(lado);
	corpo->addWidget(rolagemDoLado);

	/* ----- recado ----- */
	aviso = new QLabel(this);
	aviso->setObjectName("cenaAviso");
	aviso->setWordWrap(true);
	aviso->setMinimumHeight(42);
	coluna->addWidget(aviso);

	tempoDoSim = new QTimer(this);
	tempoDoSim->setSingleShot(true);
	tempoDoSim->setInterval(8000);
	connect(tempoDoSim, &QTimer::timeout, this, [this]() {
		pediuSim = false;
		AcertarControles();
	});

	connect(tela, &BWCenaTela::Escolheu, this, [this](int i) {
		setFocus();
		Escolher(i);
	});
	connect(tela, &BWCenaTela::ComecouAMexer, this, [this]() { Guardar(); });
	connect(tela, &BWCenaTela::Mexeu, this, [this](int i, double x, double y, double l, double a) {
		if (i < 0 || i >= int(doc.camadas.size())) {
			return;
		}
		BWCamada &c = doc.camadas[size_t(i)];
		c.x = x;
		c.y = y;
		c.l = l;
		c.a = a;
		Mostrar();
	});
	connect(tela, &BWCenaTela::ParouDeMexer, this, [this]() {
		/* só um toque, sem arrastar: não ocupa um lugar no Ctrl+Z */
		if (!passado.empty() && passado.back().Texto() == doc.Texto()) {
			passado.pop_back();
		}
		AcertarCamadas();
	});
	connect(tela, &BWCenaTela::Travada, this, [this](int i) {
		if (i >= 0 && i < int(doc.camadas.size())) {
			Dizer(T("%1 está travada. Toque no cadeado para soltar.").arg(doc.camadas[size_t(i)].Nome()));
		}
	});
}

BWCenaPainel::~BWCenaPainel()
{
	Fechar();
}

void BWCenaPainel::MontarModelos()
{
	while (QLayoutItem *item = gradeModelos->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	int n = 0;
	const auto por1 = [&](const QString &nomeDele_, const BWCenaDoc &cena) {
		BWCenaModelo *cartao = new BWCenaModelo(nomeDele_, cena, mioloModelos);
		cartao->setAutoExclusive(true);
		gradeModelos->addWidget(cartao, apertada ? n : n / 2, apertada ? 0 : n % 2);
		connect(cartao, &QAbstractButton::clicked, this, [this, cena]() { UsarModelo(cena); });
		n++;
		return cartao;
	};
	/* os do usuário primeiro: são os que ele usa */
	const QDir pasta(Pasta() + "/modelos");
	for (const QFileInfo &arq : pasta.entryInfoList({"*.bwcena"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
		QFile f(arq.filePath());
		BWCenaDoc cena;
		if (f.open(QIODevice::ReadOnly) &&
		    BWCenaDoc::Ler(QJsonDocument::fromJson(f.readAll()).object(), cena, Pasta() + "/imagens")) {
			const QString nomeDoModelo = cena.nome.isEmpty() ? arq.completeBaseName() : cena.nome;
			BWCenaModelo *cartao = por1(nomeDoModelo, cena);
			cartao->setToolTip(T("Modelo seu. Botão direito para apagar."));
			cartao->setContextMenuPolicy(Qt::CustomContextMenu);
			const QString caminho = arq.filePath();
			connect(cartao, &QWidget::customContextMenuRequested, this, [this, caminho, nomeDoModelo](const QPoint &) {
				QMenu *menu = new QMenu(this);
				menu->setAttribute(Qt::WA_DeleteOnClose);
				connect(menu->addAction(T("Apagar o modelo %1").arg(nomeDoModelo)), &QAction::triggered, this,
					[this, caminho, nomeDoModelo]() {
						QFile::remove(caminho);
						QTimer::singleShot(0, this, [this]() { MontarModelos(); });
						Dizer(T("Modelo %1 apagado. As cenas que já estão na mesa continuam.").arg(nomeDoModelo));
					});
				menu->popup(QCursor::pos());
			});
		}
	}
	for (const BWModeloDeCena &modelo : BWCenaPintura::Modelos()) {
		por1(modelo.nome, modelo.cena);
	}
	for (int i = 0; i < gradeModelos->rowCount(); i++) {
		gradeModelos->setRowStretch(i, 0);
	}
	gradeModelos->setRowStretch((apertada ? n : n / 2) + 1, 1);
}

void BWCenaPainel::MontarEntradas()
{
	FlowLayout *linha = static_cast<FlowLayout *>(mioloEntradas->layout());
	while (QLayoutItem *item = linha->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	entradas.clear();
	OBSSource cena = OBSGetStrongRef(editando);
	for (OBSSource &fonte : BWCena::FontesDaMesa()) {
		if (cena && BWCena::FariaVolta(cena, fonte)) {
			continue;
		}
		const QString uuid = QT_UTF8(obs_source_get_uuid(fonte));
		QPushButton *botao = Botao(QT_UTF8(obs_source_get_name(fonte)), nullptr, mioloEntradas);
		botao->setProperty("uuid", uuid);
		botao->setCheckable(true);
		connect(botao, &QPushButton::clicked, this, [this, uuid]() { TocarEntrada(uuid); });
		linha->addWidget(botao);
		botao->show();
		entradas.push_back(botao);
	}
	if (entradas.empty()) {
		QLabel *nada = new QLabel(T("A mesa está vazia. Volte e toque em Adicionar fonte."), mioloEntradas);
		linha->addWidget(nada);
		nada->show();
	}
	QTimer::singleShot(0, this, [this]() { AcertarAltura(); });
}

/* uma ou duas linhas de entradas; passou disso, rola. A tela da cena fica com o resto do espaço. */
void BWCenaPainel::AcertarAltura()
{
	const int precisa = mioloEntradas->layout()->heightForWidth(std::max(200, rolagemEntradas->viewport()->width()));
	rolagemEntradas->setFixedHeight(std::clamp(precisa, 32, 70));
}

void BWCenaPainel::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	if ((width() < 1480) != apertada) {
		Apertar(width() < 1480);
	}
	QTimer::singleShot(0, this, [this]() { AcertarAltura(); });
}

void BWCenaPainel::Apertar(bool sim)
{
	apertada = sim;
	rolagemModelos->setFixedWidth(sim ? 156 : 306);
	rolagemDoLado->setFixedWidth(sim ? 306 : 330);
	for (QLabel *rotulo : rotulos) {
		rotulo->setFixedWidth(sim ? 94 : 108);
	}
	/* o nome lido em voz alta continua inteiro */
	static const char *const inteiros[7] = {"Carregar cena", "Exportar cena",  "Salvar como modelo", "Voltar para a mesa",
						"Cor do cliente", "Minha imagem", "Meu vídeo"};
	static const char *const curtos[7] = {"Carregar", "Exportar", "Salvar modelo", "Voltar", "Cor", "Imagem", "Vídeo"};
	QPushButton *botoes[7] = {botoesDoTopo[0], botoesDoTopo[1], botoesDoTopo[2], botoesDoTopo[3], deCliente, deImagem, deVideo};
	for (int i = 0; i < 7; i++) {
		botoes[i]->setAccessibleName(T(inteiros[i]));
		botoes[i]->setToolTip(sim ? T(inteiros[i]) : QString());
		botoes[i]->setText(T(sim ? curtos[i] : inteiros[i]));
	}
	if (aberta) {
		MontarModelos();
	}
}

void BWCenaPainel::MontarArtes()
{
	FlowLayout *linha = new FlowLayout(mioloArtes, 0, 6, 6);
	static const struct {
		const char *nome;
		BWCamada::Tipo tipo;
	} quais[] = {{"Fundo", BWCamada::Fundo},
		     {"Logo", BWCamada::Logo},
		     {"Placa AO VIVO", BWCamada::Placa},
		     {"GC: nome e cargo", BWCamada::GC},
		     {"Imagem", BWCamada::Imagem},
		     {"Forma", BWCamada::Forma}};
	for (int i = 0; i < 6; i++) {
		QPushButton *botao = Botao(T(quais[i].nome), nullptr, mioloArtes);
		botao->setCheckable(true);
		const BWCamada::Tipo tipo = quais[i].tipo;
		connect(botao, &QPushButton::clicked, this, [this, tipo]() { TocarArte(tipo); });
		linha->addWidget(botao);
		artes[i] = botao;
	}
}

void BWCenaPainel::MontarPropriedades()
{
	const auto pagina = [this](std::initializer_list<QWidget *> linhas) {
		QWidget *folha = new QWidget(propriedades);
		QVBoxLayout *coluna = new QVBoxLayout(folha);
		coluna->setContentsMargins(0, 0, 0, 0);
		coluna->setSpacing(8);
		for (QWidget *linha : linhas) {
			linha->setParent(folha);
			coluna->addWidget(linha);
		}
		coluna->addStretch(1);
		propriedades->addWidget(folha);
	};
	const auto fila = [this]() {
		QWidget *w = new QWidget(this);
		QHBoxLayout *caixa = new QHBoxLayout(w);
		caixa->setContentsMargins(0, 0, 0, 0);
		caixa->setSpacing(6);
		return w;
	};
	const auto junta = [](QWidget *w, QWidget *peca, int estica = 0) {
		static_cast<QHBoxLayout *>(w->layout())->addWidget(peca, estica);
	};

	/* 0: nada escolhido */
	{
		QLabel *dica = new QLabel(T("Toque numa janela para mudar máscara, borda, fundo ou texto. Arraste para mudar o lugar; pelas pontas, "
					    "o tamanho."),
					  this);
		dica->setObjectName("cenaRotulo");
		dica->setWordWrap(true);
		pagina({dica});
	}

	/* 1: janela com imagem de fonte, e forma */
	MontarEdicao();

	/* 2: fundo */
	{
		QWidget *amostras = new QWidget(this);
		QGridLayout *grade = new QGridLayout(amostras);
		grade->setContentsMargins(0, 0, 0, 0);
		grade->setSpacing(6);
		const QStringList nomes = BWCenaPintura::Fundos();
		for (int i = 0; i < 16; i++) {
			fundos[i] = Botao(QString(), "cenaAmostra", amostras);
			fundos[i]->setAccessibleName(T("Fundo ") + nomes[i]);
			fundos[i]->setToolTip(nomes[i]);
			fundos[i]->setCheckable(true);
			fundos[i]->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
			connect(fundos[i], &QPushButton::clicked, this, [this, i, nomes]() {
				Mudar([this, i](BWCenaDoc &d) { d.camadas[size_t(escolhida)].fundo = i; },
				      T("Fundo: %1.").arg(nomes[i].toLower()));
			});
			grade->addWidget(fundos[i], i / 8, i % 8);
		}
		QWidget *linhaCores = fila();
		const std::vector<BWCorDeFundo> &cores = BWCenaPintura::Cores();
		for (int i = 0; i < 13; i++) {
			coresDoFundo[i] = Botao(QString(), "cenaCor", linhaCores);
			coresDoFundo[i]->setAccessibleName(T("Cor ") + T(cores[size_t(i)].nome));
			coresDoFundo[i]->setToolTip(T(cores[size_t(i)].nome));
			coresDoFundo[i]->setCheckable(true);
			coresDoFundo[i]->setStyleSheet(
				QString("QPushButton { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %1, stop:0.49 %1, stop:0.51 %2, "
					"stop:1 %2); }")
					.arg(cores[size_t(i)].cor1, cores[size_t(i)].cor2));
			connect(coresDoFundo[i], &QPushButton::clicked, this, [this, i]() {
				const BWCorDeFundo cor = BWCenaPintura::Cores()[size_t(i)];
				Mudar(
					[this, cor](BWCenaDoc &d) {
						BWCamada &c = d.camadas[size_t(escolhida)];
						c.cor1 = cor.cor1;
						c.cor2 = cor.cor2;
						if (c.fundo >= 100) {
							c.fundo = 1;
						}
					},
					T("Cor: %1.").arg(T(cor.nome).toLower()));
			});
			junta(linhaCores, coresDoFundo[i]);
		}
		deCliente = Botao(T("Cor do cliente"), nullptr, linhaCores);
		deImagem = Botao(T("Minha imagem"), nullptr, linhaCores);
		deVideo = Botao(T("Meu vídeo"), nullptr, linhaCores);
		deImagem->setCheckable(true);
		deVideo->setCheckable(true);
		connect(deCliente, &QPushButton::clicked, this, [this]() {
			BWCamada *c = Escolhida();
			if (!c) {
				return;
			}
			QColorDialog *janela = new QColorDialog(QColor(c->cor2), window());
			janela->setAttribute(Qt::WA_DeleteOnClose);
			janela->setOption(QColorDialog::DontUseNativeDialog);
			janela->setWindowTitle(T("Cor do cliente"));
			connect(janela, &QColorDialog::colorSelected, this, [this](const QColor &cor) {
				if (!Escolhida() || Escolhida()->tipo != BWCamada::Fundo || !cor.isValid()) {
					return;
				}
				Mudar(
					[this, cor](BWCenaDoc &d) {
						BWCamada &f = d.camadas[size_t(escolhida)];
						/* a cor da marca é a de destaque; a de trás é ela mesma, mais escura */
						f.cor2 = cor.name().toUpper();
						f.cor1 = QColor::fromHsvF(std::max(0.0f, cor.hsvHueF()), cor.hsvSaturationF(),
									  cor.valueF() * 0.42f)
								 .name()
								 .toUpper();
						if (f.fundo >= 100 || f.fundo == 0) {
							f.fundo = 1;
						}
					},
					T("Fundo na cor do cliente: %1.").arg(cor.name().toUpper()));
			});
			janela->open();
		});
		connect(deImagem, &QPushButton::clicked, this, [this]() { EscolherArquivo(false); });
		connect(deVideo, &QPushButton::clicked, this, [this]() { EscolherArquivo(true); });
		for (QPushButton *botao : {deCliente, deImagem, deVideo}) {
			junta(linhaCores, botao);
		}
		static_cast<QHBoxLayout *>(linhaCores->layout())->addStretch(1);
		pagina({Linha(T("Fundos"), amostras), Linha(T("Cores"), linhaCores)});
	}

	/* 3: logo e imagem */
	{
		QWidget *linhaArquivo = fila();
		arquivo = Botao(T("Escolher a imagem"), nullptr, linhaArquivo);
		nomeDoArquivo = new QLabel(linhaArquivo);
		connect(arquivo, &QPushButton::clicked, this, [this]() { EscolherArquivo(false); });
		junta(linhaArquivo, arquivo);
		junta(linhaArquivo, nomeDoArquivo, 1);
		QLabel *dica = new QLabel(T("PNG com fundo transparente entra recortado. A imagem nunca é esticada nem cortada."), this);
		dica->setObjectName("cenaRotulo");
		pagina({Linha(T("Arquivo"), linhaArquivo), Linha(QString(), dica)});
	}

	/* 4: placa   5: GC */
	const auto escrever = [this](QWidget *pai, const QString &dica, bool segundo) {
		QLineEdit *caixa = new QLineEdit(pai);
		caixa->setPlaceholderText(dica);
		caixa->setAccessibleName(dica);
		caixa->setMaxLength(120);
		connect(caixa, &QLineEdit::textEdited, this, [this, segundo](const QString &texto) {
			BWCamada *c = Escolhida();
			if (!c) {
				return;
			}
			if (!escrevendo) {
				Guardar();
				escrevendo = true;
			}
			(segundo ? c->texto2 : c->texto1) = texto;
			Mostrar();
		});
		connect(caixa, &QLineEdit::editingFinished, this, [this]() { escrevendo = false; });
		return caixa;
	};
	{
		QWidget *linhaTexto = fila();
		textoDaPlaca = escrever(linhaTexto, T("Texto da placa"), false);
		textoDaPlaca->setMaximumWidth(360);
		junta(linhaTexto, textoDaPlaca, 1);
		static_cast<QHBoxLayout *>(linhaTexto->layout())->addStretch(1);
		pagina({Linha(T("Texto"), linhaTexto)});
	}
	{
		QWidget *linhaNome = fila();
		textoNome = escrever(linhaNome, T("Nome"), false);
		textoCargo = escrever(linhaNome, T("Cargo"), true);
		junta(linhaNome, textoNome, 1);
		junta(linhaNome, textoCargo, 1);
		QLabel *dica = new QLabel(T("Para trocar de nome durante o evento, use o botão GC da mesa. Aqui fica o nome fixo desta cena."), this);
		dica->setObjectName("cenaRotulo");
		dica->setWordWrap(true);
		pagina({Linha(T("Nome e cargo"), linhaNome), Linha(QString(), dica)});
	}
}

/* as doze cores de uso; qualquer outra sai de "Outra cor" */
static const struct {
	const char *nome;
	const char *cor;
} kTintas[12] = {{"branca", "#FFFFFF"}, {"preta", "#06080D"},   {"cinza", "#8A90A0"},   {"âmbar", "#FFB547"},
		 {"amarela", "#FFD60A"}, {"laranja", "#F0703A"}, {"vermelha", "#E5383B"}, {"rosa", "#E0559B"},
		 {"roxa", "#8B5CF6"},   {"azul", "#2F6BFF"},    {"ciano", "#3FD0E0"},   {"verde", "#2FAE83"}};

double *BWCenaPainel::ValorDe(BWCamada &c, int qual)
{
	double *const todos[TotalDeReguas] = {&c.cantos, &c.espessura, &c.furo,          &c.zoom,     &c.focoX,
					      &c.focoY,  &c.suave,     &c.forcaDaSombra, &c.opacidade};
	return todos[qual];
}

QWidget *BWCenaPainel::NovaRegua(int qual, const char *rotulo, const char *lido, int de, int ate, QWidget *pai)
{
	QWidget *caixa = new QWidget(pai);
	QHBoxLayout *linha = new QHBoxLayout(caixa);
	linha->setContentsMargins(0, 0, 0, 0);
	linha->setSpacing(8);
	linha->addWidget(new QLabel(T(rotulo), caixa));
	QSlider *regua = new QSlider(Qt::Horizontal, caixa);
	regua->setRange(de, ate);
	regua->setMinimumWidth(80);
	regua->setAccessibleName(T(lido));
	linha->addWidget(regua, 1);
	QLabel *valor = new QLabel(caixa);
	valor->setFixedWidth(32);
	valor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	linha->addWidget(valor);
	connect(regua, &QSlider::sliderPressed, this, [this]() { Guardar(); });
	connect(regua, &QSlider::valueChanged, this, [this, qual, regua](int v) {
		BWCamada *c = Escolhida();
		if (acertando || !c) {
			return;
		}
		if (!regua->isSliderDown()) {
			Guardar();
		}
		*ValorDe(*c, qual) = v / Escala(qual);
		if (qual == Cantos && c->tipo == BWCamada::Fonte && c->mascara != BWCamada::PorDesenho) {
			c->mascara = v > 0 ? BWCamada::Curva : BWCamada::Inteira;
		}
		if (qual == ForcaDaSombra) {
			c->sombra = v > 0;
		}
		Mostrar();
	});
	caixaDasReguas[qual] = caixa;
	reguas[qual] = regua;
	valoresDasReguas[qual] = valor;
	return caixa;
}

void BWCenaPainel::MontarEdicao()
{
	QWidget *folha = new QWidget(propriedades);
	QVBoxLayout *coluna = new QVBoxLayout(folha);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(7);

	const auto fila = [](QWidget *pai) {
		QWidget *w = new QWidget(pai);
		QHBoxLayout *caixa = new QHBoxLayout(w);
		caixa->setContentsMargins(0, 0, 0, 0);
		caixa->setSpacing(6);
		return w;
	};
	const auto junta = [](QWidget *w, QWidget *peca, int estica = 0) {
		static_cast<QHBoxLayout *>(w->layout())->addWidget(peca, estica);
	};
	const auto fecha = [](QWidget *w) { static_cast<QHBoxLayout *>(w->layout())->addStretch(1); };

	QWidget *linhaDasAbas = fila(folha);
	folhas = new QStackedWidget(folha);
	const char *const nomesDasAbas[TotalDeAbas] = {"Forma", "Borda", "Cor", "Enquadrar", "Efeitos"};
	QButtonGroup *grupo = new QButtonGroup(this);
	for (int i = 0; i < TotalDeAbas; i++) {
		abas[i] = Botao(T(nomesDasAbas[i]), nullptr, linhaDasAbas);
		abas[i]->setAccessibleName(T("Editar: ") + T(nomesDasAbas[i]));
		abas[i]->setCheckable(true);
		grupo->addButton(abas[i]);
		connect(abas[i], &QPushButton::clicked, this, [this, i]() { folhas->setCurrentIndex(i); });
		junta(linhaDasAbas, abas[i]);
	}
	abas[AbaForma]->setChecked(true);
	fecha(linhaDasAbas);
	coluna->addWidget(Linha(T("Editar"), linhaDasAbas));
	coluna->addWidget(folhas);
	coluna->addStretch(1);
	propriedades->addWidget(folha);

	const auto pagina = [this](std::initializer_list<QWidget *> linhas) {
		QWidget *uma = new QWidget(folhas);
		QVBoxLayout *c = new QVBoxLayout(uma);
		c->setContentsMargins(0, 0, 0, 0);
		c->setSpacing(7);
		for (QWidget *linha : linhas) {
			linha->setParent(uma);
			c->addWidget(linha);
		}
		c->addStretch(1);
		folhas->addWidget(uma);
	};
	const auto tintas = [&](QWidget *linha, QPushButton **onde, const char *comeco, bool daBorda) {
		for (int i = 0; i < 12; i++) {
			const QString cor = kTintas[i].cor;
			onde[i] = Botao(QString(), "cenaCor", linha);
			onde[i]->setAccessibleName(T(comeco) + T(kTintas[i].nome));
			onde[i]->setToolTip(T(kTintas[i].nome));
			onde[i]->setCheckable(true);
			onde[i]->setStyleSheet(QString("QPushButton { background: %1; }").arg(cor));
			connect(onde[i], &QPushButton::clicked, this, [this, cor, daBorda]() {
				Mudar([this, cor, daBorda](BWCenaDoc &d) {
					BWCamada &c = d.camadas[size_t(escolhida)];
					(daBorda ? c.corDaBorda : c.cor1) = cor;
					if (daBorda && c.espessura <= 0) {
						c.espessura = 8;
					}
				});
			});
			junta(linha, onde[i]);
		}
		QPushButton *outra = Botao(T("Outra cor"), nullptr, linha);
		outra->setAccessibleName(T(comeco) + T("de outra cor"));
		connect(outra, &QPushButton::clicked, this, [this, daBorda]() { EscolherCor(daBorda); });
		junta(linha, outra);
		fecha(linha);
	};

	/* forma */
	{
		QWidget *linha = fila(this);
		const char *const nomes[5] = {"Inteira", "Em pé", "Quadrada", "Redonda", "Cantos curvos"};
		for (int i = 0; i < 5; i++) {
			mascaras[i] = Botao(T(nomes[i]), nullptr, linha);
			mascaras[i]->setCheckable(true);
			connect(mascaras[i], &QPushButton::clicked, this, [this, i]() { Mascarar(i); });
			junta(linha, mascaras[i]);
		}
		const char *const jeitos[3] = {"Cheia", "Só contorno", "Moldura com furo"};
		for (int i = 0; i < 3; i++) {
			estilos[i] = Botao(T(jeitos[i]), nullptr, linha);
			estilos[i]->setCheckable(true);
			connect(estilos[i], &QPushButton::clicked, this, [this, i]() { PorEstilo(i); });
			junta(linha, estilos[i]);
		}
		junta(linha, NovaRegua(Cantos, "Cantos", "Arredondar os cantos", 0, 100, linha), 1);
		junta(linha, NovaRegua(Furo, "Furo", "Tamanho do furo", 5, 100, linha), 1);

		QWidget *linhaDesenhos = fila(this);
		const QStringList nomesDosDesenhos = BWCenaPintura::Desenhos();
		for (int i = 0; i < BWCamada::TotalDeDesenhos; i++) {
			desenhos[i] = Botao(QString(), "cenaDesenho", linhaDesenhos);
			desenhos[i]->setAccessibleName(T("Forma ") + nomesDosDesenhos[i].toLower());
			desenhos[i]->setToolTip(nomesDosDesenhos[i]);
			desenhos[i]->setCheckable(true);
			QIcon icone;
			for (const bool ligado : {false, true}) {
				QPixmap img(44, 44);
				img.fill(Qt::transparent);
				QPainter p(&img);
				p.setRenderHint(QPainter::Antialiasing);
				const bool largo = i == BWCamada::Retangulo || i == BWCamada::Faixa || i == BWCamada::Seta;
				p.strokePath(BWCenaPintura::Caminho(i, largo ? QRectF(4, 10, 36, 24) : QRectF(5, 5, 34, 34), 0),
					     QPen(QColor(ligado ? "#06080D" : "#F5F1EA"), 3.4, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
				icone.addPixmap(img, QIcon::Normal, ligado ? QIcon::On : QIcon::Off);
			}
			desenhos[i]->setIcon(icone);
			desenhos[i]->setIconSize(QSize(22, 22));
			connect(desenhos[i], &QPushButton::clicked, this, [this, i]() { PorDesenho(i); });
			junta(linhaDesenhos, desenhos[i]);
		}
		fecha(linhaDesenhos);
		pagina({Linha(T("Formato"), linha), Linha(T("Desenho"), linhaDesenhos)});
	}
	/* borda */
	{
		QWidget *linha = fila(this);
		const char *const tipos[3] = {"Sem", "Fina", "Grossa"};
		const double grossas[3] = {0, 8, 18};
		for (int i = 0; i < 3; i++) {
			const double grossa = grossas[i];
			bordas[i] = Botao(T(tipos[i]), nullptr, linha);
			bordas[i]->setAccessibleName(T("Borda ") + T(tipos[i]).toLower());
			bordas[i]->setCheckable(true);
			connect(bordas[i], &QPushButton::clicked, this, [this, grossa]() {
				Mudar([this, grossa](BWCenaDoc &d) { d.camadas[size_t(escolhida)].espessura = grossa; });
			});
			junta(linha, bordas[i]);
		}
		junta(linha, NovaRegua(Espessura, "Espessura", "Espessura da borda", 0, 120, linha), 1);
		QWidget *linhaCores = fila(this);
		tintas(linhaCores, tintasDaBorda, "Borda ", true);
		pagina({Linha(T("Borda"), linha), Linha(T("Cor da borda"), linhaCores)});
	}
	/* cor da forma */
	{
		QWidget *linha = fila(this);
		tintas(linha, tintasDaForma, "Forma ", false);
		pagina({Linha(T("Cor da forma"), linha)});
	}
	/* enquadrar */
	{
		QWidget *linha = fila(this);
		junta(linha, NovaRegua(Aproximar, "Aproximar", "Aproximar a imagem", 100, 400, linha), 1);
		junta(linha, NovaRegua(Lado, "Lado", "Parte que aparece, de lado", 0, 100, linha), 1);
		junta(linha, NovaRegua(Altura, "Altura", "Parte que aparece, de altura", 0, 100, linha), 1);
		QWidget *linhaBotoes = fila(this);
		espelhar = Botao(T("Espelhar"), nullptr, linhaBotoes);
		espelhar->setCheckable(true);
		connect(espelhar, &QPushButton::clicked, this, [this]() {
			Mudar([this](BWCenaDoc &d) { d.camadas[size_t(escolhida)].espelhar = !d.camadas[size_t(escolhida)].espelhar; });
		});
		QPushButton *voltar = Botao(T("Voltar ao começo"), nullptr, linhaBotoes);
		voltar->setAccessibleName(T("Enquadramento do começo"));
		connect(voltar, &QPushButton::clicked, this, [this]() {
			Mudar([this](BWCenaDoc &d) {
				BWCamada &c = d.camadas[size_t(escolhida)];
				c.zoom = 1;
				c.focoX = c.focoY = 0.5;
				c.espelhar = false;
			});
		});
		junta(linhaBotoes, espelhar);
		junta(linhaBotoes, voltar);
		fecha(linhaBotoes);
		pagina({Linha(T("Enquadrar"), linha), Linha(QString(), linhaBotoes)});
	}
	/* efeitos */
	{
		QWidget *linha = fila(this);
		junta(linha, NovaRegua(Suave, "Beirada suave", "Beirada suave", 0, 100, linha), 1);
		QWidget *linhaSombra = fila(this);
		sombra = Botao(T("Sombra"), nullptr, linhaSombra);
		sombra->setCheckable(true);
		connect(sombra, &QPushButton::clicked, this, [this]() {
			Mudar([this](BWCenaDoc &d) {
				BWCamada &c = d.camadas[size_t(escolhida)];
				c.sombra = !c.sombra;
				if (c.sombra && c.forcaDaSombra < 5) {
					c.forcaDaSombra = 65;
				}
			});
		});
		junta(linhaSombra, sombra);
		junta(linhaSombra, NovaRegua(ForcaDaSombra, "Força", "Força da sombra", 0, 100, linhaSombra), 1);
		pagina({Linha(T("Suavizar"), linha), Linha(T("Sombra"), linhaSombra)});
	}
}

/* troca a máscara da janela, ou o desenho da forma, sem mexer no lugar nem no tamanho */
void BWCenaPainel::PorDesenho(int qual)
{
	const BWCamada *c = Escolhida();
	if (!c) {
		return;
	}
	const QString nomeDele_ = BWCenaPintura::Desenhos()[qual].toLower();
	Mudar(
		[this, qual](BWCenaDoc &d) {
			BWCamada &m = d.camadas[size_t(escolhida)];
			m.desenho = qual;
			if (m.tipo == BWCamada::Fonte) {
				m.mascara = BWCamada::PorDesenho;
				m.cantos = std::max(0.0, m.cantos);
			}
		},
		c->tipo == BWCamada::Fonte ? T("Máscara em %1. Arraste as pontas para mudar o tamanho.").arg(nomeDele_)
					   : T("Forma: %1.").arg(nomeDele_));
}

void BWCenaPainel::PorEstilo(int qual)
{
	if (!Escolhida()) {
		return;
	}
	Mudar(
		[this, qual](BWCenaDoc &d) {
			BWCamada &c = d.camadas[size_t(escolhida)];
			const bool era = c.estilo == BWCamada::Vazada;
			c.estilo = qual;
			if (qual == BWCamada::Contorno && c.espessura <= 0) {
				c.espessura = 12;
			}
			if (qual == BWCamada::Vazada && !era && !c.travada) {
				/* moldura é para a tela inteira; depois é só puxar as pontas */
				c.x = c.y = 0;
				c.l = c.a = 100;
			}
		},
		qual == BWCamada::Vazada ? T("Moldura por cima da tela: pelo furo aparece o que está atrás.")
					 : (qual == BWCamada::Contorno ? T("Só o contorno: o meio é vazado.") : T("Forma cheia.")));
}

void BWCenaPainel::EscolherCor(bool daBorda)
{
	const BWCamada *c = Escolhida();
	if (!c) {
		return;
	}
	const QString id = c->id;
	QColorDialog *janela = new QColorDialog(QColor(daBorda ? c->corDaBorda : c->cor1), window());
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setOption(QColorDialog::DontUseNativeDialog);
	janela->setWindowTitle(daBorda ? T("Cor da borda") : T("Cor da forma"));
	connect(janela, &QColorDialog::colorSelected, this, [this, id, daBorda](const QColor &cor) {
		const int i = doc.Achar(id);
		if (i < 0 || !cor.isValid()) {
			return;
		}
		Mudar(
			[i, cor, daBorda](BWCenaDoc &d) {
				BWCamada &m = d.camadas[size_t(i)];
				(daBorda ? m.corDaBorda : m.cor1) = cor.name().toUpper();
				if (daBorda && m.espessura <= 0) {
					m.espessura = 8;
				}
			},
			T("Cor: %1.").arg(cor.name().toUpper()));
	});
	janela->open();
}

void BWCenaPainel::AcertarEdicao(const BWCamada &c)
{
	const bool fonte = c.tipo == BWCamada::Fonte;
	const bool cheia = !fonte && c.estilo == BWCamada::Cheia;
	const QSize base = BWCena::TelaBase();
	const double prop = c.l * base.width() / (c.a * base.height());
	const bool reta = c.mascara == BWCamada::Inteira;
	const bool marcas[5] = {reta && prop > 1.2, reta && prop < 0.9, reta && prop >= 0.9 && prop <= 1.2,
				c.mascara == BWCamada::Redonda, c.mascara == BWCamada::Curva};
	for (int i = 0; i < 5; i++) {
		mascaras[i]->setVisible(fonte);
		mascaras[i]->setChecked(marcas[i]);
	}
	for (int i = 0; i < 3; i++) {
		estilos[i]->setVisible(!fonte);
		estilos[i]->setChecked(c.estilo == i);
	}
	for (int i = 0; i < BWCamada::TotalDeDesenhos; i++) {
		desenhos[i]->setChecked((!fonte || c.mascara == BWCamada::PorDesenho) && c.desenho == i);
	}
	const double grossas[3] = {0, 8, 18};
	for (int i = 0; i < 3; i++) {
		bordas[i]->setChecked(c.espessura == grossas[i]);
	}
	for (int i = 0; i < 12; i++) {
		tintasDaBorda[i]->setChecked(c.espessura > 0 && c.corDaBorda == QLatin1String(kTintas[i].cor));
		tintasDaForma[i]->setChecked(c.cor1 == QLatin1String(kTintas[i].cor));
	}
	sombra->setChecked(c.sombra);
	espelhar->setChecked(c.espelhar);

	abas[AbaCor]->setVisible(!fonte && c.estilo != BWCamada::Contorno);
	abas[AbaEnquadrar]->setVisible(fonte);
	/* beirada suave e sombra são de quem é recortado; o contorno e a moldura são pintura */
	abas[AbaEfeitos]->setVisible(fonte || cheia);
	int aba = folhas->currentIndex();
	if (abas[aba]->isHidden()) {
		aba = AbaForma;
		folhas->setCurrentIndex(aba);
	}
	abas[aba]->setChecked(true);

	/* círculo, elipse e coração não têm canto */
	const bool semCanto = (fonte && c.mascara == BWCamada::Redonda) ||
			      ((!fonte || c.mascara == BWCamada::PorDesenho) &&
			       (c.desenho == BWCamada::Elipse || c.desenho == BWCamada::Coracao));
	reguas[Cantos]->setEnabled(!semCanto);
	caixaDasReguas[Furo]->setVisible(!fonte && c.estilo == BWCamada::Vazada);
	reguas[ForcaDaSombra]->setEnabled(c.sombra);

	BWCamada copia = c;
	if (copia.cantos < 0) {
		/* a curva de sempre, dita na medida da régua */
		const double menor = std::min(c.l * base.width(), c.a * base.height()) / 100.0;
		copia.cantos = c.mascara == BWCamada::Curva && menor > 0
				       ? std::min(48.0 * base.width() / 1920.0, menor * 0.4) / (menor / 2) * 100.0
				       : 0;
	}
	if (fonte && c.mascara == BWCamada::Inteira) {
		copia.cantos = 0;
	}
	for (int i = 0; i < Opacidade; i++) {
		const int v = int(std::lround(*ValorDe(copia, i) * Escala(i)));
		if (!reguas[i]->isSliderDown()) {
			reguas[i]->setValue(v);
		}
		valoresDasReguas[i]->setText(QString::number(v));
	}
}

void BWCenaPainel::MontarLado(QVBoxLayout *coluna)
{
	QWidget *pai = coluna->parentWidget();
	const auto parte = [&](const QString &texto) {
		QLabel *rotulo = new QLabel(texto, pai);
		rotulo->setObjectName("cenaParte");
		coluna->addWidget(rotulo);
		return rotulo;
	};
	parte(T("Camadas"));
	QScrollArea *rolagem = new QScrollArea(pai);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagem->setMinimumHeight(110);
	rolagemCamadas = rolagem;
	mioloCamadas = new QWidget(rolagem);
	mioloCamadas->setObjectName("cenaMiolo");
	linhasDasCamadas = new QVBoxLayout(mioloCamadas);
	linhasDasCamadas->setContentsMargins(0, 0, 0, 0);
	linhasDasCamadas->setSpacing(5);
	rolagem->setWidget(mioloCamadas);
	coluna->addWidget(rolagem, 1);

	const auto fila = [&](std::initializer_list<std::pair<const char *, std::function<void()>>> botoes, QPushButton **onde) {
		QHBoxLayout *linha = new QHBoxLayout();
		linha->setSpacing(6);
		int i = 0;
		for (const auto &par : botoes) {
			QPushButton *botao = Botao(T(par.first), nullptr, pai);
			connect(botao, &QPushButton::clicked, this, par.second);
			linha->addWidget(botao);
			if (onde) {
				onde[i] = botao;
			}
			i++;
		}
		linha->addStretch(1);
		coluna->addLayout(linha);
	};
	fila({{"Topo", [this]() { MudarLugar(escolhida, int(doc.camadas.size()) - 1); }},
	      {"Subir", [this]() { MudarLugar(escolhida, escolhida + 1); }},
	      {"Descer", [this]() { MudarLugar(escolhida, escolhida - 1); }},
	      {"Base", [this]() { MudarLugar(escolhida, 0); }}},
	     nullptr);

	coluna->addSpacing(4);
	nomeDaEscolhida = parte(T("Nenhuma janela"));
	const char *const nomes[4] = {"Tamanho", "Altura", "Da esquerda", "De cima"};
	for (int i = 0; i < 4; i++) {
		QHBoxLayout *linha = new QHBoxLayout();
		QLabel *rotulo = new QLabel(T(nomes[i]), pai);
		rotulo->setObjectName("cenaMedida");
		valores[i] = new QLabel(pai);
		valores[i]->setObjectName("cenaMedida");
		linha->addWidget(rotulo);
		linha->addStretch(1);
		linha->addWidget(valores[i]);
		coluna->addLayout(linha);
		medidas[i] = new QSlider(Qt::Horizontal, pai);
		medidas[i]->setAccessibleName(T(nomes[i]));
		/* décimos de %: dá para acertar 48,5 */
		medidas[i]->setRange(i < 2 ? 30 : -500, 1000);
		medidas[i]->setSingleStep(5);
		medidas[i]->setPageStep(50);
		connect(medidas[i], &QSlider::sliderPressed, this, [this]() { Guardar(); });
		connect(medidas[i], &QSlider::valueChanged, this, [this, i](int v) {
			BWCamada *c = Escolhida();
			if (acertando || !c || c->travada) {
				return;
			}
			if (!medidas[i]->isSliderDown()) {
				Guardar();
			}
			const double novo = v / 10.0;
			if (i == 0) {
				c->a = std::clamp(c->a * novo / c->l, 1.0, 200.0);
				c->l = novo;
			} else if (i == 1) {
				if (c->mascara == BWCamada::Redonda) {
					c->l = c->l * novo / c->a;
				}
				c->a = novo;
			} else if (i == 2) {
				c->x = novo;
			} else {
				c->y = novo;
			}
			Mostrar();
		});
		coluna->addWidget(medidas[i]);
	}
	coluna->addWidget(NovaRegua(Opacidade, "Opacidade", "Opacidade da camada", 0, 100, pai));
	fila({{"Tela cheia",
	       [this]() {
		       Mudar([this](BWCenaDoc &d) {
			       BWCamada &c = d.camadas[size_t(escolhida)];
			       c.x = c.y = 0;
			       c.l = c.a = 100;
			       if (c.mascara == BWCamada::Redonda) {
				       c.mascara = BWCamada::Inteira;
			       }
		       });
	       }},
	      {"Duplicar", [this]() { Duplicar(); }},
	      {"Trocar lado", [this]() { TrocarLado(); }}},
	     acoes);
	fila({{"Trocar a fonte",
	       [this]() {
		       trocandoFonte = true;
		       Dizer(T("Toque na entrada que vai entrar no lugar."));
	       }}},
	     acoes + 3);

	coluna->addSpacing(4);
	parte(T("Som da cena"));
	QButtonGroup *grupo = new QButtonGroup(this);
	fila({{"Som desta cena",
	       [this]() {
		       Mudar([](BWCenaDoc &d) { d.som = BWCenaDoc::SomDaCena; },
			     T("O som das fontes desta cena entra junto com ela."));
	       }},
	      {"Som principal",
	       [this]() {
		       Mudar([](BWCenaDoc &d) { d.som = BWCenaDoc::SomPrincipal; },
			     T("Esta cena é só imagem: fica o som principal, e trocar de cena não corta o som."));
	       }}},
	     botoesDoSom);
	for (QPushButton *botao : botoesDoSom) {
		botao->setCheckable(true);
		grupo->addButton(botao);
	}
	fila({{"Som desta janela",
	       [this]() {
		       Mudar([this](BWCenaDoc &d) { d.camadas[size_t(escolhida)].som = !d.camadas[size_t(escolhida)].som; });
		       if (BWCamada *c = Escolhida()) {
			       Dizer(c->som ? T("O som de %1 entra na cena.").arg(c->Nome()) : T("%1 entra só com a imagem.").arg(c->Nome()));
		       }
	       }}},
	     &somDaJanela);
	somDaJanela->setCheckable(true);
}

/* ------------------------------------------------------------------------- */

void BWCenaPainel::Abrir(obs_source_t *cena)
{
	if (aberta) {
		return;
	}
	aberta = true;
	trocandoFonte = false;
	pediuSim = false;
	MontarModelos();

	OBSSceneAutoRelease nova = obs_scene_create_private("BW Montar cena");
	rascunho = std::move(nova);

	BWCenaDoc lida;
	if (cena && BWCena::Ler(cena, lida)) {
		editando = OBSGetWeakRef(cena);
		doc = lida;
		doc.nome = QT_UTF8(obs_source_get_name(cena));
		nomeDele = true;
		alterada = false;
		passado.clear();
		futuro.clear();
		escolhida = -1;
		Dizer(T("Editando %1. Nada muda na mesa até tocar em Atualizar na mesa.").arg(doc.nome));
	} else {
		OBSSource antes = OBSGetStrongRef(editando);
		if (antes || !alterada || doc.camadas.empty()) {
			/* começa pelo primeiro modelo; o rascunho de uma cena nova que ficou pela metade continua */
			editando = nullptr;
			doc = BWCenaPintura::Modelos().front().cena;
			nomeDele = false;
			alterada = false;
			passado.clear();
			futuro.clear();
			escolhida = -1;
			Dizer(T("Escolha um modelo e toque nas entradas para pôr cada uma no lugar. Nada vai para o ar daqui."));
		} else {
			editando = nullptr;
			Dizer(T("O rascunho de antes ficou guardado. Para começar de novo, escolha um modelo."));
		}
	}
	MontarEntradas();
	obs_source_t *fonte = obs_scene_get_source(rascunho);
	BWCena::Resolver(doc, cena);
	/* já deixa escolhida a primeira janela vazia: o próximo toque numa entrada cai nela */
	for (int i = 0; escolhida < 0 && i < int(doc.camadas.size()); i++) {
		if (doc.camadas[size_t(i)].tipo == BWCamada::Fonte && doc.camadas[size_t(i)].fonteUuid.isEmpty()) {
			escolhida = i;
		}
	}
	nome->setText(nomeDele ? doc.nome : QString());
	nome->setPlaceholderText(doc.nome.isEmpty() ? T("Nome da cena") : doc.nome);
	Mostrar();
	obs_source_inc_showing(fonte);
	tela->DefinirCena(fonte);
	AcertarCamadas();
	if (escolhida < 0) {
		rolagemCamadas->verticalScrollBar()->setValue(0);
	}
	setFocus();
	blog(LOG_INFO, "[BW cena] tela Montar cena aberta (%s)", cena ? "editar" : "nova");
}

void BWCenaPainel::Fechar()
{
	if (!aberta) {
		return;
	}
	aberta = false;
	tempoDoSim->stop();
	tela->DefinirCena(nullptr);
	if (rascunho) {
		obs_source_dec_showing(obs_scene_get_source(rascunho));
		rascunho = nullptr;
	}
	blog(LOG_INFO, "[BW cena] tela Montar cena fechada");
}

void BWCenaPainel::TrocarPara(obs_source_t *cena)
{
	OBSSource atual = OBSGetStrongRef(editando);
	if (!aberta || !cena || atual.Get() == cena) {
		return;
	}
	if (alterada) {
		Dizer(T("Guarde ou desfaça esta cena antes de abrir %1.").arg(QT_UTF8(obs_source_get_name(cena))));
		return;
	}
	Fechar();
	Abrir(cena);
}

void BWCenaPainel::MesaMudou()
{
	if (aberta) {
		MontarEntradas();
		Mostrar();
	}
}

BWCamada *BWCenaPainel::Escolhida()
{
	return escolhida >= 0 && escolhida < int(doc.camadas.size()) ? &doc.camadas[size_t(escolhida)] : nullptr;
}

void BWCenaPainel::Dizer(const QString &texto)
{
	aviso->setText(texto);
}

void BWCenaPainel::Escolher(int indice)
{
	escolhida = indice >= 0 && indice < int(doc.camadas.size()) ? indice : -1;
	trocandoFonte = false;
	escrevendo = false;
	Mostrar();
	AcertarCamadas();
}

void BWCenaPainel::Guardar()
{
	passado.push_back(doc);
	if (passado.size() > kMaximoDeVoltas) {
		passado.erase(passado.begin());
	}
	futuro.clear();
	alterada = true;
}

void BWCenaPainel::Mudar(const std::function<void(BWCenaDoc &)> &como, const QString &recado)
{
	Guardar();
	como(doc);
	escolhida = std::min(escolhida, int(doc.camadas.size()) - 1);
	Mostrar();
	AcertarCamadas();
	if (!recado.isEmpty()) {
		Dizer(recado);
	}
}

void BWCenaPainel::Desfazer()
{
	if (passado.empty()) {
		Dizer(T("Nada para desfazer."));
		return;
	}
	futuro.push_back(doc);
	doc = passado.back();
	passado.pop_back();
	escolhida = std::min(escolhida, int(doc.camadas.size()) - 1);
	Mostrar();
	AcertarCamadas();
	Dizer(T("Desfeito."));
}

void BWCenaPainel::Refazer()
{
	if (futuro.empty()) {
		return;
	}
	passado.push_back(doc);
	doc = futuro.back();
	futuro.pop_back();
	escolhida = std::min(escolhida, int(doc.camadas.size()) - 1);
	Mostrar();
	AcertarCamadas();
	Dizer(T("Refeito."));
}

/* leva o documento para o rascunho e acerta os botões */
void BWCenaPainel::Mostrar()
{
	if (rascunho && BWCena::Motor()) {
		BWCena::Motor()->Aplicar(obs_scene_get_source(rascunho), doc, true);
	}
	tela->DefinirDoc(doc, escolhida);
	AcertarControles();
}

void BWCenaPainel::AcertarControles()
{
	acertando = true;
	const BWCamada *c = Escolhida();
	OBSSource cena = OBSGetStrongRef(editando);

	por->setText(pediuSim ? T("Está no ar. Trocar agora?") : (cena ? T("Atualizar na mesa") : T("Pôr na mesa")));
	if (por->property("ar").toBool() != pediuSim) {
		por->setProperty("ar", pediuSim);
		por->style()->unpolish(por);
		por->style()->polish(por);
	}

	for (QPushButton *botao : entradas) {
		const QString uuid = botao->property("uuid").toString();
		botao->setChecked(std::any_of(doc.camadas.begin(), doc.camadas.end(), [&](const BWCamada &o) {
			return o.tipo == BWCamada::Fonte && o.fonteUuid == uuid;
		}));
	}
	const BWCamada::Tipo tipos[6] = {BWCamada::Fundo, BWCamada::Logo, BWCamada::Placa, BWCamada::GC, BWCamada::Imagem, BWCamada::Forma};
	for (int i = 0; i < 6; i++) {
		artes[i]->setChecked(
			std::any_of(doc.camadas.begin(), doc.camadas.end(), [&](const BWCamada &o) { return o.tipo == tipos[i]; }));
	}

	int pagina = 0;
	if (c) {
		switch (c->tipo) {
		case BWCamada::Fonte:
		case BWCamada::Forma:
			pagina = 1;
			break;
		case BWCamada::Fundo:
			pagina = 2;
			break;
		case BWCamada::Logo:
		case BWCamada::Imagem:
			pagina = 3;
			break;
		case BWCamada::Placa:
			pagina = 4;
			break;
		case BWCamada::GC:
			pagina = 5;
			break;
		}
	}
	propriedades->setCurrentIndex(pagina);

	if (c && pagina == 1) {
		AcertarEdicao(*c);
	}
	if (c && pagina == 2) {
		const std::vector<BWCorDeFundo> &cores = BWCenaPintura::Cores();
		const QString chave = c->cor1 + c->cor2;
		const bool repintar = fundos[0]->property("cores").toString() != chave;
		for (int i = 0; i < 16; i++) {
			if (repintar) {
				fundos[i]->setIcon(QIcon(QPixmap::fromImage(
					BWCenaPintura::Fundo(i, QColor(c->cor1), QColor(c->cor2), QSize(176, 52)))));
				fundos[i]->setIconSize(QSize(78, 24));
			}
			fundos[i]->setChecked(c->fundo == i);
		}
		fundos[0]->setProperty("cores", chave);
		for (int i = 0; i < 13; i++) {
			coresDoFundo[i]->setChecked(c->fundo < 100 && c->cor1 == cores[size_t(i)].cor1 && c->cor2 == cores[size_t(i)].cor2);
		}
		deImagem->setChecked(c->fundo == BWCamada::FundoImagem);
		deVideo->setChecked(c->fundo == BWCamada::FundoVideo);
	}
	if (c && pagina == 3) {
		const bool falta = !c->arquivo.isEmpty() && !QFileInfo::exists(c->arquivo);
		nomeDoArquivo->setText(c->arquivo.isEmpty() ? T("Nenhuma ainda. Sem imagem, esta janela não aparece na mesa.")
							    : (falta ? T("Não achei: ") : QString()) + QFileInfo(c->arquivo).fileName());
	}
	const auto escrito = [](QLineEdit *caixa, const QString &texto) {
		if (caixa->text() != texto && !caixa->hasFocus()) {
			caixa->setText(texto);
		}
	};
	if (c && pagina == 4) {
		escrito(textoDaPlaca, c->texto1);
	}
	if (c && pagina == 5) {
		escrito(textoNome, c->texto1);
		escrito(textoCargo, c->texto2);
	}

	nomeDaEscolhida->setText(c ? (c->tipo == BWCamada::Fonte && !c->fonte.isEmpty() && c->fonte != c->Nome()
					      ? c->Nome() + ": " + c->fonte
					      : c->Nome())
				   : T("Nenhuma janela"));
	const double v[4] = {c ? c->l : 0, c ? c->a : 0, c ? c->x : 0, c ? c->y : 0};
	for (int i = 0; i < 4; i++) {
		medidas[i]->setEnabled(c && !c->travada);
		if (!medidas[i]->isSliderDown()) {
			medidas[i]->setValue(int(std::lround(v[i] * 10)));
		}
		valores[i]->setText(c ? QString::number(v[i], 'f', std::fabs(v[i] - std::round(v[i])) < 0.05 ? 0 : 1).replace('.', ',') + "%"
				      : QString());
	}
	reguas[Opacidade]->setEnabled(c);
	if (!reguas[Opacidade]->isSliderDown()) {
		reguas[Opacidade]->setValue(c ? int(std::lround(c->opacidade)) : 100);
	}
	valoresDasReguas[Opacidade]->setText(c ? QString::number(int(std::lround(c->opacidade))) : QString());
	acoes[0]->setEnabled(c && !c->travada);
	acoes[1]->setEnabled(c);
	acoes[2]->setEnabled(!doc.camadas.empty());
	acoes[3]->setEnabled(c && c->tipo == BWCamada::Fonte);
	botoesDoSom[0]->setChecked(doc.som == BWCenaDoc::SomDaCena);
	botoesDoSom[1]->setChecked(doc.som == BWCenaDoc::SomPrincipal);
	somDaJanela->setEnabled(c && c->tipo == BWCamada::Fonte && doc.som == BWCenaDoc::SomDaCena);
	somDaJanela->setChecked(somDaJanela->isEnabled() && c->som);
	acertando = false;
}

/* a de cima da lista é a que fica por cima na tela */
void BWCenaPainel::AcertarCamadas()
{
	while (QLayoutItem *item = linhasDasCamadas->takeAt(0)) {
		if (item->widget()) {
			item->widget()->hide();
			item->widget()->deleteLater();
		}
		delete item;
	}
	QPointer<QWidget> linhaDela;
	for (int i = int(doc.camadas.size()) - 1; i >= 0; i--) {
		const BWCamada &c = doc.camadas[size_t(i)];
		const bool esta = i == escolhida;
		const QString dela = c.Nome();
		QWidget *linha = new QWidget(mioloCamadas);
		linha->setObjectName("cenaCamada");
		linha->setAttribute(Qt::WA_StyledBackground, true);
		linha->setProperty("escolhida", esta);
		linha->setProperty("oculta", c.oculta);
		linha->setProperty("lugar", i);
		linha->setFixedHeight(32);
		QHBoxLayout *caixa = new QHBoxLayout(linha);
		caixa->setContentsMargins(2, 0, 2, 0);
		caixa->setSpacing(2);
		const QColor tinta = esta ? QColor("#11141B") : QColor("#F5F1EA");
		const QColor fraca = esta ? QColor("#9A9488") : QColor("#5B6478");

		QPushButton *pega = Botao(T("≡"), "cenaPega", linha);
		pega->setFixedWidth(24);
		pega->setAccessibleName(T("Mudar a ordem de ") + dela);
		pega->setToolTip(T("Arraste para mudar a ordem. No teclado: setas para cima e para baixo."));
		pega->setCursor(Qt::OpenHandCursor);
		pega->installEventFilter(this);

		QPushButton *olho = Botao(QString(), nullptr, linha);
		olho->setFixedWidth(28);
		olho->setIcon(Olho(!c.oculta, c.oculta ? fraca : tinta));
		olho->setAccessibleName((c.oculta ? T("Mostrar ") : T("Esconder ")) + dela);
		connect(olho, &QPushButton::clicked, this, [this, i]() {
			Mudar([i](BWCenaDoc &d) { d.camadas[size_t(i)].oculta = !d.camadas[size_t(i)].oculta; });
			const BWCamada &m = doc.camadas[size_t(i)];
			Dizer(m.oculta ? T("%1 ficou escondida.").arg(m.Nome()) : T("%1 voltou a aparecer.").arg(m.Nome()));
		});

		QLabel *mini = new QLabel(linha);
		mini->setFixedSize(28, 18);
		if (c.tipo == BWCamada::Fundo && c.fundo < 16) {
			mini->setPixmap(QPixmap::fromImage(BWCenaPintura::Fundo(c.fundo, QColor(c.cor1), QColor(c.cor2), QSize(28, 18))));
		} else {
			QPixmap cor(28, 18);
			cor.fill(BWCenaPintura::CorDoPapel(c));
			mini->setPixmap(cor);
		}

		QPushButton *texto = Botao(QString(), "cenaNome", linha);
		texto->setAccessibleName(T("Camada ") + dela);
		texto->setText(texto->fontMetrics().elidedText(dela, Qt::ElideRight, 150));
		texto->setToolTip(dela);
		connect(texto, &QPushButton::clicked, this, [this, i]() { Escolher(i); });

		QPushButton *trava = Botao(QString(), nullptr, linha);
		trava->setFixedWidth(28);
		trava->setIcon(Cadeado(c.travada, c.travada ? (esta ? QColor("#A8480F") : QColor("#FFB547")) : fraca));
		trava->setAccessibleName((c.travada ? T("Destravar ") : T("Travar ")) + dela);
		connect(trava, &QPushButton::clicked, this, [this, i]() {
			Mudar([i](BWCenaDoc &d) { d.camadas[size_t(i)].travada = !d.camadas[size_t(i)].travada; });
			const BWCamada &m = doc.camadas[size_t(i)];
			Dizer(m.travada ? T("%1 travada no lugar.").arg(m.Nome()) : T("%1 destravada.").arg(m.Nome()));
		});

		QPushButton *tirar = Botao(T("×"), nullptr, linha);
		tirar->setFixedWidth(26);
		tirar->setAccessibleName(T("Tirar ") + dela);
		connect(tirar, &QPushButton::clicked, this, [this, i]() { TirarCamada(i); });

		caixa->addWidget(pega);
		caixa->addWidget(olho);
		caixa->addWidget(mini);
		caixa->addSpacing(5);
		caixa->addWidget(texto, 1);
		caixa->addWidget(trava);
		caixa->addWidget(tirar);
		linhasDasCamadas->addWidget(linha);
		linha->show();
		if (esta) {
			linhaDela = linha;
		}
	}
	linhasDasCamadas->addStretch(1);
	/* a camada escolhida fica sempre à vista na lista, inclusive depois de Topo e Base */
	QTimer::singleShot(0, this, [this, linhaDela]() {
		linhasDasCamadas->activate();
		if (linhaDela) {
			rolagemCamadas->ensureWidgetVisible(linhaDela, 0, 8);
		}
	});
}

/* arrastar pela pega: a linha de destino acende; solta, muda de lugar */
bool BWCenaPainel::eventFilter(QObject *alvo, QEvent *evento)
{
	QWidget *pega = qobject_cast<QWidget *>(alvo);
	if (!pega || pega->objectName() != "cenaPega" || !pega->parentWidget()) {
		return QWidget::eventFilter(alvo, evento);
	}
	const int lugar = pega->parentWidget()->property("lugar").toInt();
	const auto acender = [this](const QPoint &naTela, bool apagar) {
		int achado = -1, melhor = 1 << 20;
		QWidget *linhaDela = nullptr;
		for (int i = 0; i < linhasDasCamadas->count(); i++) {
			QWidget *linha = linhasDasCamadas->itemAt(i)->widget();
			if (!linha) {
				continue;
			}
			const int longe = std::abs(linha->mapFromGlobal(naTela).y() - linha->height() / 2);
			if (longe < melhor) {
				melhor = longe;
				achado = linha->property("lugar").toInt();
				linhaDela = linha;
			}
		}
		for (int i = 0; i < linhasDasCamadas->count(); i++) {
			QWidget *linha = linhasDasCamadas->itemAt(i)->widget();
			if (linha && linha->property("destino").toBool() != (!apagar && linha == linhaDela)) {
				linha->setProperty("destino", !apagar && linha == linhaDela);
				linha->style()->unpolish(linha);
				linha->style()->polish(linha);
			}
		}
		return achado;
	};
	switch (evento->type()) {
	case QEvent::MouseButtonPress:
		levando = lugar;
		pega->setCursor(Qt::ClosedHandCursor);
		return true;
	case QEvent::MouseMove:
		if (levando >= 0) {
			acender(static_cast<QMouseEvent *>(evento)->globalPosition().toPoint(), false);
		}
		return true;
	case QEvent::MouseButtonRelease:
		if (levando >= 0) {
			const int de = levando;
			const int para = acender(static_cast<QMouseEvent *>(evento)->globalPosition().toPoint(), true);
			levando = -1;
			pega->setCursor(Qt::OpenHandCursor);
			if (de == para) {
				Escolher(de);
			} else {
				MudarLugar(de, para);
			}
		}
		return true;
	case QEvent::KeyPress: {
		const int tecla = static_cast<QKeyEvent *>(evento)->key();
		if (tecla == Qt::Key_Up || tecla == Qt::Key_Down) {
			MudarLugar(lugar, tecla == Qt::Key_Up ? lugar + 1 : lugar - 1);
			return true;
		}
		break;
	}
	default:
		break;
	}
	return QWidget::eventFilter(alvo, evento);
}

/* ------------------------------------------------------------------------- */

void BWCenaPainel::UsarModelo(const BWCenaDoc &modelo)
{
	OBSSource cena = OBSGetStrongRef(editando);
	Guardar();
	const QString nomeDeAntes = doc.nome;
	doc = modelo;
	for (BWCamada &c : doc.camadas) {
		c.id = BWCenaDoc::NovoId();
	}
	if (nomeDele) {
		doc.nome = nomeDeAntes;
	}
	BWCena::Resolver(doc, cena);
	escolhida = -1;
	for (int i = 0; escolhida < 0 && i < int(doc.camadas.size()); i++) {
		if (doc.camadas[size_t(i)].tipo == BWCamada::Fonte && doc.camadas[size_t(i)].fonteUuid.isEmpty()) {
			escolhida = i;
		}
	}
	nome->setPlaceholderText(doc.nome);
	Mostrar();
	AcertarCamadas();
	Dizer(escolhida >= 0 ? T("Modelo: %1. Toque na entrada que faz o papel de %2.").arg(modelo.nome, Escolhida()->Nome())
			     : T("Modelo: %1. Mude o que quiser.").arg(modelo.nome));
}

void BWCenaPainel::TocarEntrada(const QString &uuid)
{
	OBSSourceAutoRelease fonte = obs_get_source_by_uuid(QT_TO_UTF8(uuid));
	if (!fonte) {
		MontarEntradas();
		Dizer(T("Essa fonte saiu da mesa."));
		return;
	}
	const QString nomeDela = QT_UTF8(obs_source_get_name(fonte));
	BWCamada *c = Escolhida();
	const bool vazia = c && c->tipo == BWCamada::Fonte && c->fonteUuid.isEmpty();
	if (vazia || (trocandoFonte && c && c->tipo == BWCamada::Fonte)) {
		Guardar();
		c->fonte = nomeDela;
		c->fonteUuid = uuid;
		const QString papel = c->Nome();
		/* o papel fica guardado neste evento: o próximo modelo já vem com ela no lugar */
		BWCena::MarcarPapel(fonte, papel);
		trocandoFonte = false;
		int proxima = -1;
		for (int i = 0; vazia && proxima < 0 && i < int(doc.camadas.size()); i++) {
			if (doc.camadas[size_t(i)].tipo == BWCamada::Fonte && doc.camadas[size_t(i)].fonteUuid.isEmpty()) {
				proxima = i;
			}
		}
		if (proxima >= 0) {
			escolhida = proxima;
		}
		Mostrar();
		AcertarCamadas();
		Dizer(proxima >= 0 ? T("%1 faz o papel de %2. Agora: %3.").arg(nomeDela, papel, doc.camadas[size_t(proxima)].Nome())
				   : T("%1 faz o papel de %2.").arg(nomeDela, papel));
		return;
	}
	for (int i = int(doc.camadas.size()) - 1; i >= 0; i--) {
		if (doc.camadas[size_t(i)].tipo == BWCamada::Fonte && doc.camadas[size_t(i)].fonteUuid == uuid) {
			Escolher(i);
			Dizer(T("%1 já está na cena. Para usar duas vezes, toque em Duplicar.").arg(nomeDela));
			return;
		}
	}
	Mudar(
		[&](BWCenaDoc &d) {
			BWCamada nova;
			nova.id = BWCenaDoc::NovoId();
			nova.papel = nomeDela;
			nova.fonte = nomeDela;
			nova.fonteUuid = uuid;
			const bool primeira = std::none_of(d.camadas.begin(), d.camadas.end(),
							   [](const BWCamada &o) { return o.tipo == BWCamada::Fonte; });
			if (!primeira) {
				nova.x = 66;
				nova.y = 8;
				nova.l = nova.a = 30;
			}
			d.camadas.push_back(nova);
			escolhida = int(d.camadas.size()) - 1;
		},
		T("%1 entrou na cena, por cima.").arg(nomeDela));
}

void BWCenaPainel::TocarArte(BWCamada::Tipo tipo)
{
	if (tipo != BWCamada::Imagem && tipo != BWCamada::Forma) {
		for (int i = int(doc.camadas.size()) - 1; i >= 0; i--) {
			if (doc.camadas[size_t(i)].tipo == tipo) {
				Escolher(i);
				Dizer(T("%1 já está na cena. Para tirar, toque no × da camada.").arg(doc.camadas[size_t(i)].Nome()));
				return;
			}
		}
	}
	BWCamada nova;
	nova.id = BWCenaDoc::NovoId();
	nova.tipo = tipo;
	switch (tipo) {
	case BWCamada::Fundo:
		nova.papel = T("Fundo");
		nova.fundo = 1;
		nova.travada = true;
		break;
	case BWCamada::Logo:
		nova.papel = T("Logo");
		nova.x = 3;
		nova.y = 3;
		nova.l = 14;
		nova.a = 7;
		break;
	case BWCamada::Placa:
		nova.papel = T("Placa AO VIVO");
		nova.texto1 = "AO VIVO";
		nova.x = 86;
		nova.y = 3;
		nova.l = 11;
		nova.a = 6;
		break;
	case BWCamada::GC:
		nova.papel = T("GC: nome e cargo");
		nova.x = 3;
		nova.y = 80;
		nova.l = 46;
		nova.a = 13;
		break;
	case BWCamada::Forma: {
		const QSize base = BWCena::TelaBase();
		nova.papel = T("Forma");
		nova.a = 50;
		nova.l = 50.0 * base.height() / base.width();
		nova.x = (100 - nova.l) / 2;
		nova.y = 25;
		nova.espessura = 12;
		nova.corDaBorda = "#FFB547";
		nova.cor1 = "#2F6BFF";
		nova.cantos = 0;
		break;
	}
	default:
		nova.papel = T("Imagem");
		nova.x = 35;
		nova.y = 35;
		nova.l = nova.a = 30;
		break;
	}
	Mudar(
		[&](BWCenaDoc &d) {
			if (tipo == BWCamada::Fundo) {
				d.camadas.insert(d.camadas.begin(), nova);
				escolhida = 0;
			} else {
				d.camadas.push_back(nova);
				escolhida = int(d.camadas.size()) - 1;
			}
		},
		tipo == BWCamada::Fundo ? T("Fundo entrou atrás de tudo.") : T("%1 entrou na cena, por cima.").arg(nova.papel));
	if (tipo == BWCamada::Logo || tipo == BWCamada::Imagem) {
		EscolherArquivo(false);
	}
}

/* muda a forma sem tirar a janela do lugar: o meio dela fica onde estava */
void BWCenaPainel::Mascarar(int qual)
{
	const char *const nomes[5] = {"inteira", "em pé", "quadrada", "redonda", "cantos curvos"};
	const BWCamada *atual = Escolhida();
	if (!atual) {
		return;
	}
	if (atual->travada) {
		AcertarControles();
		Dizer(T("%1 está travada. Toque no cadeado para soltar.").arg(atual->Nome()));
		return;
	}
	Mudar(
		[&](BWCenaDoc &d) {
			BWCamada &c = d.camadas[size_t(escolhida)];
			if (qual == 4) {
				c.mascara = c.mascara == BWCamada::Curva ? BWCamada::Inteira : BWCamada::Curva;
				c.cantos = -1;
				return;
			}
			const QSize base = BWCena::TelaBase();
			const double tela = double(base.width()) / base.height();
			const double mx = c.x + c.l / 2, my = c.y + c.a / 2;
			/* de tela cheia para recorte: cai num tamanho de uso, e não num quadrado do tamanho da tela */
			const double altura = std::min(c.a, 74.0);
			c.mascara = qual == 3 ? BWCamada::Redonda : BWCamada::Inteira;
			if (qual == 0) {
				c.l = c.a = std::max(c.l, c.a);
				c.l = c.a = std::min(c.l, 100.0);
			} else if (qual == 1) {
				c.a = std::max(altura, 40.0);
				c.l = c.a * 0.6250 / tela;
			} else {
				c.a = std::min(altura, 48.0);
				c.l = c.a / tela;
			}
			c.x = std::clamp(mx - c.l / 2, 0.0, std::max(0.0, 100.0 - c.l));
			c.y = std::clamp(my - c.a / 2, 0.0, std::max(0.0, 100.0 - c.a));
		},
		T("Máscara %1 em %2.").arg(T(nomes[qual]), atual->Nome()));
}

void BWCenaPainel::MudarLugar(int de, int para)
{
	const int quantas = int(doc.camadas.size());
	if (de < 0 || de >= quantas) {
		return;
	}
	para = std::clamp(para, 0, quantas - 1);
	if (de == para) {
		return;
	}
	Mudar([&](BWCenaDoc &d) {
		BWCamada c = d.camadas[size_t(de)];
		d.camadas.erase(d.camadas.begin() + de);
		d.camadas.insert(d.camadas.begin() + para, c);
		escolhida = para;
	});
	const QString dela = doc.camadas[size_t(para)].Nome();
	Dizer(para == quantas - 1 ? T("%1 está por cima de tudo.").arg(dela)
				  : (para == 0 ? T("%1 está atrás de tudo.").arg(dela) : T("%1 mudou de camada.").arg(dela)));
}

void BWCenaPainel::TirarCamada(int indice)
{
	if (indice < 0 || indice >= int(doc.camadas.size())) {
		return;
	}
	const QString dela = doc.camadas[size_t(indice)].Nome();
	Mudar(
		[&](BWCenaDoc &d) {
			d.camadas.erase(d.camadas.begin() + indice);
			if (indice < escolhida || escolhida >= int(d.camadas.size())) {
				escolhida--;
			}
		},
		T("%1 saiu da cena. Ctrl+Z desfaz.").arg(dela));
}

void BWCenaPainel::Duplicar()
{
	if (!Escolhida()) {
		return;
	}
	Mudar([this](BWCenaDoc &d) {
		BWCamada c = d.camadas[size_t(escolhida)];
		c.id = BWCenaDoc::NovoId();
		c.travada = false;
		c.x = std::min(90.0, c.x + 4);
		c.y = std::min(90.0, c.y + 4);
		d.camadas.insert(d.camadas.begin() + escolhida + 1, c);
		escolhida++;
	});
	Dizer(T("%1 duplicada.").arg(Escolhida()->Nome()));
}

void BWCenaPainel::TrocarLado()
{
	Mudar(
		[](BWCenaDoc &d) {
			for (BWCamada &c : d.camadas) {
				if (c.tipo == BWCamada::Fonte && !c.travada) {
					c.x = 100 - c.x - c.l;
				}
			}
		},
		T("As janelas trocaram de lado. Logo, placa e GC ficaram onde estavam."));
}

/* as janelas de arquivo não travam o programa: a mesa segue funcionando por trás */
void BWCenaPainel::EscolherArquivo(bool video)
{
	const BWCamada *c = Escolhida();
	if (!c) {
		return;
	}
	const QString id = c->id;
	AcertarControles();
	QFileDialog *janela = new QFileDialog(window(), video ? T("Escolher o vídeo do fundo") : T("Escolher a imagem"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFile);
	janela->setNameFilter(video ? T("Vídeos (*.mp4 *.mov *.mkv *.avi *.webm *.m4v *.ts)")
				    : T("Imagens (*.png *.jpg *.jpeg *.webp *.bmp)"));
	janela->setModal(false);
	connect(janela, &QFileDialog::fileSelected, this, [this, id, video](const QString &caminho) {
		const int i = doc.Achar(id);
		if (caminho.isEmpty() || i < 0) {
			return;
		}
		ultimaPasta = QFileInfo(caminho).absolutePath();
		if (!video && QImage(caminho).isNull()) {
			Dizer(T("Não consegui abrir %1 como imagem.").arg(QFileInfo(caminho).fileName()));
			return;
		}
		Mudar(
			[&](BWCenaDoc &d) {
				BWCamada &m = d.camadas[size_t(i)];
				m.arquivo = caminho;
				if (m.tipo == BWCamada::Fundo) {
					m.fundo = video ? BWCamada::FundoVideo : BWCamada::FundoImagem;
				}
			},
			T("%1 entrou em %2.").arg(QFileInfo(caminho).fileName(), doc.camadas[size_t(i)].Nome()));
	});
	janela->show();
}

static bool Gravar(const QString &caminho, const QByteArray &dados)
{
	QSaveFile arq(caminho);
	return arq.open(QIODevice::WriteOnly) && arq.write(dados) == dados.size() && arq.commit();
}

void BWCenaPainel::SalvarModelo()
{
	if (doc.camadas.empty()) {
		Dizer(T("A cena está vazia. Ponha pelo menos uma janela."));
		return;
	}
	BWCenaDoc modelo = doc;
	const QString pasta = Pasta() + "/modelos/";
	const QString base = doc.nome.isEmpty() ? T("Meu modelo") : doc.nome;
	QString nomeDoModelo = base, arquivoDele = NomeDeArquivo(base);
	/* não apaga um modelo seu que já tenha o mesmo nome. O nome mostrado é o que você escreveu, com vírgula e tudo */
	for (int n = 2; QFileInfo::exists(pasta + arquivoDele + ".bwcena") && n < 1000; n++) {
		nomeDoModelo = QString("%1 %2").arg(base).arg(n);
		arquivoDele = NomeDeArquivo(nomeDoModelo);
	}
	modelo.nome = nomeDoModelo;
	QStringList faltou;
	const bool foi = Gravar(pasta + arquivoDele + ".bwcena", QJsonDocument(modelo.Json(true, &faltou)).toJson(QJsonDocument::Compact));
	if (!foi) {
		Dizer(T("Não consegui salvar o modelo. Veja se o disco tem espaço."));
		return;
	}
	MontarModelos();
	Dizer(T("Modelo %1 salvo. Aparece na lista em todos os seus eventos.").arg(nomeDoModelo) +
	      (faltou.isEmpty() ? QString() : T(" Ficou sem o arquivo: %1.").arg(faltou.join(", "))));
	blog(LOG_INFO, "[BW cena] modelo salvo, %d camadas", int(modelo.camadas.size()));
}

void BWCenaPainel::Exportar()
{
	if (doc.camadas.empty()) {
		Dizer(T("A cena está vazia. Ponha pelo menos uma janela."));
		return;
	}
	QFileDialog *janela = new QFileDialog(window(), T("Exportar a cena"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setAcceptMode(QFileDialog::AcceptSave);
	janela->setNameFilter(T("Cena do BW Estúdio (*.bwcena)"));
	janela->setDefaultSuffix("bwcena");
	janela->selectFile(NomeDeArquivo(doc.nome) + ".bwcena");
	janela->setModal(false);
	connect(janela, &QFileDialog::fileSelected, this, [this](const QString &caminho) {
		QStringList faltou;
		ultimaPasta = QFileInfo(caminho).absolutePath();
		if (!Gravar(caminho, QJsonDocument(doc.Json(true, &faltou)).toJson(QJsonDocument::Compact))) {
			Dizer(T("Não consegui gravar o arquivo nessa pasta."));
			return;
		}
		Dizer(T("Cena exportada num arquivo só: %1.").arg(QFileInfo(caminho).fileName()) +
		      (faltou.isEmpty() ? T(" As imagens foram junto.")
					: T(" Vídeo não vai junto: leve à parte o de %1.").arg(faltou.join(", "))));
	});
	janela->show();
}

void BWCenaPainel::Carregar()
{
	QFileDialog *janela = new QFileDialog(window(), T("Carregar uma cena"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFile);
	janela->setNameFilter(T("Cena do BW Estúdio (*.bwcena)"));
	janela->setModal(false);
	connect(janela, &QFileDialog::fileSelected, this, [this](const QString &caminho) {
		QFile arq(caminho);
		BWCenaDoc lida;
		ultimaPasta = QFileInfo(caminho).absolutePath();
		if (arq.size() > 400LL * 1024 * 1024 || !arq.open(QIODevice::ReadOnly) ||
		    !BWCenaDoc::Ler(QJsonDocument::fromJson(arq.readAll()).object(), lida, Pasta() + "/imagens")) {
			Dizer(T("Este arquivo não é uma cena do BW Estúdio."));
			return;
		}
		Guardar();
		doc = lida;
		nomeDele = !doc.nome.isEmpty();
		nome->setText(doc.nome);
		BWCena::Resolver(doc, OBSGetStrongRef(editando));
		escolhida = -1;
		QStringList faltam;
		for (int i = 0; i < int(doc.camadas.size()); i++) {
			const BWCamada &c = doc.camadas[size_t(i)];
			if (c.tipo == BWCamada::Fonte && c.fonteUuid.isEmpty()) {
				faltam << c.Nome();
				escolhida = escolhida < 0 ? i : escolhida;
			}
		}
		Mostrar();
		AcertarCamadas();
		Dizer(faltam.isEmpty() ? T("Cena carregada.")
				       : T("Cena carregada. Toque na entrada que faz o papel de: %1.").arg(faltam.join(", ")));
	});
	janela->show();
}

void BWCenaPainel::PorNaMesa()
{
	if (!BWCena::Motor()) {
		return;
	}
	if (doc.camadas.empty()) {
		Dizer(T("A cena está vazia. Ponha pelo menos uma janela."));
		return;
	}
	OBSSource cena = OBSGetStrongRef(editando);
	if (cena && obs_source_removed(cena)) {
		cena = nullptr;
		editando = nullptr;
	}
	if (cena) {
		OBSSourceAutoRelease noAr = obs_frontend_get_current_scene();
		if (noAr && (noAr.Get() == cena.Get() || BWCena::FariaVolta(cena, noAr)) && !pediuSim) {
			pediuSim = true;
			tempoDoSim->start();
			AcertarControles();
			Dizer(T("%1 está no ar: a mudança aparece na hora para o público. Toque de novo para trocar.")
				      .arg(QT_UTF8(obs_source_get_name(cena))));
			return;
		}
		pediuSim = false;
		tempoDoSim->stop();
		if (!BWCena::Motor()->Aplicar(cena, doc, false)) {
			AcertarControles();
			Dizer(T("Não consegui atualizar a cena."));
			return;
		}
		const QString velho = QT_UTF8(obs_source_get_name(cena));
		if (!doc.nome.isEmpty() && doc.nome != velho) {
			OBSSourceAutoRelease outra = obs_get_source_by_name(QT_TO_UTF8(doc.nome));
			if (!outra) {
				obs_source_set_name(cena, QT_TO_UTF8(doc.nome));
			}
		}
	} else {
		cena = BWCena::Motor()->Criar(doc);
		if (!cena) {
			Dizer(T("Não consegui criar a cena."));
			return;
		}
	}
	int vazias = 0;
	for (const BWCamada &c : doc.camadas) {
		vazias += c.tipo == BWCamada::Fonte && c.fonteUuid.isEmpty() ? 1 : 0;
	}
	const QString recado = T("%1 está na mesa. Nada foi para o ar.").arg(QT_UTF8(obs_source_get_name(cena))) +
			       (vazias ? T(" Há janela sem fonte: ela não aparece até você escolher uma.") : QString());
	int escondidas = 0;
	for (const BWCamada &c : doc.camadas) {
		escondidas += c.oculta ? 1 : 0;
	}
	blog(LOG_INFO, "[BW cena] na mesa: '%s', %d camadas, %d escondida(s), som %s", obs_source_get_name(cena), int(doc.camadas.size()),
	     escondidas, doc.som == BWCenaDoc::SomDaCena ? "da cena" : "principal");
	obs_frontend_save();
	alterada = false;
	editando = nullptr;
	/* primeiro a mesa volta, depois recebe o recado: voltar limpa a barra de recados */
	emit Voltar();
	emit Mudou(recado);
}

/* ----- teclado ----- */

static bool TeclaDaCena(const QKeyEvent *e)
{
	const Qt::KeyboardModifiers mods = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier);
	switch (e->key()) {
	case Qt::Key_Left:
	case Qt::Key_Right:
	case Qt::Key_Up:
	case Qt::Key_Down:
	case Qt::Key_Delete:
	case Qt::Key_Backspace:
		return mods == Qt::NoModifier;
	case Qt::Key_Z:
	case Qt::Key_Y:
	case Qt::Key_D:
		return mods == Qt::ControlModifier;
	default:
		return false;
	}
}

bool BWCenaPainel::event(QEvent *evento)
{
	/* estas teclas são desta tela, e não do programa por baixo */
	if (evento->type() == QEvent::ShortcutOverride && aberta && TeclaDaCena(static_cast<QKeyEvent *>(evento))) {
		evento->accept();
		return true;
	}
	return QWidget::event(evento);
}

void BWCenaPainel::keyPressEvent(QKeyEvent *evento)
{
	if (!aberta || !TeclaDaCena(evento)) {
		QWidget::keyPressEvent(evento);
		return;
	}
	const bool shift = evento->modifiers() & Qt::ShiftModifier;
	switch (evento->key()) {
	case Qt::Key_Z:
		shift ? Refazer() : Desfazer();
		return;
	case Qt::Key_Y:
		Refazer();
		return;
	case Qt::Key_D:
		Duplicar();
		return;
	case Qt::Key_Delete:
	case Qt::Key_Backspace:
		TirarCamada(escolhida);
		return;
	default:
		break;
	}
	BWCamada *c = Escolhida();
	if (!c) {
		return;
	}
	if (c->travada) {
		Dizer(T("%1 está travada. Toque no cadeado para soltar.").arg(c->Nome()));
		return;
	}
	if (!evento->isAutoRepeat()) {
		Guardar();
	}
	const double passo = shift ? 5.0 : 0.5;
	c->x += evento->key() == Qt::Key_Left ? -passo : (evento->key() == Qt::Key_Right ? passo : 0);
	c->y += evento->key() == Qt::Key_Up ? -passo : (evento->key() == Qt::Key_Down ? passo : 0);
	c->x = std::clamp(c->x, 4.0 - c->l, 96.0);
	c->y = std::clamp(c->y, 4.0 - c->a, 96.0);
	Mostrar();
}
