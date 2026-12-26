/******************************************************************************
    BW Estúdio ao vivo: janela Ajustar imagem. Veja BWAjustar.hpp.
******************************************************************************/
#include "BWAjustar.hpp"
#include "BWMesa.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>
#include <media-io/video-io.h>

#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const char *const kFiltroFundo = "BW recorte de fundo";
const char *const kFiltroCor = "BW cor";
const char *const kGuardado = "bw_ajuste";

const char *const kEstilo = R"(
QDialog#bwAjustar { background: #11141B; }
#bwAjustar QLabel#bwAjustarTitulo { font-size: 16px; font-weight: 600; }
#bwAjustar QLabel#bwAjustarNota { color: #B4B8C2; font-size: 13px; }
#bwAjustar QLabel#bwAjustarAviso { color: #FFB547; font-size: 13px; font-weight: 600; }
#bwAjustar QLabel#bwAjustarParte { font-size: 14px; font-weight: 600; padding-top: 6px; }
#bwAjustar QLabel#bwAjustarNome { font-size: 13px; }
#bwAjustar QLabel#bwAjustarValor { color: #B4B8C2; font-size: 13px; }
#bwAjustar QScrollArea, #bwAjustar QWidget#bwAjustarMiolo { background: transparent; border: none; }
#bwAjustar QPushButton:checked { color: #0B0D12; background: #F3EEE6; border-color: #F3EEE6; }
)";

/* a peça que a mesa pôs na cena da fonte: a primeira (e única) */
bool PrimeiraPeca(obs_scene_t *, obs_sceneitem_t *peca, void *dados)
{
	*static_cast<obs_sceneitem_t **>(dados) = peca;
	return false;
}

obs_sceneitem_t *PecaDa(obs_scene_t *cena)
{
	obs_sceneitem_t *peca = nullptr;
	if (cena) {
		obs_scene_enum_items(cena, PrimeiraPeca, &peca);
	}
	return peca;
}

/* Põe (ou acerta) um filtro na cena sem piscar no ar.
 * Filtro novo nasce JÁ com os ajustes certos e DESLIGADO, entra na cena, vai para o lugar certo na ordem e só então
 * é ligado. Assim nunca existe um quadro com o filtro nos ajustes de fábrica (o recorte de fábrica é verde, ligado). */
void PorFiltro(obs_source_t *cena, const char *nome, const char *tipo, obs_data_t *ajustes)
{
	OBSSourceAutoRelease existente = obs_source_get_filter_by_name(cena, nome);
	if (existente) {
		obs_source_update(existente, ajustes);
		if (!obs_source_enabled(existente)) {
			obs_source_set_enabled(existente, true);
		}
		return;
	}

	OBSSourceAutoRelease novo = obs_source_create(obs_get_latest_input_type_id(tipo), nome, ajustes, nullptr);
	if (!novo) {
		return;
	}
	obs_source_set_enabled(novo, false);
	obs_source_filter_add(cena, novo);

	/* Ordem: primeiro recorta o fundo, depois mexe na cor. No programa, o filtro de índice 0 é o ÚLTIMO a agir e
	 * filtro novo entra no índice 0. Então a cor tem de ficar com índice menor que o do recorte. */
	OBSSourceAutoRelease fundo = obs_source_get_filter_by_name(cena, kFiltroFundo);
	OBSSourceAutoRelease cor = obs_source_get_filter_by_name(cena, kFiltroCor);
	if (fundo && cor) {
		const int doFundo = obs_source_filter_get_index(cena, fundo);
		const int daCor = obs_source_filter_get_index(cena, cor);
		if (doFundo >= 0 && daCor >= 0 && daCor > doFundo) {
			/* quem acabou de nascer ainda está desligado: trocar de lugar agora não aparece no ar */
			obs_source_filter_set_index(cena, novo, size_t(novo.Get() == fundo.Get() ? daCor : doFundo));
		}
	}
	obs_source_set_enabled(novo, true);
}

/* Filtro que deixou de ser usado fica DESLIGADO na cena, em vez de ser apagado: ligar de novo depois não precisa
 * montar o filtro outra vez (montar custa quadros; medido na bancada). Desligado, o programa pula o filtro. */
void TirarFiltro(obs_source_t *cena, const char *nome)
{
	OBSSourceAutoRelease filtro = obs_source_get_filter_by_name(cena, nome);
	if (filtro && obs_source_enabled(filtro)) {
		obs_source_set_enabled(filtro, false);
	}
}
} // namespace

/* ------------------------------------------------------------------------- */

bool BWAjuste::Neutro() const
{
	return *this == BWAjuste();
}

bool BWAjuste::operator==(const BWAjuste &o) const
{
	/* força, borda e reflexo só contam com o recorte ligado */
	const bool recorte = fundo == o.fundo && (fundo == 0 || (forca == o.forca && borda == o.borda && reflexo == o.reflexo));
	return recorte && zoom == o.zoom && ladoALado == o.ladoALado && altoEBaixo == o.altoEBaixo &&
	       corte[0] == o.corte[0] && corte[1] == o.corte[1] && corte[2] == o.corte[2] && corte[3] == o.corte[3] &&
	       brilho == o.brilho && contraste == o.contraste && saturacao == o.saturacao;
}

bool BWAjustar::PodeAjustar(obs_source_t *cena)
{
	if (!cena || !obs_scene_from_source(cena)) {
		return false;
	}
	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	const char *tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
	return tipo && *tipo;
}

BWAjuste BWAjustar::Guardado(obs_source_t *cena)
{
	BWAjuste ajuste;
	if (!cena) {
		return ajuste;
	}

	OBSDataAutoRelease particular = obs_source_get_private_settings(cena);
	OBSDataAutoRelease dados = obs_data_get_obj(particular, kGuardado);
	if (!dados) {
		return ajuste;
	}

	const auto ler = [&dados](const char *nome, int padrao, int minimo, int maximo) {
		obs_data_set_default_int(dados, nome, padrao);
		return std::clamp(int(obs_data_get_int(dados, nome)), minimo, maximo);
	};
	ajuste.fundo = ler("fundo", 0, 0, 2);
	ajuste.forca = ler("forca", 40, 0, 100);
	ajuste.borda = ler("borda", 8, 0, 100);
	ajuste.reflexo = ler("reflexo", 10, 0, 100);
	ajuste.zoom = ler("zoom", 100, 100, 400);
	ajuste.ladoALado = ler("lado_a_lado", 0, -100, 100);
	ajuste.altoEBaixo = ler("alto_e_baixo", 0, -100, 100);
	ajuste.corte[0] = ler("corte_esquerda", 0, 0, 45);
	ajuste.corte[1] = ler("corte_direita", 0, 0, 45);
	ajuste.corte[2] = ler("corte_em_cima", 0, 0, 45);
	ajuste.corte[3] = ler("corte_embaixo", 0, 0, 45);
	ajuste.brilho = ler("brilho", 0, -100, 100);
	ajuste.contraste = ler("contraste", 0, -100, 100);
	ajuste.saturacao = ler("saturacao", 0, -100, 100);
	return ajuste;
}

static void Guardar(obs_source_t *cena, const BWAjuste &ajuste)
{
	OBSDataAutoRelease particular = obs_source_get_private_settings(cena);
	if (ajuste.Neutro()) {
		obs_data_erase(particular, kGuardado);
		return;
	}

	OBSDataAutoRelease dados = obs_data_create();
	obs_data_set_int(dados, "fundo", ajuste.fundo);
	obs_data_set_int(dados, "forca", ajuste.forca);
	obs_data_set_int(dados, "borda", ajuste.borda);
	obs_data_set_int(dados, "reflexo", ajuste.reflexo);
	obs_data_set_int(dados, "zoom", ajuste.zoom);
	obs_data_set_int(dados, "lado_a_lado", ajuste.ladoALado);
	obs_data_set_int(dados, "alto_e_baixo", ajuste.altoEBaixo);
	obs_data_set_int(dados, "corte_esquerda", ajuste.corte[0]);
	obs_data_set_int(dados, "corte_direita", ajuste.corte[1]);
	obs_data_set_int(dados, "corte_em_cima", ajuste.corte[2]);
	obs_data_set_int(dados, "corte_embaixo", ajuste.corte[3]);
	obs_data_set_int(dados, "brilho", ajuste.brilho);
	obs_data_set_int(dados, "contraste", ajuste.contraste);
	obs_data_set_int(dados, "saturacao", ajuste.saturacao);
	obs_data_set_obj(particular, kGuardado, dados);
}

/* Corte e zoom viram o corte da peça (a mesa já mandou a peça caber na tela inteira, então cortar é aproximar).
 * Recorte de fundo e cor viram dois filtros do OBS na cena. Sempre na mesma ordem: primeiro recorta, depois a cor. */
void BWAjustar::Por(obs_scene_t *cena, const BWAjuste &ajuste)
{
	if (!cena) {
		return;
	}
	obs_source_t *fonteDaCena = obs_scene_get_source(cena);

	/* ---- corte e zoom */
	obs_sceneitem_t *peca = PecaDa(cena);
	obs_source_t *entrada = peca ? obs_sceneitem_get_source(peca) : nullptr;
	const double largura = entrada ? double(obs_source_get_width(entrada)) : 0.0;
	const double altura = entrada ? double(obs_source_get_height(entrada)) : 0.0;
	if (peca && largura >= 16.0 && altura >= 16.0) {
		const double x0 = largura * ajuste.corte[0] / 100.0;
		const double x1 = largura * (1.0 - ajuste.corte[1] / 100.0);
		const double y0 = altura * ajuste.corte[2] / 100.0;
		const double y1 = altura * (1.0 - ajuste.corte[3] / 100.0);
		const double escala = std::max(1.0, ajuste.zoom / 100.0);
		const double w = (x1 - x0) / escala;
		const double h = (y1 - y0) / escala;
		const double cx = (x0 + x1) / 2.0 + (ajuste.ladoALado / 100.0) * ((x1 - x0) - w) / 2.0;
		const double cy = (y0 + y1) / 2.0 + (ajuste.altoEBaixo / 100.0) * ((y1 - y0) - h) / 2.0;

		struct obs_sceneitem_crop corte = {};
		corte.left = std::max(0, int(cx - w / 2.0 + 0.5));
		corte.top = std::max(0, int(cy - h / 2.0 + 0.5));
		corte.right = std::max(0, int(largura - (cx + w / 2.0) + 0.5));
		corte.bottom = std::max(0, int(altura - (cy + h / 2.0) + 0.5));
		obs_sceneitem_set_crop(peca, &corte);
	}

	/* ---- filtros */
	const bool temCor = ajuste.brilho != 0 || ajuste.contraste != 0 || ajuste.saturacao != 0;
	if (ajuste.fundo == 0 && !temCor) {
		TirarFiltro(fonteDaCena, kFiltroCor);
		TirarFiltro(fonteDaCena, kFiltroFundo);
		return;
	}

	/* cada filtro só existe enquanto é usado: quem aplica só cor nunca ganha um recorte de fundo */
	if (ajuste.fundo != 0) {
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_string(dados, "key_color_type", ajuste.fundo == 2 ? "blue" : "green");
		obs_data_set_int(dados, "similarity", std::clamp(ajuste.forca * 10, 1, 1000));
		obs_data_set_int(dados, "smoothness", std::clamp(ajuste.borda * 10, 1, 1000));
		obs_data_set_int(dados, "spill", std::clamp(ajuste.reflexo * 10, 1, 1000));
		PorFiltro(fonteDaCena, kFiltroFundo, "chroma_key_filter", dados);
	} else {
		TirarFiltro(fonteDaCena, kFiltroFundo);
	}

	if (temCor) {
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_double(dados, "brightness", ajuste.brilho / 100.0 * 0.5);
		obs_data_set_double(dados, "contrast", ajuste.contraste / 100.0);
		obs_data_set_double(dados, "saturation", ajuste.saturacao / 100.0);
		PorFiltro(fonteDaCena, kFiltroCor, "color_filter", dados);
	} else {
		TirarFiltro(fonteDaCena, kFiltroCor);
	}
}

/* ------------------------------------------------------------------------- */

QSlider *BWAjustar::Deslizante(QGridLayout *grade, int &linha, const char *titulo, int minimo, int maximo, const char *unidade)
{
	QLabel *nome = new QLabel(T(titulo), controles);
	nome->setObjectName("bwAjustarNome");
	QLabel *valor = new QLabel(controles);
	valor->setObjectName("bwAjustarValor");
	valor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	valor->setMinimumWidth(52);
	QSlider *barra = new QSlider(Qt::Horizontal, controles);
	barra->setRange(minimo, maximo);
	barra->setPageStep(10);
	barra->setAccessibleName(T(titulo));
	barra->setMinimumWidth(180);

	const QString sufixo = T(unidade);
	connect(barra, &QSlider::valueChanged, this, [this, valor, sufixo](int v) {
		valor->setText(QString::number(v) + sufixo);
		if (!enchendo) {
			Mudou();
		}
	});
	valor->setText(QString::number(barra->value()) + sufixo);

	grade->addWidget(nome, linha, 0);
	grade->addWidget(barra, linha, 1);
	grade->addWidget(valor, linha, 2);
	linha++;
	return barra;
}

BWAjustar::BWAjustar(QWidget *parent) : QDialog(parent)
{
	setObjectName("bwAjustar");
	setWindowTitle(T("Ajustar imagem"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setStyleSheet(QString::fromUtf8(kEstilo));
	setMinimumSize(1040, 560);
	resize(1160, 640);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(18, 16, 18, 16);
	coluna->setSpacing(10);

	/* ---- em cima: título, fonte e os botões */
	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(10);
	QLabel *titulo = new QLabel(T("Ajustar imagem"), this);
	titulo->setObjectName("bwAjustarTitulo");
	topo->addWidget(titulo);
	fontes = new QComboBox(this);
	fontes->setAccessibleName(T("Fonte a ajustar"));
	fontes->setMinimumWidth(240);
	connect(fontes, &QComboBox::activated, this, [this](int indice) {
		OBSSourceAutoRelease escolhida = obs_get_source_by_uuid(QT_TO_UTF8(fontes->itemData(indice).toString()));
		Escolher(escolhida);
	});
	topo->addWidget(fontes);
	topo->addStretch(1);

	verAntes = new QPushButton(T("Ver antes"), this);
	verAntes->setCheckable(true);
	verAntes->setToolTip(T("Mostra aqui a imagem sem nenhum ajuste, para comparar. Não muda o que está no ar."));
	connect(verAntes, &QPushButton::toggled, this, [this](bool) { Mudou(); });
	topo->addWidget(verAntes);

	original = new QPushButton(T("Voltar ao original"), this);
	original->setToolTip(T("Zera todos os ajustes aqui. Só vai para o ar em Aplicar no ar."));
	connect(original, &QPushButton::clicked, this, [this]() {
		ParaATela(BWAjuste());
		Mudou();
	});
	topo->addWidget(original);

	aplicar = new BWBotao(T("Aplicar no ar"), true, this);
	aplicar->setFixedSize(168, 44);
	aplicar->setToolTip(T("Leva os ajustes para a fonte de verdade. Se ela estiver no ar, o público vê na hora."));
	connect(aplicar, &QAbstractButton::clicked, this, [this]() { Aplicar(); });
	topo->addWidget(aplicar);
	coluna->addLayout(topo);

	/* ---- no meio: a imagem à esquerda, os ajustes à direita */
	QHBoxLayout *meio = new QHBoxLayout();
	meio->setSpacing(14);

	previa = new BWVideo(BWVideo::Tipo::Miniatura, this);
	previa->setMinimumSize(560, 340);
	previa->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	meio->addWidget(previa, 3);

	QScrollArea *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setMinimumWidth(400);
	controles = new QWidget(rolagem);
	controles->setObjectName("bwAjustarMiolo");
	rolagem->setWidget(controles);
	meio->addWidget(rolagem, 2);
	coluna->addLayout(meio, 1);

	QGridLayout *grade = new QGridLayout(controles);
	grade->setContentsMargins(0, 0, 6, 0);
	grade->setHorizontalSpacing(10);
	grade->setVerticalSpacing(8);
	grade->setColumnStretch(1, 1);
	int linha = 0;

	const auto parte = [this, grade, &linha](const char *texto) {
		QLabel *rotulo = new QLabel(T(texto), controles);
		rotulo->setObjectName("bwAjustarParte");
		grade->addWidget(rotulo, linha++, 0, 1, 3);
	};

	parte("Recortar fundo");
	QHBoxLayout *linhaFundo = new QHBoxLayout();
	linhaFundo->setSpacing(8);
	const char *const nomes[3] = {"Não recortar", "Verde", "Azul"};
	for (int i = 0; i < 3; i++) {
		fundos[i] = new QPushButton(T(nomes[i]), controles);
		fundos[i]->setCheckable(true);
		fundos[i]->setAutoExclusive(true);
		fundos[i]->setAccessibleName(T("Fundo: %1").arg(T(nomes[i])));
		connect(fundos[i], &QPushButton::clicked, this, [this]() { Mudou(); });
		linhaFundo->addWidget(fundos[i]);
	}
	grade->addLayout(linhaFundo, linha++, 0, 1, 3);
	forca = Deslizante(grade, linha, "Força do recorte", 0, 100, "%");
	borda = Deslizante(grade, linha, "Borda suave", 0, 100, "%");
	reflexo = Deslizante(grade, linha, "Tirar reflexo da cor", 0, 100, "%");

	parte("Corte e zoom");
	zoom = Deslizante(grade, linha, "Zoom", 100, 400, "%");
	ladoALado = Deslizante(grade, linha, "Para os lados", -100, 100, "");
	altoEBaixo = Deslizante(grade, linha, "Para cima e para baixo", -100, 100, "");
	cortes[0] = Deslizante(grade, linha, "Cortar à esquerda", 0, 45, "%");
	cortes[1] = Deslizante(grade, linha, "Cortar à direita", 0, 45, "%");
	cortes[2] = Deslizante(grade, linha, "Cortar em cima", 0, 45, "%");
	cortes[3] = Deslizante(grade, linha, "Cortar embaixo", 0, 45, "%");

	parte("Cor");
	brilho = Deslizante(grade, linha, "Brilho", -100, 100, "");
	contraste = Deslizante(grade, linha, "Contraste", -100, 100, "");
	saturacao = Deslizante(grade, linha, "Saturação", -100, 100, "");
	grade->setRowStretch(linha, 1);

	vazio = new QLabel(T("Nenhuma fonte para ajustar. Adicione uma câmera, tela ou vídeo em Adicionar fonte, na mesa."), this);
	vazio->setObjectName("bwAjustarNota");
	vazio->setWordWrap(true);
	coluna->addWidget(vazio);

	/* ---- embaixo: o aviso que não pode faltar */
	aviso = new QLabel(this);
	aviso->setObjectName("bwAjustarNota");
	aviso->setWordWrap(true);
	coluna->addWidget(aviso);

	enchendo = true;
	ParaATela(BWAjuste());
	enchendo = false;
	AcertarAviso();
}

BWAjustar::~BWAjustar()
{
	Soltar();
}

void BWAjustar::hideEvent(QHideEvent *evento)
{
	/* fechar sem aplicar joga fora o que não foi para o ar: a cópia some */
	if (copia && atual != noAr) {
		blog(LOG_INFO, "[BW ajustar] janela fechada com ajustes que nao foram para o ar: descartados");
	}
	Soltar();
	QDialog::hideEvent(evento);
}

void BWAjustar::Soltar()
{
	if (previa) {
		previa->DefinirFonteDona(nullptr);
	}
	copia = nullptr;
	cena = nullptr;
}

void BWAjustar::Abrir(obs_source_t *cenaDaFonte)
{
	EncherFontes(cenaDaFonte);
	show();
	raise();
	activateWindow();
}

void BWAjustar::EncherFontes(obs_source_t *preferida)
{
	QSignalBlocker quieto(fontes);
	fontes->clear();

	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	OBSSource primeira;
	OBSSource escolhida;
	for (size_t i = 0; i < cenas.sources.num; i++) {
		obs_source_t *uma = cenas.sources.array[i];
		if (!PodeAjustar(uma)) {
			continue;
		}
		fontes->addItem(QString::fromUtf8(obs_source_get_name(uma)), QString::fromUtf8(obs_source_get_uuid(uma)));
		if (!primeira) {
			primeira = uma;
		}
		if (uma == preferida) {
			escolhida = uma;
		}
	}
	obs_frontend_source_list_free(&cenas);

	if (!escolhida) {
		escolhida = primeira;
	}
	const bool tem = escolhida != nullptr;
	vazio->setVisible(!tem);
	controles->setEnabled(tem);
	fontes->setEnabled(tem);
	verAntes->setEnabled(tem);
	original->setEnabled(tem);
	aplicar->setEnabled(tem);

	if (tem) {
		fontes->setCurrentIndex(fontes->findData(QString::fromUtf8(obs_source_get_uuid(escolhida))));
	}
	Escolher(escolhida);
}

void BWAjustar::Escolher(obs_source_t *nova)
{
	Soltar();
	aplicadoAs.clear();

	obs_scene_t *deVerdade = nova ? obs_scene_from_source(nova) : nullptr;
	if (!deVerdade || !PodeAjustar(nova)) {
		AcertarAviso();
		return;
	}

	cena = OBSGetWeakRef(nova);
	noAr = Guardado(nova);
	atual = noAr;

	/* a cópia particular usa a MESMA câmera (não abre o aparelho duas vezes) e não aparece em lugar nenhum */
	OBSSceneAutoRelease nasceu = obs_scene_duplicate(deVerdade, obs_source_get_name(nova), OBS_SCENE_DUP_PRIVATE_REFS);
	copia = nasceu.Get();
	previa->DefinirFonteDona(copia ? obs_scene_get_source(copia) : nullptr);

	enchendo = true;
	verAntes->setChecked(false);
	ParaATela(atual);
	enchendo = false;

	Por(copia, atual);
	blog(LOG_INFO, "[BW ajustar] aberta para '%s'", obs_source_get_name(nova));
	AcertarAviso();
	ConferirPrevia(0);
}

/* A3: no PC do dono a prévia ficou BRANCA e parada, e o líder não conseguiu repetir. Branco quer dizer que a
 * tela de vídeo desta janela nunca desenhou. Então: 0,8 s depois de escolher a fonte, anota no registro o estado
 * da tela (existe? tamanho? ligada? quantos desenhos?) e o tamanho da fonte. Se a tela não existe ou não
 * desenhou nada, refaz a tela e confere de novo (até 3 vezes). Só mexe na prévia desta janela. */
void BWAjustar::ConferirPrevia(int tentativa)
{
	if (!previa) {
		return;
	}
	const uint32_t antes = previa->Desenhos();
	const int vez = ++vezDaConferencia;
	QTimer::singleShot(800, this, [this, antes, tentativa, vez]() {
		if (!previa || !isVisible() || vez != vezDaConferencia) {
			return;
		}
		const uint32_t desenhos = previa->Desenhos() - antes;
		OBSSource fonte = previa->Fonte();
		const QSize tamanho = previa->TamanhoDaTela();
		const bool bem = previa->TemTela() && desenhos > 0;
		blog(bem ? LOG_INFO : LOG_WARNING,
		     "[BW ajustar] previa: tela de video %s, %d x %d, %s; %u desenhos em 0,8 s; fonte %s de %u x %u; tentativa %d",
		     previa->TemTela() ? "existe" : "NAO EXISTE", tamanho.width(), tamanho.height(), previa->TelaLigada() ? "ligada" : "DESLIGADA",
		     desenhos, fonte ? "presente" : "AUSENTE", fonte ? obs_source_get_width(fonte) : 0, fonte ? obs_source_get_height(fonte) : 0,
		     tentativa + 1);
		if (!bem && tentativa < 2) {
			blog(LOG_WARNING, "[BW ajustar] previa sem desenho: refazendo a tela de video desta janela");
			previa->RefazerTela();
			ConferirPrevia(tentativa + 1);
		}
	});
}

void BWAjustar::ParaATela(const BWAjuste &a)
{
	const bool antes = enchendo;
	enchendo = true;
	for (int i = 0; i < 3; i++) {
		fundos[i]->setChecked(a.fundo == i);
	}
	forca->setValue(a.forca);
	borda->setValue(a.borda);
	reflexo->setValue(a.reflexo);
	zoom->setValue(a.zoom);
	ladoALado->setValue(a.ladoALado);
	altoEBaixo->setValue(a.altoEBaixo);
	for (int i = 0; i < 4; i++) {
		cortes[i]->setValue(a.corte[i]);
	}
	brilho->setValue(a.brilho);
	contraste->setValue(a.contraste);
	saturacao->setValue(a.saturacao);
	enchendo = antes;
}

void BWAjustar::DaTela()
{
	atual.fundo = fundos[2]->isChecked() ? 2 : (fundos[1]->isChecked() ? 1 : 0);
	atual.forca = forca->value();
	atual.borda = borda->value();
	atual.reflexo = reflexo->value();
	atual.zoom = zoom->value();
	atual.ladoALado = ladoALado->value();
	atual.altoEBaixo = altoEBaixo->value();
	for (int i = 0; i < 4; i++) {
		atual.corte[i] = cortes[i]->value();
	}
	atual.brilho = brilho->value();
	atual.contraste = contraste->value();
	atual.saturacao = saturacao->value();
}

/* qualquer controle mexido: só a cópia muda */
void BWAjustar::Mudou()
{
	if (enchendo || !copia) {
		return;
	}
	DaTela();
	Por(copia, verAntes->isChecked() ? BWAjuste() : atual);
	AcertarAviso();
}

void BWAjustar::Aplicar()
{
	OBSSource deVerdade = OBSGetStrongRef(cena);
	obs_scene_t *cenaDeVerdade = deVerdade ? obs_scene_from_source(deVerdade) : nullptr;
	if (!cenaDeVerdade || !copia) {
		return;
	}
	DaTela();

	/* 1) a cena de verdade da fonte (é o que fica salvo com o evento) */
	Por(cenaDeVerdade, atual);
	Guardar(deVerdade, atual);

	/* 2) o que o público está vendo: com prévia e programa, o que está no ar é uma cópia da cena.
	 *    Se a cópia no ar é desta fonte, recebe os mesmos ajustes agora. */
	bool foiParaOAr = false;
	OBSSourceAutoRelease saida = obs_get_output_source(0);
	if (saida) {
		OBSSourceAutoRelease ativo = obs_source_get_type(saida) == OBS_SOURCE_TYPE_TRANSITION
						     ? obs_transition_get_active_source(saida)
						     : obs_source_get_ref(saida);
		obs_scene_t *cenaNoAr = ativo ? obs_scene_from_source(ativo) : nullptr;
		if (cenaNoAr && strcmp(obs_source_get_name(ativo), obs_source_get_name(deVerdade)) == 0) {
			foiParaOAr = true;
			if (ativo.Get() != deVerdade.Get()) {
				Por(cenaNoAr, atual);
				Guardar(ativo, atual);
			}
		}
	}

	/* quanto pesou: quadros atrasados no segundo seguinte, como a mesa faz na troca de formato */
	{
		static int aplicacoes = 0;
		const int numero = ++aplicacoes;
		const uint32_t desenhados = obs_get_total_frames();
		const uint32_t atrasados = obs_get_lagged_frames();
		video_t *video = obs_get_video();
		const uint32_t pulados = video ? video_output_get_skipped_frames(video) : 0;
		QTimer::singleShot(1000, this, [numero, desenhados, atrasados, pulados]() {
			video_t *saidaDeVideo = obs_get_video();
			const uint32_t puladosAgora = saidaDeVideo ? video_output_get_skipped_frames(saidaDeVideo) : 0;
			blog(LOG_INFO,
			     "[BW ajustar] aplicacao n. %d: %u quadros atrasados no desenho e %u pulados na codificacao, em %u quadros (1 s depois de aplicar)",
			     numero, obs_get_lagged_frames() - atrasados, puladosAgora - pulados,
			     obs_get_total_frames() - desenhados);
		});
	}

	noAr = atual;
	aplicadoAs = QDateTime::currentDateTime().toString("HH:mm:ss");
	blog(LOG_INFO, "[BW ajustar] '%s': ajustes aplicados%s (fundo %d, zoom %d%%, cortes %d/%d/%d/%d, cor %d/%d/%d)",
	     obs_source_get_name(deVerdade), foiParaOAr ? "; a fonte esta no ar, o publico ja ve" : "; a fonte nao esta no ar",
	     atual.fundo, atual.zoom, atual.corte[0], atual.corte[1], atual.corte[2], atual.corte[3], atual.brilho,
	     atual.contraste, atual.saturacao);
	AcertarAviso();
}

void BWAjustar::AcertarAviso()
{
	QString texto;
	bool pendente = false;

	if (!copia) {
		texto = QString();
	} else if (atual != noAr) {
		pendente = true;
		texto = T("Há ajustes que ainda NÃO foram para o ar. Eles aparecem só aqui; o público vê quando você tocar em Aplicar no ar.");
	} else if (!aplicadoAs.isEmpty()) {
		texto = T("Aplicado às %1. O que está aqui é igual ao que vale para o ar.").arg(aplicadoAs);
	} else {
		texto = T("Os ajustes aparecem só aqui. O público vê quando você tocar em Aplicar no ar.");
	}
	if (copia && verAntes->isChecked()) {
		texto = T("Vendo a imagem sem ajustes, só para comparar. ") + texto;
	}

	aviso->setObjectName(pendente ? "bwAjustarAviso" : "bwAjustarNota");
	aviso->setStyleSheet(pendente ? "color: #FFB547; font-weight: 600;" : "color: #B4B8C2; font-weight: 400;");
	aviso->setText(texto);
	aviso->setAccessibleName(texto);
	aviso->setVisible(!texto.isEmpty());
}
