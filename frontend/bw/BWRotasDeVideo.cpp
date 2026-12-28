/******************************************************************************
    BW Estúdio ao vivo: ROTAS DE VÍDEO (item K, pedido do dono em 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWRotasDeVideo.hpp"
#include "BWCena.hpp"
#include "BWTelas.hpp"

#include <obs-frontend-api.h>

#include <QGridLayout>
#include <QLabel>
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
const char *const kFixas[4] = {"PROGRAMA (NO AR)", "PROGRAMA sem GC", "PRÉVIA", "TELA PRETA"};
} // namespace

BWRotasDeVideo::BWRotasDeVideo(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwRotasDeVideo");
	setAccessibleName(T("Rotas de vídeo"));
	setStyleSheet("QWidget#bwRotasDeVideo, QWidget#bwRotasDeVideoMiolo { background: #0E1117; }"
		      "QLabel { color: #E7EAF0; font-size: 14px; }"
		      "QLabel#bwRvTitulo { font-size: 18px; font-weight: 700; }"
		      "QLabel#bwRvParte { font-size: 13px; font-weight: 700; color: #9AA3B2; }"
		      "QLabel#bwRvApoio { color: #9AA3B2; font-size: 12px; }"
		      "QLabel#bwRvSaida { font-size: 13px; font-weight: 700; }"
		      "QPushButton { height: 30px; min-height: 30px; max-height: 30px; margin: 0; padding: 0 8px; border-radius: 6px;"
		      " background: #1A1F29; color: #9AA3B2; font-size: 12px; border: 1px solid #323B4A; }"
		      "QPushButton:checked { background: #1E6FD9; border-color: #4C93F0; color: white; font-weight: 700; }"
		      "QPushButton#bwRvLigar:checked { background: #C62828; border-color: #FF5252; }"
		      "QPushButton:disabled { color: #566070; }");

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);
	QLabel *titulo = new QLabel(T("Rotas de vídeo"), this);
	titulo->setObjectName("bwRvTitulo");
	tudo->addWidget(titulo);
	QLabel *apoio = new QLabel(T("Cada saída mostra uma imagem: marque a linha na coluna dela. Marcar não liga a tela; ligue no alto da coluna."), this);
	apoio->setObjectName("bwRvApoio");
	apoio->setWordWrap(true);
	tudo->addWidget(apoio);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setAccessibleName(T("Tabela das rotas de vídeo"));
	miolo = new QWidget(rolagem);
	miolo->setObjectName("bwRotasDeVideoMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setHorizontalSpacing(6);
	grade->setVerticalSpacing(4);
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	dito = new QLabel(this);
	dito->setObjectName("bwRvApoio");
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
	const int primeiraExterna = 1 + std::max(deVideo, 1);

	/* linha 0: os títulos das duas partes; linha 1: cabeça de cada coluna; da 2 em diante, as imagens */
	QLabel *parteVideo = new QLabel(T("SAÍDAS DE VÍDEO  ·  HDMI, placa, dock"), miolo);
	parteVideo->setObjectName("bwRvParte");
	grade->addWidget(parteVideo, 0, 1, 1, std::max(deVideo, 1));
	QLabel *parteExterna = new QLabel(T("EXTERNO  ·  internet e reunião"), miolo);
	parteExterna->setObjectName("bwRvParte");
	grade->addWidget(parteExterna, 0, primeiraExterna, 1, 2);
	grade->setColumnMinimumWidth(0, 170);

	if (deVideo == 0) {
		QLabel *nenhuma = new QLabel(T("Nenhuma tela além da mesa. Ligue um cabo HDMI, a placa ou a dock."), miolo);
		nenhuma->setObjectName("bwRvApoio");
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
		nome->setObjectName("bwRvSaida");
		dentro->addWidget(nome);
		coluna.onde = new QLabel(cabeca);
		coluna.onde->setObjectName("bwRvApoio");
		dentro->addWidget(coluna.onde);
		coluna.ligar = new QPushButton(cabeca);
		coluna.ligar->setObjectName("bwRvLigar");
		coluna.ligar->setCheckable(true);
		coluna.ligar->setFocusPolicy(Qt::NoFocus);
		const QString chave = s.chave;
		connect(coluna.ligar, &QPushButton::clicked, this, [this, chave](bool quer) {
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
			connect(celula.botao, &QPushButton::clicked, this, [this, chave, l]() {
				BWTelas *motor = BWTelas::Motor();
				if (motor && l >= 0 && l < int(linhas.size())) {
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
		QLabel *cabeca = new QLabel(T(externas[e]), miolo);
		cabeca->setObjectName("bwRvSaida");
		cabeca->setToolTip(T("Mostra sempre o PROGRAMA (o que está NO AR)"));
		grade->addWidget(cabeca, 1, primeiraExterna + e, Qt::AlignBottom);
		QLabel *fixa = new QLabel(T("sempre"), miolo);
		fixa->setObjectName("bwRvApoio");
		fixa->setAlignment(Qt::AlignCenter);
		fixa->setAccessibleName(T("%1: mostra sempre o PROGRAMA").arg(T(externas[e])));
		grade->addWidget(fixa, 2, primeiraExterna + e);
		grade->setColumnMinimumWidth(primeiraExterna + e, 110);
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
			coluna.ligar->setText(texto);
			coluna.ligar->setChecked(s.ligada);
			coluna.ligar->setAccessibleName(T("%1: %2").arg(s.nome, s.ligada ? T("ligada") : T("desligada")));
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
			celula.botao->setChecked(marcada);
			celula.botao->setText(texto);
			celula.botao->setAccessibleName(falado);
		}
	}
}
