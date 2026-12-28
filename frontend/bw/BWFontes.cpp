/******************************************************************************
    BW Estúdio ao vivo: tela Adicionar fonte. Veja BWFontes.hpp.
******************************************************************************/
#include "BWFontes.hpp"
#include "BWArquivos.hpp"
#include "BWCena.hpp"
#include "BWMesa.hpp"
#include "BWMidia.hpp"
#include "BWSom.hpp"

#include <obs-frontend-api.h>
#include <graphics/vec2.h>
#include <qt-wrappers.hpp>

#include <util/config-file.h>
#include <util/platform.h>

#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const int kMaximoDeLinhas = 24;
/* cada linha de janela abre uma captura para mostrar a imagem: de início, só as primeiras */
const int kJanelasDeInicio = 6;

/* A lista vem da propriedade da própria fonte do programa (a mesma da tela de montagem) */
std::vector<std::pair<QString, std::string>> ListaDaPropriedade(const char *tipo, const char *propriedade)
{
	std::vector<std::pair<QString, std::string>> saida;

	const char *id = obs_get_latest_input_type_id(tipo);
	if (!id) {
		return saida;
	}

	OBSSourceAutoRelease provisoria = obs_source_create_private(id, "bw-lista", nullptr);
	if (!provisoria) {
		return saida;
	}

	obs_properties_t *propriedades = obs_source_properties(provisoria);
	if (!propriedades) {
		return saida;
	}

	obs_property_t *lista = obs_properties_get(propriedades, propriedade);
	if (lista && obs_property_get_type(lista) == OBS_PROPERTY_LIST &&
	    obs_property_list_format(lista) == OBS_COMBO_FORMAT_STRING) {
		const size_t total = obs_property_list_item_count(lista);
		for (size_t i = 0; i < total; i++) {
			if (obs_property_list_item_disabled(lista, i)) {
				continue;
			}
			const char *nome = obs_property_list_item_name(lista, i);
			const char *valor = obs_property_list_item_string(lista, i);
			if (nome && *nome && valor && *valor) {
				saida.emplace_back(QT_UTF8(nome), std::string(valor));
			}
		}
	}

	obs_properties_destroy(propriedades);
	return saida;
}

QString NomeLivre(const QString &base)
{
	QString nome = base;
	for (int n = 2; n < 100; n++) {
		OBSSourceAutoRelease existente = obs_get_source_by_name(QT_TO_UTF8(nome));
		if (!existente) {
			break;
		}
		nome = QString("%1 %2").arg(base).arg(n);
	}
	return nome;
}
} // namespace

/* ------------------------------------------------------------------------- */

const char *const kEstiloDosBlocos = R"(
#bwAdicionar { background: #06080D; }
#bwAdicionar QLabel#fonteTitulo { font-size: 24px; font-weight: 600; }
#bwAdicionar QLabel#fonteApoio { color: #B4B8C2; font-size: 13px; }
#bwAdicionar #fonteBloco { background: #11141B; border-radius: 6px; }
#bwAdicionar #fonteBloco[qual="0"] { border-top: 3px solid #FFB547; }
#bwAdicionar #fonteBloco[qual="1"] { border-top: 3px solid #3FD0E0; }
#bwAdicionar #fonteBloco[qual="2"] { border-top: 3px solid #7FE0B0; }
#bwAdicionar #fonteBloco[qual="3"] { border-top: 3px solid #F5F1EA; }
#bwAdicionar QLabel#fonteBlocoNome { font-size: 18px; font-weight: 600; }
#bwAdicionar QLabel#fonteNome { font-size: 14px; font-weight: 600; }
#bwAdicionar QLabel#fonteDetalhe { color: #B4B8C2; font-size: 12px; }
#bwAdicionar QScrollArea, #bwAdicionar #fonteMiolo { background: transparent; border: none; }
#bwAdicionar #fonteCartao { background: transparent; }
#bwAdicionar #fonteCartao[cartao="true"] { background: #1A1F29; border-radius: 8px; }
#bwAdicionar #fonteQuadroDoSom { background: #06080D; border-radius: 4px; }
#bwAdicionar QPushButton { margin: 0; }
#bwAdicionar QPushButton#fonteAmpliar { background: transparent; border: 1px solid #4A5060; color: #B4B8C2; margin: 0; height: 26px; min-height: 26px; max-height: 26px; padding: 0 10px; font-size: 12px; }
#bwAdicionar QPushButton#fonteMais { background: transparent; border: 1px solid #4A5060; height: 34px; min-height: 34px; max-height: 34px; padding: 0 14px; }
#bwAdicionar QPushButton#fonteVoltar { background: transparent; border: 1px solid #4A5060; height: 40px; min-height: 40px; max-height: 40px; padding: 0 18px; font-size: 14px; }
#bwAdicionar QPushButton#fonteBotao {
	background: transparent; color: #FFB547; border: 1px solid #FFB547; padding: 0; font-size: 13px; font-weight: 700;
	height: 38px; min-height: 38px; max-height: 38px; min-width: 102px; max-width: 102px;
}
#bwAdicionar QPushButton#fonteBotao[naMesa="true"] { background: #FFB547; color: #06080D; }
#bwAdicionar QPushButton#fonteSom {
	background: transparent; border: 1px solid #4A5060; padding: 0; height: 38px; min-height: 38px; max-height: 38px; min-width: 96px; max-width: 96px;
}
#bwAdicionar QPushButton#fonteSom:checked { background: #F5F1EA; color: #06080D; border-color: #F5F1EA; }
#bwAdicionar QPushButton:focus { border-color: #3FD0E0; }
#bwAdicionar #fonteRodape { background: #11141B; border-radius: 6px; }
#bwAdicionar QLabel#fonteRecado { font-size: 15px; font-weight: 500; }
#bwAdicionar QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
#bwAdicionar QScrollBar::handle:vertical { background: #3A404D; border-radius: 4px; min-height: 28px; }
#bwAdicionar QScrollBar::add-line:vertical, #bwAdicionar QScrollBar::sub-line:vertical { height: 0; }
)";

const char *const kFrase = "Tocar em Adicionar põe o input na mesa. Nada vai para o ar sozinho.";

/* O programa tem seis canais de som geral: 1 e 2 são o som do computador, 3 a 6 são entradas. São eles que o
 * evento guarda sozinho, com volume, mudo e rotas. */
const int kPrimeiroCanalDeEntrada = 3;
const int kUltimoCanalDeEntrada = 6;

BWAdicionarFonte::BWAdicionarFonte(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwAdicionar");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstiloDosBlocos);
	setAcceptDrops(true);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(14);

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(14);
	QLabel *titulo = new QLabel(T("Adicionar input"), this);
	titulo->setObjectName("fonteTitulo");
	QLabel *apoio = new QLabel(T("Arraste arquivos para qualquer lugar desta tela"), this);
	apoio->setObjectName("fonteApoio");
	QPushButton *voltar = new QPushButton(T("Voltar para a mesa"), this);
	voltar->setObjectName("fonteVoltar");
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	topo->addWidget(titulo);
	topo->addWidget(apoio);
	topo->addStretch(1);
	topo->addWidget(voltar);
	coluna->addLayout(topo);

	QGridLayout *grade = gradeDosBlocos = new QGridLayout();
	grade->setSpacing(16);
	static const struct {
		const char *nome;
		const char *apoio;
		const char *vazio;
		const char *mais;
	} textos[TotalDeBlocos] = {
		{"Câmeras e placas", "Ligadas neste computador",
		 "Nenhuma câmera ou placa encontrada. Confira o cabo e abra esta tela de novo.", ""},
		{"Telas e programas", "Com o som do programa, se você quiser", "Nenhuma tela ou janela encontrada.",
		 ""},
		{"Áudio", "Microfones, interfaces e mesas",
		 "Nenhum input de som encontrado. Confira o cabo e abra esta tela de novo.", ""},
		{"Mídia", "Vídeos, imagens e músicas",
		 "Nenhum arquivo ainda. Arraste para cá ou escolha no computador.", "Escolher arquivos do computador"},
	};
	for (int i = 0; i < TotalDeBlocos; i++) {
		QWidget *bloco = new QWidget(this);
		bloco->setObjectName("fonteBloco");
		bloco->setProperty("qual", QString::number(i));
		bloco->setAttribute(Qt::WA_StyledBackground, true);
		QVBoxLayout *dentro = new QVBoxLayout(bloco);
		dentro->setContentsMargins(16, 12, 10, 14);
		dentro->setSpacing(10);
		QHBoxLayout *cabeca = new QHBoxLayout();
		cabeca->setSpacing(12);
		QLabel *nome = new QLabel(T(textos[i].nome), bloco);
		nome->setObjectName("fonteBlocoNome");
		QLabel *explica = new QLabel(T(textos[i].apoio), bloco);
		explica->setObjectName("fonteApoio");
		cabeca->addWidget(nome);
		cabeca->addWidget(explica);
		cabeca->addStretch(1);
		Parte &parte = partes[i];
		parte.bloco = bloco;
		parte.ampliar = new QPushButton(T("Ampliar"), bloco);
		parte.ampliar->setObjectName("fonteAmpliar");
		parte.ampliar->setAccessibleName(T("Ampliar: %1").arg(T(textos[i].nome)));
		connect(parte.ampliar, &QPushButton::clicked, this, [this, i]() { Ampliar(ampliado == i ? -1 : i); });
		cabeca->addWidget(parte.ampliar);
		dentro->addLayout(cabeca);

		QScrollArea *rolagem = new QScrollArea(bloco);
		rolagem->setFrameShape(QFrame::NoFrame);
		rolagem->setWidgetResizable(true);
		rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		parte.miolo = new QWidget(rolagem);
		parte.miolo->setObjectName("fonteMiolo");
		parte.rolagem = rolagem;
		parte.linhas = new QGridLayout(parte.miolo);
		parte.linhas->setContentsMargins(0, 0, 6, 0);
		parte.linhas->setSpacing(12);
		parte.vazio = new QLabel(T(textos[i].vazio), parte.miolo);
		parte.vazio->setObjectName("fonteApoio");
		parte.vazio->setWordWrap(true);
		parte.linhas->addWidget(parte.vazio, 0, 0, 1, -1);
		rolagem->setWidget(parte.miolo);
		/* A miniatura ao vivo é uma janelinha do Windows. Só outra janela do Windows a corta na beirada: sem isto ela
		 * aparecia por cima do bloco de baixo (gravação do dono, 27/12 16h27). */
		rolagem->viewport()->setAttribute(Qt::WA_DontCreateNativeAncestors, true);
		rolagem->viewport()->setAttribute(Qt::WA_NativeWindow, true);
		/* e cada degrau entre ela e o bloco também: assim a janelinha anda junto com o cartão dela. Sem isto, no PC do dono (tela em
		 * 125%) a imagem de um programa aparecia na linha de outro (gravação de 28/12 19h05). */
		parte.miolo->setAttribute(Qt::WA_DontCreateNativeAncestors, true);
		parte.miolo->setAttribute(Qt::WA_NativeWindow, true);
		dentro->addWidget(rolagem, 1);

		QHBoxLayout *pe = new QHBoxLayout();
		parte.mais = new QPushButton(T(textos[i].mais), bloco);
		parte.mais->setObjectName("fonteMais");
		parte.mais->setVisible(i == Midia);
		pe->addWidget(parte.mais);
		pe->addStretch(1);
		dentro->addLayout(pe);
		grade->addWidget(bloco, i / 2, i % 2);
	}
	for (int i = 0; i < 2; i++) {
		grade->setRowStretch(i, 1);
		grade->setColumnStretch(i, 1);
	}
	coluna->addLayout(grade, 1);
	connect(partes[Cameras].mais, &QPushButton::clicked, this, [this]() {
		mostrarVirtuais = !mostrarVirtuais;
		Refazer(Cameras);
	});
	connect(partes[Telas].mais, &QPushButton::clicked, this, [this]() {
		todasAsJanelas = !todasAsJanelas;
		Refazer(Telas);
	});
	connect(partes[Midia].mais, &QPushButton::clicked, this, &BWAdicionarFonte::EscolherArquivo);

	QWidget *rodape = new QWidget(this);
	rodape->setObjectName("fonteRodape");
	rodape->setAttribute(Qt::WA_StyledBackground, true);
	rodape->setMinimumHeight(46);
	QHBoxLayout *linhaDoPe = new QHBoxLayout(rodape);
	linhaDoPe->setContentsMargins(16, 4, 10, 4);
	recado = new QLabel(T(kFrase), rodape);
	recado->setObjectName("fonteRecado");
	recado->setWordWrap(true);
	desfazer = new QPushButton(T("Desfazer"), rodape);
	desfazer->setObjectName("fonteMais");
	desfazer->hide();
	connect(desfazer, &QPushButton::clicked, this, &BWAdicionarFonte::Desfazer);
	linhaDoPe->addWidget(recado, 1);
	linhaDoPe->addWidget(desfazer);
	coluna->addWidget(rodape);

	tempoDeDesfazer = new QTimer(this);
	tempoDeDesfazer->setSingleShot(true);
	tempoDeDesfazer->setInterval(8000);
	connect(tempoDeDesfazer, &QTimer::timeout, this, [this]() {
		desfazer->hide();
		saiu = nullptr;
		somQueSaiu = nullptr;
	});

	tempoDosNiveis = new QTimer(this);
	tempoDosNiveis->setInterval(60);
	connect(tempoDosNiveis, &QTimer::timeout, this, [this]() {
		for (auto &linha : linhas) {
			if (linha->medicao) {
				for (int c = 0; c < 2; c++) {
					linha->niveis[c]->Definir(linha->medicao->pico[c].exchange(-96.0f));
				}
			}
		}
	});

	/* capa de vídeo fica pronta depois: acerta só a linha dela */
	connect(BWCapas::Motor(), &BWCapas::Pronta, this, [this](const QString &caminho) {
		for (auto &linha : linhas) {
			if (linha->capa && QT_UTF8(linha->item.chave.c_str()) == caminho) {
				Marcar(*linha);
			}
		}
	});

	/* a janela mudou de tamanho: as miniaturas são recolocadas (as janelinhas do Windows ficavam no lugar antigo) */
	tempoDasMiniaturas = new QTimer(this);
	tempoDasMiniaturas->setSingleShot(true);
	tempoDasMiniaturas->setInterval(150);
	connect(tempoDasMiniaturas, &QTimer::timeout, this, [this]() {
		for (auto &linha : linhas) {
			if (linha->video) {
				linha->video->hide();
				linha->video->show();
			}
		}
	});

	ultimaPasta = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	hide();
}

BWAdicionarFonte::~BWAdicionarFonte()
{
	for (int i = 0; i < TotalDeBlocos; i++) {
		Limpar(Bloco(i));
	}
}

void BWAdicionarFonte::Abrir()
{
	aberta = true;
	mostrarVirtuais = false;
	todasAsJanelas = false;
	show();
	raise();
	Dizer(T(kFrase));
	Ampliar(-1);
	/* Listar câmeras leva 1 a 2 s neste computador. A janela aparece antes, já no tamanho certo, e cada bloco enche na sua
	 * vez; as câmeras, que demoram mais, por último. */
	const quint64 vez = ++vezDaBusca;
	int espera = 30;
	for (const Bloco qual : {Midia, Telas, Audio, Cameras}) {
		Limpar(qual);
		partes[qual].vazio->setText(T("Procurando..."));
		partes[qual].vazio->show();
		QTimer::singleShot(espera, this, [this, vez, qual]() {
			if (aberta && vez == vezDaBusca) {
				Refazer(qual);
			}
		});
		espera += 60;
	}
	tempoDosNiveis->start();
}

/* Ao sair, as miniaturas soltam câmeras, telas, janelas e microfones que abriram só para mostrar */
void BWAdicionarFonte::Fechar()
{
	aberta = false;
	tempoDosNiveis->stop();
	tempoDeDesfazer->stop();
	desfazer->hide();
	saiu = nullptr;
	somQueSaiu = nullptr;
	for (int i = 0; i < TotalDeBlocos; i++) {
		Limpar(Bloco(i));
	}
	hide();
}

void BWAdicionarFonte::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	if (aberta) {
		if (ampliado >= 0) {
			QTimer::singleShot(0, this, [this]() {
				if (aberta && ampliado >= 0) {
					Arrumar(Bloco(ampliado));
				}
			});
		}
		tempoDasMiniaturas->start();
	}
}

void BWAdicionarFonte::Ampliar(int qual)
{
	ampliado = qual;
	for (int i = 0; i < TotalDeBlocos; i++) {
		const bool sozinho = i == qual;
		partes[i].bloco->setVisible(qual < 0 || sozinho);
		partes[i].ampliar->setText(sozinho ? T("Ver os quatro") : T("Ampliar"));
	}
	for (int i = 0; i < 2; i++) {
		gradeDosBlocos->setRowStretch(i, qual < 0 || qual / 2 == i ? 1 : 0);
		gradeDosBlocos->setColumnStretch(i, qual < 0 || qual % 2 == i ? 1 : 0);
	}
	for (int i = 0; i < TotalDeBlocos; i++) {
		Arrumar(Bloco(i));
	}
	if (aberta) {
		/* a largura de verdade só existe depois de o bloco ocupar a tela */
		QTimer::singleShot(0, this, [this]() {
			if (aberta && ampliado >= 0) {
				Arrumar(Bloco(ampliado));
			}
		});
		tempoDasMiniaturas->start();
	}
}

void BWAdicionarFonte::Arrumar(Bloco qual)
{
	Parte &parte = partes[qual];
	const bool mosaico = ampliado == qual;
	const int util = std::max(200, parte.rolagem->viewport()->width() - 8);
	/* som não tem imagem para ver: cartões mais estreitos */
	int colunas = mosaico ? std::clamp(util / (qual == Audio ? 280 : 400), 1, 6) : 1;
	/* janela baixa: cartões menores, para o nome e o botão aparecerem inteiros sem rolar */
	while (mosaico && qual != Audio && colunas < 6 && util / (colunas + 1) >= 250 &&
	       (util / colunas - 34) * 9 / 16 + 118 > parte.rolagem->viewport()->height()) {
		colunas++;
	}
	const int vao = mosaico ? 14 : 12, largura = (util - vao * (colunas - 1)) / colunas;
	parte.linhas->setSpacing(vao);
	for (auto &linha : linhas) {
		if (linha->bloco == qual) {
			parte.linhas->removeWidget(linha->quadro);
		}
	}
	for (int c = 0; c < 6; c++) {
		parte.linhas->setColumnStretch(c, c < colunas ? 1 : 0);
	}
	int n = 0;
	for (auto &linha : linhas) {
		if (linha->bloco == qual) {
			ArrumarLinha(*linha, mosaico, largura);
			parte.linhas->addWidget(linha->quadro, 1 + n / colunas, n % colunas);
			n++;
		}
	}
	for (int r = 0; r < parte.linhas->rowCount(); r++) {
		parte.linhas->setRowStretch(r, 0);
	}
	parte.linhas->setRowStretch(1 + (n + colunas - 1) / colunas, 1);
}

void BWAdicionarFonte::ArrumarLinha(Linha &linha, bool mosaico, int largura)
{
	const int folga = mosaico ? 10 : 0;
	linha.caixa->setDirection(mosaico ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
	linha.caixa->setContentsMargins(folga, folga, folga, folga);
	linha.caixa->setSpacing(mosaico ? 8 : 12);
	if (linha.quadro->property("cartao").toBool() != mosaico) {
		linha.quadro->setProperty("cartao", mosaico);
		linha.quadro->style()->unpolish(linha.quadro);
		linha.quadro->style()->polish(linha.quadro);
	}
	const int w = mosaico ? largura - 2 * folga : 100;
	const QSize imagem(w, mosaico ? (linha.bloco == Audio ? 56 : w * 9 / 16) : 56);
	QWidget *quadro = linha.video ? static_cast<QWidget *>(linha.video) : static_cast<QWidget *>(linha.capa);
	if (!quadro && linha.niveis[0]) {
		quadro = linha.niveis[0]->parentWidget();
	}
	if (quadro && quadro->size() != imagem) {
		quadro->setFixedSize(imagem);
	}
}

void BWAdicionarFonte::MesaMudou()
{
	if (!aberta) {
		return;
	}
	for (auto &linha : linhas) {
		if (linha->botao->property("naMesa").toBool() != NaMesa(linha->item)) {
			Marcar(*linha);
		}
	}
}

void BWAdicionarFonte::Dizer(const QString &texto, bool comDesfazer)
{
	recado->setText(texto);
	desfazer->setVisible(comDesfazer);
	if (comDesfazer) {
		tempoDeDesfazer->start();
	} else {
		tempoDeDesfazer->stop();
		saiu = nullptr;
		somQueSaiu = nullptr;
	}
}

void BWAdicionarFonte::Limpar(Bloco qual)
{
	for (auto it = linhas.begin(); it != linhas.end();) {
		Linha &linha = **it;
		if (linha.bloco != qual) {
			++it;
			continue;
		}
		if (linha.medidor) {
			obs_volmeter_remove_callback(linha.medidor, BWAdicionarFonte::Medido, linha.medicao.get());
			obs_volmeter_destroy(linha.medidor);
		}
		linha.ouvindo = nullptr;
		partes[qual].linhas->removeWidget(linha.quadro);
		linha.quadro->hide();
		linha.quadro->deleteLater();
		if (linha.video) {
			linha.video->DefinirFonteDona(nullptr);
		}
		it = linhas.erase(it);
	}
}

bool BWAdicionarFonte::CameraVirtual(const QString &nome, const QString &caminho)
{
	/* placa de verdade com nome de programa: a marca manda */
	static const QRegularExpression placas(
		"blackmagic|decklink|intensity|ultrastudio|magewell|avermedia|elgato (hd|4k|cam|game)|aja ",
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression virtuais(
		"virtual|\\bndi\\b|newtek|\\bobs\\b|vmix|manycam|xsplit|snap camera|droidcam|iriun|epoccam|"
		"ivcam|camo|streamlabs|unity video|nvidia broadcast|mmhmm",
		QRegularExpression::CaseInsensitiveOption);
	if (placas.match(nome).hasMatch()) {
		return false;
	}
	return virtuais.match(nome).hasMatch() || caminho.contains("@device:sw:", Qt::CaseInsensitive) ||
	       caminho.contains("root#", Qt::CaseInsensitive);
}

std::vector<BWAdicionarFonte::Item> BWAdicionarFonte::Listar(Bloco qual, int &escondidos)
{
	std::vector<Item> itens;
	escondidos = 0;

	if (qual == Cameras) {
		for (auto &par : ListaDaPropriedade("dshow_input", "video_device_id")) {
			const Item item = {par.first, T("Câmera ou placa de captura"), "dshow_input", par.second,
					   "video_device_id"};
			if (CameraVirtual(par.first, QT_UTF8(par.second.c_str()))) {
				escondidos++;
				/* a que já está na mesa aparece sempre: escondida, pareceria que sumiu */
				if (!mostrarVirtuais && !CenaDaMesa(item)) {
					continue;
				}
				itens.push_back(item);
				itens.back().detalhe = T("Câmera virtual, de outro programa");
			} else {
				itens.push_back(item);
			}
		}
	} else if (qual == Telas) {
		/* Nomes de operador, não os do sistema: "Tela 1 (principal)" e o nome do programa da janela.
		 * O nome comprido do sistema vai para a linha de baixo e para a dica. */
		int numeroDaTela = 0;
		for (auto &par : ListaDaPropriedade("monitor_capture", "monitor_id")) {
			numeroDaTela++;
			/* a tela principal do Windows é sempre a que começa no ponto 0,0 */
			const bool principal = par.first.contains(QStringLiteral("@ 0,0"));
			const QRegularExpressionMatch tamanho =
				QRegularExpression(QStringLiteral("(\\d+)x(\\d+)")).match(par.first);
			const QString nome = principal ? T("Tela %1 (principal)").arg(numeroDaTela)
						       : T("Tela %1").arg(numeroDaTela);
			const QString detalhe = tamanho.hasMatch() ? T("Tela inteira, %1").arg(tamanho.captured(0))
								   : T("Tela inteira");
			itens.push_back({nome, detalhe, "monitor_capture", par.second, "monitor_id"});
		}
		int janelas = 0;
		for (auto &par : ListaDaPropriedade("window_capture", "window")) {
			/* a janela do próprio programa não entra: daria imagem dentro da imagem */
			if (par.second.find("bw-estudio.exe") != std::string::npos) {
				continue;
			}
			/* a lista vem como "[programa.exe]: título da janela" */
			const QRegularExpressionMatch partesDoNome =
				QRegularExpression(QStringLiteral("^\\[(.+?)(\\.exe)?\\]:\\s*(.*)$"),
						   QRegularExpression::CaseInsensitiveOption)
					.match(par.first);
			QString nome = par.first;
			QString detalhe = T("Só a janela");
			if (partesDoNome.hasMatch() && !partesDoNome.captured(1).isEmpty()) {
				nome = partesDoNome.captured(1);
				nome[0] = nome[0].toUpper();
				if (!partesDoNome.captured(3).isEmpty()) {
					detalhe = T("Janela: %1").arg(partesDoNome.captured(3));
				}
			}
			const Item item = {nome, detalhe, "window_capture", par.second, "window"};
			janelas++;
			if (!todasAsJanelas && janelas > kJanelasDeInicio && !CenaDaMesa(item)) {
				escondidos++;
				continue;
			}
			itens.push_back(item);
		}
	} else if (qual == Audio) {
		for (auto &par : ListaDaPropriedade("wasapi_input_capture", "device_id")) {
			const bool padrao = par.second == "default";
			itens.push_back(
				{padrao ? T("Entrada padrão do Windows") : par.first,
				 padrao ? T("A que estiver escolhida no Windows") : T("Entra aberta em qualquer cena"),
				 "wasapi_input_capture", par.second, "device_id"});
		}
	} else {
		/* o que já está na mesa vem primeiro; depois, os últimos arquivos usados neste computador */
		QStringList vistos;
		const auto por = [&](const QString &arquivo) {
			const BWMidia::Tipo tipo = BWMidia::TipoDoArquivo(arquivo);
			if (tipo == BWMidia::Nenhum || vistos.contains(arquivo, Qt::CaseInsensitive)) {
				return;
			}
			vistos << arquivo;
			const bool imagem = tipo == BWMidia::Imagem;
			itens.push_back({QFileInfo(arquivo).completeBaseName(), BWMidia::NomeDoTipo(tipo),
					 imagem ? "image_source" : "ffmpeg_source", std::string(QT_TO_UTF8(arquivo)),
					 imagem ? "file" : "local_file"});
		};
		obs_frontend_source_list cenas = {};
		obs_frontend_get_scenes(&cenas);
		for (size_t i = 0; i < cenas.sources.num; i++) {
			OBSDataAutoRelease guardado = obs_source_get_private_settings(cenas.sources.array[i]);
			const std::string tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
			if (tipo == "ffmpeg_source" || tipo == "image_source") {
				por(QT_UTF8(obs_data_get_string(guardado, "bw_fonte_chave")));
			}
		}
		obs_frontend_source_list_free(&cenas);
		for (const QString &arquivo : Recentes()) {
			if (QFileInfo::exists(arquivo)) {
				por(arquivo);
			}
		}
	}

	if (int(itens.size()) > kMaximoDeLinhas) {
		itens.resize(size_t(kMaximoDeLinhas));
	}
	return itens;
}

/* a janela é identificada por "título:classe:programa.exe"; o programa é o último pedaço */
QString BWAdicionarFonte::ProgramaDaJanela(const char *janela)
{
	QString texto = QString::fromUtf8(janela ? janela : "");
	const int corte = int(texto.lastIndexOf(':'));
	QString programa = corte >= 0 ? texto.mid(corte + 1) : texto;
	programa.replace("#3A", ":").replace("#22", "#");
	if (programa.endsWith(".exe", Qt::CaseInsensitive)) {
		programa.chop(4);
	}
	return programa.toLower();
}

QString BWAdicionarFonte::SomDoProgramaJaEntraPor(obs_source_t *menosEsta, const char *janela)
{
	struct Procura {
		obs_source_t *menosEsta;
		QString programa;
		QString achada;
	} procura = {menosEsta, ProgramaDaJanela(janela), QString()};
	if (procura.programa.isEmpty()) {
		return QString();
	}

	obs_enum_sources(
		[](void *dados, obs_source_t *fonte) {
			Procura *p = static_cast<Procura *>(dados);
			const char *tipo = obs_source_get_unversioned_id(fonte);
			if (fonte == p->menosEsta || obs_source_removed(fonte) || !tipo ||
			    strcmp(tipo, "window_capture") != 0) {
				return true;
			}
			OBSDataAutoRelease ajustes = obs_source_get_settings(fonte);
			if (obs_data_get_bool(ajustes, "capture_audio") &&
			    ProgramaDaJanela(obs_data_get_string(ajustes, "window")) == p->programa) {
				p->achada = QString::fromUtf8(obs_source_get_name(fonte));
				return false;
			}
			return true;
		},
		&procura);
	return procura.achada;
}

OBSData BWAdicionarFonte::Ajustes(const Item &item)
{
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_string(ajustes, item.campo.c_str(), item.chave.c_str());

	if (item.tipo == "ffmpeg_source") {
		/* vídeo toca do começo na hora em que entra no ar, e não fica repetindo */
		obs_data_set_bool(ajustes, "is_local_file", true);
		obs_data_set_bool(ajustes, "looping", false);
		obs_data_set_bool(ajustes, "restart_on_activate", true);
	}

	return OBSData(ajustes.Get());
}

/* A cena criada pela mesa leva, nos dados guardados dela, de qual aparelho ou arquivo veio */
OBSSource BWAdicionarFonte::CenaDaMesa(const Item &item)
{
	OBSSource achada;

	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	for (size_t i = 0; i < cenas.sources.num && !achada; i++) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(cenas.sources.array[i]);
		if (item.tipo == obs_data_get_string(guardado, "bw_fonte_tipo") &&
		    item.chave == obs_data_get_string(guardado, "bw_fonte_chave")) {
			achada = cenas.sources.array[i];
		}
	}
	obs_frontend_source_list_free(&cenas);

	return achada;
}

void BWAdicionarFonte::Refazer(Bloco qual)
{
	Limpar(qual);
	int escondidos = 0;
	const std::vector<Item> itens = Listar(qual, escondidos);
	for (const Item &item : itens) {
		CriarLinha(qual, item);
	}
	Arrumar(qual);
	Parte &parte = partes[qual];
	static const char *const vazios[TotalDeBlocos] = {
		"Nenhuma câmera ou placa encontrada. Confira o cabo e abra esta tela de novo.", "Nenhuma tela ou janela encontrada.",
		"Nenhum input de som encontrado. Confira o cabo e abra esta tela de novo.",
		"Nenhum arquivo ainda. Arraste para cá ou escolha no computador."};
	parte.vazio->setText(T(vazios[qual]));
	parte.vazio->setVisible(itens.empty());
	if (qual == Cameras) {
		parte.mais->setVisible(escondidos > 0);
		parte.mais->setText(mostrarVirtuais ? T("Esconder as câmeras virtuais")
						    : T("Mostrar câmeras virtuais (%1)").arg(escondidos));
	} else if (qual == Telas) {
		parte.mais->setVisible(escondidos > 0 || todasAsJanelas);
		parte.mais->setText(todasAsJanelas ? T("Mostrar menos")
						   : T("Ver todas as janelas (mais %1)").arg(escondidos));
	}
	blog(LOG_INFO, "[BW fontes] bloco %d: %d itens, %d recolhidos", int(qual), int(itens.size()), escondidos);
}

BWAdicionarFonte::Linha *BWAdicionarFonte::Achar(const std::string &tipo, const std::string &chave)
{
	for (auto &linha : linhas) {
		if (linha->item.tipo == tipo && linha->item.chave == chave) {
			return linha.get();
		}
	}
	return nullptr;
}

void BWAdicionarFonte::CriarLinha(Bloco bloco, const Item &item)
{
	auto nova = std::make_unique<Linha>();
	Linha &linha = *nova;
	linha.item = item;
	linha.bloco = bloco;
	linha.quadro = new QWidget(partes[bloco].miolo);
	linha.quadro->setObjectName("fonteCartao");
	linha.quadro->setAttribute(Qt::WA_DontCreateNativeAncestors, true);
	linha.quadro->setAttribute(Qt::WA_NativeWindow, true);
	linha.quadro->setAttribute(Qt::WA_StyledBackground, true);
	QBoxLayout *caixa = new QBoxLayout(QBoxLayout::LeftToRight, linha.quadro);
	linha.caixa = caixa;
	caixa->setContentsMargins(0, 0, 0, 0);
	caixa->setSpacing(12);

	if (bloco == Audio) {
		QWidget *quadro = new QWidget(linha.quadro);
		quadro->setObjectName("fonteQuadroDoSom");
		quadro->setAttribute(Qt::WA_StyledBackground, true);
		quadro->setFixedSize(100, 56);
		QVBoxLayout *barras = new QVBoxLayout(quadro);
		barras->setContentsMargins(10, 16, 10, 16);
		barras->setSpacing(7);
		for (BWNivel *&nivel : linha.niveis) {
			nivel = new BWNivel(quadro);
			nivel->setAccessibleName(T("Nível de %1").arg(item.nome));
			barras->addWidget(nivel);
		}
		caixa->addWidget(quadro);
		linha.medicao = std::make_unique<Medicao>();
	} else if (bloco == Midia) {
		linha.capa = new BWCapa(linha.quadro);
		linha.capa->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		linha.capa->setFixedSize(100, 56);
		caixa->addWidget(linha.capa);
	} else {
		linha.video = new BWVideo(BWVideo::Tipo::Miniatura, linha.quadro);
		/* o BWVideo nasce sem medida própria: sem isto a coluna dele fica com largura zero e cobre o nome */
		linha.video->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		linha.video->setFixedSize(100, 56);
		caixa->addWidget(linha.video);
	}

	QVBoxLayout *textos = new QVBoxLayout();
	textos->setSpacing(1);
	QLabel *nome = new QLabel(item.nome, linha.quadro);
	nome->setObjectName("fonteNome");
	nome->setToolTip(item.nome);
	nome->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	QLabel *detalhe = new QLabel(item.detalhe, linha.quadro);
	detalhe->setObjectName("fonteDetalhe");
	detalhe->setToolTip(item.detalhe);
	detalhe->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	textos->addStretch(1);
	textos->addWidget(nome);
	textos->addWidget(detalhe);
	textos->addStretch(1);
	caixa->addLayout(textos, 1);
	QHBoxLayout *acoes = new QHBoxLayout();
	acoes->setSpacing(12);
	caixa->addLayout(acoes);

	if (item.tipo == "window_capture") {
		linha.som = new QPushButton(linha.quadro);
		linha.som->setObjectName("fonteSom");
		linha.som->setCheckable(true);
		/* duas janelas do mesmo programa trariam o mesmo som duas vezes: a segunda nasce sem */
		const QString outra = SomDoProgramaJaEntraPor(nullptr, item.chave.c_str());
		linha.som->setChecked(outra.isEmpty());
		linha.presoPorOutra = !outra.isEmpty();
		const auto acertar = [botao = linha.som, nome = item.nome]() {
			botao->setText(botao->isChecked() ? T("Com som") : T("Sem som"));
			botao->setAccessibleName((botao->isChecked() ? T("%1: com som") : T("%1: sem som")).arg(nome));
		};
		acertar();
		linha.som->setToolTip(T("O som é do programa inteiro: todas as janelas e abas dele"));
		connect(linha.som, &QPushButton::toggled, this, [acertar](bool) { acertar(); });
		connect(linha.som, &QPushButton::clicked, this,
			[this, botao = linha.som, nome = item.nome, janela = item.chave](bool sim) {
				const QString outra = SomDoProgramaJaEntraPor(nullptr, janela.c_str());
				if (sim && !outra.isEmpty()) {
					botao->setChecked(false);
					Dizer(T("O som desse programa já entra por %1. Duas vezes daria eco.")
						      .arg(outra));
					return;
				}
				Dizer(sim ? T("%1 entra com o som do programa inteiro.").arg(nome)
					  : T("%1 entra só com a imagem.").arg(nome));
			});
		acoes->addWidget(linha.som);
	}

	linha.botao = new QPushButton(linha.quadro);
	linha.botao->setObjectName("fonteBotao");
	const std::string tipo = item.tipo, chave = item.chave;
	/* pela chave, e não pela posição: a lista muda quando algo entra ou sai */
	connect(
		linha.botao, &QPushButton::clicked, this, [this, tipo, chave]() { Alternar(tipo, chave); },
		Qt::QueuedConnection);
	acoes->addWidget(linha.botao);

	linha.quadro->show();
	Marcar(linha);
	linhas.push_back(std::move(nova));
}

int BWAdicionarFonte::CanalDoSom(const Item &item)
{
	for (int canal = kPrimeiroCanalDeEntrada; canal <= kUltimoCanalDeEntrada; canal++) {
		OBSSourceAutoRelease fonte = obs_get_output_source(uint32_t(canal));
		if (!fonte) {
			continue;
		}
		const char *tipo = obs_source_get_unversioned_id(fonte);
		OBSDataAutoRelease ajustes = obs_source_get_settings(fonte);
		if (tipo && item.tipo == tipo && item.chave == obs_data_get_string(ajustes, item.campo.c_str())) {
			return canal;
		}
	}
	return 0;
}

bool BWAdicionarFonte::NaMesa(const Item &item) const
{
	return item.tipo == "wasapi_input_capture" ? CanalDoSom(item) > 0 : CenaDaMesa(item).Get() != nullptr;
}

void BWAdicionarFonte::Medido(void *dados, const float[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS],
			      const float[MAX_AUDIO_CHANNELS])
{
	Medicao *m = static_cast<Medicao *>(dados);
	for (int c = 0; c < 2; c++) {
		const float v = std::isfinite(pico[c]) ? pico[c] : -96.0f;
		float antes = m->pico[c].load();
		while (v > antes && !m->pico[c].compare_exchange_weak(antes, v)) {
		}
	}
}

/* Acerta o botão e o que se vê: a fonte da mesa, se já está lá; senão, uma só para mostrar */
void BWAdicionarFonte::Marcar(Linha &linha)
{
	const Item &item = linha.item;
	OBSSource cena = item.tipo == "wasapi_input_capture" ? OBSSource() : CenaDaMesa(item);
	const bool naMesa = NaMesa(item);

	linha.botao->setText(naMesa ? T("Na mesa") : T("Adicionar"));
	linha.botao->setAccessibleName((naMesa ? T("Tirar %1") : T("Adicionar %1")).arg(item.nome));
	linha.botao->setToolTip(naMesa ? T("Já está na mesa. Tocar tira da mesa.") : T("Põe na mesa como input novo"));
	if (linha.botao->property("naMesa").toBool() != naMesa) {
		linha.botao->setProperty("naMesa", naMesa);
		linha.botao->style()->unpolish(linha.botao);
		linha.botao->style()->polish(linha.botao);
	}
	if (linha.som) {
		linha.som->setVisible(!naMesa);
	}

	if (linha.capa) {
		const QString arquivo = QT_UTF8(item.chave.c_str());
		const BWMidia::Tipo tipo = BWMidia::TipoDoArquivo(arquivo);
		linha.capa->Definir(tipo, BWCapas::Motor()->Pedir(arquivo, tipo), QFileInfo(arquivo).fileName());
		return;
	}
	if (linha.medicao) {
		if (!linha.medidor) {
			linha.medidor = obs_volmeter_create(OBS_FADER_LOG);
			obs_volmeter_add_callback(linha.medidor, BWAdicionarFonte::Medido, linha.medicao.get());
		}
		const int canal = CanalDoSom(item);
		OBSSourceAutoRelease daMesa = canal ? obs_get_output_source(uint32_t(canal)) : nullptr;
		if (daMesa) {
			linha.ouvindo = daMesa.Get();
		} else {
			/* particular e fora de qualquer saída: mede, mas não toca em lugar nenhum */
			const char *id = obs_get_latest_input_type_id(item.tipo.c_str());
			OBSData ajustes = Ajustes(item);
			OBSSourceAutoRelease escuta = id ? obs_source_create_private(id, "bw-nivel", ajustes) : nullptr;
			linha.ouvindo = escuta.Get();
		}
		if (linha.ouvindo) {
			obs_volmeter_attach_source(linha.medidor, linha.ouvindo);
		}
		return;
	}
	if (naMesa) {
		linha.video->DefinirFonteDona(cena);
		return;
	}
	const char *id = obs_get_latest_input_type_id(item.tipo.c_str());
	OBSData ajustes = Ajustes(item);
	OBSSourceAutoRelease mostra = id ? obs_source_create_private(id, "bw-miniatura", ajustes) : nullptr;
	linha.video->DefinirFonteDona(mostra.Get());
}

void BWAdicionarFonte::Alternar(const std::string &tipo, const std::string &chave)
{
	Linha *linha = Achar(tipo, chave);
	if (!linha || !aberta) {
		return;
	}
	const Item item = linha->item;
	const Bloco bloco = linha->bloco;

	if (NaMesa(item)) {
		Tirar(item);
	} else if (bloco == Audio) {
		linha->ouvindo = nullptr;
		obs_volmeter_detach_source(linha->medidor);
		AdicionarSom(item);
	} else if (bloco == Midia) {
		PorArquivos({QT_UTF8(item.chave.c_str())});
		return;
	} else {
		/* solta a miniatura ANTES de criar a fonte de verdade: placa de captura só abre uma vez */
		linha->video->DefinirFonteDona(nullptr);
		obs_wait_for_destroy_queue();
		Adicionar(item, !linha->som || linha->som->isChecked());
	}
	if (Linha *depois = Achar(tipo, chave)) {
		Marcar(*depois);
	}
	AcertarSomDasJanelas();
}

/* O som é do programa inteiro: entrou uma janela com som, as outras do mesmo programa passam a Sem som na hora */
void BWAdicionarFonte::AcertarSomDasJanelas()
{
	for (auto &linha : linhas) {
		if (linha->som && !NaMesa(linha->item)) {
			const bool livre = SomDoProgramaJaEntraPor(nullptr, linha->item.chave.c_str()).isEmpty();
			if (!livre) {
				linha->som->setChecked(false);
				linha->presoPorOutra = true;
			} else if (linha->presoPorOutra) {
				linha->som->setChecked(true);
				linha->presoPorOutra = false;
			}
		}
	}
}

/* Entrada de som nova: som geral do evento, aberta em qualquer cena. Nas saídas de caixa ela nasce fora, pela trava
 * de microfonia das rotas. */
bool BWAdicionarFonte::AdicionarSom(const Item &item)
{
	int livre = 0;
	for (int canal = kPrimeiroCanalDeEntrada; canal <= kUltimoCanalDeEntrada && !livre; canal++) {
		OBSSourceAutoRelease fonte = obs_get_output_source(uint32_t(canal));
		livre = fonte ? 0 : canal;
	}
	if (!livre) {
		Dizer(T("Já há 4 inputs de som na mesa, que é o máximo. Tire um para pôr %1.").arg(item.nome));
		return false;
	}
	const char *id = obs_get_latest_input_type_id(item.tipo.c_str());
	OBSData ajustes = Ajustes(item);
	OBSSourceAutoRelease fonte = id ? obs_source_create(id, QT_TO_UTF8(NomeLivre(item.nome)), ajustes, nullptr)
					: nullptr;
	if (!fonte) {
		Dizer(T("Não consegui abrir %1.").arg(item.nome));
		return false;
	}
	obs_set_output_source(uint32_t(livre), fonte);
	obs_frontend_save();
	blog(LOG_INFO, "[BW fontes] entrada de som na mesa: canal %d", livre);
	Dizer(T("%1 na mesa. Nasce desligado nas caixas, para não dar microfonia.").arg(item.nome));
	emit Mudou();
	return true;
}

/* Sai na hora, com Desfazer por 8 s. O que está no ar não sai daqui: a pergunta é na mesa, onde se vê o ar. */
void BWAdicionarFonte::Tirar(const Item &item)
{
	if (item.tipo == "wasapi_input_capture") {
		const int canal = CanalDoSom(item);
		OBSSourceAutoRelease fonte = canal ? obs_get_output_source(uint32_t(canal)) : nullptr;
		if (!fonte) {
			return;
		}
		if (obs_frontend_recording_active() || obs_frontend_streaming_active()) {
			Dizer(T("Está gravando ou transmitindo com %1. Deixe em Mudo na mesa, ou pare antes de tirar.")
				      .arg(item.nome));
			return;
		}
		obs_set_output_source(uint32_t(canal), nullptr);
		obs_frontend_save();
		blog(LOG_INFO, "[BW fontes] entrada de som tirada da mesa: canal %d", canal);
		Dizer(T("%1 saiu da mesa.").arg(item.nome), true);
		somQueSaiu = fonte.Get();
		canalQueSaiu = canal;
		saiu = nullptr;
		nomeDoQueSaiu = item.nome;
		emit Mudou();
		return;
	}

	OBSSource cena = CenaDaMesa(item);
	if (!cena) {
		return;
	}
	const QString nome = QT_UTF8(obs_source_get_name(cena));
	OBSSourceAutoRelease noAr = obs_frontend_get_current_scene();
	if (noAr && BWCena::FariaVolta(cena, noAr)) {
		Dizer(T("%1 está NO AR. Corte para outro input antes de tirar.").arg(nome));
		return;
	}
	const std::vector<OBSSource> mesa = BWCena::FontesDaMesa();
	if (mesa.size() <= 1) {
		Dizer(T("É o único input da mesa: não dá para tirar."));
		return;
	}
	/* estava na prévia: a prévia passa para outra */
	OBSSourceAutoRelease previa =
		obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene() : nullptr;
	if (previa && previa.Get() == cena.Get()) {
		for (const OBSSource &outra : mesa) {
			if (outra.Get() != cena.Get()) {
				obs_frontend_set_current_preview_scene(outra);
				break;
			}
		}
	}
	OBSData guardado = BWMidia::Guardar(cena);
	BWMidia::Remover(cena);
	blog(LOG_INFO, "[BW fontes] tirada da mesa: '%s'", QT_TO_UTF8(nome));
	Dizer(T("%1 saiu da mesa.").arg(nome), true);
	saiu = guardado;
	somQueSaiu = nullptr;
	nomeDoQueSaiu = nome;
	emit Mudou();
}

void BWAdicionarFonte::Desfazer()
{
	bool voltou = false;
	const QString nome = nomeDoQueSaiu;
	if (somQueSaiu) {
		OBSSourceAutoRelease ocupado = obs_get_output_source(uint32_t(canalQueSaiu));
		if (!ocupado) {
			obs_set_output_source(uint32_t(canalQueSaiu), somQueSaiu);
			obs_frontend_save();
			voltou = true;
		}
	} else if (saiu) {
		voltou = BWMidia::Devolver(saiu).Get() != nullptr;
	}
	Dizer(voltou ? T("%1 voltou para a mesa.").arg(nome) : T("Não consegui devolver %1.").arg(nome));
	emit Mudou();
	for (auto &linha : linhas) {
		Marcar(*linha);
	}
	AcertarSomDasJanelas();
}

/* ----- arquivos ----- */

void BWAdicionarFonte::dragEnterEvent(QDragEnterEvent *evento)
{
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile() && BWMidia::TipoDoArquivo(url.toLocalFile()) != BWMidia::Nenhum) {
			evento->acceptProposedAction();
			return;
		}
	}
}

void BWAdicionarFonte::dropEvent(QDropEvent *evento)
{
	QStringList arquivos;
	for (const QUrl &url : evento->mimeData()->urls()) {
		if (url.isLocalFile()) {
			arquivos << url.toLocalFile();
		}
	}
	evento->acceptProposedAction();
	PorArquivos(arquivos);
}

void BWAdicionarFonte::PorArquivos(const QStringList &arquivos)
{
	int entraram = 0;
	QString ultimo;
	QStringList problemas;
	for (const QString &arquivo : arquivos) {
		const QFileInfo arq(arquivo);
		const BWMidia::Tipo tipo = BWMidia::TipoDoArquivo(arquivo);
		if (tipo == BWMidia::Nenhum) {
			problemas << T("%1: formato não aceito.").arg(arq.fileName());
			continue;
		}
		Item item;
		item.tipo = tipo == BWMidia::Imagem ? "image_source" : "ffmpeg_source";
		item.chave = QT_TO_UTF8(arquivo);
		if (CenaDaMesa(item)) {
			problemas << T("%1 já está na mesa.").arg(arq.completeBaseName());
			continue;
		}
		QString erro;
		OBSSource cena = BWMidia::Criar(arquivo, &erro);
		if (!cena) {
			problemas << (erro.isEmpty() ? T("Não consegui abrir %1.").arg(arq.fileName()) : erro);
			continue;
		}
		entraram++;
		ultimo = QT_UTF8(obs_source_get_name(cena));
		blog(LOG_INFO, "[BW fontes] adicionada a mesa: '%s'", QT_TO_UTF8(ultimo));
		Lembrar(arquivo);
	}
	QString texto = entraram == 1 ? T("%1 na mesa.").arg(ultimo)
				      : (entraram ? T("%1 arquivos na mesa.").arg(entraram) : QString());
	if (!problemas.isEmpty()) {
		texto += (texto.isEmpty() ? "" : " ") + problemas.mid(0, 3).join(" ");
	}
	if (entraram) {
		emit Mudou();
	}
	if (aberta) {
		Refazer(Midia);
	}
	Dizer(texto.isEmpty() ? T(kFrase) : texto);
}

/* Janela de escolher arquivo SEM travar o programa: a mesa continua funcionando por trás */
void BWAdicionarFonte::EscolherArquivo()
{
	QFileDialog *janela = new QFileDialog(window(), T("Escolher vídeos, imagens e músicas"),
					      BWArquivos::UltimaPasta("midia", ultimaPasta));
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFiles);
	janela->setNameFilters(
		{T("Vídeos, imagens e músicas (*.mp4 *.mov *.mkv *.avi *.webm *.ts *.m4v *.mpg *.wmv *.png *.jpg *.jpeg *.bmp "
		   "*.gif *.webp *.tga *.mp3 *.wav *.m4a *.aac *.ogg *.flac)"),
		 T("Todos os arquivos (*)")});
	janela->setModal(false);
	connect(janela, &QFileDialog::filesSelected, this, [this](const QStringList &arquivos) {
		if (!arquivos.isEmpty()) {
			BWArquivos::Lembrar("midia", arquivos.first());
			PorArquivos(arquivos);
		}
	});
	janela->show();
}

QStringList BWAdicionarFonte::Recentes()
{
	const char *texto = config_get_string(obs_frontend_get_user_config(), "BWEstudio", "MidiasRecentes");
	QStringList lista;
	for (const QJsonValue &v : QJsonDocument::fromJson(QByteArray(texto ? texto : "")).array()) {
		lista << v.toString();
	}
	return lista;
}

void BWAdicionarFonte::Lembrar(const QString &arquivo)
{
	QStringList lista = Recentes();
	lista.removeAll(arquivo);
	lista.prepend(arquivo);
	QJsonArray json;
	for (const QString &um : lista.mid(0, 12)) {
		json.append(um);
	}
	config_t *config = obs_frontend_get_user_config();
	config_set_string(config, "BWEstudio", "MidiasRecentes",
			  QJsonDocument(json).toJson(QJsonDocument::Compact).constData());
	config_save_safe(config, "tmp", nullptr);
}

bool BWAdicionarFonte::Adicionar(const Item &item, bool comSom)
{
	const char *id = obs_get_latest_input_type_id(item.tipo.c_str());
	if (!id) {
		Dizer(T("Este tipo de input não existe nesta versão do programa."));
		return false;
	}

	const QString nomeCena = NomeLivre(item.nome);
	const QString nomeEntrada = NomeLivre(T("%1 (entrada)").arg(item.nome));

	OBSData ajustes = Ajustes(item);
	/* A1 (26/12): janela de programa entra COM o som do programa (antes nascia muda e a gravação saía sem som).
	 * Só a fonte de verdade leva o som; a miniatura desta tela, não. Segunda janela do mesmo programa entra sem som. */
	QString recadoDoSom;
	if (item.tipo == "window_capture") {
		const QString outra = SomDoProgramaJaEntraPor(nullptr, item.chave.c_str());
		obs_data_set_bool(ajustes, "capture_audio", comSom && outra.isEmpty());
		recadoDoSom =
			!outra.isEmpty()
				? T("%1 entrou SEM som: o som desse programa já entra por \"%2\".").arg(item.nome, outra)
			: comSom
				? T("%1 entrou com o som do PROGRAMA INTEIRO (todas as janelas e abas dele). Para tirar: painel Som.")
					  .arg(item.nome)
				: T("%1 entrou só com a imagem. Para ligar o som depois: painel Som.").arg(item.nome);
	}
	OBSSourceAutoRelease entrada = obs_source_create(id, QT_TO_UTF8(nomeEntrada), ajustes, nullptr);
	if (!entrada) {
		Dizer(T("Não consegui abrir %1.").arg(item.nome));
		return false;
	}

	OBSSceneAutoRelease cena = obs_scene_create(QT_TO_UTF8(nomeCena));
	if (!cena) {
		obs_source_remove(entrada);
		Dizer(T("Não consegui criar o input na mesa."));
		return false;
	}

	obs_source_t *fonteDaCena = obs_scene_get_source(cena);
	OBSDataAutoRelease guardado = obs_source_get_private_settings(fonteDaCena);
	obs_data_set_string(guardado, "bw_fonte_tipo", item.tipo.c_str());
	obs_data_set_string(guardado, "bw_fonte_chave", item.chave.c_str());
	obs_data_set_string(guardado, "bw_fonte_entrada", QT_TO_UTF8(nomeEntrada));
	/* a mesa põe as fontes adicionadas no fim, na ordem em que entraram */
	obs_data_set_int(guardado, "bw_fonte_ordem", QDateTime::currentMSecsSinceEpoch());

	/* o quadro inteiro, sem cortar borda, no meio da tela */
	obs_sceneitem_t *peca = obs_scene_add(cena, entrada);
	struct obs_video_info video = {};
	if (peca && obs_get_video_info(&video)) {
		struct vec2 caixa;
		vec2_set(&caixa, float(video.base_width), float(video.base_height));
		obs_sceneitem_set_bounds_type(peca, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(peca, OBS_ALIGN_CENTER);
		obs_sceneitem_set_bounds(peca, &caixa);
	}

	blog(LOG_INFO, "[BW fontes] adicionada a mesa: '%s' (%s)", QT_TO_UTF8(nomeCena), item.tipo.c_str());
	if (item.tipo == "window_capture") {
		OBSDataAutoRelease postos = obs_source_get_settings(entrada);
		blog(LOG_INFO, "[BW fontes] janela '%s': som do programa %s", QT_TO_UTF8(nomeCena),
		     obs_data_get_bool(postos, "capture_audio") ? "LIGADO" : "desligado (ja entra por outra fonte)");
	}
	emit Mudou();
	Dizer(recadoDoSom.isEmpty() ? T("%1 na mesa.").arg(nomeCena) : recadoDoSom);
	return true;
}
