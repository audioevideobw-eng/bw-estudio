/******************************************************************************
    BW Estúdio ao vivo: tela Adicionar fonte. Veja BWFontes.hpp.
******************************************************************************/
#include "BWFontes.hpp"
#include "BWMesa.hpp"

#include <obs-frontend-api.h>
#include <graphics/vec2.h>
#include <qt-wrappers.hpp>

#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>

namespace {
inline QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}

const int kMaximoDeCartoes = 12;
const char *const kExtensoesDeImagem[] = {"png", "jpg", "jpeg", "bmp", "gif", "webp", "tga"};

bool EhImagem(const QString &arquivo)
{
	const QString fim = QFileInfo(arquivo).suffix().toLower();
	for (const char *extensao : kExtensoesDeImagem) {
		if (fim == QLatin1String(extensao)) {
			return true;
		}
	}
	return false;
}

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

BWAdicionarFonte::BWAdicionarFonte(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwAdicionar");
	setAttribute(Qt::WA_StyledBackground, true);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(40, 24, 40, 24);
	coluna->setSpacing(20);

	QHBoxLayout *topo = new QHBoxLayout();
	QLabel *titulo = new QLabel(T("Adicionar fonte"), this);
	titulo->setObjectName("bwTitulo");
	QPushButton *voltar = new QPushButton(T("Voltar para a mesa"), this);
	voltar->setObjectName("bwVoltar");
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });
	topo->addWidget(titulo);
	topo->addStretch(1);
	topo->addWidget(voltar);
	coluna->addLayout(topo);

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(32);

	QVBoxLayout *tipos = new QVBoxLayout();
	tipos->setSpacing(8);
	const char *const nomes[TotalDeAbas] = {"Câmeras e placas", "Tela e janelas", "Vídeos e imagens"};
	for (int i = 0; i < TotalDeAbas; i++) {
		QPushButton *botao = new QPushButton(T(nomes[i]), this);
		botao->setObjectName("bwTipo");
		botao->setCheckable(true);
		botao->setAutoExclusive(true);
		botao->setFixedSize(260, 56);
		botao->setMinimumHeight(56);
		connect(botao, &QPushButton::clicked, this, [this, i]() { AbrirAba(Aba(i)); });
		botoesAba[i] = botao;
		tipos->addWidget(botao);
	}
	tipos->addStretch(1);
	corpo->addLayout(tipos);

	QVBoxLayout *direita = new QVBoxLayout();
	direita->setSpacing(14);

	dica = new QLabel(this);
	dica->setObjectName("bwDica");
	dica->setWordWrap(true);
	direita->addWidget(dica);

	QHBoxLayout *linhaEscolher = new QHBoxLayout();
	escolher = new QPushButton(T("Escolher vídeo ou imagem do computador"), this);
	escolher->setObjectName("bwEscolher");
	connect(escolher, &QPushButton::clicked, this, &BWAdicionarFonte::EscolherArquivo);
	linhaEscolher->addWidget(escolher);
	linhaEscolher->addStretch(1);
	direita->addLayout(linhaEscolher);

	recado = new QLabel(this);
	recado->setObjectName("bwRecado");
	recado->setWordWrap(true);
	recado->hide();
	direita->addWidget(recado);

	rolagem = new QScrollArea(this);
	rolagem->setObjectName("bwRolagem");
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setWidgetResizable(true);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	miolo = new QWidget(rolagem);
	miolo->setObjectName("bwMiolo");
	grade = new QGridLayout(miolo);
	grade->setContentsMargins(0, 0, 0, 0);
	grade->setSpacing(20);
	for (int c = 0; c < 3; c++) {
		grade->setColumnStretch(c, 1);
	}
	rolagem->setWidget(miolo);
	direita->addWidget(rolagem, 1);

	corpo->addLayout(direita, 1);
	coluna->addLayout(corpo, 1);

	tempoDeTirar = new QTimer(this);
	tempoDeTirar->setSingleShot(true);
	tempoDeTirar->setInterval(5000);
	connect(tempoDeTirar, &QTimer::timeout, this, &BWAdicionarFonte::DesistirDeTirar);

	ultimaPasta = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	hide();
}

BWAdicionarFonte::~BWAdicionarFonte()
{
	Limpar();
}

void BWAdicionarFonte::Abrir()
{
	show();
	raise();
	AbrirAba(aba);
}

/* Ao sair, as miniaturas soltam câmeras, telas e janelas que abriram só para mostrar */
void BWAdicionarFonte::Fechar()
{
	Limpar();
	hide();
}

void BWAdicionarFonte::Dizer(const QString &texto)
{
	recado->setText(texto);
	recado->setVisible(!texto.isEmpty());
}

/* Sem o segundo toque em 5 s, o botão volta para "Na mesa" e nada sai */
void BWAdicionarFonte::DesistirDeTirar()
{
	tempoDeTirar->stop();
	const int indice = pedidoDeTirar;
	pedidoDeTirar = -1;
	if (indice >= 0 && indice < int(cartoes.size())) {
		Marcar(cartoes[size_t(indice)]);
	}
}

void BWAdicionarFonte::Limpar()
{
	tempoDeTirar->stop();
	pedidoDeTirar = -1;
	for (Cartao &cartao : cartoes) {
		grade->removeWidget(cartao.quadro);
		delete cartao.quadro;
	}
	cartoes.clear();
}

std::vector<BWAdicionarFonte::Item> BWAdicionarFonte::Listar(Aba qual)
{
	std::vector<Item> itens;

	if (qual == Cameras) {
		for (auto &par : ListaDaPropriedade("dshow_input", "video_device_id")) {
			itens.push_back({par.first, T("Câmera ou placa de captura"), "dshow_input", par.second,
					 "video_device_id"});
		}
	} else if (qual == Telas) {
		/* Nomes de operador, não os do sistema: "Tela 1 (principal)" e o nome do programa da janela.
		 * O nome comprido do sistema vai para a linha de baixo e para a dica do cartão. */
		int numeroDaTela = 0;
		for (auto &par : ListaDaPropriedade("monitor_capture", "monitor_id")) {
			numeroDaTela++;
			/* a tela principal do Windows é sempre a que começa no ponto 0,0 */
			const bool principal = par.first.contains(QStringLiteral("@ 0,0"));
			const QRegularExpressionMatch tamanho = QRegularExpression(QStringLiteral("(\\d+)x(\\d+)")).match(par.first);
			const QString nome = principal ? T("Tela %1 (principal)").arg(numeroDaTela) : T("Tela %1").arg(numeroDaTela);
			const QString detalhe = tamanho.hasMatch() ? T("Tela inteira, %1").arg(tamanho.captured(0)) : T("Tela inteira");
			itens.push_back({nome, detalhe, "monitor_capture", par.second, "monitor_id"});
		}
		for (auto &par : ListaDaPropriedade("window_capture", "window")) {
			/* a janela do próprio programa não entra: daria imagem dentro da imagem */
			if (par.second.find("bw-estudio.exe") != std::string::npos) {
				continue;
			}
			/* a lista vem como "[programa.exe]: título da janela" */
			const QRegularExpressionMatch partes =
				QRegularExpression(QStringLiteral("^\\[(.+?)(\\.exe)?\\]:\\s*(.*)$"), QRegularExpression::CaseInsensitiveOption)
					.match(par.first);
			QString nome = par.first;
			QString detalhe = T("Só a janela");
			if (partes.hasMatch() && !partes.captured(1).isEmpty()) {
				nome = partes.captured(1);
				nome[0] = nome[0].toUpper();
				if (!partes.captured(3).isEmpty()) {
					detalhe = T("Janela: %1").arg(partes.captured(3));
				}
			}
			itens.push_back({nome, detalhe, "window_capture", par.second, "window"});
		}
	} else {
		/* vídeos e imagens que já estão na mesa; os novos entram pelo botão de escolher */
		obs_frontend_source_list cenas = {};
		obs_frontend_get_scenes(&cenas);
		for (size_t i = 0; i < cenas.sources.num; i++) {
			OBSDataAutoRelease guardado = obs_source_get_private_settings(cenas.sources.array[i]);
			const std::string tipo = obs_data_get_string(guardado, "bw_fonte_tipo");
			const std::string chave = obs_data_get_string(guardado, "bw_fonte_chave");
			if (chave.empty() || (tipo != "ffmpeg_source" && tipo != "image_source")) {
				continue;
			}
			const bool imagem = tipo == "image_source";
			itens.push_back({QFileInfo(QT_UTF8(chave.c_str())).fileName(), imagem ? T("Imagem") : T("Vídeo"),
					 tipo, chave, imagem ? "file" : "local_file"});
		}
		obs_frontend_source_list_free(&cenas);
	}

	if (int(itens.size()) > kMaximoDeCartoes) {
		itens.resize(size_t(kMaximoDeCartoes));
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
			if (fonte == p->menosEsta || !tipo || strcmp(tipo, "window_capture") != 0) {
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

void BWAdicionarFonte::AbrirAba(Aba nova)
{
	aba = nova;
	botoesAba[aba]->setChecked(true);
	Limpar();
	Dizer(QString());

	const char *const dicas[TotalDeAbas] = {
		"Tudo que está ligado neste computador.",
		"Escolha uma tela inteira ou só uma janela.",
		"Tocam do começo na hora em que entram no ar.",
	};
	dica->setText(T(dicas[aba]));
	escolher->setVisible(aba == Arquivos);

	const std::vector<Item> itens = Listar(aba);
	for (const Item &item : itens) {
		CriarCartao(item);
	}

	if (itens.empty()) {
		const char *const vazios[TotalDeAbas] = {
			"Nenhuma câmera ou placa de captura encontrada. Confira o cabo e abra esta tela de novo.",
			"Nenhuma tela ou janela encontrada.",
			"Nenhum vídeo ou imagem na mesa ainda.",
		};
		Dizer(T(vazios[aba]));
	}

	blog(LOG_INFO, "[BW fontes] aba %d: %d itens", int(aba), int(itens.size()));
}

void BWAdicionarFonte::CriarCartao(const Item &item)
{
	Cartao cartao;
	cartao.item = item;

	cartao.quadro = new QWidget(miolo);
	cartao.quadro->setObjectName("bwCartao");
	cartao.quadro->setAttribute(Qt::WA_StyledBackground, true);

	QVBoxLayout *coluna = new QVBoxLayout(cartao.quadro);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(0);

	cartao.video = new BWVideo(BWVideo::Tipo::Miniatura, cartao.quadro);
	cartao.video->setFixedHeight(170);
	coluna->addWidget(cartao.video);

	QHBoxLayout *baixo = new QHBoxLayout();
	baixo->setContentsMargins(14, 12, 14, 12);
	baixo->setSpacing(12);

	QVBoxLayout *textos = new QVBoxLayout();
	textos->setSpacing(2);
	QLabel *nome = new QLabel(item.nome, cartao.quadro);
	nome->setObjectName("bwCartaoNome");
	nome->setToolTip(item.nome);
	nome->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	QLabel *detalhe = new QLabel(item.detalhe, cartao.quadro);
	detalhe->setToolTip(item.detalhe);
	detalhe->setObjectName("bwCartaoDetalhe");
	detalhe->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	textos->addWidget(nome);
	textos->addWidget(detalhe);

	cartao.botao = new QPushButton(cartao.quadro);
	cartao.botao->setObjectName("bwCartaoBotao");
	cartao.botao->setFixedSize(112, 44);
	const size_t indice = cartoes.size();
	connect(cartao.botao, &QPushButton::clicked, this, [this, indice]() { Alternar(indice); });

	baixo->addLayout(textos, 1);
	baixo->addWidget(cartao.botao);
	coluna->addLayout(baixo);

	grade->addWidget(cartao.quadro, int(indice) / 3, int(indice) % 3, Qt::AlignTop);

	cartoes.push_back(cartao);
	Marcar(cartoes.back());
}

/* Acerta o botão e a miniatura: a cena da mesa, se já está lá; senão, uma fonte só para mostrar */
void BWAdicionarFonte::Marcar(Cartao &cartao)
{
	OBSSource cena = CenaDaMesa(cartao.item);
	const bool naMesa = cena.Get() != nullptr;

	cartao.botao->setText(naMesa ? T("Na mesa") : T("Adicionar"));
	cartao.botao->setAccessibleName((naMesa ? T("Tirar %1") : T("Adicionar %1")).arg(cartao.item.nome));
	cartao.botao->setToolTip(naMesa ? T("Já está na mesa. Tocar tira da mesa.") : T("Põe na mesa como fonte nova"));
	cartao.botao->setProperty("naMesa", naMesa);
	cartao.botao->setProperty("tirar", false);
	cartao.botao->style()->unpolish(cartao.botao);
	cartao.botao->style()->polish(cartao.botao);

	if (naMesa) {
		cartao.video->DefinirFonteDona(cena);
		return;
	}

	const char *id = obs_get_latest_input_type_id(cartao.item.tipo.c_str());
	OBSData ajustes = Ajustes(cartao.item);
	OBSSourceAutoRelease mostra = id ? obs_source_create_private(id, "bw-miniatura", ajustes) : nullptr;
	cartao.video->DefinirFonteDona(mostra.Get());
}

void BWAdicionarFonte::Alternar(size_t indice)
{
	if (indice >= cartoes.size()) {
		return;
	}

	Cartao &cartao = cartoes[indice];
	Dizer(QString());

	if (pedidoDeTirar >= 0 && pedidoDeTirar != int(indice)) {
		DesistirDeTirar();
	}

	if (CenaDaMesa(cartao.item)) {
		/* primeiro toque: só pergunta. O botão vira "Tirar?" por 5 s; o segundo toque tira. */
		if (pedidoDeTirar != int(indice)) {
			pedidoDeTirar = int(indice);
			cartao.botao->setText(T("Tirar?"));
			cartao.botao->setAccessibleName(T("Confirmar: tirar %1").arg(cartao.item.nome));
			cartao.botao->setToolTip(T("Toque de novo para tirar da mesa. Some sozinho em 5 segundos."));
			cartao.botao->setProperty("tirar", true);
			cartao.botao->style()->unpolish(cartao.botao);
			cartao.botao->style()->polish(cartao.botao);
			tempoDeTirar->start();
			return;
		}
		tempoDeTirar->stop();
		pedidoDeTirar = -1;

		if (aba == Arquivos) {
			if (Tirar(cartao.item)) {
				AbrirAba(aba);
			}
			return;
		}
		Tirar(cartao.item);
	} else {
		/* solta a miniatura ANTES de criar a fonte de verdade: placa de captura só abre uma vez */
		cartao.video->DefinirFonteDona(nullptr);
		obs_wait_for_destroy_queue();
		Adicionar(cartao.item);
	}

	Marcar(cartao);
}

bool BWAdicionarFonte::Adicionar(const Item &item)
{
	const char *id = obs_get_latest_input_type_id(item.tipo.c_str());
	if (!id) {
		Dizer(T("Este tipo de fonte não existe nesta versão do programa."));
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
		obs_data_set_bool(ajustes, "capture_audio", outra.isEmpty());
		recadoDoSom = outra.isEmpty()
				      ? T("%1 entrou com o som do PROGRAMA INTEIRO (todas as janelas e abas dele). Para tirar: painel Som.").arg(item.nome)
				      : T("%1 entrou SEM som: o som desse programa já entra por \"%2\".").arg(item.nome, outra);
	}
	OBSSourceAutoRelease entrada = obs_source_create(id, QT_TO_UTF8(nomeEntrada), ajustes, nullptr);
	if (!entrada) {
		Dizer(T("Não consegui abrir %1.").arg(item.nome));
		return false;
	}

	OBSSceneAutoRelease cena = obs_scene_create(QT_TO_UTF8(nomeCena));
	if (!cena) {
		obs_source_remove(entrada);
		Dizer(T("Não consegui criar a fonte na mesa."));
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
	if (!recadoDoSom.isEmpty()) {
		Dizer(recadoDoSom);
	}
	return true;
}

/* Só tira o que a própria mesa criou, e nunca o que está no ar ou na prévia */
bool BWAdicionarFonte::Tirar(const Item &item)
{
	OBSSource cena = CenaDaMesa(item);
	if (!cena) {
		return false;
	}

	OBSSourceAutoRelease noAr = obs_frontend_get_current_scene();
	OBSSourceAutoRelease previa = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
										  : nullptr;
	if (cena.Get() == noAr.Get()) {
		Dizer(T("%1 está NO AR. Corte para outra fonte antes de tirar.").arg(QT_UTF8(obs_source_get_name(cena))));
		return false;
	}
	if (cena.Get() == previa.Get()) {
		Dizer(T("%1 está na PRÉVIA. Escolha outra fonte na mesa antes de tirar.")
			      .arg(QT_UTF8(obs_source_get_name(cena))));
		return false;
	}

	obs_frontend_source_list cenas = {};
	obs_frontend_get_scenes(&cenas);
	const size_t total = cenas.sources.num;
	obs_frontend_source_list_free(&cenas);
	if (total <= 1) {
		Dizer(T("É a única fonte da mesa: não dá para tirar."));
		return false;
	}

	OBSDataAutoRelease guardado = obs_source_get_private_settings(cena);
	OBSSourceAutoRelease entrada = obs_get_source_by_name(obs_data_get_string(guardado, "bw_fonte_entrada"));

	blog(LOG_INFO, "[BW fontes] tirada da mesa: '%s'", obs_source_get_name(cena));
	obs_source_remove(cena);
	if (entrada) {
		obs_source_remove(entrada);
	}

	emit Mudou();
	return true;
}

/* Janela de escolher arquivo SEM travar o programa: a mesa continua funcionando por trás */
void BWAdicionarFonte::EscolherArquivo()
{
	QFileDialog *janela = new QFileDialog(this, T("Escolher vídeo ou imagem"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFile);
	janela->setNameFilters({T("Vídeos e imagens (*.mp4 *.mov *.mkv *.avi *.webm *.ts *.m4v *.png *.jpg *.jpeg *.bmp *.gif "
				 "*.webp *.tga)"),
				T("Todos os arquivos (*)")});
	janela->setModal(false);

	connect(janela, &QFileDialog::fileSelected, this, [this](const QString &arquivo) {
		if (arquivo.isEmpty()) {
			return;
		}

		ultimaPasta = QFileInfo(arquivo).absolutePath();

		const bool imagem = EhImagem(arquivo);
		Item item;
		item.nome = QFileInfo(arquivo).completeBaseName();
		item.detalhe = imagem ? T("Imagem") : T("Vídeo");
		item.tipo = imagem ? "image_source" : "ffmpeg_source";
		item.chave = QT_TO_UTF8(arquivo);
		item.campo = imagem ? "file" : "local_file";

		if (CenaDaMesa(item)) {
			Dizer(T("%1 já está na mesa.").arg(item.nome));
			return;
		}
		if (Adicionar(item) && isVisible() && aba == Arquivos) {
			AbrirAba(aba);
		}
	});

	janela->show();
}
