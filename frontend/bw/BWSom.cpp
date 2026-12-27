/******************************************************************************
    BW Estúdio ao vivo: painel Som da mesa. Veja BWSom.hpp.
******************************************************************************/
#include "BWSom.hpp"
#include <cstring>
#include "BWFontes.hpp"
#include "BWMesa.hpp"
#include "BWMedidor.hpp"
#include "BWRotas.hpp"

#include <obs-audio-controls.h>
#include <qt-wrappers.hpp>

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const size_t kMaximoDeLinhas = 8;

/* janela de programa com o som do programa desligado: o som é possível, só não está ligado */
bool JanelaSemSom(obs_source_t *fonte)
{
	const char *tipo = obs_source_get_unversioned_id(fonte);
	return tipo && strcmp(tipo, "window_capture") == 0 && !obs_source_audio_active(fonte);
}

bool JuntarComSom(void *dados, obs_source_t *fonte)
{
	std::vector<OBSSource> *lista = static_cast<std::vector<OBSSource> *>(dados);

	/* A1 (26/12): fonte com som possível mas desligado NÃO some da lista: aparece apagada, com o motivo */
	if (lista->size() < kMaximoDeLinhas && (obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) != 0 &&
	    (obs_source_audio_active(fonte) || JanelaSemSom(fonte))) {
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

	/* D7: o painel não pode mandar na altura da janela. O título e os dois medidores ficam fixos no alto; as linhas das
	 * fontes rolam embaixo quando não cabem (com os medidores a janela passava da tela e as fontes da mesa sumiam
	 * por baixo da barra do Windows: rodada 52059590634 da prova 3.12b). */
	QVBoxLayout *fora = new QVBoxLayout(this);
	fora->setContentsMargins(14, 12, 14, 12);
	fora->setSpacing(8);

	QLabel *titulo = new QLabel(T("Som"), this);
	titulo->setObjectName("bwPainelTitulo");
	fora->addWidget(titulo);

	/* D7: MASTER (o som que sai para o evento: mistura Transmissão) e REC (o que o gravador recebe: mistura Gravação) */
	medidorMaster = new BWMedidorDeMistura(T("MASTER"), BWRotas::Transmissao, false, this);
	medidorRec = new BWMedidorDeMistura(T("REC"), BWRotas::Gravacao, true, this);
	fora->addWidget(medidorMaster);
	fora->addWidget(medidorRec);
	/* ligados desde já e até o programa fechar: o alarme do REC tem de valer com o painel Som fechado */
	medidorMaster->Ligar(true);
	medidorRec->Ligar(true);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolagem->setStyleSheet("QScrollArea { background: transparent; border: none; } QScrollArea > QWidget > QWidget { background: transparent; }");
	rolagem->setAccessibleName(T("Fontes de som"));
	rolagem->setMinimumHeight(60);
	QWidget *miolo = new QWidget(rolagem);
	rolagem->setWidget(miolo);
	coluna = new QVBoxLayout(miolo);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(8);
	fora->addWidget(rolagem, 1);

	vazio = new QLabel(T("Nenhuma fonte com som."), miolo);
	vazio->setObjectName("bwPainelVazio");
	vazio->setWordWrap(true);
	coluna->addWidget(vazio);
	coluna->addStretch(1);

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
		linha->quadro->setMinimumHeight(60);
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
		linha->db = new QLabel(linha->quadro);
		linha->db->setStyleSheet("color: #B4B8C2; font-size: 11px; font-weight: 600;");
		QHBoxLayout *doNome = new QHBoxLayout();
		doNome->setContentsMargins(0, 0, 0, 0);
		doNome->setSpacing(6);
		doNome->addWidget(linha->nome, 1);
		doNome->addWidget(linha->db);
		esquerda->addLayout(doNome);
		esquerda->addWidget(linha->barra);
		/* volume da fonte, o mesmo de Rotas: -60 a +6 dB, de meio em meio (dono, 27/12 15h23) */
		linha->volume = new QSlider(Qt::Horizontal, linha->quadro);
		linha->volume->setRange(-120, 12);
		linha->volume->setPageStep(6);
		linha->volume->setFocusPolicy(Qt::NoFocus);
		linha->volume->setAccessibleName(T("Volume de %1").arg(QT_UTF8(obs_source_get_name(fonte))));
		connect(linha->volume, &QSlider::valueChanged, this, [linha](int valor) {
			OBSSource alvo = OBSGetStrongRef(linha->fonte);
			if (alvo) {
				obs_source_set_volume(alvo, valor <= -120 ? 0.0f : obs_db_to_mul(float(valor) / 2.0f));
				AcertarVolume(linha, alvo);
			}
		});
		esquerda->addWidget(linha->volume);
		AcertarVolume(linha, fonte);
		const char *tipoDaFonte = obs_source_get_unversioned_id(fonte);
		const bool janela = tipoDaFonte && strcmp(tipoDaFonte, "window_capture") == 0;
		linha->semSom = JanelaSemSom(fonte);
		if (janela) {
			linha->quadro->setMinimumHeight(76);
			linha->motivo = new QLabel(linha->quadro);
			linha->motivo->setObjectName("bwSomMotivo");
			linha->motivo->setStyleSheet("color: #7C8290; font-size: 11px;");
			linha->motivo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
			esquerda->addWidget(linha->motivo);
		}
		if (linha->semSom) {
			linha->barra->setEnabled(false);
			linha->volume->setEnabled(false);
			linha->nome->setStyleSheet("color: #7C8290;");
		}

		/* botão desenhado pela mesa: o tema do programa limita a altura dos botões comuns e cortava a borda */
		linha->botao = new BWBotao(QString(), false, linha->quadro);
		linha->botao->setObjectName("bwSomBotao");
		linha->botao->setFixedSize(76, 40);
		OBSWeakSource fraca = linha->fonte;
		connect(linha->botao, &QAbstractButton::clicked, this, [this, fraca]() {
			OBSSource alvo = OBSGetStrongRef(fraca);
			if (alvo && JanelaSemSom(alvo)) {
				/* liga o som do programa desta janela, se outra janela do mesmo programa já não o traz */
				OBSDataAutoRelease atuais = obs_source_get_settings(alvo);
				const QString outra = BWAdicionarFonte::SomDoProgramaJaEntraPor(alvo, obs_data_get_string(atuais, "window"));
				if (outra.isEmpty()) {
					OBSDataAutoRelease novo = obs_data_create();
					obs_data_set_bool(novo, "capture_audio", true);
					obs_source_update(alvo, novo);
					blog(LOG_INFO, "[BW som] '%s': som do programa LIGADO pelo painel Som", obs_source_get_name(alvo));
				} else {
					blog(LOG_INFO, "[BW som] '%s': som do programa nao ligado (ja entra por outra fonte)", obs_source_get_name(alvo));
				}
				Atualizar();
				return;
			}
			if (alvo) {
				const bool mudo = !obs_source_muted(alvo);
				obs_source_set_muted(alvo, mudo);
				blog(LOG_INFO, "[BW som] '%s': %s", obs_source_get_name(alvo), mudo ? "mudo" : "aberto");
				Atualizar();
			}
		});

		deitado->addLayout(esquerda, 1);
		deitado->addWidget(linha->botao);
		coluna->insertWidget(coluna->count() - 1, linha->quadro); /* antes do espaço que empurra tudo para cima */

		linha->medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(linha->medidor, BWSom::Medido, linha);
		obs_volmeter_attach_source(linha->medidor, fonte);

		linhas.push_back(linha);
	}

	vazio->setVisible(linhas.empty());
	blog(LOG_INFO, "[BW som] fontes com som no painel: %d", int(linhas.size()));
}

/* o volume também se muda em Rotas: a barra acompanha */
void BWSom::AcertarVolume(Linha *linha, obs_source_t *fonte)
{
	const float volume = obs_source_get_volume(fonte);
	const int meios = volume <= 0.0f ? -120 : std::clamp(int(std::lround(obs_mul_to_db(volume) * 2.0f)), -120, 12);
	if (linha->volume->value() != meios && !linha->volume->isSliderDown()) {
		QSignalBlocker quieto(linha->volume);
		linha->volume->setValue(meios);
	}
	const QString texto = meios <= -120 ? QString::fromUtf8("-\xE2\x88\x9E dB") : QString::number(meios / 2.0, 'f', meios % 2 ? 1 : 0).replace('.', ',') + " dB";
	if (linha->db->text() != texto) {
		linha->db->setText(texto);
	}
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
		igual = atual.Get() == lista[i].Get() && linhas[i]->semSom == JanelaSemSom(lista[i]);
	}
	if (!igual) {
		Refazer(lista);
	}

	for (Linha *linha : linhas) {
		OBSSource fonte = OBSGetStrongRef(linha->fonte);
		if (!fonte) {
			continue;
		}

		AcertarVolume(linha, fonte);
		const QString nome = QT_UTF8(obs_source_get_name(fonte));
		if (linha->nome->text() != nome) {
			linha->nome->setText(nome);
			linha->nome->setToolTip(nome);
			linha->volume->setAccessibleName(T("Volume de %1").arg(nome));
		}

		if (linha->motivo) {
			QString motivo = T("Som do PROGRAMA INTEIRO (todas as janelas e abas dele)");
			if (linha->semSom) {
				OBSDataAutoRelease atuais = obs_source_get_settings(fonte);
				const QString outra = BWAdicionarFonte::SomDoProgramaJaEntraPor(fonte, obs_data_get_string(atuais, "window"));
				motivo = outra.isEmpty() ? T("Sem som: o som do programa está desligado nesta janela")
							 : T("Sem som: o som desse programa já entra por %1").arg(outra);
			}
			if (linha->motivo->text() != motivo) {
				linha->motivo->setText(motivo);
				linha->motivo->setToolTip(motivo);
				linha->motivo->setAccessibleName(T("%1: %2").arg(nome, motivo));
			}
		}
		if (linha->semSom) {
			const QString ligar = T("Ligar som");
			if (linha->botao->text() != ligar) {
				linha->botao->setText(ligar);
				linha->botao->setToolTip(T("Liga o som do programa de %1 (o programa inteiro, não só esta janela)").arg(nome));
				linha->botao->setAccessibleName(T("%1: ligar o som do programa").arg(nome));
				linha->botao->DefinirCores(QColor(0x06, 0x08, 0x0D), QColor(0x4A, 0x50, 0x60), QColor(0x7C, 0x82, 0x90), 12);
			}
			continue;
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
