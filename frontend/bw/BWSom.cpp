/******************************************************************************
    BW Estúdio ao vivo: painel Som da mesa. Veja BWSom.hpp.
******************************************************************************/
#include "BWSom.hpp"
#include "BWMesa.hpp"

#include <obs-audio-controls.h>
#include <qt-wrappers.hpp>

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const size_t kMaximoDeLinhas = 8;

bool JuntarComSom(void *dados, obs_source_t *fonte)
{
	std::vector<OBSSource> *lista = static_cast<std::vector<OBSSource> *>(dados);

	if (lista->size() < kMaximoDeLinhas && (obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) != 0 &&
	    obs_source_audio_active(fonte)) {
		lista->push_back(fonte);
	}

	return true;
}
} // namespace

/* ------------------------------------------------------------------------- */

BWNivel::BWNivel(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(8);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BWNivel::Definir(float db)
{
	if (db != nivel) {
		nivel = db;
		update();
	}
}

void BWNivel::paintEvent(QPaintEvent *)
{
	QPainter pintor(this);
	pintor.fillRect(rect(), QColor(0x26, 0x2B, 0x36));

	const float parte = std::clamp((nivel + 60.0f) / 60.0f, 0.0f, 1.0f);
	if (parte <= 0.0f) {
		return;
	}

	/* verde no normal, âmbar perto do limite, vermelho estourando */
	QColor cor(0x7F, 0xE0, 0xB0);
	if (nivel >= -1.0f) {
		cor = QColor(0xC4, 0x26, 0x2E);
	} else if (nivel >= -9.0f) {
		cor = QColor(0xFF, 0xB5, 0x47);
	}

	pintor.fillRect(QRect(0, 0, int(float(width()) * parte), height()), cor);
}

/* ------------------------------------------------------------------------- */

BWSom::BWSom(QWidget *parent) : QFrame(parent)
{
	setObjectName("bwPainel");

	coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(14, 12, 14, 12);
	coluna->setSpacing(8);

	QLabel *titulo = new QLabel(T("Som"), this);
	titulo->setObjectName("bwPainelTitulo");
	coluna->addWidget(titulo);

	vazio = new QLabel(T("Nenhuma fonte com som."), this);
	vazio->setObjectName("bwPainelVazio");
	vazio->setWordWrap(true);
	coluna->addWidget(vazio);

	relogio = new QTimer(this);
	relogio->setInterval(50);
	connect(relogio, &QTimer::timeout, this, &BWSom::Niveis);
}

BWSom::~BWSom()
{
	Limpar();
}

void BWSom::Ligar(bool ligar)
{
	ligado = ligar;

	if (ligar) {
		Atualizar();
		relogio->start();
	} else {
		relogio->stop();
		Limpar();
	}
}

/* Roda na thread de som: só guarda o maior pico desde a última leitura da tela */
void BWSom::Medido(void *dados, const float[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
		   const float[MAX_AUDIO_CHANNELS])
{
	Linha *linha = static_cast<Linha *>(dados);

	float maior = -96.0f;
	for (int canal = 0; canal < MAX_AUDIO_CHANNELS; canal++) {
		if (pico[canal] > maior) {
			maior = pico[canal];
		}
	}

	float atual = linha->pico.load();
	while (maior > atual && !linha->pico.compare_exchange_weak(atual, maior)) {
	}
}

void BWSom::Limpar()
{
	for (Linha *linha : linhas) {
		if (linha->medidor) {
			obs_volmeter_remove_callback(linha->medidor, BWSom::Medido, linha);
			obs_volmeter_destroy(linha->medidor);
		}
		if (linha->quadro) {
			coluna->removeWidget(linha->quadro);
			delete linha->quadro;
		}
		delete linha;
	}
	linhas.clear();
}

void BWSom::Refazer(const std::vector<OBSSource> &lista)
{
	Limpar();

	for (const OBSSource &fonte : lista) {
		Linha *linha = new Linha();
		linha->fonte = OBSGetWeakRef(fonte);

		linha->quadro = new QWidget(this);
		/* a linha tem a altura do botão (40) garantida: o estilo só chega depois que a tela já foi medida */
		linha->quadro->setMinimumHeight(44);
		QHBoxLayout *deitado = new QHBoxLayout(linha->quadro);
		deitado->setContentsMargins(0, 0, 0, 0);
		deitado->setSpacing(10);

		QVBoxLayout *esquerda = new QVBoxLayout();
		esquerda->setContentsMargins(0, 0, 0, 0);
		esquerda->setSpacing(5);
		linha->nome = new QLabel(linha->quadro);
		linha->nome->setObjectName("bwSomNome");
		linha->nome->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		linha->barra = new BWNivel(linha->quadro);
		esquerda->addWidget(linha->nome);
		esquerda->addWidget(linha->barra);

		/* botão desenhado pela mesa: o tema do programa limita a altura dos botões comuns e cortava a borda */
		linha->botao = new BWBotao(QString(), false, linha->quadro);
		linha->botao->setObjectName("bwSomBotao");
		linha->botao->setFixedSize(76, 40);
		OBSWeakSource fraca = linha->fonte;
		connect(linha->botao, &QAbstractButton::clicked, this, [this, fraca]() {
			OBSSource alvo = OBSGetStrongRef(fraca);
			if (alvo) {
				const bool mudo = !obs_source_muted(alvo);
				obs_source_set_muted(alvo, mudo);
				blog(LOG_INFO, "[BW som] '%s': %s", obs_source_get_name(alvo), mudo ? "mudo" : "aberto");
				Atualizar();
			}
		});

		deitado->addLayout(esquerda, 1);
		deitado->addWidget(linha->botao);
		coluna->addWidget(linha->quadro);

		linha->medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(linha->medidor, BWSom::Medido, linha);
		obs_volmeter_attach_source(linha->medidor, fonte);

		linhas.push_back(linha);
	}

	vazio->setVisible(linhas.empty());
	blog(LOG_INFO, "[BW som] fontes com som no painel: %d", int(linhas.size()));
}

void BWSom::Atualizar()
{
	if (!ligado) {
		return;
	}

	std::vector<OBSSource> lista;
	obs_enum_sources(JuntarComSom, &lista);

	bool igual = lista.size() == linhas.size();
	for (size_t i = 0; igual && i < lista.size(); i++) {
		OBSSource atual = OBSGetStrongRef(linhas[i]->fonte);
		igual = atual.Get() == lista[i].Get();
	}
	if (!igual) {
		Refazer(lista);
	}

	for (Linha *linha : linhas) {
		OBSSource fonte = OBSGetStrongRef(linha->fonte);
		if (!fonte) {
			continue;
		}

		const QString nome = QT_UTF8(obs_source_get_name(fonte));
		if (linha->nome->text() != nome) {
			linha->nome->setText(nome);
			linha->nome->setToolTip(nome);
		}

		const bool mudo = obs_source_muted(fonte);
		/* palavras do desenho aprovado: Aberto e Mudo */
		const QString estado = mudo ? T("Mudo") : T("Aberto");
		if (linha->botao->text() != estado) {
			linha->botao->setText(estado);
			linha->botao->setToolTip(mudo ? T("Ligar o som de %1").arg(nome) : T("Deixar %1 mudo").arg(nome));
			linha->botao->setAccessibleName(T("%1: %2").arg(nome, estado));
			/* palavra escrita E cor, como no desenho: verde aberto, cinza mudo */
			if (mudo) {
				linha->botao->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0xB4, 0xB8, 0xC2), 13);
			} else {
				linha->botao->DefinirCores(QColor(0x12, 0x33, 0x25), QColor(0x7F, 0xE0, 0xB0), QColor(0xCF, 0xF5, 0xE2), 13);
			}
		}
	}
}

void BWSom::Niveis()
{
	for (Linha *linha : linhas) {
		const float novo = linha->pico.exchange(-96.0f);
		/* sobe na hora, desce devagar: dá para ler */
		linha->mostrado = std::max(novo, linha->mostrado - 1.5f);
		linha->barra->Definir(linha->mostrado);
	}
}
