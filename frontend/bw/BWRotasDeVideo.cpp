/******************************************************************************
    BW Estúdio ao vivo: ROTAS DE VÍDEO (item K, pedido do dono em 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWEstilo.hpp"
#include "BWRotasDeVideo.hpp"
#include "BWCena.hpp"
#include "BWTelas.hpp"

#include <obs-frontend-api.h>

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}
const char *const kFixas[4] = {"PROGRAMA (NO AR)", "PROGRAMA sem GC", "PRÉVIA", "TELA PRETA"};
} // namespace

BWRotasDeVideo::BWRotasDeVideo(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwRotasDeVideo");
	setAccessibleName(T("Rotas de vídeo"));
	setStyleSheet(BWEstilos::Folha("bwRotasDeVideo"));

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);
	QLabel *titulo = new QLabel(T("Rotas de vídeo"), this);
	titulo->setObjectName("bwTituloDaTela");
	tudo->addWidget(titulo);
	QLabel *apoio = new QLabel(T("Cada saída mostra uma imagem: marque a linha na coluna dela. Marcar não liga a tela; ligue no alto da coluna."), this);
	apoio->setObjectName("bwNota");
	apoio->setWordWrap(true);
	tudo->addWidget(apoio);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setAccessibleName(T("Tabela das rotas de vídeo"));
	miolo = new QWidget(rolagem);
	miolo->setObjectName("bwMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setHorizontalSpacing(6);
	grade->setVerticalSpacing(4);
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	dito = new QLabel(this);
	dito->setObjectName("bwNota");
	dito->setWordWrap(true);
	tudo->addWidget(dito);

	if (BWTelas *telas = BWTelas::Motor()) {
		connect(telas, &BWTelas::Mudou, this, [this]() { Acertar(); });
		connect(telas, &BWTelas::Aviso, this, [this](const QString &texto) { Dizer(texto); });
	}
	relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, [this]() { Acertar(); });
	relogio->start();
	setMinimumSize(480, 320);
	Acertar();
}

void BWRotasDeVideo::Dizer(const QString &texto)
{
	dito->setText(texto);
	dito->setAccessibleName(texto);
	emit Aviso(texto);
}

/* o que decide se a tabela precisa ser refeita: as saídas que existem e as fontes da mesa */
QString BWRotasDeVideo::Assinatura() const
{
	QString a;
	if (BWTelas *telas = BWTelas::Motor()) {
		for (const BWTelas::Saida &s : telas->Saidas()) {
			a += s.chave + '=' + s.nome + '=' + s.onde + (s.operador ? "o" : "") + (s.tela ? "t" : "") + '|';
		}
	}
	a += '#';
	for (const OBSSource &fonte : BWCena::FontesDaMesa()) {
		a += QString::fromUtf8(obs_source_get_uuid(fonte)) + QString::fromUtf8(obs_source_get_name(fonte)) + '|';
	}
	return a;
}

void BWRotasDeVideo::Refazer()
{
	while (QLayoutItem *item = grade->takeAt(0)) {
		if (item->widget()) {
			item->widget()->deleteLater();
		}
		delete item;
	}
	linhas.clear();
	colunas.clear();
	celulas.clear();
	estadoExterno[0] = estadoExterno[1] = nullptr;

	for (int i = 0; i < 4; i++) {
		Linha l;
		l.tipo = i; /* Master, MasterSemGC, Previa, Preta: na ordem do motor */
		l.nome = T(kFixas[i]);
		linhas.push_back(l);
	}
	for (const OBSSource &fonte : BWCena::FontesDaMesa()) {
		Linha l;
		l.tipo = BWImagemDeSaida::Fonte;
		l.fonte = OBSGetWeakRef(fonte);
		l.nome = QString::fromUtf8(obs_source_get_name(fonte));
		linhas.push_back(l);
	}

	BWTelas *telas = BWTelas::Motor();
	const std::vector<BWTelas::Saida> vazia;
	const std::vector<BWTelas::Saida> &saidas = telas ? telas->Saidas() : vazia;
	const int deVideo = int(saidas.size());
	/* uma coluna vazia separa as duas partes: os títulos não encostam */
	const int separador = 1 + std::max(deVideo, 1);
	const int primeiraExterna = separador + 1;
	grade->setColumnMinimumWidth(separador, 28);

	/* linha 0: os títulos das duas partes; linha 1: cabeça de cada coluna; da 2 em diante, as imagens */
	QLabel *parteVideo = new QLabel(T("SAÍDAS DE VÍDEO  ·  HDMI, placa, dock"), miolo);
	parteVideo->setObjectName("bwParte");
	grade->addWidget(parteVideo, 0, 1, 1, std::max(deVideo, 1));
	QLabel *parteExterna = new QLabel(T("EXTERNO  ·  internet e reunião"), miolo);
	parteExterna->setObjectName("bwParte");
	grade->addWidget(parteExterna, 0, primeiraExterna, 1, 2);
	grade->setColumnMinimumWidth(0, 170);

	if (deVideo == 0) {
		QLabel *nenhuma = new QLabel(T("Nenhuma tela além da mesa. Ligue um cabo HDMI, a placa ou a dock."), miolo);
		nenhuma->setObjectName("bwNota");
		nenhuma->setWordWrap(true);
		grade->addWidget(nenhuma, 1, 1);
	}
	for (int c = 0; c < deVideo; c++) {
		const BWTelas::Saida &s = saidas[size_t(c)];
		Coluna coluna;
		coluna.chave = s.chave;
		QWidget *cabeca = new QWidget(miolo);
		QVBoxLayout *dentro = new QVBoxLayout(cabeca);
		dentro->setContentsMargins(0, 0, 0, 0);
		dentro->setSpacing(3);
		QLabel *nome = new QLabel(s.nome, cabeca);
		nome->setObjectName("bwParte");
		dentro->addWidget(nome);
		coluna.onde = new QLabel(cabeca);
		coluna.onde->setObjectName("bwNota");
		dentro->addWidget(coluna.onde);
		coluna.ligar = new QPushButton(cabeca);
		coluna.ligar->setObjectName("bwLigarSaida");
		coluna.ligar->setCheckable(true);
		coluna.ligar->setFocusPolicy(Qt::NoFocus);
		const QString chave = s.chave;
		/* "toggled" e não "clicked": o leitor de tela (e a prova) vira o botão sem rato, e isso só avisa por aqui.
		 * Quando é a própria tela que acerta o botão, o aviso fica calado (QSignalBlocker em Acertar). */
		connect(coluna.ligar, &QPushButton::toggled, this, [this, chave](bool quer) {
			BWTelas *motor = BWTelas::Motor();
			QString erro;
			if (motor && !motor->Ligar(chave, quer, erro)) {
				Dizer(erro);
			}
			Acertar();
		});
		dentro->addWidget(coluna.ligar);
		grade->addWidget(cabeca, 1, 1 + c);
		grade->setColumnMinimumWidth(1 + c, 128);
		colunas.push_back(coluna);

		for (int l = 0; l < int(linhas.size()); l++) {
			Celula celula;
			celula.linha = l;
			celula.chave = s.chave;
			celula.botao = new QPushButton(miolo);
			celula.botao->setCheckable(true);
			celula.botao->setFocusPolicy(Qt::NoFocus);
			connect(celula.botao, &QPushButton::toggled, this, [this, chave, l](bool marcar) {
				BWTelas *motor = BWTelas::Motor();
				/* desmarcar a que já está escolhida não escolhe nada: a coluna sempre mostra uma imagem */
				if (marcar && motor && l >= 0 && l < int(linhas.size())) {
					const Linha &linha = linhas[size_t(l)];
					OBSSource fonte = OBSGetStrongRef(linha.fonte);
					if (linha.tipo == BWImagemDeSaida::Fonte && !fonte) {
						Dizer(T("Essa fonte não está mais na mesa."));
					} else {
						motor->Escolher(chave, linha.tipo, fonte);
						blog(LOG_INFO, "[BW rotas de video] saida mudou de imagem (linha %d)", l + 1);
					}
				}
				Acertar();
			});
			grade->addWidget(celula.botao, 2 + l, 1 + c);
			celulas.push_back(celula);
		}
	}

	/* EXTERNO: nesta versão as duas mostram sempre o PROGRAMA; a coluna não finge escolha */
	const char *const externas[2] = {"Transmissão", "Câmera virtual"};
	for (int e = 0; e < 2; e++) {
		/* a mesma cabeça das saídas de vídeo: nome, o que mostra e o estado, nas mesmas alturas */
		QWidget *cabeca = new QWidget(miolo);
		QVBoxLayout *dentro = new QVBoxLayout(cabeca);
		dentro->setContentsMargins(0, 0, 0, 0);
		dentro->setSpacing(3);
		QLabel *nome = new QLabel(T(externas[e]), cabeca);
		nome->setObjectName("bwParte");
		dentro->addWidget(nome);
		QLabel *mostra = new QLabel(T("mostra o PROGRAMA"), cabeca);
		mostra->setObjectName("bwNota");
		dentro->addWidget(mostra);
		estadoExterno[e] = new QPushButton(cabeca);
		estadoExterno[e]->setCheckable(true);
		estadoExterno[e]->setEnabled(false); /* só mostra: ligar a transmissão e a câmera virtual é na mesa */
		estadoExterno[e]->setFocusPolicy(Qt::NoFocus);
		dentro->addWidget(estadoExterno[e]);
		grade->addWidget(cabeca, 1, primeiraExterna + e);
		QLabel *fixa = new QLabel(T("sempre"), miolo);
		fixa->setObjectName("bwNota");
		fixa->setAlignment(Qt::AlignCenter);
		fixa->setAccessibleName(T("%1: mostra sempre o PROGRAMA").arg(T(externas[e])));
		grade->addWidget(fixa, 2, primeiraExterna + e);
		grade->setColumnMinimumWidth(primeiraExterna + e, 128);
	}

	for (int l = 0; l < int(linhas.size()); l++) {
		QLabel *nome = new QLabel(linhas[size_t(l)].nome, miolo);
		nome->setAccessibleName(T("Imagem: %1").arg(linhas[size_t(l)].nome));
		grade->addWidget(nome, 2 + l, 0);
	}
	grade->setRowStretch(2 + int(linhas.size()), 1);
	grade->setColumnStretch(primeiraExterna + 2, 1);
}

void BWRotasDeVideo::Acertar()
{
	if (!isVisible() && !assinatura.isEmpty()) {
		return;
	}
	const QString agora = Assinatura();
	if (agora != assinatura) {
		assinatura = agora;
		Refazer();
	}
	BWTelas *telas = BWTelas::Motor();
	if (!telas) {
		return;
	}
	for (Coluna &coluna : colunas) {
		const int i = telas->Indice(coluna.chave);
		if (i < 0) {
			continue;
		}
		const BWTelas::Saida &s = telas->Saidas()[size_t(i)];
		const QString onde = !s.tela ? T("sem sinal") : (s.operador ? T("tela da mesa") : s.onde);
		if (coluna.onde->text() != onde) {
			coluna.onde->setText(onde);
		}
		const QString texto = s.ligada ? T("LIGADA") : (s.esperando ? T("Esperando o toque") : T("Desligada"));
		if (coluna.ligar->text() != texto || coluna.ligar->isChecked() != s.ligada) {
			QSignalBlocker calado(coluna.ligar);
			coluna.ligar->setText(texto);
			coluna.ligar->setChecked(s.ligada);
			coluna.ligar->setAccessibleName(T("%1: %2").arg(s.nome, s.ligada ? T("ligada") : T("desligada")));
		}
	}
	const bool externos[2] = {obs_frontend_streaming_active(), obs_frontend_virtualcam_active()};
	const char *const ligados[2] = {"NO AR", "LIGADA"};
	const char *const parados[2] = {"Parada", "Desligada"};
	for (int e = 0; e < 2; e++) {
		if (!estadoExterno[e]) {
			continue;
		}
		const QString texto = T(externos[e] ? ligados[e] : parados[e]);
		if (estadoExterno[e]->text() != texto) {
			estadoExterno[e]->setText(texto);
			estadoExterno[e]->setChecked(externos[e]);
			estadoExterno[e]->setAccessibleName(T(e == 0 ? "Transmissão: %1" : "Câmera virtual: %1").arg(texto.toLower()));
		}
	}
	for (Celula &celula : celulas) {
		const int i = telas->Indice(celula.chave);
		if (i < 0 || celula.linha >= int(linhas.size())) {
			continue;
		}
		const BWTelas::Saida &s = telas->Saidas()[size_t(i)];
		const Linha &linha = linhas[size_t(celula.linha)];
		bool marcada = s.tipo == linha.tipo;
		if (marcada && linha.tipo == BWImagemDeSaida::Fonte) {
			OBSSource daLinha = OBSGetStrongRef(linha.fonte);
			OBSSource daSaida = telas->FonteDa(s);
			marcada = daLinha && daSaida.Get() == daLinha.Get();
		}
		const QString texto = marcada ? (s.ligada ? T("NA TELA") : T("Escolhida")) : QString();
		const QString falado = T("%1 em %2: %3").arg(linha.nome, s.nome, marcada ? (s.ligada ? T("na tela") : T("escolhida")) : T("não"));
		if (celula.botao->isChecked() != marcada || celula.botao->text() != texto || celula.botao->accessibleName() != falado) {
			QSignalBlocker calado(celula.botao);
			celula.botao->setChecked(marcada);
			celula.botao->setText(texto);
			celula.botao->setAccessibleName(falado);
		}
	}
}
