/******************************************************************************
    BW Estúdio ao vivo: Configurar overlay (ver BWOverlayTela.hpp).
******************************************************************************/
#include "BWOverlayTela.hpp"
#include "BWArraste.hpp"
#include "BWCena.hpp"
#include "BWEstilo.hpp"
#include "BWOverlay.hpp"
#include "BWTocador.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

void PorPropriedade(QWidget *w, const char *nome, bool valor)
{
	if (w->property(nome).isValid() && w->property(nome).toBool() == valor) {
		return;
	}
	w->setProperty(nome, valor);
	w->style()->unpolish(w);
	w->style()->polish(w);
}
} // namespace

BWEntradaPainel::BWEntradaPainel(QWidget *pai) : QWidget(pai)
{
	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(7);
	entra = NovaLinha("Entrada");
	sai = NovaLinha("Saída");
	QHBoxLayout *l = new QHBoxLayout();
	l->setSpacing(6);
	QLabel *r = new QLabel(T("No ar"), this);
	r->setFixedWidth(56);
	l->addWidget(r);
	tempo = new QComboBox(this);
	tempo->setAccessibleName(T("Tempo no ar"));
	tempo->addItems({T("Fica até eu tirar"), T("Sai sozinho depois de")});
	l->addWidget(tempo, 1);
	segundos = new QSpinBox(this);
	segundos->setAccessibleName(T("Segundos no ar"));
	segundos->setRange(1, 3600);
	segundos->setValue(8);
	segundos->setSuffix(T(" s"));
	segundos->setButtonSymbols(QAbstractSpinBox::NoButtons);
	segundos->setFixedWidth(66);
	segundos->setKeyboardTracking(false);
	l->addWidget(segundos);
	coluna->addLayout(l);
	connect(tempo, &QComboBox::currentIndexChanged, this, &BWEntradaPainel::Avisar);
	connect(segundos, &QSpinBox::valueChanged, this, &BWEntradaPainel::Avisar);
}

BWEntradaPainel::Linha BWEntradaPainel::NovaLinha(const char *nome)
{
	Linha n;
	QHBoxLayout *l = new QHBoxLayout();
	l->setSpacing(6);
	QLabel *r = new QLabel(T(nome), this);
	r->setFixedWidth(56);
	l->addWidget(r);
	n.tipo = new QComboBox(this);
	n.tipo->setAccessibleName(T(nome));
	n.tipo->addItems({T("Corte"), T("Fusão"), T("Deslizar")});
	l->addWidget(n.tipo, 1);
	n.lado = new QComboBox(this);
	n.lado->setAccessibleName(T(nome) + T(": por onde"));
	n.lado->addItems({T("Por baixo"), T("Por cima"), T("Pela esquerda"), T("Pela direita")});
	l->addWidget(n.lado, 1);
	n.ms = new QSpinBox(this);
	n.ms->setAccessibleName(T(nome) + T(": duração"));
	n.ms->setRange(100, 3000);
	n.ms->setSingleStep(100);
	n.ms->setSuffix(T(" ms"));
	n.ms->setButtonSymbols(QAbstractSpinBox::NoButtons);
	n.ms->setFixedWidth(66);
	n.ms->setKeyboardTracking(false);
	l->addWidget(n.ms);
	static_cast<QVBoxLayout *>(layout())->addLayout(l);
	connect(n.tipo, &QComboBox::currentIndexChanged, this, &BWEntradaPainel::Avisar);
	connect(n.lado, &QComboBox::currentIndexChanged, this, &BWEntradaPainel::Avisar);
	connect(n.ms, &QSpinBox::valueChanged, this, &BWEntradaPainel::Avisar);
	return n;
}

BWEntrada BWEntradaPainel::Ler(const Linha &l)
{
	return BWEntrada{l.tipo->currentIndex(), l.lado->currentIndex(), l.ms->value()};
}

void BWEntradaPainel::PorNa(const Linha &l, const BWEntrada &e)
{
	l.tipo->setCurrentIndex(e.tipo);
	l.lado->setCurrentIndex(e.lado);
	if (!l.ms->hasFocus()) {
		l.ms->setValue(e.ms);
	}
	l.lado->setVisible(e.tipo == BWEntrada::Deslizar);
	l.ms->setVisible(e.tipo != BWEntrada::Corte);
}

void BWEntradaPainel::Por(const BWEntrada &e, const BWEntrada &s, int quantos)
{
	acertando = true;
	PorNa(entra, e);
	PorNa(sai, s);
	tempo->setCurrentIndex(quantos > 0);
	segundos->setVisible(quantos > 0);
	if (quantos > 0 && !segundos->hasFocus()) {
		segundos->setValue(quantos);
	}
	acertando = false;
}

void BWEntradaPainel::Avisar()
{
	if (!acertando) {
		const BWEntrada e = Ler(entra), s = Ler(sai);
		const int quantos = tempo->currentIndex() ? segundos->value() : 0;
		Por(e, s, quantos);
		emit Mudou(e, s, quantos);
	}
}

/* ------------------------------------------------------------------------- */

BWOverlayTela::BWOverlayTela(QWidget *pai) : QWidget(pai)
{
	setObjectName("bwOverlayTela");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWEstilos::Folha("bwOverlayTela"));

	QHBoxLayout *tudo = new QHBoxLayout(this);
	tudo->setContentsMargins(16, 14, 16, 14);
	tudo->setSpacing(14);

	/* ---- os oito números */
	QWidget *lado = new QWidget(this);
	lado->setObjectName("bwLado");
	lado->setAttribute(Qt::WA_StyledBackground, true);
	lado->setFixedWidth(300);
	QVBoxLayout *coluna = new QVBoxLayout(lado);
	coluna->setContentsMargins(12, 10, 12, 12);
	coluna->setSpacing(6);
	QLabel *ordem = new QLabel(T("Os oito números"), lado);
	ordem->setObjectName("bwParte");
	coluna->addWidget(ordem);
	QLabel *nota = new QLabel(T("Arraste para mudar a ordem. Número maior fica por cima."), lado);
	nota->setObjectName("bwNota");
	nota->setWordWrap(true);
	coluna->addWidget(nota);
	for (int n = 1; n <= 8; n++) {
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		QPushButton *linha = new QPushButton(lado);
		linha->setObjectName("bwLinha");
		linha->setCheckable(true);
		linha->setFocusPolicy(Qt::NoFocus);
		linha->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		linha->installEventFilter(this);
		connect(linha, &QPushButton::clicked, this, [this, n]() { Escolher(n); });
		l->addWidget(linha, 1);
		QPushButton *olho = new QPushButton(T("Ver"), lado);
		olho->setCheckable(true);
		olho->setFocusPolicy(Qt::NoFocus);
		olho->setFixedWidth(46);
		olho->setAccessibleName(T("Ver o número %1 na telinha").arg(n));
		olho->setToolTip(T("Mostra junto na telinha, sem pôr no ar"));
		connect(olho, &QPushButton::clicked, this, &BWOverlayTela::Atualizar);
		l->addWidget(olho);
		coluna->addLayout(l);
		linhas[n - 1] = linha;
		olhos[n - 1] = olho;
	}
	coluna->addStretch(1);
	QHBoxLayout *baixo = new QHBoxLayout();
	baixo->setSpacing(6);
	zerar = new QPushButton(T("Zerar tudo"), lado);
	zerar->setToolTip(T("Esvazia os oito números. O que está no ar fica."));
	desfazer = new QPushButton(T("Desfazer"), lado);
	baixo->addWidget(zerar);
	baixo->addWidget(desfazer);
	baixo->addStretch(1);
	coluna->addLayout(baixo);
	tudo->addWidget(lado);

	/* ---- o número escolhido */
	QVBoxLayout *meio = new QVBoxLayout();
	meio->setSpacing(10);
	tela = new BWArraste(this);
	tela->SoOlhar(true);
	meio->addWidget(tela, 1);
	recado = new QLabel(this);
	recado->setObjectName("bwRecado");
	recado->setWordWrap(true);
	meio->addWidget(recado);
	tudo->addLayout(meio, 1);

	QWidget *direita = new QWidget(this);
	direita->setObjectName("bwLado");
	direita->setAttribute(Qt::WA_StyledBackground, true);
	direita->setFixedWidth(372);
	QVBoxLayout *colunaD = new QVBoxLayout(direita);
	colunaD->setContentsMargins(12, 10, 12, 12);
	colunaD->setSpacing(8);
	titulo = new QLabel(direita);
	titulo->setObjectName("bwTituloDaTela");
	colunaD->addWidget(titulo);
	const auto parte = [direita, colunaD](const char *texto) {
		QLabel *r = new QLabel(T(texto), direita);
		r->setObjectName("bwParte");
		colunaD->addWidget(r);
	};
	parte("O que este número põe por cima");
	oQue = new QComboBox(direita);
	oQue->setAccessibleName(T("O que entra neste número"));
	oQue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	colunaD->addWidget(oQue);
	editar = new QPushButton(direita);
	colunaD->addWidget(editar);
	parte("Como entra e sai");
	entrada = new BWEntradaPainel(direita);
	colunaD->addWidget(entrada);
	colunaD->addStretch(1);
	/* dono, 28/12: aqui se configura. Pôr no ar é tocando no número, na mesa. */
	QHBoxLayout *acoes = new QHBoxLayout();
	acoes->setSpacing(8);
	ver = new QPushButton(T("PREVIEW"), direita);
	ver->setObjectName("bwAoVivo");
	ver->setToolTip(T("Mostra na telinha como entra, como fica e como sai. Não vai para o ar."));
	salvar = new QPushButton(T("SALVAR"), direita);
	salvar->setObjectName("bwAoVivo");
	salvar->setToolTip(T("Guarda os oito números com o evento"));
	acoes->addWidget(ver, 1);
	acoes->addWidget(salvar, 1);
	colunaD->addLayout(acoes);
	tudo->addWidget(direita);

	connect(oQue, &QComboBox::activated, this, [this](int i) {
		const QString chave = oQue->itemData(i).toString();
		QString porque;
		bool deu = false;
		if (chave.startsWith("f:")) {
			OBSSourceAutoRelease fonte = obs_get_source_by_uuid(QT_TO_UTF8(chave.mid(2)));
			deu = fonte && BWOverlay::PorNaCasa(escolhido, BWOverlay::Fonte, fonte, &porque);
		} else {
			deu = BWOverlay::PorNaCasa(escolhido, chave.toInt(), nullptr, &porque);
		}
		if (!deu && !porque.isEmpty()) {
			Dizer(porque);
		}
		Atualizar();
	});
	connect(editar, &QPushButton::clicked, this, [this]() {
		if (aoEditar) {
			aoEditar(BWOverlay::LerCasa(escolhido).tipo);
		}
	});
	connect(entrada, &BWEntradaPainel::Mudou, this,
		[this](const BWEntrada &e, const BWEntrada &s, int quantos) { BWOverlay::Acertar(escolhido, e, s, quantos); });
	ensaio = new BWPorta(BWPorta::kSemSaida, this);
	fimDoEnsaio = new QTimer(this);
	fimDoEnsaio->setSingleShot(true);
	connect(fimDoEnsaio, &QTimer::timeout, this, [this]() { ensaio->Tirar(BWOverlay::LerCasa(escolhido).sai); });
	connect(ensaio, &BWPorta::Saiu, this, [this]() {
		/* a cópia do vídeo volta a ficar parada no primeiro quadro */
		if (obs_source_t *dela = copia ? obs_scene_get_source(copia) : nullptr) {
			if (BWTocador::Ler(dela).tocando) {
				BWTocador::TocarPausar(dela);
			}
			BWTocador::IrPara(dela, 0);
		}
		Atualizar();
	});
	connect(ver, &QPushButton::clicked, this, &BWOverlayTela::Prever);
	connect(salvar, &QPushButton::clicked, this, [this]() {
		obs_frontend_save();
		blog(LOG_INFO, "[BW overlay] SALVAR: os oito numeros foram guardados com o evento");
		Dizer(T("Salvo. Para pôr no ar, toque no %1 na mesa.").arg(escolhido));
	});
	connect(zerar, &QPushButton::clicked, this, [this]() {
		const int ficaram = BWOverlay::Zerar();
		Dizer(ficaram ? T("Números esvaziados. O que está no ar ficou (%1).").arg(ficaram) : T("Os oito números estão vazios."));
	});
	connect(desfazer, &QPushButton::clicked, this, [this]() {
		BWOverlay::Desfazer();
		Dizer(T("Os números voltaram como estavam."));
	});
	if (BWOverlay::Sinais()) {
		connect(BWOverlay::Sinais(), &BWOverlaySinais::Mudou, this, &BWOverlayTela::Atualizar);
	}
	relogio = new QTimer(this);
	relogio->setInterval(500);
	connect(relogio, &QTimer::timeout, this, &BWOverlayTela::Atualizar);
}

/* arrastar um número sobre outro muda a ordem */
bool BWOverlayTela::eventFilter(QObject *alvo, QEvent *evento)
{
	int n = 0;
	for (int i = 0; i < 8; i++) {
		n = linhas[i] == alvo ? i + 1 : n;
	}
	if (!n) {
		return QWidget::eventFilter(alvo, evento);
	}
	if (evento->type() == QEvent::MouseButtonPress) {
		QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
		levando = rato->button() == Qt::LeftButton ? n : 0;
		levou = false;
		pegou = rato->globalPosition().toPoint();
	} else if (evento->type() == QEvent::MouseMove && levando) {
		QMouseEvent *rato = static_cast<QMouseEvent *>(evento);
		const QPoint agora = rato->globalPosition().toPoint();
		if (!levou && (agora - pegou).manhattanLength() < QApplication::startDragDistance()) {
			return false;
		}
		levou = true;
		static_cast<QWidget *>(alvo)->setCursor(Qt::ClosedHandCursor);
		for (int i = 0; i < 8; i++) {
			const QRect r(linhas[i]->mapToGlobal(QPoint(0, 0)), linhas[i]->size());
			if (i + 1 != levando && agora.y() >= r.top() && agora.y() <= r.bottom()) {
				QString porque;
				if (BWOverlay::Mover(levando, i + 1, &porque)) {
					/* quem segura o rato é o botão em que ele apertou: os movimentos continuam chegando por ele */
					const int de = levando;
					levando = i + 1;
					escolhido = escolhido == de ? levando : escolhido;
					Atualizar();
				} else if (!porque.isEmpty()) {
					Dizer(porque);
					levando = 0;
				}
				break;
			}
		}
		return true;
	} else if (evento->type() == QEvent::MouseButtonRelease && levando) {
		const bool arrastou = levou;
		levando = 0;
		levou = false;
		static_cast<QWidget *>(alvo)->unsetCursor();
		if (arrastou) {
			static_cast<QPushButton *>(alvo)->setDown(false);
			Atualizar();
			return true;
		}
	}
	return QWidget::eventFilter(alvo, evento);
}

void BWOverlayTela::Dizer(const QString &texto)
{
	recado->setProperty("fixo", texto);
	Atualizar();
	QTimer::singleShot(5000, this, [this, texto]() {
		if (recado->property("fixo").toString() == texto) {
			recado->setProperty("fixo", QString());
			Atualizar();
		}
	});
}

void BWOverlayTela::Escolher(int numero)
{
	if (escolhido != std::clamp(numero, 1, 8)) {
		PararPreview();
	}
	escolhido = std::clamp(numero, 1, 8);
	Atualizar();
}

void BWOverlayTela::Abrir()
{
	aberta = true;
	Atualizar();
	relogio->start();
	blog(LOG_INFO, "[BW overlay] tela Configurar overlay aberta");
}

void BWOverlayTela::Fechar()
{
	aberta = false;
	relogio->stop();
	PararPreview();
	tela->DefinirImagens({});
	copia = nullptr;
	daCopia.clear();
}

OBSSource BWOverlayTela::ImagemPara(int numero)
{
	OBSSource fonte = BWOverlay::ImagemDa(numero);
	if (numero != escolhido || !fonte || BWOverlay::LerCasa(numero).tipo != BWOverlay::Fonte || BWOverlay::NoAr(numero)) {
		return fonte;
	}
	const BWTocador::Estado midia = BWTocador::Ler(fonte);
	if (!midia.midia || midia.noAr) {
		return fonte;
	}
	const QString uuid = QT_UTF8(obs_source_get_uuid(fonte));
	if (daCopia != uuid || !copia) {
		copia = BWTocador::CriarEnsaio(fonte, true);
		daCopia = uuid;
		if (copia) {
			BWTocador::IrPara(obs_scene_get_source(copia), 0);
		}
	}
	return copia ? OBSSource(obs_scene_get_source(copia)) : fonte;
}

void BWOverlayTela::PararPreview()
{
	fimDoEnsaio->stop();
	if (ensaio->NaTela()) {
		tela->DefinirImagens({});
		ensaio->Soltar();
	}
}

void BWOverlayTela::Prever()
{
	if (ensaio->NoAr()) { /* tocar de novo: sai do jeito escolhido */
		fimDoEnsaio->stop();
		ensaio->Tirar(BWOverlay::LerCasa(escolhido).sai);
		Atualizar();
		return;
	}
	PararPreview();
	const OBSSource imagem = ImagemPara(escolhido);
	if (!imagem) {
		return;
	}
	const BWOverlay::Casa casa = BWOverlay::LerCasa(escolhido);
	if (copia && imagem.Get() == obs_scene_get_source(copia)) {
		BWTocador::IrPara(imagem, 0);
		if (!BWTocador::Ler(imagem).tocando) {
			BWTocador::TocarPausar(imagem);
		}
	}
	ensaio->Por(imagem, casa.entra, BWOverlay::OndeFica(escolhido));
	fimDoEnsaio->start(casa.entra.ms + (casa.segundos ? std::min(casa.segundos, 10) * 1000 : 4000));
	blog(LOG_INFO, "[BW overlay] PREVIEW do numero %d na telinha (nada foi para o ar)", escolhido);
	Atualizar();
}

void BWOverlayTela::Atualizar()
{
	if (!aberta || acertando) {
		return;
	}
	acertando = true;
	std::vector<OBSSource> imagens;
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	imagens.push_back(doAr.Get());
	std::vector<BWArraste::Peca> pecas;
	int marca = -1;
	bool algum = false;
	for (int n = 1; n <= 8; n++) {
		const bool tem = BWOverlay::Ocupada(n), ar = BWOverlay::NoAr(n);
		const BWOverlay::Casa casa = BWOverlay::LerCasa(n);
		algum = algum || tem;
		const QString nome = tem ? BWOverlay::NomeDaCasa(n) : T("Vazio");
		const QString baixo = ar ? T("NO AR") : (tem ? (casa.segundos ? T("sai sozinho em %1 s").arg(casa.segundos) : T("pronto")) : T("escolha o que entra"));
		QPushButton *linha = linhas[n - 1];
		const QString texto = QString("%1   %2\n      %3").arg(n).arg(QFontMetrics(linha->font()).elidedText(nome, Qt::ElideRight, 170), baixo);
		if (linha->text() != texto) {
			linha->setText(texto);
		}
		linha->setAccessibleName(T("Overlay %1: %2; %3").arg(n).arg(nome, baixo));
		linha->setChecked(n == escolhido);
		PorPropriedade(linha, "ar", ar);
		olhos[n - 1]->setEnabled(tem && n != escolhido);
		if (tem && (n == escolhido || ar || olhos[n - 1]->isChecked())) {
			imagens.push_back(n == escolhido && ensaio->NaTela() ? ensaio->Imagem() : ImagemPara(n));
		}
	}
	tela->DefinirImagens(imagens);

	const BWOverlay::Casa casa = BWOverlay::LerCasa(escolhido);
	const bool tem = BWOverlay::Ocupada(escolhido), ar = BWOverlay::NoAr(escolhido);
	titulo->setText(T("Número %1").arg(escolhido));
	if (!oQue->view()->isVisible()) {
		QStringList nomes, chaves;
		const auto poe = [&](const QString &nome, const QString &chave) {
			nomes << nome;
			chaves << chave;
		};
		poe(T("Vazio"), QString::number(BWOverlay::Vazio));
		for (int t : {BWOverlay::Nome, BWOverlay::Logo, BWOverlay::Crono, BWOverlay::Pip}) {
			const int dono = BWOverlay::NumeroDaPeca(t);
			poe(BWOverlay::NomeDoTipo(t) + (dono && dono != escolhido ? T(" (está no %1)").arg(dono) : QString()), QString::number(t));
		}
		int atual = tem && casa.tipo != BWOverlay::Fonte ? int(chaves.indexOf(QString::number(casa.tipo))) : 0;
		OBSSource minha = BWOverlay::FonteDo(escolhido);
		for (const OBSSource &f : BWCena::FontesDaMesa()) {
			const int dono = BWOverlay::NumeroDa(f);
			if (minha && f.Get() == minha.Get()) {
				atual = int(nomes.size());
			}
			poe(T("Input: %1").arg(QT_UTF8(obs_source_get_name(f))) + (dono && dono != escolhido ? T(" (está no %1)").arg(dono) : QString()),
			    QString("f:") + QT_UTF8(obs_source_get_uuid(f)));
		}
		if (oQue->property("retrato").toStringList() != nomes + chaves) {
			oQue->setProperty("retrato", QStringList(nomes + chaves));
			oQue->clear();
			for (int i = 0; i < nomes.size(); i++) {
				oQue->addItem(nomes[i], chaves[i]);
			}
		}
		oQue->setCurrentIndex(atual);
	}
	oQue->setEnabled(!ar);
	oQue->setToolTip(ar ? T("Está no ar. Tire do ar antes de trocar.") : QString());
	const char *rotulos[] = {"", "", "Editar os nomes no GC", "Editar o logo no GC", "Editar o cronômetro", "Editar o PIP"};
	const bool peca = tem && casa.tipo >= BWOverlay::Nome;
	editar->setVisible(peca);
	if (peca) {
		editar->setText(T(rotulos[casa.tipo]));
	}
	entrada->Por(casa.entra, casa.sai, casa.segundos);
	entrada->setEnabled(tem);
	ver->setEnabled(tem && !ar);
	ver->setText(ensaio->NoAr() ? T("TIRAR PREVIEW") : T("PREVIEW"));
	zerar->setEnabled(algum);
	desfazer->setEnabled(BWOverlay::PodeDesfazer());
	QString frase = recado->property("fixo").toString();
	if (frase.isEmpty()) {
		frase = tem ? (ar ? T("O %1 está NO AR.").arg(escolhido) : T("A telinha mostra como vai ficar. Para pôr no ar, toque no %1 na mesa.").arg(escolhido))
			    : T("O %1 está vazio. Escolha ao lado o que ele põe por cima.").arg(escolhido);
	}
	if (recado->text() != frase) {
		recado->setText(frase);
		recado->setAccessibleName(frase);
	}
	PorPropriedade(recado, "ar", ar);
	acertando = false;
}
