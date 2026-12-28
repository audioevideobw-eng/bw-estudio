/******************************************************************************
    BW Estúdio ao vivo: a aparência das camadas (ver BWEstilo.hpp).
******************************************************************************/
#include "BWEstilo.hpp"
#include "BWCenaPainel.hpp"

#include <qt-wrappers.hpp>
#include <util/base.h>

#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFontComboBox>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

/* a maior letra que cabe na caixa, em altura e em largura */
QFont Caber(const BWEstilo &e, bool negrito, const QString &texto, double largura, double altura)
{
	QFont f(e.letra);
	f.setWeight(negrito ? QFont::Bold : QFont::Normal);
	f.setPixelSize(std::max(6, int(altura)));
	const QFontMetricsF m(f);
	const double porAltura = altura / std::max(1.0, m.ascent() + m.descent());
	const double porLargura = largura / std::max(1.0, m.horizontalAdvance(texto));
	f.setPixelSize(std::max(6, int(f.pixelSize() * std::min(porAltura, porLargura))));
	return f;
}

void Escrever(QPainter &p, const BWEstilo &e, const QRectF &onde, const QString &texto, bool negrito, const QColor &cor)
{
	if (texto.isEmpty()) {
		return;
	}
	const QFont f = Caber(e, negrito, texto, onde.width(), onde.height());
	const QFontMetricsF m(f);
	const double l = m.horizontalAdvance(texto);
	const double x = e.alinhar == 1 ? onde.center().x() - l / 2 : (e.alinhar == 2 ? onde.right() - l : onde.left());
	const double y = onde.center().y() + (m.ascent() - m.descent()) / 2;
	if (e.sombra && e.fundo < 30) {
		/* texto solto em cima do vídeo: a sombra vai na letra */
		QPainterPath c;
		c.addText(x, y, f, texto);
		for (int i = 4; i >= 1; i--) {
			p.strokePath(c, QPen(QColor(0, 0, 0, 40), i * f.pixelSize() * 0.045, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		}
	}
	p.setFont(f);
	p.setPen(cor);
	p.drawText(QPointF(x, y), texto);
}

/* sombra, fundo, faixa e borda */
void Fundo(QPainter &p, const BWEstilo &e, const QRectF &r, double um, bool comFaixa)
{
	const double raio = std::min(r.width(), r.height()) / 2 * e.cantos / 100.0;
	QPainterPath forma;
	forma.addRoundedRect(r, raio, raio);
	if (e.sombra && e.fundo >= 30) {
		p.setPen(Qt::NoPen);
		QPainterPath fora;
		fora.addRect(r.adjusted(-60 * um, -60 * um, 60 * um, 60 * um));
		p.save();
		p.setClipPath(fora.subtracted(forma));
		for (int i = 12; i >= 1; i--) {
			const double g = i * 1.8 * um;
			p.setBrush(QColor(0, 0, 0, 14));
			p.drawRoundedRect(r.adjusted(-g, -g + 6 * um, g, g + 6 * um), raio + g, raio + g);
		}
		p.restore();
	}
	if (e.fundo > 0) {
		QColor c(e.corFundo);
		c.setAlphaF(float(e.fundo / 100.0));
		p.fillPath(forma, c);
	}
	if (comFaixa && e.faixa > 0) {
		p.save();
		p.setClipPath(forma);
		p.fillRect(QRectF(r.left(), r.top(), e.faixa * 19.2 * um, r.height()), QColor(e.corFaixa));
		p.restore();
	}
	if (e.borda > 0) {
		const double b = e.borda * um;
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(e.corBorda), b, Qt::SolidLine, Qt::SquareCap, raio > 0 ? Qt::RoundJoin : Qt::MiterJoin));
		p.drawRoundedRect(r.adjusted(b / 2, b / 2, -b / 2, -b / 2), std::max(0.0, raio - b / 2), std::max(0.0, raio - b / 2));
	}
}

QString Arquivo()
{
	const QString pasta = BWCenaPainel::Pasta();
	return pasta.isEmpty() ? QString() : pasta + "/modelos/aparencias.json";
}

const char *const kChaves[BWEstilo::TotalDePecas] = {"nome", "logo", "cronometro"};

QJsonObject LerArquivo()
{
	QFile f(Arquivo());
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool GravarArquivo(const QJsonObject &tudo)
{
	QSaveFile f(Arquivo());
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(tudo).toJson()) > 0 && f.commit();
}

QString CorBoa(const char *lida, const QString &seFaltar)
{
	const QColor c(QT_UTF8(lida));
	return c.isValid() ? c.name().toUpper() : seFaltar;
}

} // namespace

bool BWEstilo::operator==(const BWEstilo &o) const
{
	const auto perto = [](double a, double b) { return std::fabs(a - b) < 0.005; };
	return perto(caixa.x(), o.caixa.x()) && perto(caixa.y(), o.caixa.y()) && perto(caixa.width(), o.caixa.width()) &&
	       perto(caixa.height(), o.caixa.height()) && letra == o.letra && negrito == o.negrito && alinhar == o.alinhar &&
	       corTexto == o.corTexto && corTexto2 == o.corTexto2 && corFundo == o.corFundo && perto(fundo, o.fundo) && corFaixa == o.corFaixa &&
	       perto(faixa, o.faixa) && corBorda == o.corBorda && perto(borda, o.borda) && perto(cantos, o.cantos) && sombra == o.sombra &&
	       perto(opacidade, o.opacidade) && corAlerta == o.corAlerta && alerta == o.alerta;
}

OBSDataAutoRelease BWEstilo::Dados() const
{
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_double(d, "x", caixa.x());
	obs_data_set_double(d, "y", caixa.y());
	obs_data_set_double(d, "l", caixa.width());
	obs_data_set_double(d, "a", caixa.height());
	obs_data_set_string(d, "letra", QT_TO_UTF8(letra));
	obs_data_set_bool(d, "negrito", negrito);
	obs_data_set_int(d, "alinhar", alinhar);
	obs_data_set_string(d, "cor_texto", QT_TO_UTF8(corTexto));
	obs_data_set_string(d, "cor_texto2", QT_TO_UTF8(corTexto2));
	obs_data_set_string(d, "cor_fundo", QT_TO_UTF8(corFundo));
	obs_data_set_double(d, "fundo", fundo);
	obs_data_set_string(d, "cor_faixa", QT_TO_UTF8(corFaixa));
	obs_data_set_double(d, "faixa", faixa);
	obs_data_set_string(d, "cor_borda", QT_TO_UTF8(corBorda));
	obs_data_set_double(d, "borda", borda);
	obs_data_set_double(d, "cantos", cantos);
	obs_data_set_bool(d, "sombra", sombra);
	obs_data_set_double(d, "opacidade", opacidade);
	obs_data_set_string(d, "cor_alerta", QT_TO_UTF8(corAlerta));
	obs_data_set_int(d, "alerta", alerta);
	return d;
}

BWEstilo BWEstilo::DosDados(obs_data_t *d, const BWEstilo &seFaltar)
{
	BWEstilo e = seFaltar;
	if (!d || !obs_data_has_user_value(d, "l")) {
		return e;
	}
	const double l = std::clamp(obs_data_get_double(d, "l"), 2.0, 400.0), a = std::clamp(obs_data_get_double(d, "a"), 2.0, 400.0);
	e.caixa = QRectF(std::clamp(obs_data_get_double(d, "x"), 2 - l, 98.0), std::clamp(obs_data_get_double(d, "y"), 2 - a, 98.0), l, a);
	const QString f = QT_UTF8(obs_data_get_string(d, "letra"));
	e.letra = f.isEmpty() ? seFaltar.letra : f;
	e.negrito = obs_data_get_bool(d, "negrito");
	e.alinhar = std::clamp(int(obs_data_get_int(d, "alinhar")), 0, 2);
	e.corTexto = CorBoa(obs_data_get_string(d, "cor_texto"), seFaltar.corTexto);
	e.corTexto2 = CorBoa(obs_data_get_string(d, "cor_texto2"), seFaltar.corTexto2);
	e.corFundo = CorBoa(obs_data_get_string(d, "cor_fundo"), seFaltar.corFundo);
	e.fundo = std::clamp(obs_data_get_double(d, "fundo"), 0.0, 100.0);
	e.corFaixa = CorBoa(obs_data_get_string(d, "cor_faixa"), seFaltar.corFaixa);
	e.faixa = std::clamp(obs_data_get_double(d, "faixa"), 0.0, 5.0);
	e.corBorda = CorBoa(obs_data_get_string(d, "cor_borda"), seFaltar.corBorda);
	e.borda = std::clamp(obs_data_get_double(d, "borda"), 0.0, 30.0);
	e.cantos = std::clamp(obs_data_get_double(d, "cantos"), 0.0, 100.0);
	e.sombra = obs_data_get_bool(d, "sombra");
	e.opacidade = std::clamp(obs_data_get_double(d, "opacidade"), 5.0, 100.0);
	e.corAlerta = CorBoa(obs_data_get_string(d, "cor_alerta"), seFaltar.corAlerta);
	e.alerta = std::clamp(int(obs_data_get_int(d, "alerta")), 0, 600);
	return e;
}

BWEstilo BWEstilo::DeFabrica(int peca)
{
	BWEstilo e;
	if (peca == Logo) {
		e.caixa = QRectF(82, 3 * 16.0 / 9.0, 15, 15);
		e.fundo = 0;
		e.faixa = 0;
	} else if (peca == Crono) {
		e.caixa = QRectF(42, 4, 16, 9);
		e.faixa = 0;
		e.alinhar = 1;
	}
	return e;
}

QImage BWEstilos::Pintar(int peca, const BWEstilo &e, const QSize &tela, const QString &um, const QString &dois, const QImage &logo, bool alerta,
			 QPoint &lugar)
{
	const double escala = tela.width() / 1920.0;
	const QRectF naTela(e.caixa.x() * tela.width() / 100, e.caixa.y() * tela.height() / 100, e.caixa.width() * tela.width() / 100,
			    e.caixa.height() * tela.height() / 100);
	const int folga = e.sombra ? int(std::ceil(30 * escala)) : 0;
	lugar = QPoint(int(std::floor(naTela.x())) - folga, int(std::floor(naTela.y())) - folga);
	QImage img(std::max(2, int(std::ceil(naTela.width())) + 2 * folga), std::max(2, int(std::ceil(naTela.height())) + 2 * folga),
		   QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	const QRectF r(folga, folga, std::ceil(naTela.width()), std::ceil(naTela.height()));
	{
		QPainter p(&img);
		p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
		Fundo(p, e, r, escala, peca == BWEstilo::Nome);
		if (peca == BWEstilo::Nome) {
			const double faixa = e.faixa * 19.2 * escala, ar = r.height() * 0.17;
			const QRectF dentro = r.adjusted(faixa + ar, 0, -ar, 0);
			if (dois.trimmed().isEmpty()) {
				Escrever(p, e, QRectF(dentro.left(), r.top() + r.height() * 0.22, dentro.width(), r.height() * 0.56), um,
					 e.negrito, QColor(e.corTexto));
			} else {
				Escrever(p, e, QRectF(dentro.left(), r.top() + r.height() * 0.08, dentro.width(), r.height() * 0.50), um,
					 e.negrito, QColor(e.corTexto));
				Escrever(p, e, QRectF(dentro.left(), r.top() + r.height() * 0.58, dentro.width(), r.height() * 0.34), dois,
					 false, QColor(e.corTexto2));
			}
		} else if (peca == BWEstilo::Crono) {
			/* cada algarismo numa casa da mesma largura: o relógio não dança a cada segundo */
			QString medida = um;
			for (QChar &c : medida) {
				c = c.isDigit() ? QChar('0') : c;
			}
			const QRectF dentro = r.adjusted(r.width() * 0.10, r.height() * 0.10, -r.width() * 0.10, -r.height() * 0.10);
			const QFont f = Caber(e, e.negrito, medida, dentro.width(), dentro.height());
			const QFontMetricsF m(f);
			const double l = m.horizontalAdvance(medida);
			double x = e.alinhar == 1 ? dentro.center().x() - l / 2 : (e.alinhar == 2 ? dentro.right() - l : dentro.left());
			const double y = dentro.center().y() + (m.ascent() - m.descent()) / 2;
			QPainterPath caminho;
			for (const QChar &c : um) {
				const double casa = m.horizontalAdvance(c.isDigit() ? QChar('0') : c);
				caminho.addText(x + (casa - m.horizontalAdvance(c)) / 2, y, f, QString(c));
				x += casa;
			}
			if (e.sombra && e.fundo < 30) {
				for (int i = 4; i >= 1; i--) {
					p.strokePath(caminho, QPen(QColor(0, 0, 0, 40), i * f.pixelSize() * 0.045, Qt::SolidLine, Qt::RoundCap,
								   Qt::RoundJoin));
				}
			}
			p.fillPath(caminho, QColor(alerta ? e.corAlerta : e.corTexto));
		} else if (!logo.isNull()) {
			/* com fundo ou borda o logo ganha um respiro; sem, encosta na caixa */
			const double ar = e.fundo > 0 || e.borda > 0 ? std::min(r.width(), r.height()) * 0.08 + e.borda * escala : 0;
			const QRectF dentro = r.adjusted(ar, ar, -ar, -ar);
			const double k = std::min(dentro.width() / logo.width(), dentro.height() / logo.height());
			const QSize cabe(std::max(1, int(std::lround(logo.width() * k))), std::max(1, int(std::lround(logo.height() * k))));
			/* reduzir com o filtro bom do Qt: logo com letra pequena não fica serrilhado */
			const QImage menor = logo.scaled(cabe, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			p.drawImage(QPointF(std::round(dentro.center().x() - cabe.width() / 2.0), std::round(dentro.center().y() - cabe.height() / 2.0)),
				    menor);
		} else if (!um.isEmpty()) {
			p.setPen(QPen(QColor(255, 255, 255, 150), std::max(1.0, r.height() * 0.02), Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawRect(r.adjusted(1, 1, -1, -1));
			BWEstilo exemplo = e;
			exemplo.alinhar = 1;
			Escrever(p, exemplo, r.adjusted(r.width() * 0.2, r.height() * 0.3, -r.width() * 0.2, -r.height() * 0.3), um, true, Qt::white);
		}
	}
	if (e.opacidade < 99.9) {
		QPainter p(&img);
		p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		p.fillRect(img.rect(), QColor(0, 0, 0, int(std::lround(e.opacidade * 2.55))));
	}
	return img;
}

std::vector<BWModeloDeEstilo> BWEstilos::Modelos(int peca)
{
	std::vector<BWModeloDeEstilo> todos;
	const BWEstilo base = BWEstilo::DeFabrica(peca);
	const auto novo = [&](const char *nome, const std::function<void(BWEstilo &)> &como) {
		BWModeloDeEstilo m;
		m.nome = T(nome);
		m.estilo = base;
		como(m.estilo);
		todos.push_back(m);
	};
	if (peca == BWEstilo::Nome) {
		novo("Barra", [](BWEstilo &) {});
		novo("Faixa inteira", [](BWEstilo &e) {
			e.caixa = QRectF(0, 80, 100, 14);
			e.faixa = 1.2;
		});
		novo("Cartão claro", [](BWEstilo &e) {
			e.corFundo = "#FFFFFF";
			e.corTexto = "#10141C";
			e.corTexto2 = "#3A4150";
			e.cantos = 30;
			e.sombra = true;
		});
		novo("Pílula", [](BWEstilo &e) {
			e.cantos = 100;
			e.faixa = 0;
			e.alinhar = 1;
			e.fundo = 80;
			e.caixa = QRectF(27, 80, 46, 13);
		});
		novo("Só o texto", [](BWEstilo &e) {
			e.fundo = 0;
			e.faixa = 0;
			e.sombra = true;
		});
		novo("Contorno", [](BWEstilo &e) {
			e.fundo = 55;
			e.faixa = 0;
			e.borda = 4;
			e.corBorda = "#FFB547";
			e.cantos = 18;
		});
	} else if (peca == BWEstilo::Crono) {
		novo("Escuro", [](BWEstilo &) {});
		novo("Claro", [](BWEstilo &e) {
			e.corFundo = "#FFFFFF";
			e.corTexto = "#10141C";
			e.cantos = 30;
			e.sombra = true;
		});
		novo("Só os números", [](BWEstilo &e) {
			e.fundo = 0;
			e.sombra = true;
		});
		novo("Grande no centro", [](BWEstilo &e) {
			e.caixa = QRectF(20, 28, 60, 44);
			e.fundo = 0;
			e.sombra = true;
		});
		novo("Palco (vermelho no fim)", [](BWEstilo &e) {
			e.caixa = QRectF(5, 15, 90, 70);
			e.corFundo = "#000000";
			e.alerta = 60;
		});
	} else {
		novo("Sem fundo", [](BWEstilo &) {});
		novo("Transparente (marca d'água)", [](BWEstilo &e) { e.opacidade = 45; });
		novo("Em cartão branco", [](BWEstilo &e) {
			e.fundo = 100;
			e.corFundo = "#FFFFFF";
			e.cantos = 25;
			e.sombra = true;
		});
	}
	const QJsonArray meus = LerArquivo().value(kChaves[peca]).toArray();
	for (const QJsonValue &v : meus) {
		const QJsonObject o = v.toObject();
		OBSDataAutoRelease d = obs_data_create_from_json(QJsonDocument(o.value("estilo").toObject()).toJson().constData());
		BWModeloDeEstilo m;
		m.nome = o.value("nome").toString().left(60);
		m.estilo = BWEstilo::DosDados(d, base);
		m.meu = true;
		if (!m.nome.isEmpty()) {
			todos.push_back(m);
		}
	}
	return todos;
}

void BWEstilos::Apagar(int peca, const QString &nome)
{
	QJsonObject tudo = LerArquivo();
	QJsonArray ficam;
	for (const QJsonValue &v : tudo.value(kChaves[peca]).toArray()) {
		if (v.toObject().value("nome").toString() != nome) {
			ficam.append(v);
		}
	}
	tudo[kChaves[peca]] = ficam;
	GravarArquivo(tudo);
}

bool BWEstilos::Salvar(int peca, const QString &nome, const BWEstilo &estilo)
{
	QJsonObject tudo = LerArquivo();
	QJsonArray ficam;
	for (const QJsonValue &v : tudo.value(kChaves[peca]).toArray()) {
		if (v.toObject().value("nome").toString() != nome) {
			ficam.append(v);
		}
	}
	OBSDataAutoRelease d = estilo.Dados();
	QJsonObject um;
	um["nome"] = nome;
	um["estilo"] = QJsonDocument::fromJson(QByteArray(obs_data_get_json(d))).object();
	ficam.append(um);
	tudo[kChaves[peca]] = ficam;
	return GravarArquivo(tudo);
}

QString BWEstilos::Folha(const char *tela)
{
	QString f = QString::fromUtf8(R"(
QWidget#%1 { background: #06080D; }
#%1 QWidget { font-family: 'Inter', 'Open Sans', 'Segoe UI', Arial, sans-serif; }
#%1 QLabel { color: #F5F1EA; background: transparent; font-size: 13px; }
#%1 QLabel#bwTituloDaTela { font-size: 22px; font-weight: 700; }
#%1 QLabel#bwParte { font-size: 15px; font-weight: 700; padding-top: 4px; }
#%1 QLabel#bwNota { color: #B4B8C2; }
#%1 QLabel#bwRecado { background: #0E1118; border-radius: 8px; padding: 10px 14px; font-size: 14px; }
#%1 QLabel#bwRecado[ar="true"] { background: #2A0F13; color: #FF8A8A; font-weight: 700; }
#%1 QWidget#bwLado { background: #0E1118; border-radius: 10px; }
#%1 QScrollArea, #%1 QWidget#bwMiolo { background: transparent; border: none; }
#%1 QPushButton { margin: 0; height: 34px; min-height: 34px; max-height: 34px; padding: 0 10px; border: 1px solid #3A404D; border-radius: 6px;
	background: #0B0E15; color: #F5F1EA; font-size: 13px; font-weight: 600; }
#%1 QPushButton:hover { border-color: #8A90A0; }
#%1 QPushButton:focus { border-color: #3FD0E0; }
#%1 QPushButton:checked { color: #0B0D12; background: #F3EEE6; border-color: #F3EEE6; }
#%1 QPushButton:disabled { color: #5B6478; border-color: #2A2F3A; background: #0B0E15; }
#%1 QPushButton:checked:disabled { color: #0B0D12; background: #8D8A84; border-color: #8D8A84; }
#%1 QPushButton#bwForte { color: #0B0D12; background: #FFB547; border-color: #FFB547; font-weight: 700; }
#%1 QPushButton#bwForte:disabled { color: #5B6478; background: #1B1F29; border-color: #2A2F3A; }
#%1 QPushButton#bwAoVivo { height: 44px; min-height: 44px; max-height: 44px; font-size: 15px; font-weight: 700; }
#%1 QPushButton#bwAoVivo[ar="true"] { background: #C4262E; border-color: #C4262E; color: #FFFFFF; }
#%1 QPushButton#bwLinha { height: 48px; min-height: 48px; max-height: 48px; text-align: left; padding: 2px 12px; }
#%1 QPushButton#bwLinha[ar="true"] { background: #C4262E; border-color: #C4262E; color: #FFFFFF; }
#%1 QPushButton#bwLinha:checked { color: #F5F1EA; background: #1B1F29; border: 2px solid #FFB547; }
#%1 QPushButton#bwLinha[ar="true"]:checked { background: #C4262E; }
#%1 QLineEdit, #%1 QComboBox, #%1 QSpinBox, #%1 QDoubleSpinBox { height: 32px; min-height: 32px; max-height: 32px; margin: 0; border: 1px solid #3A404D;
	border-radius: 6px; background: #06080D; color: #F5F1EA; padding: 0 8px; font-size: 13px; }
#%1 QLineEdit:focus, #%1 QComboBox:focus, #%1 QSpinBox:focus, #%1 QDoubleSpinBox:focus { border-color: #FFB547; }
#%1 QComboBox QAbstractItemView { background: #11141B; color: #F5F1EA; selection-background-color: #FFB547; selection-color: #06080D; }
#%1 QComboBox QLineEdit { border: none; height: 28px; min-height: 28px; padding: 0; }
#%1 QSlider { height: 20px; min-height: 20px; max-height: 20px; background: transparent; }
#%1 QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #3A404D; }
#%1 QSlider::sub-page:horizontal { height: 6px; border-radius: 3px; background: #FFB547; }
#%1 QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; background: #FFB547; }
#%1 QSlider::sub-page:horizontal:disabled, #%1 QSlider::handle:horizontal:disabled { background: #4A5060; }
#%1 QTabBar::tab { background: #11141B; color: #B4B8C2; padding: 8px 14px; font-size: 13px; font-weight: 600; border: none; margin-right: 2px;
	border-top-left-radius: 6px; border-top-right-radius: 6px; }
#%1 QTabBar::tab:selected { background: #FFB547; color: #06080D; }
#%1 QTabWidget::pane { border: none; }
)");
	return f.replace("%1", QString::fromLatin1(tela));
}

void BWEstilos::Colorir(QPushButton *botao, const QString &cor)
{
	if (botao->property("cor").toString() == cor) {
		return;
	}
	botao->setProperty("cor", cor);
	botao->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid #8A90A0; min-width: 44px; max-width: 44px; }").arg(cor));
	botao->setToolTip(cor);
}

QPushButton *BWEstilos::BotaoDeCor(const QString &nome, QWidget *pai, std::function<void(const QString &)> aoEscolher)
{
	QPushButton *botao = new QPushButton(pai);
	botao->setAccessibleName(nome);
	QObject::connect(botao, &QPushButton::clicked, botao, [botao, nome, aoEscolher]() {
		QColorDialog *janela = new QColorDialog(QColor(botao->property("cor").toString()), botao->window());
		janela->setAttribute(Qt::WA_DeleteOnClose);
		janela->setOption(QColorDialog::DontUseNativeDialog);
		janela->setWindowTitle(nome);
		/* a cor muda na telinha enquanto se escolhe; Cancelar volta à de antes */
		const QString antes = botao->property("cor").toString();
		QObject::connect(janela, &QColorDialog::currentColorChanged, botao, [aoEscolher](const QColor &c) {
			if (c.isValid()) {
				aoEscolher(c.name().toUpper());
			}
		});
		QObject::connect(janela, &QColorDialog::rejected, botao, [aoEscolher, antes]() { aoEscolher(antes); });
		janela->open();
	});
	return botao;
}

/* ------------------------------------------------------------------------- */

BWRegua::BWRegua(const QString &nome, double de, double ate, double passo_, const QString &sufixo, QWidget *pai) : QWidget(pai), passo(passo_)
{
	QHBoxLayout *linha = new QHBoxLayout(this);
	linha->setContentsMargins(0, 0, 0, 0);
	linha->setSpacing(8);
	QLabel *rotulo = new QLabel(nome, this);
	rotulo->setMinimumWidth(92);
	linha->addWidget(rotulo);
	regua = new QSlider(Qt::Horizontal, this);
	regua->setRange(int(std::lround(de / passo)), int(std::lround(ate / passo)));
	regua->setMinimumWidth(60);
	regua->setAccessibleName(nome);
	linha->addWidget(regua, 1);
	numero = new QDoubleSpinBox(this);
	numero->setRange(de, ate);
	numero->setDecimals(passo < 1 ? (passo < 0.1 ? 2 : 1) : 0);
	numero->setSingleStep(passo);
	numero->setSuffix(sufixo);
	numero->setButtonSymbols(QAbstractSpinBox::NoButtons);
	numero->setAlignment(Qt::AlignRight);
	numero->setFixedWidth(72);
	numero->setKeyboardTracking(false);
	numero->setAccessibleName(nome + T(", número"));
	linha->addWidget(numero);
	connect(regua, &QSlider::valueChanged, this, [this](int v) {
		if (!acertando) {
			acertando = true;
			numero->setValue(v * passo);
			acertando = false;
			emit Mudou(v * passo);
		}
	});
	connect(numero, &QDoubleSpinBox::valueChanged, this, [this](double v) {
		if (!acertando) {
			acertando = true;
			regua->setValue(int(std::lround(v / passo)));
			acertando = false;
			emit Mudou(v);
		}
	});
}

void BWRegua::Por(double valor)
{
	acertando = true;
	if (!numero->hasFocus() || std::fabs(numero->value() - valor) > passo) {
		numero->setValue(valor);
	}
	if (!regua->isSliderDown()) {
		regua->setValue(int(std::lround(valor / passo)));
	}
	acertando = false;
}

double BWRegua::Valor() const
{
	return numero->value();
}

/* ------------------------------------------------------------------------- */

BWEstiloPainel::BWEstiloPainel(int peca_, QWidget *pai) : QWidget(pai), peca(peca_)
{
	estilo = BWEstilo::DeFabrica(peca);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(7);
	const auto parte = [this, coluna](const char *texto) {
		QLabel *r = new QLabel(T(texto), this);
		r->setObjectName("bwParte");
		coluna->addWidget(r);
	};
	const auto regua = [this, coluna](const char *nome, double de, double ate, double passo, const char *sufixo, auto como) {
		BWRegua *r = new BWRegua(T(nome), de, ate, passo, T(sufixo), this);
		coluna->addWidget(r);
		connect(r, &BWRegua::Mudou, this, [this, como](double v) {
			como(estilo, v);
			Avisar();
		});
		return r;
	};
	const auto cor = [this](const char *nome, QString BWEstilo::*campo) {
		return BWEstilos::BotaoDeCor(T(nome), this, [this, campo](const QString &c) {
			estilo.*campo = c;
			Por(BWEstilo(estilo));
			Avisar();
		});
	};
	const auto linhaDe = [this, coluna](std::initializer_list<std::pair<const char *, QWidget *>> pares) {
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(8);
		for (const auto &par : pares) {
			if (*par.first) {
				l->addWidget(new QLabel(T(par.first), this));
			}
			l->addWidget(par.second);
		}
		l->addStretch(1);
		coluna->addLayout(l);
	};

	parte("Modelo");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		modelos = new QComboBox(this);
		modelos->setAccessibleName(T("Modelo"));
		l->addWidget(modelos, 1);
		QPushButton *salvar = new QPushButton(T("Salvar"), this);
		salvar->setToolTip(T("Guarda esta aparência com um nome, para usar em outros eventos"));
		l->addWidget(salvar);
		apagar = new QPushButton(T("Apagar"), this);
		apagar->setToolTip(T("Apaga o modelo seu que está escolhido"));
		l->addWidget(apagar);
		coluna->addLayout(l);
		connect(modelos, &QComboBox::activated, this, [this](int i) {
			const auto todos = BWEstilos::Modelos(peca);
			if (i < 1 || i > int(todos.size())) {
				return;
			}
			BWEstilo novo = todos[size_t(i - 1)].estilo;
			if (peca == BWEstilo::Logo) {
				novo.caixa = estilo.caixa; /* o lugar do logo é do evento, não do modelo */
			}
			Por(novo);
			modelos->setCurrentIndex(i);
			apagar->setEnabled(todos[size_t(i - 1)].meu);
			Avisar();
		});
		connect(salvar, &QPushButton::clicked, this, [this]() {
			QInputDialog *d = new QInputDialog(window());
			d->setAttribute(Qt::WA_DeleteOnClose);
			d->setWindowTitle(T("Salvar modelo"));
			d->setLabelText(T("Nome do modelo"));
			connect(d, &QInputDialog::textValueSelected, this, [this](const QString &t) {
				const QString nome = t.trimmed().left(60);
				if (nome.isEmpty()) {
					return;
				}
				const bool deu = BWEstilos::Salvar(peca, nome, estilo);
				RefazerModelos();
				modelos->setCurrentIndex(deu ? modelos->count() - 1 : 0);
				apagar->setEnabled(deu);
				emit Recado(deu ? T("Modelo %1 guardado.").arg(nome) : T("Não consegui guardar o modelo."));
			});
			d->open();
		});
		connect(apagar, &QPushButton::clicked, this, [this]() {
			const QString nome = modelos->currentText();
			BWEstilos::Apagar(peca, nome);
			RefazerModelos();
			emit Recado(T("Modelo %1 apagado. A aparência de agora não mudou.").arg(nome));
		});
	}

	parte("Lugar e tamanho");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(4);
		const char *const sinais[5] = {"↖", "↗", "●", "↙", "↘"};
		const char *const nomes[5] = {"Em cima, à esquerda", "Em cima, à direita", "No centro", "Embaixo, à esquerda", "Embaixo, à direita"};
		for (int i = 0; i < 5; i++) {
			QPushButton *b = new QPushButton(T(sinais[i]), this);
			b->setAccessibleName(T(nomes[i]));
			b->setToolTip(T(nomes[i]));
			connect(b, &QPushButton::clicked, this, [this, i]() { PorNoLugar(i); });
			l->addWidget(b, 1);
		}
		coluna->addLayout(l);
	}
	medidas[2] = regua("Largura", 2, 100, 0.1, "%", [this](BWEstilo &e, double v) {
		if (peca == BWEstilo::Logo) { /* o logo guarda a proporção */
			e.caixa.setHeight(e.caixa.height() * v / std::max(0.1, e.caixa.width()));
			medidas[3]->Por(e.caixa.height());
		}
		e.caixa.setWidth(v);
	});
	medidas[3] = regua("Altura", 2, 100, 0.1, "%", [this](BWEstilo &e, double v) {
		if (peca == BWEstilo::Logo) {
			e.caixa.setWidth(e.caixa.width() * v / std::max(0.1, e.caixa.height()));
			medidas[2]->Por(e.caixa.width());
		}
		e.caixa.setHeight(v);
	});
	medidas[0] = regua("Da esquerda", 0, 98, 0.1, "%", [](BWEstilo &e, double v) { e.caixa.moveLeft(v); });
	medidas[1] = regua("Do alto", 0, 98, 0.1, "%", [](BWEstilo &e, double v) { e.caixa.moveTop(v); });

	if (peca != BWEstilo::Logo) {
		parte("Letra");
		letra = new QFontComboBox(this);
		letra->setAccessibleName(T("Letra"));
		letra->setEditable(false);
		letra->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		coluna->addWidget(letra);
		connect(letra, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) {
			if (!acertando) {
				estilo.letra = f.family();
				Avisar();
			}
		});
		negrito = new QPushButton(T("Negrito"), this);
		negrito->setCheckable(true);
		connect(negrito, &QPushButton::clicked, this, [this](bool sim) {
			estilo.negrito = sim;
			Avisar();
		});
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(4);
		l->addWidget(negrito);
		const char *const lados[3] = {"Esquerda", "Centro", "Direita"};
		for (int i = 0; i < 3; i++) {
			alinhar[i] = new QPushButton(T(lados[i]), this);
			alinhar[i]->setCheckable(true);
			alinhar[i]->setAccessibleName(T("Alinhar: %1").arg(T(lados[i])));
			connect(alinhar[i], &QPushButton::clicked, this, [this, i]() {
				estilo.alinhar = i;
				Por(BWEstilo(estilo));
				Avisar();
			});
			l->addWidget(alinhar[i]);
		}
		l->addStretch(1);
		coluna->addLayout(l);
		corTexto = cor(peca == BWEstilo::Nome ? "Cor do nome" : "Cor dos números", &BWEstilo::corTexto);
		if (peca == BWEstilo::Nome) {
			corTexto2 = cor("Cor do cargo", &BWEstilo::corTexto2);
			linhaDe({{"Nome", corTexto}, {"Cargo", corTexto2}});
		} else {
			corAlerta = cor("Cor no fim da contagem", &BWEstilo::corAlerta);
			linhaDe({{"Números", corTexto}, {"No fim", corAlerta}});
			alerta = regua("Muda no fim", 0, 300, 1, " s", [](BWEstilo &e, double v) { e.alerta = int(v); });
			alerta->setToolTip(T("Quantos segundos antes de zerar o número muda de cor. 0 = não muda."));
		}
	}

	parte("Fundo e borda");
	corFundo = cor("Cor do fundo", &BWEstilo::corFundo);
	corBorda = cor("Cor da borda", &BWEstilo::corBorda);
	if (peca == BWEstilo::Nome) {
		corFaixa = cor("Cor da faixa", &BWEstilo::corFaixa);
		linhaDe({{"Fundo", corFundo}, {"Faixa", corFaixa}, {"Borda", corBorda}});
	} else {
		linhaDe({{"Fundo", corFundo}, {"Borda", corBorda}});
	}
	fundo = regua("Fundo", 0, 100, 1, "%", [](BWEstilo &e, double v) { e.fundo = v; });
	fundo->setToolTip(T("0 = sem fundo; 100 = fundo cheio"));
	if (peca == BWEstilo::Nome) {
		faixa = regua("Faixa", 0, 5, 0.1, "%", [](BWEstilo &e, double v) { e.faixa = v; });
	}
	borda = regua("Borda", 0, 30, 1, "", [](BWEstilo &e, double v) { e.borda = v; });
	cantos = regua("Cantos", 0, 100, 1, "%", [](BWEstilo &e, double v) { e.cantos = v; });
	opacidade = regua("Opacidade", 5, 100, 1, "%", [](BWEstilo &e, double v) { e.opacidade = v; });
	sombra = new QPushButton(T("Sombra"), this);
	sombra->setCheckable(true);
	connect(sombra, &QPushButton::clicked, this, [this](bool sim) {
		estilo.sombra = sim;
		Avisar();
	});
	linhaDe({{"", sombra}});
	coluna->addStretch(1);
	RefazerModelos();
	Por(estilo);
}

void BWEstiloPainel::RefazerModelos()
{
	modelos->clear();
	modelos->addItem(T("Escolher um modelo"));
	for (const BWModeloDeEstilo &m : BWEstilos::Modelos(peca)) {
		modelos->addItem(m.nome);
	}
	apagar->setEnabled(false);
}

/* os cantos com a margem de sempre: 3% da largura da tela dos dois lados */
void BWEstiloPainel::PorNoLugar(int qual)
{
	struct obs_video_info ovi = {};
	const double razao = obs_get_video_info(&ovi) && ovi.base_height ? double(ovi.base_width) / ovi.base_height : 16.0 / 9.0;
	const double mx = 3, my = 3 * razao, l = estilo.caixa.width(), a = estilo.caixa.height();
	const double xs[5] = {mx, 100 - mx - l, 50 - l / 2, mx, 100 - mx - l}, ys[5] = {my, my, 50 - a / 2, 100 - my - a, 100 - my - a};
	estilo.caixa.moveTo(xs[qual], ys[qual]);
	Por(BWEstilo(estilo));
	Avisar();
}

void BWEstiloPainel::Avisar()
{
	if (!acertando) {
		emit Mudou(estilo);
	}
}

void BWEstiloPainel::Por(const BWEstilo &novo)
{
	estilo = novo;
	acertando = true;
	if (letra) {
		if (letra->currentFont().family() != estilo.letra) {
			letra->setCurrentFont(QFont(estilo.letra));
		}
		negrito->setChecked(estilo.negrito);
		for (int i = 0; i < 3; i++) {
			alinhar[i]->setChecked(estilo.alinhar == i);
		}
		BWEstilos::Colorir(corTexto, estilo.corTexto);
	}
	if (corTexto2) {
		BWEstilos::Colorir(corTexto2, estilo.corTexto2);
		BWEstilos::Colorir(corFaixa, estilo.corFaixa);
		faixa->Por(estilo.faixa);
	}
	if (corAlerta) {
		BWEstilos::Colorir(corAlerta, estilo.corAlerta);
		alerta->Por(estilo.alerta);
	}
	BWEstilos::Colorir(corFundo, estilo.corFundo);
	BWEstilos::Colorir(corBorda, estilo.corBorda);
	fundo->Por(estilo.fundo);
	borda->Por(estilo.borda);
	cantos->Por(estilo.cantos);
	opacidade->Por(estilo.opacidade);
	sombra->setChecked(estilo.sombra);
	medidas[0]->Por(estilo.caixa.x());
	medidas[1]->Por(estilo.caixa.y());
	medidas[2]->Por(estilo.caixa.width());
	medidas[3]->Por(estilo.caixa.height());
	acertando = false;
}
