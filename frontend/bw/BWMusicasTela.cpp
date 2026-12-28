/******************************************************************************
    BW Estúdio ao vivo: a janela da lista de áudio (ver BWMusicasTela.hpp).
******************************************************************************/
#include "BWMusicasTela.hpp"
#include "BWArquivos.hpp"
#include "BWJanela.hpp"
#include "BWMidia.hpp"
#include "BWMusicas.hpp"
#include "BWPecasDeSom.hpp"
#include "BWTocador.hpp"
#include "BWVideosTela.hpp"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}
const char *const kSons = "*.mp3 *.wav *.m4a *.aac *.ogg *.flac *.wma *.opus *.aif *.aiff";

void Trocar(QWidget *w, const char *qual, const QVariant &valor)
{
	if (w->property(qual) != valor) {
		w->setProperty(qual, valor);
		w->style()->unpolish(w);
		w->style()->polish(w);
	}
}
void Escrever(QLabel *l, const QString &texto)
{
	if (l->text() != texto) {
		l->setText(texto);
	}
}
QString NomeDe(const QString &arquivo)
{
	return QFileInfo(arquivo).completeBaseName();
}
} // namespace

BWMusicasTela::BWMusicasTela(QWidget *pai) : QWidget(pai)
{
	setObjectName("bwMusicasTela");
	setAttribute(Qt::WA_StyledBackground, true);
	/* música tocando não é imagem no ar: verde, e não o vermelho do NO AR */
	setStyleSheet(BWFolhaDaLista("bwMusicasTela") +
		      "#bwMusicasTela QLabel#vdSelo[noAr=\"true\"] { background: #1F7A4D; }"
		      "#bwMusicasTela #vdDoAr[noAr=\"true\"] { border-color: #1F7A4D; }"
		      "#bwMusicasTela #vdLinha[marca=\"ar\"] { border-color: #2FA36B; }"
		      "#bwMusicasTela QPushButton#vdSaiEm:checked { background: #FFB547; border-color: #FFB547; color: #06080D; }");
	setAcceptDrops(true);
	BWMusicas *m = BWMusicas::Motor();

	const auto botao = [this](const char *texto, const char *classe) {
		QPushButton *b = new QPushButton(T(texto), this);
		b->setObjectName(classe);
		b->setCursor(Qt::PointingHandCursor);
		b->setFocusPolicy(Qt::TabFocus);
		return b;
	};
	const auto rotulo = [this](const char *texto, const char *classe) {
		QLabel *l = new QLabel(T(texto), this);
		l->setObjectName(classe);
		return l;
	};

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(12);
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(12);
	topo->addWidget(rotulo("Lista de áudio", "vdTitulo"));
	QLabel *apoio = rotulo("Dois cliques tocam. Arraste para mudar a ordem", "vdApoio");
	topo->addWidget(apoio);
	topo->addStretch(1);
	QPushButton *adicionar = botao("Adicionar músicas", "vdAdicionar");
	topo->addWidget(adicionar);
	QHBoxLayout *lados = new QHBoxLayout();
	lados->setSpacing(6);
	topo->addLayout(lados);
	QPushButton *voltar = botao("Voltar para a mesa", "vdVoltar");
	topo->addWidget(voltar);
	coluna->addLayout(topo);
	connect(adicionar, &QPushButton::clicked, this, &BWMusicasTela::EscolherArquivos);
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });

	QWidget *ladoDaLista = new QWidget(this), *ladoDoSom = new QWidget(this);
	ladoDaLista->setMinimumWidth(420);
	QSplitter *corpo = BWDivisorDeLados(ladoDaLista, ladoDoSom, this);
	corpo->setStretchFactor(0, 60);
	corpo->setStretchFactor(1, 40);
	corpo->setSizes({600, 400});
	coluna->addWidget(corpo, 1);
	BWBotoesDosLados(T("Lista"), T("Som"), lados, this, [this, ladoDaLista, ladoDoSom, apoio, voltar](bool lista, bool som) {
		const bool tudo = lista && som;
		ladoDaLista->setVisible(lista);
		ladoDoSom->setVisible(som);
		apoio->setVisible(tudo);
		voltar->setVisible(tudo);
		menorLargura = tudo ? 900 : (lista ? 520 : 460);
		updateGeometry();
	});

	/* ----- esquerda: o que toca e a lista ----- */
	QVBoxLayout *esquerda = new QVBoxLayout(ladoDaLista);
	esquerda->setContentsMargins(0, 0, 0, 0);
	esquerda->setSpacing(8);
	caixa = new QWidget(this);
	caixa->setObjectName("vdDoAr");
	caixa->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *naCaixa = new QVBoxLayout(caixa);
	naCaixa->setContentsMargins(14, 10, 14, 12);
	naCaixa->setSpacing(8);
	QHBoxLayout *linha1 = new QHBoxLayout();
	linha1->setSpacing(12);
	selo = rotulo("PARADA", "vdSelo");
	nome = rotulo("", "vdNome");
	depois = rotulo("", "vdRegra");
	falta = rotulo("", "vdFalta");
	for (QLabel *um : {nome, depois}) {
		um->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}
	QVBoxLayout *textos = new QVBoxLayout();
	textos->setSpacing(2);
	textos->addWidget(nome);
	textos->addWidget(depois);
	linha1->addWidget(selo, 0, Qt::AlignVCenter);
	linha1->addLayout(textos, 1);
	linha1->addWidget(falta);
	naCaixa->addLayout(linha1);
	trilho = new QSlider(Qt::Horizontal, caixa);
	trilho->setRange(0, 1000);
	trilho->setAccessibleName(T("Ponto da música"));
	connect(trilho, &QSlider::sliderPressed, this, [this]() { puxando = true; });
	connect(trilho, &QSlider::sliderReleased, this, [this, m]() {
		puxando = false;
		m->IrPara(m->DuracaoMs() * trilho->value() / 1000);
	});
	naCaixa->addWidget(trilho);
	QHBoxLayout *comandos = new QHBoxLayout();
	comandos->setSpacing(8);
	anterior = botao("Anterior", "vdOpcao");
	tocar = botao("Tocar", "vdForte");
	tocar->setMinimumWidth(92);
	proxima = botao("Próxima", "vdOpcao");
	baixar = botao("Baixar", "vdOpcao");
	baixar->setCheckable(true);
	baixar->setToolTip(T("Deixa a música baixinha para alguém falar. Toque de novo para voltar."));
	parar = botao("Baixar e parar", "vdOpcao");
	parar->setToolTip(T("O som desce em 3 segundos e para"));
	for (QPushButton *b : {anterior, tocar, proxima}) {
		comandos->addWidget(b);
	}
	comandos->addStretch(1);
	comandos->addWidget(baixar);
	comandos->addWidget(parar);
	naCaixa->addLayout(comandos);
	esquerda->addWidget(caixa);
	connect(anterior, &QPushButton::clicked, m, &BWMusicas::Anterior);
	connect(proxima, &QPushButton::clicked, m, &BWMusicas::Proxima);
	connect(parar, &QPushButton::clicked, m, &BWMusicas::BaixarEParar);
	connect(baixar, &QPushButton::clicked, m, &BWMusicas::Baixar);
	connect(tocar, &QPushButton::clicked, this, [this, m]() {
		m->TocarPausar();
		AvisarOnde();
	});

	rolagem = new QScrollArea(this);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	miolo = new QWidget(rolagem);
	miolo->setObjectName("vdMiolo");
	linhas = new QVBoxLayout(miolo);
	linhas->setContentsMargins(0, 0, 4, 0);
	linhas->setSpacing(6);
	vazia = rotulo("Lista vazia. Arraste as músicas para cá ou toque em Adicionar músicas.", "vdApoio");
	vazia->setWordWrap(true);
	linhas->addWidget(vazia);
	linhas->addStretch(1);
	ondeSolta = new QWidget(miolo);
	ondeSolta->setObjectName("vdSolta");
	ondeSolta->setAttribute(Qt::WA_StyledBackground, true);
	ondeSolta->hide();
	rolagem->setWidget(miolo);
	esquerda->addWidget(rolagem, 1);
	QHBoxLayout *acoes = new QHBoxLayout();
	acoes->setSpacing(8);
	subir = botao("Subir", "vdSubir");
	descer = botao("Descer", "vdDescer");
	tirar = botao("Tirar da lista", "vdTirar");
	tirar->setToolTip(T("O arquivo continua no computador"));
	for (QPushButton *b : {subir, descer, tirar}) {
		acoes->addWidget(b);
	}
	acoes->addStretch(1);
	esquerda->addLayout(acoes);
	const auto mover = [this, m](int passo) {
		const int de = escolhida, para = escolhida + passo;
		if (de >= 0 && para >= 0 && para < int(m->Lista().size())) {
			escolhida = para;
			m->MoverPara(de, para);
		}
	};
	connect(subir, &QPushButton::clicked, this, [mover]() { mover(-1); });
	connect(descer, &QPushButton::clicked, this, [mover]() { mover(1); });
	connect(tirar, &QPushButton::clicked, this, [this, m]() { m->Tirar(escolhida); });

	/* ----- direita: para onde vai, como troca, conferir ----- */
	QVBoxLayout *direita = new QVBoxLayout(ladoDoSom);
	direita->setContentsMargins(0, 0, 0, 0);
	direita->setSpacing(12);
	saiEm = new BWSaiEm([m]() { return m->Fonte(); }, this);
	direita->addWidget(saiEm);
	QWidget *como = new QWidget(this);
	como->setObjectName("vdCaixa");
	como->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout *noComo = new QVBoxLayout(como);
	noComo->setContentsMargins(14, 12, 14, 12);
	noComo->setSpacing(8);
	noComo->addWidget(rotulo("De uma música para a outra", "vdSecao"));
	QHBoxLayout *linhaFusao = new QHBoxLayout();
	linhaFusao->setSpacing(6);
	for (int s : {0, 2, 3, 5, 8}) {
		QPushButton *b = botao("", "vdOpcao");
		b->setText(s ? T("%1 s").arg(s) : T("Seco"));
		b->setAccessibleName(s ? T("Mistura de %1 segundos").arg(s) : T("Troca seca"));
		b->setToolTip(s ? T("Uma entra enquanto a outra sai, em %1 segundos").arg(s) : T("Uma acaba e a outra começa"));
		b->setCheckable(true);
		b->setProperty("ms", s * 1000);
		connect(b, &QPushButton::clicked, m, [m, s]() { m->DefinirFusao(s * 1000); });
		linhaFusao->addWidget(b);
		fusoes.push_back(b);
	}
	linhaFusao->addStretch(1);
	noComo->addLayout(linhaFusao);
	QHBoxLayout *linhaOrdem = new QHBoxLayout();
	linhaOrdem->setSpacing(6);
	repetir = botao("Repetir a lista", "vdOpcao");
	embaralhar = botao("Embaralhar", "vdOpcao");
	for (QPushButton *b : {repetir, embaralhar}) {
		b->setCheckable(true);
		linhaOrdem->addWidget(b);
	}
	linhaOrdem->addStretch(1);
	noComo->addLayout(linhaOrdem);
	connect(repetir, &QPushButton::clicked, m, &BWMusicas::DefinirRepetir);
	connect(embaralhar, &QPushButton::clicked, m, &BWMusicas::DefinirEmbaralhar);
	direita->addWidget(como);
	conferir = new BWConferir(false, this);
	connect(conferir, &BWConferir::Recado, this, &BWMusicasTela::Dizer);
	direita->addWidget(conferir);
	direita->addStretch(1);

	QWidget *rodape = new QWidget(this);
	rodape->setObjectName("vdRodape");
	rodape->setAttribute(Qt::WA_StyledBackground, true);
	rodape->setMinimumHeight(42);
	QHBoxLayout *pe = new QHBoxLayout(rodape);
	pe->setContentsMargins(16, 4, 16, 4);
	recado = rotulo("", "vdNome");
	recado->setWordWrap(true);
	pe->addWidget(recado);
	coluna->addWidget(rodape);

	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, &BWMusicasTela::Atualizar);
	connect(BWCapas::Motor(), &BWCapas::Pronta, this, [this](const QString &caminho) {
		for (BWLinhaDeVideo *linha : todas) {
			if (linha->Arquivo() == caminho) {
				linha->AcertarCapa();
			}
		}
	});
	connect(m, &BWMusicas::Mudou, this, [this]() {
		if (isVisible()) {
			Refazer();
		}
	});
	connect(m, &BWMusicas::Aviso, this, &BWMusicasTela::Dizer);
	hide();
}

void BWMusicasTela::Abrir()
{
	show();
	raise();
	BWMusicas *m = BWMusicas::Motor();
	if (escolhida < 0 || escolhida >= m->Lista().size()) {
		escolhida = m->Atual();
	}
	Dizer(T("A música continua tocando com esta janela fechada e não muda quando você corta as câmeras."));
	conferir->AcertarSaidas();
	Refazer();
	relogio->start();
}

void BWMusicasTela::Fechar()
{
	relogio->stop();
	conferir->Fechar();
	hide();
}

void BWMusicasTela::Dizer(const QString &texto)
{
	Escrever(recado, texto);
}

void BWMusicasTela::AvisarOnde()
{
	if (BWMusicas::Motor()->Tocando() && saiEm->SoGravaETransmite()) {
		Dizer(T("Tocando, mas não sai em nenhuma caixa daqui. Para o público ouvir, ligue OUT PA SOM em Sai em."));
	}
}

void BWMusicasTela::Refazer()
{
	BWMusicas *m = BWMusicas::Motor();
	const QStringList lista = m->Lista();
	escolhida = std::min(escolhida, int(lista.size()) - 1);
	if (escolhida < 0 && !lista.isEmpty()) {
		escolhida = 0;
	}
	if (int(todas.size()) != lista.size()) {
		for (BWLinhaDeVideo *linha : todas) {
			linhas->removeWidget(linha);
			linha->hide();
			linha->deleteLater();
		}
		todas.clear();
		for (int i = 0; i < lista.size(); i++) {
			BWLinhaDeVideo *linha = new BWLinhaDeVideo(i, miolo);
			linha->SemCapa();
			linhas->insertWidget(i + 1, linha);
			linha->show();
			connect(linha, &BWLinhaDeVideo::Tocada, this, &BWMusicasTela::Escolher);
			connect(linha, &BWLinhaDeVideo::DoisToques, this, [this, m](int qual) {
				m->Tocar(qual);
				if (m->Tocando()) {
					Dizer(T("Tocando %1.").arg(NomeDe(m->Lista().value(qual))));
				}
				AvisarOnde();
			});
			const auto destino = [this](int y) {
				int d = 0;
				while (d < int(todas.size()) && y > todas[size_t(d)]->geometry().center().y()) {
					d++;
				}
				return d; /* entra antes da linha d */
			};
			connect(linha, &BWLinhaDeVideo::Arrastando, this, [this, destino](int, int y) {
				const int d = destino(y);
				const int em = d < int(todas.size()) ? todas[size_t(d)]->y() - 5 : todas.back()->geometry().bottom() + 3;
				ondeSolta->setGeometry(0, std::max(0, em), miolo->width() - 4, 4);
				ondeSolta->show();
				ondeSolta->raise();
				rolagem->ensureVisible(0, y, 0, 60);
			});
			connect(
				linha, &BWLinhaDeVideo::Solta, this,
				[this, m, destino](int de, int y) {
					ondeSolta->hide();
					int d = destino(y);
					d = d > de ? d - 1 : d;
					if (d != de) {
						escolhida = d;
						m->MoverPara(de, d);
					}
				},
				Qt::QueuedConnection);
			todas.push_back(linha);
		}
	}
	vazia->setVisible(lista.isEmpty());
	for (int i = 0; i < lista.size(); i++) {
		todas[size_t(i)]->Definir(lista.at(i), QString(), QFileInfo::exists(lista.at(i)));
	}
	for (QPushButton *b : fusoes) {
		b->setChecked(b->property("ms").toInt() == m->FusaoMs());
	}
	repetir->setChecked(m->Repetir());
	embaralhar->setChecked(m->Embaralhar());
	saiEm->Acertar();
	const QString arquivo = escolhida >= 0 ? lista.at(escolhida) : QString();
	if (arquivo != conferindo) {
		conferindo = arquivo;
		conferir->Por(NomeDe(arquivo), arquivo.isEmpty() ? std::function<OBSSource()>() : [arquivo]() {
			return QFileInfo::exists(arquivo) ? BWVozes::Tocadora(arquivo, false, false) : OBSSource();
		});
	}
	Atualizar();
}

void BWMusicasTela::Escolher(int indice)
{
	if (indice != escolhida) {
		escolhida = indice;
		Refazer();
	}
}

void BWMusicasTela::Atualizar()
{
	BWMusicas *m = BWMusicas::Motor();
	const QStringList &lista = m->Lista();
	const int atual = m->Atual();
	const bool aberta = m->Tocando() || m->Pausada();
	Trocar(caixa, "noAr", m->Tocando());
	Trocar(selo, "noAr", m->Tocando());
	Escrever(selo, m->Tocando() ? T("TOCANDO") : (m->Pausada() ? T("PAUSADA") : T("PARADA")));
	Escrever(nome, atual >= 0 ? NomeDe(lista.value(atual)) : T("Nenhuma música na lista"));
	Escrever(depois, m->Seguinte() >= 0 ? T("Depois: %1").arg(NomeDe(lista.value(m->Seguinte())))
					    : (lista.isEmpty() ? QString() : T("É a última: depois, silêncio")));
	const qint64 total = m->DuracaoMs(), vai = m->PosicaoMs();
	Escrever(falta, aberta && total > 0 ? BWTocador::Relogio(total - vai + 500) : QString());
	trilho->setEnabled(aberta && total > 0);
	if (!puxando) {
		const QSignalBlocker quieto(trilho);
		trilho->setValue(aberta && total > 0 ? int(vai * 1000 / total) : 0);
	}
	const QString palavra = m->Tocando() ? T("Pausar") : T("Tocar");
	if (tocar->text() != palavra) {
		tocar->setText(palavra);
	}
	tocar->setAccessibleName(palavra + T(" a lista"));
	for (QPushButton *b : {anterior, tocar, proxima}) {
		b->setEnabled(!lista.isEmpty());
	}
	parar->setEnabled(aberta);
	baixar->setChecked(m->Baixa());
	for (int i = 0; i < int(todas.size()) && i < lista.size(); i++) {
		todas[size_t(i)]->Marcar(i == escolhida, aberta && i == atual, aberta && i == m->Seguinte() && i != atual);
	}
	subir->setEnabled(escolhida > 0);
	descer->setEnabled(escolhida >= 0 && escolhida + 1 < lista.size());
	tirar->setEnabled(escolhida >= 0);
}

void BWMusicasTela::Por(const QStringList &arquivos)
{
	QStringList boas;
	for (const QString &arquivo : arquivos) {
		if (BWMidia::TipoDoArquivo(arquivo) == BWMidia::Audio) {
			boas << arquivo;
		}
	}
	const int fora = int(arquivos.size() - boas.size());
	BWMusicas::Motor()->Adicionar(boas);
	QString texto = boas.size() == 1 ? T("1 música entrou na lista.") : T("%1 músicas entraram na lista.").arg(boas.size());
	if (fora) {
		texto += " " + T("Aqui só entram arquivos de som: %1 de fora.").arg(fora);
	}
	Dizer(texto);
}

/* sem travar o programa: a mesa continua funcionando por trás */
void BWMusicasTela::EscolherArquivos()
{
	QFileDialog *janela = new QFileDialog(window(), T("Escolher músicas"),
					      BWArquivos::UltimaPasta("musicas", QStandardPaths::writableLocation(QStandardPaths::MusicLocation)));
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFiles);
	janela->setNameFilters({T("Músicas e sons (%1)").arg(T(kSons)), T("Todos os arquivos (*)")});
	janela->setModal(false);
	connect(janela, &QFileDialog::filesSelected, this, [this](const QStringList &arquivos) {
		BWArquivos::Lembrar("musicas", arquivos.value(0));
		Por(arquivos);
	});
	janela->show();
}

void BWMusicasTela::dragEnterEvent(QDragEnterEvent *evento)
{
	if (evento->mimeData()->hasUrls()) {
		evento->acceptProposedAction();
	}
}

void BWMusicasTela::dropEvent(QDropEvent *evento)
{
	QStringList arquivos;
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile()) {
			arquivos << url.toLocalFile();
		}
	}
	evento->acceptProposedAction();
	Por(arquivos);
}
