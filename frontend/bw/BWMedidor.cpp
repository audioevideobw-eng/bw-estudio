#include "BWMedidor.hpp"
#include "BWMistura.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"
#include "BWRecSom.hpp"

#include <obs-frontend-api.h>
#include <media-io/audio-io.h>

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

/* ------------------------------------------------------------------------- */
/* o motor do MASTER                                                         */

namespace {
float gVolumeDb = 0.0f;
bool gMudo = false;
/* quem segue o Master, por mistura (ordem do BWRotas): Gravação, Transmissão, Reunião, Sala, Fone, Telão */
bool gSegue[6] = {false, true, false, true, false, true};
bool gInstalado = false;
/* 3.14: volume de cada saída (1 = 100%, não mexe), por cima do Master. Na ordem do BWRotas. */
float gVolumeDaSaida[6] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

void AplicarMaster()
{
	const float ganho = gMudo ? 0.0f : std::pow(10.0f, std::clamp(gVolumeDb, -60.0f, 6.0f) / 20.0f);
	/* Gravação, Transmissão e Reunião saem pela mistura do programa: o ganho é o da mistura, no núcleo.
	 * Sala, Telão e Fone saem por aparelho: o ganho é o da soma daquela saída. Tudo em 1 = nada é tocado.
	 * A Gravação só segue o Master quando o REC grava "Master". O volume da saída (3.14) multiplica por cima. */
	obs_bw_set_mix_gain(size_t(BWRotas::Transmissao),
			    gVolumeDaSaida[BWRotas::Transmissao] * (gSegue[BWRotas::Transmissao] ? ganho : 1.0f));
	obs_bw_set_mix_gain(size_t(BWRotas::Gravacao), gVolumeDaSaida[BWRotas::Gravacao] * (BWRecSom::SegueOMaster() ? ganho : 1.0f));
	obs_bw_set_mix_gain(size_t(BWRotas::Reuniao), gVolumeDaSaida[BWRotas::Reuniao]);
	BWSaidas::GanhoDaSaida(BWRotas::Sala, gVolumeDaSaida[BWRotas::Sala] * (gSegue[BWRotas::Sala] ? ganho : 1.0f));
	BWSaidas::GanhoDaSaida(BWRotas::Telao, gVolumeDaSaida[BWRotas::Telao] * (gSegue[BWRotas::Telao] ? ganho : 1.0f));
	BWSaidas::GanhoDaSaida(BWRotas::Fone, gVolumeDaSaida[BWRotas::Fone] * (gSegue[BWRotas::Fone] ? ganho : 1.0f));
}

void GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *)
{
	if (guardando) {
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_double(dados, "volume_db", gVolumeDb);
		obs_data_set_bool(dados, "mudo", gMudo);
		obs_data_set_bool(dados, "segue_transmissao", gSegue[BWRotas::Transmissao]);
		obs_data_set_bool(dados, "segue_sala", gSegue[BWRotas::Sala]);
		obs_data_set_bool(dados, "segue_telao", gSegue[BWRotas::Telao]);
		obs_data_set_bool(dados, "segue_fone", gSegue[BWRotas::Fone]);
		for (int m = 0; m < 6; m++) {
			obs_data_set_double(dados, QString("volume_saida_%1").arg(m).toUtf8().constData(), gVolumeDaSaida[m]);
		}
		obs_data_set_obj(modulos, "bw_master", dados);
		return;
	}
	/* evento aberto: o que estava guardado; evento sem nada guardado abre em 0 dB, sem Mudo, com os de fábrica */
	gVolumeDb = 0.0f;
	gMudo = false;
	gSegue[BWRotas::Transmissao] = true;
	gSegue[BWRotas::Sala] = true;
	gSegue[BWRotas::Telao] = true;
	gSegue[BWRotas::Fone] = false;
	for (float &volume : gVolumeDaSaida) {
		volume = 1.0f;
	}
	OBSDataAutoRelease dados = obs_data_get_obj(modulos, "bw_master");
	if (dados) {
		for (int m = 0; m < 6; m++) {
			const QByteArray chave = QString("volume_saida_%1").arg(m).toUtf8();
			if (obs_data_has_user_value(dados, chave.constData())) {
				gVolumeDaSaida[m] = std::clamp(float(obs_data_get_double(dados, chave.constData())), 0.0f, 1.0f);
			}
		}
		gVolumeDb = std::clamp(float(obs_data_get_double(dados, "volume_db")), -60.0f, 6.0f);
		gMudo = obs_data_get_bool(dados, "mudo");
		if (obs_data_has_user_value(dados, "segue_transmissao")) {
			gSegue[BWRotas::Transmissao] = obs_data_get_bool(dados, "segue_transmissao");
			gSegue[BWRotas::Sala] = obs_data_get_bool(dados, "segue_sala");
			gSegue[BWRotas::Telao] = obs_data_get_bool(dados, "segue_telao");
			gSegue[BWRotas::Fone] = obs_data_get_bool(dados, "segue_fone");
		}
	}
	AplicarMaster();
	blog(LOG_INFO, "[BW master] evento aberto: volume %.1f dB, %s", gVolumeDb, gMudo ? "MUDO" : "sem mudo");
}
} // namespace

namespace BWMaster {
void Instalar()
{
	if (gInstalado) {
		return;
	}
	gInstalado = true;
	obs_frontend_add_save_callback(GuardarOuCarregar, nullptr);
	AplicarMaster();
}
float VolumeDb()
{
	return gVolumeDb;
}
bool Mudo()
{
	return gMudo;
}
void DefinirVolumeDb(float db)
{
	db = std::clamp(db, -60.0f, 6.0f);
	if (db == gVolumeDb) {
		return;
	}
	gVolumeDb = db;
	AplicarMaster();
	blog(LOG_INFO, "[BW master] volume %.1f dB", gVolumeDb);
}
void DefinirMudo(bool mudo)
{
	if (mudo == gMudo) {
		return;
	}
	gMudo = mudo;
	AplicarMaster();
	blog(LOG_INFO, "[BW master] %s", gMudo ? "MUDO ligado" : "mudo desligado");
}
bool Segue(int mistura)
{
	return mistura >= 0 && mistura < 6 && gSegue[mistura];
}
void DefinirSegue(int mistura, bool segue)
{
	if (mistura < 0) {
		AplicarMaster(); /* pedido de "refaça a conta" (a escolha do REC mudou) */
		return;
	}
	if (mistura >= 6 || mistura == BWRotas::Gravacao || mistura == BWRotas::Reuniao) {
		return;
	}
	gSegue[mistura] = segue;
	AplicarMaster();
	blog(LOG_INFO, "[BW master] %s %s o Master", BWRotas::Nome(mistura), segue ? "segue" : "nao segue");
}
float VolumeDaSaida(int mistura)
{
	return mistura >= 0 && mistura < 6 ? gVolumeDaSaida[mistura] : 1.0f;
}
void DefinirVolumeDaSaida(int mistura, float volume)
{
	if (mistura < 0 || mistura >= 6) {
		return;
	}
	volume = std::clamp(volume, 0.0f, 1.0f);
	if (volume == gVolumeDaSaida[mistura]) {
		return;
	}
	gVolumeDaSaida[mistura] = volume;
	AplicarMaster();
}
} // namespace BWMaster

/* o botão da tira e o da coluna Gravação são estreitos: "Som da gravação" saía cortado */
static QString NomeCurto()
{
	return BWRecSom::Atual().tipo == BWRecSom::Propria ? QString::fromUtf8("Marcados") : BWRecSom::Titulo(BWRecSom::Atual());
}

std::function<void(int, const QString &)> BWMedidorDeMistura::aoAlarmeDoRec;
BWMedidorDeMistura *BWMedidorDeMistura::doRec = nullptr;

void BWMedidorDeMistura::EscolherSomDoRec(QWidget *perto)
{
	if (doRec) {
		doRec->AbrirEscolha(perto);
	}
}

QString BWMedidorDeMistura::TextoDoSomDoRec()
{
	/* curto: a coluna da Gravação é estreita */
	return doRec && doRec->pedidoPendente ? QString::fromUtf8("Tocar de novo") : NomeCurto() + QString::fromUtf8("  \xE2\x96\xBE");
}

/* as duas barras em pé (esquerda e direita), o risco do pico que segura e a régua de -60 a 0 */
class BWBarrasDoMedidor : public QWidget {
public:
	explicit BWBarrasDoMedidor(QWidget *parent = nullptr) : QWidget(parent)
	{
		setMinimumSize(40, 24);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	}
	void Definir(const float nivelNovo[2], const float seguroNovo[2])
	{
		bool mudou = false;
		for (int i = 0; i < 2; i++) {
			if (std::fabs(nivelNovo[i] - nivel[i]) > 0.1f || std::fabs(seguroNovo[i] - seguro[i]) > 0.1f) {
				mudou = true;
			}
			nivel[i] = nivelNovo[i];
			seguro[i] = seguroNovo[i];
		}
		if (mudou) {
			update();
		}
	}

protected:
	static double Parte(float db) { return std::clamp((double(db) + 60.0) / 60.0, 0.0, 1.0); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const double A = height(), l = 9.0;
		/* verde até -9, laranja até -1, vermelho acima: a cor é do trecho, não da barra inteira */
		const double laranja = Parte(-9.0f) * A, vermelho = Parte(-1.0f) * A;
		for (int i = 0; i < 2; i++) {
			const double x = i * (l + 3.0);
			p.fillRect(QRectF(x, 0, l, A), QColor(0x26, 0x2B, 0x36));
			const double fim = Parte(nivel[i]) * A;
			const auto trecho = [&](double de, double ate, const QColor &cor) {
				if (ate > de) {
					p.fillRect(QRectF(x, A - ate, l, ate - de), cor);
				}
			};
			trecho(0, std::min(fim, laranja), QColor(0x7F, 0xE0, 0xB0));
			trecho(laranja, std::min(fim, vermelho), QColor(0xFF, 0xB5, 0x47));
			trecho(vermelho, fim, QColor(0xE0, 0x3A, 0x3A));
			if (seguro[i] > -59.5f) {
				p.fillRect(QRectF(x, std::clamp(A - Parte(seguro[i]) * A, 0.0, A - 2.0), l, 2), QColor(0xF5, 0xF1, 0xEA));
			}
		}
		QFont letra = font();
		letra.setPixelSize(10);
		p.setFont(letra);
		p.setPen(QColor(0x8A, 0x90, 0x9C));
		/* baixinho, a régua mostra só as marcas que não encostam umas nas outras */
		double ultimo = -100.0;
		for (int marca : {0, -9, -20, -40, -60}) {
			const double y = std::clamp(A - Parte(float(marca)) * A + 4.0, 8.0, A - 1.0);
			if (y - ultimo < 11.0) {
				continue;
			}
			ultimo = y;
			p.drawText(QPointF(2 * l + 7.0, y), QString::number(marca));
		}
	}

private:
	float nivel[2] = {-96.0f, -96.0f};
	float seguro[2] = {-96.0f, -96.0f};
};

namespace {
/* todo botão das tiras tem a mesma altura */
QString EstiloDoBotao(const char *borda)
{
	return QString("QPushButton { margin: 0; height: 20px; min-height: 20px; max-height: 20px; padding: 0 4px; border: 1px solid %1; border-radius: 5px;"
		       " background: #12151D; color: #F5F1EA; font-size: 11px; font-weight: 600; }"
		       "QPushButton:disabled { color: #6A7080; border-color: #2A2F3A; }")
		.arg(borda);
}
} // namespace

/* 28/12 (dono: "fica exposto o rec e master no canto direito no plano dos inputs, fixos", "coloque eles na vertical"):
 * uma tira em pé: nome, nível, barras ao lado do volume, e os botões embaixo. */
BWMedidorDeMistura::BWMedidorDeMistura(const QString &titulo_, int mistura_, bool eRec_, QWidget *parent)
	: QFrame(parent), titulo(titulo_), mistura(mistura_), eRec(eRec_)
{
	pico[0].store(0.0f);
	pico[1].store(0.0f);
	setObjectName("bwMedidorDeMistura");
	setAccessibleName(titulo);
	setFixedWidth(kLargura);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
	Moldura(0);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(7, 5, 7, 6);
	coluna->setSpacing(4);
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(4);
	topo->addStretch(1);
	if (eRec) {
		/* o ponto vermelho só aparece gravando */
		ponto = new QLabel(QString::fromUtf8("\xE2\x97\x8F"), this);
		ponto->setStyleSheet("color: #E03A3A; font-size: 11px;");
		ponto->setAccessibleName(QString::fromUtf8("Gravando"));
		ponto->hide();
		topo->addWidget(ponto);
	}
	nome = new QLabel(titulo, this);
	topo->addWidget(nome);
	topo->addStretch(1);
	coluna->addLayout(topo);
	valor = new QLabel(QString::fromUtf8("-\xE2\x88\x9E dB"), this);
	valor->setAlignment(Qt::AlignCenter);
	valor->setStyleSheet("font-size: 11px; font-weight: 600; color: #B4B8C2;");
	valor->setAccessibleName(titulo + QString::fromUtf8(": sem som"));
	coluna->addWidget(valor);

	QHBoxLayout *meio = new QHBoxLayout();
	meio->setSpacing(4);
	barras = new BWBarrasDoMedidor(this);
	meio->addWidget(barras, 1);
	QSlider *corredor = new QSlider(Qt::Vertical, this);
	corredor->setFocusPolicy(Qt::NoFocus);
	corredor->setMinimumHeight(24);
	corredor->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
	corredor->setStyleSheet("QSlider { background: transparent; min-width: 22px; }"
				"QSlider::groove:vertical { width: 4px; background: #2A2F3A; border-radius: 2px; }"
				"QSlider::sub-page:vertical { background: #2A2F3A; border-radius: 2px; }"
				"QSlider::add-page:vertical { background: #8A90A0; border-radius: 2px; }"
				"QSlider::handle:vertical { height: 12px; margin: 0 -8px; border-radius: 3px; background: #F5F1EA; border: 1px solid #06080D; }");
	meio->addWidget(corredor);
	coluna->addLayout(meio, 1);
	porCento = new QLabel(this);
	porCento->setAlignment(Qt::AlignCenter);
	porCento->setStyleSheet("font-size: 11px; font-weight: 600; color: #F5F1EA;");

	if (!eRec) {
		BWMaster::Instalar();
		mudo = new QPushButton(QString::fromUtf8("Mudo"), this);
		mudo->setCheckable(true);
		mudo->setFocusPolicy(Qt::NoFocus);
		mudo->setCursor(Qt::PointingHandCursor);
		mudo->setStyleSheet(EstiloDoBotao("#4A5060") + "QPushButton:checked { background: #E03A3A; border-color: #E03A3A; color: #FFFFFF; }");
		mudo->setAccessibleName(QString::fromUtf8("Mudo do MASTER: desligado"));
		QObject::connect(mudo, &QPushButton::clicked, this, [this](bool marcado) {
			BWMaster::DefinirMudo(marcado);
			AcertarControles();
		});
		coluna->addWidget(porCento);
		coluna->addWidget(mudo);
		/* volume geral: -60 a +6 dB, de meio em meio dB */
		volume = corredor;
		volume->setRange(-120, 12);
		volume->setPageStep(6);
		volume->setAccessibleName(QString::fromUtf8("Volume do MASTER"));
		volume->setToolTip(QString::fromUtf8("Volume geral: mexe na Transmissão, no OUT PA SOM e no OUT HDMI."));
		QObject::connect(volume, &QSlider::valueChanged, this, [this](int meios) {
			BWMaster::DefinirVolumeDb(float(meios) / 2.0f);
			AcertarControles();
		});
		AcertarControles();
	} else {
		ouvir = new QPushButton(QString::fromUtf8("Ouvir"), this);
		ouvir->setCheckable(true);
		ouvir->setFocusPolicy(Qt::NoFocus);
		ouvir->setCursor(Qt::PointingHandCursor);
		ouvir->setStyleSheet(EstiloDoBotao("#4A5060") + "QPushButton:checked { background: #F5F1EA; border-color: #F5F1EA; color: #06080D; }");
		QObject::connect(ouvir, &QPushButton::clicked, this, [this](bool marcado) {
			BWSaidas::Ouvir(marcado ? mistura : -1);
			AcertarOuvir();
		});
		volumeDoRec = corredor;
		volumeDoRec->setRange(0, 100);
		volumeDoRec->setPageStep(5);
		volumeDoRec->setAccessibleName(QString::fromUtf8("Volume da gravação"));
		volumeDoRec->setToolTip(QString::fromUtf8("Volume do que vai para o arquivo. É o mesmo da coluna Gravação, em Rotas de áudio."));
		volumeDoRec->setValue(int(std::lround(BWMaster::VolumeDaSaida(mistura) * 100.0f)));
		QObject::connect(volumeDoRec, &QSlider::valueChanged, this, [this](int valor) {
			BWMaster::DefinirVolumeDaSaida(mistura, float(valor) / 100.0f);
			AcertarVolumeDoRec();
		});
		AcertarVolumeDoRec();
		/* o que o REC grava: a escolha vale para o evento. Gravando, trocar pede um segundo toque. */
		BWRecSom::Instalar();
		doRec = this;
		grava = new QPushButton(this);
		grava->setFocusPolicy(Qt::NoFocus);
		grava->setCursor(Qt::PointingHandCursor);
		grava->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		grava->setStyleSheet(EstiloDoBotao("#FFB547"));
		QObject::connect(grava, &QPushButton::clicked, this, [this]() { AbrirEscolha(); });
		QHBoxLayout *baixo = new QHBoxLayout();
		baixo->setSpacing(4);
		baixo->addWidget(porCento);
		baixo->addWidget(ouvir, 1);
		coluna->addLayout(baixo);
		coluna->addWidget(grava);
		AcertarOuvir();
		AcertarEscolha();
	}

	relogio = new QTimer(this);
	relogio->setInterval(50);
	QObject::connect(relogio, &QTimer::timeout, this, [this]() { Volta(); });
	obs_frontend_add_event_callback(Evento, this);
}

/* o alarme aparece na própria tira (a frase inteira fica no aviso da mesa): âmbar = sem som, vermelho = estourando */
void BWMedidorDeMistura::Moldura(int alarme)
{
	const char *cor = alarme == 2 ? "#E03A3A" : (alarme == 1 ? "#FFB547" : "#2A2F3A");
	setStyleSheet(QString("#bwMedidorDeMistura { border: %1px solid %2; border-radius: 8px; background: #0E1118; }"
			      "#bwMedidorDeMistura QLabel { color: #F5F1EA; font-size: 12px; font-weight: 700; border: 0; background: transparent; }")
			      .arg(alarme ? 2 : 1)
			      .arg(cor));
}

/* Ouvir só existe com aparelho no Fone; desligar o Fone desliga também */
void BWMedidorDeMistura::AcertarOuvir()
{
	const bool temFone = BWSaidas::Motor() && !BWSaidas::Motor()->AparelhoDa(BWRotas::Fone).empty();
	const bool sim = temFone && BWSaidas::Ouvindo() == mistura;
	if (ouvir->isEnabled() != temFone || ouvir->isChecked() != sim || ouvir->accessibleName().startsWith(QString::fromUtf8("Ouvindo")) != sim || ouvir->accessibleName().isEmpty()) {
		ouvir->setEnabled(temFone);
		ouvir->setChecked(sim);
		ouvir->setAccessibleName(sim ? QString::fromUtf8("Ouvindo no OUT P2 FONE o que o REC grava")
					     : QString::fromUtf8("Ouvir no OUT P2 FONE o que o REC grava"));
		ouvir->setToolTip(temFone ? QString::fromUtf8("O OUT P2 FONE toca só o que vai para o arquivo, até você tocar de novo")
					  : QString::fromUtf8("Escolha o aparelho do OUT P2 FONE em Rotas de áudio"));
	}
}

BWMedidorDeMistura::~BWMedidorDeMistura()
{
	obs_frontend_remove_event_callback(Evento, this);
	Ligar(false);
	if (doRec == this) {
		doRec = nullptr;
	}
}

void BWMedidorDeMistura::Evento(enum obs_frontend_event evento, void *dados)
{
	/* o programa está fechando: solta a mistura antes de o som do programa acabar */
	if (evento == OBS_FRONTEND_EVENT_EXIT || evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		static_cast<BWMedidorDeMistura *>(dados)->Ligar(false);
	}
}

void BWMedidorDeMistura::Ligar(bool ligar)
{
	if (ligar == ligado) {
		return;
	}
	audio_t *som = obs_get_audio();
	if (!som) {
		ligado = false;
		if (ligar) {
			/* o som do programa ainda não subiu: tenta de novo daqui a pouco */
			QTimer::singleShot(2000, this, [this]() { Ligar(true); });
		}
		return;
	}
	if (ligar) {
		/* sem conversão: recebe a mistura como o programa a entrega (decimais, um plano por lado) */
		if (!audio_output_connect(som, size_t(mistura), nullptr, Som, this)) {
			blog(LOG_WARNING, "[BW medidor] nao consegui ler a mistura %d (%s)", mistura + 1, titulo.toUtf8().constData());
			return;
		}
		relogio->start();
		blog(LOG_INFO, "[BW medidor] %s ligado na mistura %d", titulo.toUtf8().constData(), mistura + 1);
	} else {
		audio_output_disconnect(som, size_t(mistura), Som, this);
		relogio->stop();
	}
	ligado = ligar;
}

/* linha do som: só guarda o maior pico de cada lado */
void BWMedidorDeMistura::Som(void *param, size_t, struct audio_data *dados)
{
	BWMedidorDeMistura *eu = static_cast<BWMedidorDeMistura *>(param);
	if (!dados || !dados->frames) {
		return;
	}
	for (int lado = 0; lado < 2; lado++) {
		const float *amostras = reinterpret_cast<const float *>(dados->data[lado] ? dados->data[lado] : dados->data[0]);
		if (!amostras) {
			continue;
		}
		float maior = 0.0f;
		for (uint32_t i = 0; i < dados->frames; i++) {
			const float v = std::fabs(amostras[i]);
			if (v > maior) {
				maior = v;
			}
		}
		float antes = eu->pico[lado].load();
		while (maior > antes && !eu->pico[lado].compare_exchange_weak(antes, maior)) {
		}
	}
}

void BWMedidorDeMistura::AcertarEscolha()
{
	if (!grava) {
		return;
	}
	const qint64 agora = QDateTime::currentMSecsSinceEpoch();
	if (pedidoPendente && agora > pedidoAte) {
		pedidoPendente = false; /* sem o segundo toque em 5 s, nada muda */
	}
	QString texto, dito;
	if (pedidoPendente) {
		BWRecSom::Escolha pedida;
		pedida.tipo = BWRecSom::Tipo(tipoPendente);
		pedida.uuid = fontePendente.toStdString();
		texto = QString::fromUtf8("Tocar de novo");
		dito = QString::fromUtf8("Confirmar: gravar %1").arg(BWRecSom::Titulo(pedida));
	} else {
		const QString titulo = BWRecSom::Titulo(BWRecSom::Atual());
		texto = NomeCurto() + QString::fromUtf8("  \xE2\x96\xBE");
		dito = QString::fromUtf8("Grava: %1").arg(titulo);
	}
	const QString curto = grava->fontMetrics().elidedText(texto, Qt::ElideRight, kLargura - 14 - 12);
	if (grava->text() != curto || grava->accessibleName() != dito) {
		grava->setText(curto);
		grava->setAccessibleName(dito);
		grava->setToolTip(dito);
	}
}

void BWMedidorDeMistura::AbrirEscolha(QWidget *perto)
{
	if (!grava) {
		return;
	}
	if (pedidoPendente) {
		/* segundo toque: confirma a troca com a gravação rodando */
		pedidoPendente = false;
		BWRecSom::Escolha pedida;
		pedida.tipo = BWRecSom::Tipo(tipoPendente);
		pedida.uuid = fontePendente.toStdString();
		BWRecSom::Escolher(pedida);
		AcertarEscolha();
		return;
	}
	if (!perto) {
		perto = grava;
	}
	QMenu *menu = new QMenu(perto);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setToolTipsVisible(true);
	menu->setAccessibleName(QString::fromUtf8("O que o REC grava"));
	const BWRecSom::Escolha atual = BWRecSom::Atual();
	for (const BWRecSom::Opcao &opcao : BWRecSom::Opcoes()) {
		QAction *acao = menu->addAction(opcao.titulo + QString::fromUtf8("  \xC2\xB7  ") + opcao.explicacao);
		acao->setCheckable(true);
		acao->setChecked(opcao.escolha == atual);
		const int tipo = int(opcao.escolha.tipo);
		const QString fonte = QString::fromStdString(opcao.escolha.uuid);
		QObject::connect(acao, &QAction::triggered, this, [this, tipo, fonte]() {
			BWRecSom::Escolha pedida;
			pedida.tipo = BWRecSom::Tipo(tipo);
			pedida.uuid = fonte.toStdString();
			if (pedida.tipo == BWRecSom::Propria) {
				/* B: "Mistura própria" abre a janela onde se marca fonte por fonte */
				BWMistura::Abrir(grava);
			}
			if (pedida == BWRecSom::Atual()) {
				return;
			}
			if (obs_frontend_recording_active()) {
				/* gravando: não troca com um toque só */
				pedidoPendente = true;
				pedidoAte = QDateTime::currentMSecsSinceEpoch() + 5000;
				tipoPendente = tipo;
				fontePendente = fonte;
				blog(LOG_INFO, "[BW rec] troca do som do REC pedida com a gravacao rodando: espera o segundo toque");
			} else {
				BWRecSom::Escolher(pedida);
			}
			AcertarEscolha();
		});
	}
	menu->popup(perto->mapToGlobal(QPoint(0, perto->height())));
}

/* D7: gravando com o REC abaixo de -50 dB por 10 s, "A gravação está sem som"; acima de -1 dB por 1 s, estourando */
void BWMedidorDeMistura::ConferirAlarme(float dbAgora, qint64 agora)
{
	int novo = 0;
	if (obs_frontend_recording_active()) {
		if (dbAgora < -50.0f) {
			if (!semSomDesde) {
				semSomDesde = agora;
			}
		} else {
			semSomDesde = 0;
		}
		if (dbAgora > -1.0f) {
			if (!estourandoDesde) {
				estourandoDesde = agora;
			}
			if (agora - estourandoDesde >= 1000) {
				ultimoEstouro = agora;
			}
		} else {
			estourandoDesde = 0;
		}
		if (ultimoEstouro && agora - ultimoEstouro < 5000) {
			novo = 2; /* o aviso de estouro fica 5 s depois de o som baixar, para dar tempo de ver */
		} else if (semSomDesde && agora - semSomDesde >= 10000) {
			novo = 1;
		}
	} else {
		semSomDesde = estourandoDesde = ultimoEstouro = 0;
	}
	if (novo == estadoDoAlarme) {
		return;
	}
	estadoDoAlarme = novo;
	const QString texto = novo == 1 ? QString::fromUtf8("A gravação está sem som.")
					: (novo == 2 ? QString::fromUtf8("A gravação está estourando: abaixe o som.") : QString());
	Moldura(novo);
	setToolTip(texto);
	setAccessibleDescription(texto);
	blog(novo ? LOG_WARNING : LOG_INFO, "[BW rec] alarme: %s", novo == 1 ? "a gravacao esta sem som (abaixo de -50 dB por 10 s)"
								   : (novo == 2 ? "a gravacao esta estourando (acima de -1 dB por 1 s)" : "nenhum"));
	if (aoAlarmeDoRec) {
		aoAlarmeDoRec(novo, texto);
	}
}

/* o volume também se muda em Rotas e ao abrir um evento: a barra acompanha */
void BWMedidorDeMistura::AcertarVolumeDoRec()
{
	if (!volumeDoRec) {
		return;
	}
	const int valor = int(std::lround(BWMaster::VolumeDaSaida(mistura) * 100.0f));
	if (volumeDoRec->value() != valor && !volumeDoRec->isSliderDown()) {
		QSignalBlocker quieto(volumeDoRec);
		volumeDoRec->setValue(valor);
	}
	const QString texto = QString::number(valor) + "%";
	if (porCento->text() != texto) {
		porCento->setText(texto);
	}
}

void BWMedidorDeMistura::AcertarControles()
{
	if (!mudo || !volume) {
		return;
	}
	const bool eMudo = BWMaster::Mudo();
	const int meios = int(std::lround(BWMaster::VolumeDb() * 2.0f));
	{
		QSignalBlocker quieto(volume);
		if (volume->value() != meios) {
			volume->setValue(meios);
		}
	}
	if (mudo->isChecked() != eMudo) {
		mudo->setChecked(eMudo);
	}
	const QString numero = QLocale(QLocale::Portuguese, QLocale::Brazil).toString(double(meios) / 2.0, 'f', 1);
	const QString dito = QString::fromUtf8("Volume do MASTER: %1 dB").arg(numero);
	if (volume->accessibleDescription() != dito) {
		volume->setAccessibleDescription(dito);
	}
	const QString curto = (meios > 0 ? "+" : "") + numero + " dB";
	if (porCento && porCento->text() != curto) {
		porCento->setText(curto);
	}
	const QString doMudo = QString::fromUtf8(eMudo ? "Mudo do MASTER: LIGADO" : "Mudo do MASTER: desligado");
	if (mudo->accessibleName() != doMudo) {
		mudo->setAccessibleName(doMudo);
	}
}

void BWMedidorDeMistura::Volta()
{
	if (ouvir && voltas % 10 == 0) {
		AcertarOuvir();
	}
	const qint64 agora = QDateTime::currentMSecsSinceEpoch();
	for (int lado = 0; lado < 2; lado++) {
		const float linear = pico[lado].exchange(0.0f);
		const float db = linear > 0.000016f ? 20.0f * std::log10(linear) : -96.0f;
		ultimoDb[lado] = db;
		/* sobe na hora, desce devagar: dá para ler */
		mostrado[lado] = std::max(db, mostrado[lado] - 1.5f);
		/* o pico segura 1,5 s */
		if (db >= seguro[lado] || agora - seguroDesde[lado] > 1500) {
			seguro[lado] = db;
			seguroDesde[lado] = agora;
		}
	}
	barras->Definir(mostrado, seguro);
	if (eRec) {
		/* o alarme olha o nível deste instante (o maior dos dois lados), não o pico que segura */
		float deAgora = -96.0f;
		for (int lado = 0; lado < 2; lado++) {
			deAgora = std::max(deAgora, ultimoDb[lado]);
		}
		ConferirAlarme(deAgora, agora);
	}

	if (++voltas % 5 == 0) { /* o número muda 4 vezes por segundo: mais que isso não dá para ler */
		const float maior = std::max(seguro[0], seguro[1]);
		QString texto, dito;
		if (maior <= -90.0f) {
			texto = QString::fromUtf8("-\xE2\x88\x9E dB");
			dito = titulo + QString::fromUtf8(": sem som");
		} else {
			const QString numero = QLocale(QLocale::Portuguese, QLocale::Brazil).toString(double(maior), 'f', 1);
			texto = numero + " dB";
			dito = titulo + ": " + numero + " dB";
		}
		if (valor->text() != texto) {
			valor->setText(texto);
			valor->setAccessibleName(dito);
		}
		AcertarControles(); /* evento aberto por baixo: a tela acompanha */
		AcertarVolumeDoRec();
		AcertarEscolha();
		if (ponto) {
			const bool gravando = obs_frontend_recording_active();
			if (ponto->isVisible() != gravando) {
				ponto->setVisible(gravando);
			}
		}
	}
}
