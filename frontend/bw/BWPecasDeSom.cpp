/******************************************************************************
    BW Estúdio ao vivo: peças das janelas de som (ver BWPecasDeSom.hpp).
******************************************************************************/
#include "BWPecasDeSom.hpp"
#include "BWMesa.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"
#include "BWTocador.hpp"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}
QPushButton *Botao(const QString &texto, const char *nome, QWidget *pai)
{
	QPushButton *b = new QPushButton(texto, pai);
	b->setObjectName(nome);
	b->setCursor(Qt::PointingHandCursor);
	b->setFocusPolicy(Qt::TabFocus);
	return b;
}
QLabel *Rotulo(const QString &texto, const char *nome, QWidget *pai)
{
	QLabel *l = new QLabel(texto, pai);
	l->setObjectName(nome);
	return l;
}
} // namespace

BWConferir::BWConferir(bool comImagem, QWidget *pai) : QWidget(pai)
{
	setObjectName("vdCaixa");
	setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(14, 12, 14, 12);
	coluna->setSpacing(8);
	QHBoxLayout *cabeca = new QHBoxLayout();
	cabeca->addWidget(Rotulo(T("Conferir antes"), "vdSecao", this));
	cabeca->addWidget(Rotulo(comImagem ? T("Só você vê e ouve.") : T("Só você ouve."), "vdSoVoce", this));
	cabeca->addStretch(1);
	coluna->addLayout(cabeca);
	nome = Rotulo("", "vdNome", this);
	nome->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	coluna->addWidget(nome);
	if (comImagem) {
		quadro = new BWVideo(BWVideo::Tipo::Miniatura, this);
		quadro->setAccessibleName(T("Quadro da conferência"));
		quadro->setFixedHeight(150);
		coluna->addWidget(quadro);
	}
	QHBoxLayout *linha = new QHBoxLayout();
	linha->setSpacing(10);
	tocar = Botao(T("Tocar"), "vdTocar", this);
	tocar->setMinimumWidth(84);
	tocar->setAccessibleName(T("Tocar a conferência"));
	trilho = new QSlider(Qt::Horizontal, this);
	trilho->setRange(0, 1000);
	trilho->setAccessibleName(T("Ponto da conferência"));
	tempo = Rotulo("0:00 / 0:00", "vdRegra", this);
	linha->addWidget(tocar);
	linha->addWidget(trilho, 1);
	linha->addWidget(tempo);
	coluna->addLayout(linha);
	QHBoxLayout *ouvir = new QHBoxLayout();
	ouvir->setSpacing(6);
	for (int o : {-1, int(BWRotas::Fone), int(BWRotas::Telao), int(BWRotas::Sala)}) {
		QPushButton *b = Botao(o < 0 ? T("Mudo") : T(BWRotas::Nome(o)), "vdSaida", this);
		b->setCheckable(true);
		b->setProperty("onde", o);
		connect(b, &QPushButton::clicked, this, [this, o]() { Pedir(o); });
		ouvir->addWidget(b);
		saidas.push_back(b);
	}
	ouvir->addStretch(1);
	coluna->addLayout(ouvir);
	semAparelho = Rotulo(T("Escolha o aparelho de cada saída em Rotas de áudio."), "vdApoio", this);
	semAparelho->setWordWrap(true);
	coluna->addWidget(semAparelho);
	QHBoxLayout *linhaDoVolume = new QHBoxLayout();
	linhaDoVolume->addWidget(Rotulo(T("Volume da escuta"), "vdApoio", this));
	volume = new QSlider(Qt::Horizontal, this);
	volume->setRange(0, 100);
	volume->setValue(60);
	volume->setAccessibleName(T("Volume da escuta"));
	linhaDoVolume->addWidget(volume, 1);
	coluna->addLayout(linhaDoVolume);

	connect(tocar, &QPushButton::clicked, this, &BWConferir::Tocar);
	connect(volume, &QSlider::valueChanged, this, [this]() { MandarSom(); });
	connect(trilho, &QSlider::sliderPressed, this, [this]() { puxando = true; });
	connect(trilho, &QSlider::sliderReleased, this, [this]() { puxando = false; });
	connect(trilho, &QSlider::valueChanged, this, [this](int valor) {
		const int64_t total = midia ? obs_source_media_get_duration(midia) : 0;
		if (total > 0) {
			obs_source_media_set_time(midia, total * valor / 1000);
		}
	});
	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, &BWConferir::Volta);
	prazo = new QTimer(this);
	prazo->setSingleShot(true);
	prazo->setInterval(5000);
	connect(prazo, &QTimer::timeout, this, [this]() {
		pedindo = -1;
		AcertarSaidas();
	});
	tocar->setEnabled(false);
	trilho->setEnabled(false);
}

BWConferir::~BWConferir()
{
	Fechar();
}

void BWConferir::Por(const QString &texto, std::function<OBSSource()> abrir, bool temImagem)
{
	Fechar();
	if (quadro) {
		quadro->setVisible(temImagem);
	}
	comoAbrir = abrir;
	nome->setText(texto);
	tocar->setEnabled(bool(comoAbrir));
}

void BWConferir::Fechar()
{
	relogio->stop();
	if (midia) {
		BWSaidas::DefinirEscuta(nullptr, -1, 0.0f);
	}
	if (quadro) {
		quadro->DefinirFonteDona(nullptr);
	}
	midia = nullptr;
	tocando = false;
	tocar->setText(T("Tocar"));
	trilho->setEnabled(false);
	const QSignalBlocker quieto(trilho);
	trilho->setValue(0);
	tempo->setText("0:00 / 0:00");
}

void BWConferir::Tocar()
{
	if (tocando) {
		tocando = false;
		MandarSom();
		obs_source_media_play_pause(midia, true);
	} else if (midia && obs_source_media_get_state(midia) == OBS_MEDIA_STATE_PAUSED) {
		tocando = true;
		obs_source_media_play_pause(midia, false);
		MandarSom();
	} else if (comoAbrir) {
		Fechar();
		midia = comoAbrir();
		if (!midia) {
			emit Recado(T("O arquivo não está neste computador."));
			return;
		}
		tocando = true;
		if (quadro) {
			quadro->DefinirFonteDona(midia);
		}
		MandarSom();
		if (onde < 0) {
			emit Recado(T("Conferência muda: escolha onde ouvir."));
		}
		relogio->start();
	}
	tocar->setText(tocando ? T("Pausar") : T("Tocar"));
	tocar->setAccessibleName(tocando ? T("Pausar a conferência") : T("Tocar a conferência"));
}

void BWConferir::MandarSom()
{
	if (midia) {
		BWSaidas::DefinirEscuta(midia, tocando ? onde : -1, float(volume->value()) / 100.0f);
	}
}

void BWConferir::Volta()
{
	if (!midia) {
		return;
	}
	const int64_t total = std::max<int64_t>(0, obs_source_media_get_duration(midia));
	const int64_t vai = std::clamp<int64_t>(obs_source_media_get_time(midia), 0, total);
	tempo->setText(QString("%1 / %2").arg(BWTocador::Relogio(vai), BWTocador::Relogio(total)));
	trilho->setEnabled(total > 0);
	if (!puxando) {
		const QSignalBlocker quieto(trilho);
		trilho->setValue(total > 0 ? int(vai * 1000 / total) : 0);
	}
	if (tocando && obs_source_media_get_state(midia) == OBS_MEDIA_STATE_ENDED) {
		Fechar();
	}
}

void BWConferir::Pedir(int o)
{
	prazo->stop();
	if (o == BWRotas::Sala && onde != o && pedindo != o) {
		pedindo = o;
		prazo->start();
		AcertarSaidas();
		emit Recado(T("O OUT PA SOM é a caixa de som do público. Toque de novo em 5 segundos para ouvir lá."));
		return;
	}
	pedindo = -1;
	onde = o;
	MandarSom();
	AcertarSaidas();
}

void BWConferir::AcertarSaidas()
{
	BWSaidas *motor = BWSaidas::Motor();
	bool algum = false;
	for (QPushButton *b : saidas) {
		const int o = b->property("onde").toInt();
		if (o >= 0) {
			const bool tem = motor && !motor->AparelhoDa(o).empty();
			algum = algum || tem;
			b->setEnabled(tem);
			b->setToolTip(tem ? QString() : T("Sem aparelho escolhido em Rotas de áudio"));
			const bool pergunta = pedindo == o;
			b->setText(pergunta ? T("Tocar no PA?") : T(BWRotas::Nome(o)));
			b->setAccessibleName(pergunta ? T("Confirmar: ouvir no OUT PA SOM") : T("Ouvir em %1").arg(T(BWRotas::Nome(o))));
			b->setObjectName(pergunta ? "vdPergunta" : "vdSaida");
			b->style()->unpolish(b);
			b->style()->polish(b);
		}
		b->setChecked(o == onde && pedindo != o);
	}
	semAparelho->setVisible(!algum);
}

/* ------------------------------------------------------------------------- */

BWSaiEm::BWSaiEm(std::function<OBSSource()> fonte_, QWidget *pai) : QWidget(pai), fonte(fonte_)
{
	setObjectName("vdCaixa");
	setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(14, 12, 14, 12);
	coluna->setSpacing(8);
	coluna->addWidget(Rotulo(T("Sai em"), "vdSecao", this));
	QGridLayout *grade = new QGridLayout();
	grade->setSpacing(6);
	for (int m = 0; m < BWRotas::TotalDeMisturas; m++) {
		QPushButton *b = Botao(T(BWRotas::Nome(m)), "vdSaiEm", this);
		b->setCheckable(true);
		b->setAccessibleName(T("Sai em %1").arg(T(BWRotas::Nome(m))));
		connect(b, &QPushButton::clicked, this, [this, m](bool sim) {
			OBSSource f = fonte();
			if (f && BWRotas::Motor()) {
				BWRotas::Motor()->Ligar(f, m, sim);
			}
			Acertar();
		});
		grade->addWidget(b, m / 3, m % 3);
		chaves.push_back(b);
	}
	coluna->addLayout(grade);
	QHBoxLayout *linha = new QHBoxLayout();
	linha->addWidget(Rotulo(T("Volume"), "vdApoio", this));
	volume = new QSlider(Qt::Horizontal, this);
	volume->setRange(-80, 12); /* meios dB, a mesma régua do Som */
	volume->setAccessibleName(T("Volume de saída"));
	quanto = Rotulo("", "vdRegra", this);
	quanto->setFixedWidth(58);
	connect(volume, &QSlider::valueChanged, this, [this](int meios) {
		OBSSource f = fonte();
		if (f) {
			obs_source_set_volume(f, meios <= -80 ? 0.0f : obs_db_to_mul(float(meios) / 2.0f));
		}
		Acertar();
	});
	linha->addWidget(volume, 1);
	linha->addWidget(quanto);
	coluna->addLayout(linha);
	if (BWRotas::Motor()) {
		connect(BWRotas::Motor(), &BWRotas::Mudou, this, &BWSaiEm::Acertar);
	}
}

bool BWSaiEm::SoGravaETransmite() const
{
	OBSSource f = fonte();
	BWRotas *r = BWRotas::Motor();
	return f && r && !r->Ligada(f, BWRotas::Sala) && !r->Ligada(f, BWRotas::Fone) && !r->Ligada(f, BWRotas::Telao);
}

void BWSaiEm::Acertar()
{
	OBSSource f = fonte();
	setEnabled(f != nullptr);
	for (int m = 0; m < int(chaves.size()); m++) {
		const char *trava = f ? BWRotas::Trava(f, m) : nullptr;
		chaves[size_t(m)]->setChecked(f && BWRotas::Motor() && BWRotas::Motor()->Ligada(f, m));
		chaves[size_t(m)]->setEnabled(f && !trava);
		chaves[size_t(m)]->setToolTip(trava ? T(trava) : QString());
	}
	if (f && !volume->isSliderDown()) {
		const float v = obs_source_get_volume(f);
		const int meios = v <= 0.0f ? -80 : std::clamp(int(std::lround(obs_mul_to_db(v) * 2.0f)), -80, 12);
		const QSignalBlocker quieto(volume);
		volume->setValue(meios);
	}
	const int meios = volume->value();
	quanto->setText(meios <= -80 ? T("mudo") : QString::number(meios / 2.0, 'f', meios % 2 ? 1 : 0).replace('.', ',') + " dB");
}
