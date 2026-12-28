/******************************************************************************
    BW Estúdio ao vivo: MISTURA DA GRAVAÇÃO (item B da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWMistura.hpp"
#include "BWJanela.hpp"
#include "BWRecSom.hpp"
#include "BWRotas.hpp"
#include "BWSom.hpp"

#include <obs-frontend-api.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}
QPointer<BWJanela> gJanela;
} // namespace

BWMistura::BWMistura(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwMistura");
	setAccessibleName(T("Mistura da gravação"));
	setStyleSheet("QWidget#bwMistura { background: #0E1117; }"
		      "QLabel { color: #E7EAF0; font-size: 14px; }"
		      "QLabel#bwMisturaTitulo { font-size: 18px; font-weight: 700; }"
		      "QLabel#bwMisturaApoio { color: #9AA3B2; font-size: 13px; }"
		      "QWidget#bwMisturaLinha { background: #161B24; border-radius: 6px; }"
		      "QPushButton { height: 30px; min-height: 30px; max-height: 30px; margin: 0; padding: 0 12px; border-radius: 6px;"
		      " background: #232A36; color: #E7EAF0; font-size: 13px; border: 1px solid #323B4A; }"
		      "QPushButton:checked { background: #C62828; border-color: #E53935; color: white; font-weight: 700; }"
		      "QPushButton:disabled { color: #6B7483; }");

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);

	QLabel *titulo = new QLabel(T("Mistura da gravação"), this);
	titulo->setObjectName("bwMisturaTitulo");
	tudo->addWidget(titulo);
	QLabel *apoio = new QLabel(T("Marcada, a fonte entra no arquivo. Vale gravando, sem parar o arquivo. Não muda a transmissão nem as saídas."), this);
	apoio->setObjectName("bwMisturaApoio");
	apoio->setWordWrap(true);
	tudo->addWidget(apoio);

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(6);
	estado = new QLabel(this);
	estado->setObjectName("bwMisturaApoio");
	topo->addWidget(estado, 1);
	usarPropria = new QPushButton(T("Usar a mistura própria"), this);
	usarPropria->setFocusPolicy(Qt::NoFocus);
	usarPropria->setToolTip(T("O REC passa a gravar o que estiver marcado aqui, fonte por fonte"));
	connect(usarPropria, &QPushButton::clicked, this, [this]() {
		BWRecSom::Escolha propria;
		BWRecSom::Escolher(propria);
		Acertar();
	});
	topo->addWidget(usarPropria);
	todas = new QPushButton(T("Marcar todas"), this);
	todas->setFocusPolicy(Qt::NoFocus);
	connect(todas, &QPushButton::clicked, this, [this]() { MarcarTodas(true); });
	topo->addWidget(todas);
	nenhuma = new QPushButton(T("Desmarcar todas"), this);
	nenhuma->setFocusPolicy(Qt::NoFocus);
	connect(nenhuma, &QPushButton::clicked, this, [this]() { MarcarTodas(false); });
	topo->addWidget(nenhuma);
	tudo->addLayout(topo);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setAccessibleName(T("Fontes de som da gravação"));
	QWidget *miolo = new QWidget(rolagem);
	coluna = new QVBoxLayout(miolo);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(6);
	coluna->addStretch(1);
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	aviso = new QLabel(this);
	aviso->setObjectName("bwMisturaApoio");
	aviso->setWordWrap(true);
	tudo->addWidget(aviso);

	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, [this]() { Acertar(); });
	relogio->start();
	setMinimumSize(420, 260);
	Refazer();
	Acertar();
}

BWMistura::~BWMistura()
{
	Soltar();
}

void BWMistura::Abrir(QWidget *perto)
{
	if (!gJanela) {
		QWidget *dona = perto ? perto->window() : nullptr;
		gJanela = new BWJanela("mistura", T("Mistura da gravação"), new BWMistura(), dona);
	}
	gJanela->Mostrar();
	gJanela->raise();
	gJanela->activateWindow();
}

void BWMistura::Medido(void *dados, const float[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS], const float[MAX_AUDIO_CHANNELS])
{
	Linha *linha = static_cast<Linha *>(dados);
	float maior = -96.0f;
	for (int canal = 0; canal < MAX_AUDIO_CHANNELS; canal++) {
		maior = std::max(maior, pico[canal]);
	}
	float atual = linha->pico.load();
	while (maior > atual && !linha->pico.compare_exchange_weak(atual, maior)) {
	}
}

void BWMistura::Soltar()
{
	for (Linha *linha : linhas) {
		if (linha->medidor) {
			obs_volmeter_remove_callback(linha->medidor, BWMistura::Medido, linha);
			obs_volmeter_destroy(linha->medidor);
		}
		if (linha->quadro) {
			linha->quadro->deleteLater();
		}
		delete linha;
	}
	linhas.clear();
}

/* refaz as linhas só quando a lista de fontes de som do evento mudou */
void BWMistura::Refazer()
{
	BWRotas *rotas = BWRotas::Motor();
	const std::vector<OBSSource> fontes = rotas ? rotas->Fontes() : std::vector<OBSSource>();
	bool igual = fontes.size() == linhas.size();
	for (size_t i = 0; igual && i < fontes.size(); i++) {
		OBSSource tinha = OBSGetStrongRef(linhas[i]->fonte);
		igual = tinha.Get() == fontes[i].Get();
	}
	if (igual) {
		return;
	}
	Soltar();
	for (const OBSSource &fonte : fontes) {
		Linha *linha = new Linha();
		linha->fonte = OBSGetWeakRef(fonte);
		linha->quadro = new QWidget(this);
		linha->quadro->setObjectName("bwMisturaLinha");
		QHBoxLayout *deitado = new QHBoxLayout(linha->quadro);
		deitado->setContentsMargins(8, 6, 8, 6);
		deitado->setSpacing(10);
		linha->marca = new QPushButton(linha->quadro);
		linha->marca->setCheckable(true);
		linha->marca->setFocusPolicy(Qt::NoFocus);
		linha->marca->setFixedWidth(96);
		OBSWeakSource fraca = linha->fonte;
		connect(linha->marca, &QPushButton::clicked, this, [this, fraca](bool entra) {
			OBSSource alvo = OBSGetStrongRef(fraca);
			Marcar(alvo, entra);
		});
		deitado->addWidget(linha->marca);
		linha->nome = new QLabel(linha->quadro);
		linha->nome->setMinimumWidth(120);
		deitado->addWidget(linha->nome, 1);
		linha->barra = new BWNivel(linha->quadro);
		linha->barra->setMinimumWidth(120);
		deitado->addWidget(linha->barra, 1);
		coluna->insertWidget(coluna->count() - 1, linha->quadro);

		linha->medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(linha->medidor, BWMistura::Medido, linha);
		obs_volmeter_attach_source(linha->medidor, fonte);
		linhas.push_back(linha);
	}
}

void BWMistura::Acertar()
{
	if (!isVisible()) {
		return;
	}
	Refazer();
	BWRotas *rotas = BWRotas::Motor();
	const BWRecSom::Escolha atual = BWRecSom::Atual();
	const bool propria = atual.tipo == BWRecSom::Propria;
	const bool gravando = obs_frontend_recording_active();

	const QString dito = propria ? (gravando ? T("GRAVANDO a mistura própria: o que você marcar muda no arquivo agora")
						 : T("O REC grava a mistura própria: o que está marcado"))
				     : T("O REC grava %1. Para escolher fonte por fonte, use a mistura própria.").arg(BWRecSom::Titulo(atual));
	if (estado->text() != dito) {
		estado->setText(dito);
		estado->setAccessibleName(dito);
	}
	usarPropria->setVisible(!propria);
	todas->setEnabled(propria);
	nenhuma->setEnabled(propria);

	int marcadas = 0;
	for (Linha *linha : linhas) {
		OBSSource fonte = OBSGetStrongRef(linha->fonte);
		if (!fonte || !rotas) {
			continue;
		}
		const bool entra = rotas->Ligada(fonte, BWRotas::Gravacao);
		marcadas += entra ? 1 : 0;
		const QString nome = QString::fromUtf8(obs_source_get_name(fonte));
		const QString texto = entra ? T("Grava") : T("Fora");
		const QString falado = T("%1: %2").arg(nome, entra ? T("entra na gravação") : T("fora da gravação"));
		if (linha->marca->isChecked() != entra || linha->marca->text() != texto || linha->marca->accessibleName() != falado) {
			linha->marca->setChecked(entra);
			linha->marca->setText(texto);
			linha->marca->setAccessibleName(falado);
		}
		linha->marca->setEnabled(propria);
		if (linha->nome->text() != nome) {
			linha->nome->setText(nome);
		}
		/* medidor: sobe na hora, desce devagar; mostra o som da FONTE, entre ou não na gravação */
		const float pico = linha->pico.exchange(-96.0f);
		linha->mostrado = std::max(pico, linha->mostrado - 2.4f);
		linha->barra->Definir(linha->mostrado);
	}
	const QString resumo = linhas.empty() ? T("Este evento ainda não tem fonte de som.")
					      : (marcadas == 0 && propria ? T("Nenhuma fonte marcada: o arquivo sai sem som.")
									 : T("%1 de %2 fontes entram no arquivo.").arg(marcadas).arg(linhas.size()));
	if (aviso->text() != resumo) {
		aviso->setText(resumo);
		aviso->setAccessibleName(resumo);
	}
}

void BWMistura::Marcar(obs_source_t *fonte, bool entra)
{
	BWRotas *rotas = BWRotas::Motor();
	if (!fonte || !rotas || BWRecSom::Atual().tipo != BWRecSom::Propria) {
		Acertar();
		return;
	}
	if (rotas->Ligada(fonte, BWRotas::Gravacao) != entra) {
		rotas->Ligar(fonte, BWRotas::Gravacao, entra);
		blog(LOG_INFO, "[BW mistura] '%s' %s da gravacao (com rampa)%s", obs_source_get_name(fonte), entra ? "entra" : "sai",
		     obs_frontend_recording_active() ? "; GRAVANDO, sem parar o arquivo" : "");
	}
	Acertar();
}

void BWMistura::MarcarTodas(bool entra)
{
	BWRotas *rotas = BWRotas::Motor();
	if (!rotas || BWRecSom::Atual().tipo != BWRecSom::Propria) {
		return;
	}
	for (const OBSSource &fonte : rotas->Fontes()) {
		if (rotas->Ligada(fonte, BWRotas::Gravacao) != entra) {
			rotas->Ligar(fonte, BWRotas::Gravacao, entra);
		}
	}
	blog(LOG_INFO, "[BW mistura] todas as fontes %s da gravacao", entra ? "entram" : "saem");
	Acertar();
}
