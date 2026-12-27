/******************************************************************************
    BW Estúdio ao vivo: Projeto do evento, a tela (ver BWProjeto.hpp).
******************************************************************************/
#include "BWProjeto.hpp"

#include <OBSApp.hpp>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <qt-wrappers.hpp>
#include <util/config-file.h>

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

const char *const kEstilo = R"(
#bwProjeto { background: #06080D; }
#bwProjeto QWidget { font-family: 'Inter', 'Open Sans', 'Segoe UI', Arial, sans-serif; }
#bwProjeto QLabel { color: #F5F1EA; background: transparent; font-size: 13px; }
#bwProjeto QLabel#projTitulo { font-size: 24px; font-weight: 600; }
#bwProjeto QLabel#projParte { font-size: 19px; font-weight: 600; }
#bwProjeto QLabel#projApoio { color: #B4B8C2; font-size: 14px; }
#bwProjeto QLabel#projTotal { font-size: 26px; font-weight: 700; }
#bwProjeto QLabel#projNome { font-size: 15px; font-weight: 600; }
#bwProjeto QLabel#projPronto { color: #7FE0B0; font-size: 12px; }
#bwProjeto QLabel#projFalta { color: #FF8A8F; font-size: 12px; }
#bwProjeto QLabel#projNunca { border: 1px solid #262B36; border-radius: 6px; padding: 10px 12px; }
#bwProjeto QLabel#projAviso { background: #11141B; border-radius: 6px; padding: 10px 16px; font-size: 15px; font-weight: 500; }
#bwProjeto #projLado { background: #11141B; border-radius: 6px; border-top: 3px solid #FFB547; }
#bwProjeto #projLado[abrir="true"] { border-top: 3px solid #3FD0E0; }
#bwProjeto #projLinha { border: 1px solid #262B36; border-radius: 6px; }
#bwProjeto #projLinha[on="true"] { border-color: #FFB547; }
#bwProjeto #projLinha[falta="true"] { border-color: #FF8A8F; }
#bwProjeto QScrollArea, #bwProjeto #projMiolo { background: transparent; border: none; }
#bwProjeto QCheckBox { color: #F5F1EA; font-size: 15px; font-weight: 600; spacing: 12px; background: transparent; }
#bwProjeto QCheckBox::indicator { width: 20px; height: 20px; border: 2px solid #6C7480; border-radius: 4px; background: transparent; }
#bwProjeto QCheckBox::indicator:checked { background: #FFB547; border-color: #FFB547; image: none; }
#bwProjeto QCheckBox:focus { color: #3FD0E0; }
#bwProjeto QPushButton {
	background: transparent; color: #F5F1EA; border: 1px solid #4A5060; border-radius: 6px; padding: 0 16px; margin: 0;
	font-size: 14px; font-weight: 600; height: 38px; min-height: 38px; max-height: 38px;
}
#bwProjeto QPushButton:hover { border-color: #8A90A0; }
#bwProjeto QPushButton:focus { border-color: #3FD0E0; }
#bwProjeto QPushButton:disabled { color: #5B6478; border-color: #2A2F3A; }
#bwProjeto QPushButton#projForte { background: #FFB547; color: #06080D; border: none; font-weight: 700; height: 40px; min-height: 40px; max-height: 40px; }
#bwProjeto QPushButton#projForte:disabled { background: #2A2F3A; color: #6C7480; }
#bwProjeto QPushButton#projTrocar { color: #FFB547; border-color: #FFB547; height: 34px; min-height: 34px; max-height: 34px; }
#bwProjeto QProgressBar { background: #262B36; border: none; border-radius: 4px; height: 8px; min-height: 8px; max-height: 8px; }
#bwProjeto QProgressBar::chunk { background: #FFB547; border-radius: 4px; }
#bwProjeto QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
#bwProjeto QScrollBar::handle:vertical { background: #3A404D; border-radius: 4px; min-height: 28px; }
#bwProjeto QScrollBar::add-line:vertical, #bwProjeto QScrollBar::sub-line:vertical { height: 0; }
)";

QString Peso(qint64 bytes)
{
	const double mega = double(bytes) / (1024.0 * 1024.0);
	if (mega < 1) {
		return T("menos de 1 MB");
	}
	if (mega < 1000) {
		return QString("%1 MB").arg(qRound(mega));
	}
	return QString::number(mega / 1024.0, 'f', 1).replace('.', ',') + " GB";
}

QString Quantos(int n, const char *um, const char *varios)
{
	return QString("%1 %2").arg(n).arg(T(n == 1 ? um : varios));
}

QString Pasta(const char *qual)
{
	char caminho[1024];
	return GetAppConfigPath(caminho, sizeof(caminho), qual) > 0 ? QT_UTF8(caminho) : QString();
}

QString ArquivoDosPapeis()
{
	return Pasta("obs-studio/bw-cenas") + "/papeis.json";
}

/* onde o programa guarda o evento que está aberto */
QString ArquivoDoEvento()
{
	const char *nome = config_get_string(obs_frontend_get_user_config(), "Basic", "SceneCollectionFile");
	if (!nome || !*nome) {
		return QString();
	}
	QString arquivo = QT_UTF8(nome);
	if (!arquivo.endsWith(".json")) {
		arquivo += ".json";
	}
	return Pasta("obs-studio/basic/scenes") + "/" + QFileInfo(arquivo).fileName();
}

bool GravarTexto(const QString &arquivo, const QByteArray &texto)
{
	QDir().mkpath(QFileInfo(arquivo).absolutePath());
	QSaveFile f(arquivo);
	return f.open(QIODevice::WriteOnly) && f.write(texto) == texto.size() && f.commit();
}

/* a caixinha com o sinal de certo desenhado por nós: a folha de estilo só saberia pôr um arquivo de imagem */
class Marcar : public QCheckBox {
public:
	using QCheckBox::QCheckBox;

protected:
	void paintEvent(QPaintEvent *evento) override
	{
		QCheckBox::paintEvent(evento);
		if (isChecked()) {
			QPainter p(this);
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(QPen(QColor("#06080D"), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			const double meio = height() / 2.0;
			p.drawPolyline(QPolygonF({QPointF(7, meio), QPointF(10.8, meio + 4), QPointF(17.5, meio - 4.2)}));
		}
	}
};

void Repintar(QWidget *w)
{
	w->style()->unpolish(w);
	w->style()->polish(w);
}

} // namespace

std::vector<BWProjetoPainel::Aparelho> BWProjetoPainel::Listar(BWPapel::Tipo tipo)
{
	static const struct {
		const char *fonte;
		const char *propriedade;
	} onde[] = {{"dshow_input", "video_device_id"},
		    {"monitor_capture", "monitor_id"},
		    {"window_capture", "window"},
		    {"wasapi_input_capture", "device_id"},
		    {"wasapi_output_capture", "device_id"}};
	std::vector<Aparelho> lista;
	const char *id = obs_get_latest_input_type_id(onde[int(tipo)].fonte);
	if (!id) {
		return lista;
	}
	OBSSourceAutoRelease provisoria = obs_source_create_private(id, "bw-lista", nullptr);
	obs_properties_t *props = provisoria ? obs_source_properties(provisoria) : nullptr;
	obs_property_t *p = props ? obs_properties_get(props, onde[int(tipo)].propriedade) : nullptr;
	if (p && obs_property_get_type(p) == OBS_PROPERTY_LIST && obs_property_list_format(p) == OBS_COMBO_FORMAT_STRING) {
		for (size_t i = 0; i < obs_property_list_item_count(p); i++) {
			const char *nomeDele = obs_property_list_item_name(p, i);
			const char *chave = obs_property_list_item_string(p, i);
			if (!obs_property_list_item_disabled(p, i) && nomeDele && *nomeDele && chave && *chave &&
			    strcmp(chave, "DUMMY") != 0) {
				lista.push_back({QT_UTF8(chave), QT_UTF8(nomeDele)});
			}
		}
	}
	if (props) {
		obs_properties_destroy(props);
	}
	return lista;
}

BWProjetoPainel::BWProjetoPainel(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwProjeto");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(kEstilo);
	setFocusPolicy(Qt::StrongFocus);

	QVBoxLayout *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(24, 14, 24, 16);
	coluna->setSpacing(14);

	QHBoxLayout *topo = new QHBoxLayout();
	topo->setSpacing(12);
	QLabel *titulo = new QLabel(T("Projeto do evento"), this);
	titulo->setObjectName("projTitulo");
	nome = new QLabel(this);
	nome->setObjectName("projApoio");
	abrir = new QPushButton(T("Abrir projeto"), this);
	exportar = new QPushButton(T("Exportar projeto"), this);
	exportar->setObjectName("projForte");
	voltar = new QPushButton(T("Voltar para a mesa"), this);
	topo->addWidget(titulo);
	topo->addWidget(nome);
	topo->addStretch(1);
	topo->addWidget(abrir);
	topo->addWidget(exportar);
	topo->addWidget(voltar);
	coluna->addLayout(topo);
	connect(abrir, &QPushButton::clicked, this, &BWProjetoPainel::AbrirArquivo);
	connect(exportar, &QPushButton::clicked, this, &BWProjetoPainel::Exportar);
	connect(voltar, &QPushButton::clicked, this, [this]() { emit Voltar(); });

	QHBoxLayout *corpo = new QHBoxLayout();
	corpo->setSpacing(20);
	coluna->addLayout(corpo, 1);

	const auto lado = [&](bool paraAbrir, const QString &texto) {
		QWidget *w = new QWidget(this);
		w->setObjectName("projLado");
		w->setProperty("abrir", paraAbrir);
		w->setAttribute(Qt::WA_StyledBackground, true);
		QVBoxLayout *c = new QVBoxLayout(w);
		c->setContentsMargins(18, 16, 18, 16);
		c->setSpacing(10);
		QLabel *t = new QLabel(texto, w);
		t->setObjectName("projParte");
		c->addWidget(t);
		corpo->addWidget(w, 1);
		return c;
	};

	/* ----- levar ----- */
	QVBoxLayout *levar = lado(false, T("Levar para outro computador"));
	QLabel *apoio = new QLabel(T("Marque o que vai no arquivo."), this);
	apoio->setObjectName("projApoio");
	levar->addWidget(apoio);
	QScrollArea *rolaItens = new QScrollArea(this);
	rolaItens->setWidgetResizable(true);
	rolaItens->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	QWidget *mioloItens = new QWidget(rolaItens);
	mioloItens->setObjectName("projMiolo");
	QVBoxLayout *colunaItens = new QVBoxLayout(mioloItens);
	colunaItens->setContentsMargins(0, 0, 0, 0);
	colunaItens->setSpacing(10);
	rolaItens->setWidget(mioloItens);
	levar->addWidget(rolaItens, 1);
	const char *const nomes[6] = {"Cenas e fontes",           "GC, nomes e artes",          "Som e volumes",
				      "Teclas de atalho",         "Vídeos e imagens do evento", "Ajustes de gravação"};
	for (int i = 0; i < 6; i++) {
		QWidget *linha = new QWidget(mioloItens);
		linha->setObjectName("projLinha");
		linha->setAttribute(Qt::WA_StyledBackground, true);
		QHBoxLayout *l = new QHBoxLayout(linha);
		l->setContentsMargins(14, 9, 14, 9);
		QVBoxLayout *textos = new QVBoxLayout();
		textos->setSpacing(1);
		itens[i] = new Marcar(T(nomes[i]), linha);
		itens[i]->setChecked(i != 5);
		detalhes[i] = new QLabel(linha);
		detalhes[i]->setObjectName("projApoio");
		detalhes[i]->setIndent(34);
		textos->addWidget(itens[i]);
		textos->addWidget(detalhes[i]);
		tamanhos[i] = new QLabel(linha);
		tamanhos[i]->setObjectName("projNome");
		l->addLayout(textos, 1);
		l->addWidget(tamanhos[i]);
		colunaItens->addWidget(linha);
		connect(itens[i], &QCheckBox::toggled, this, [this, i](bool sim) {
			AcertarLista();
			Dizer(i == 4 && !sim ? T("Sem os vídeos, o outro computador vai pedir onde eles estão.")
					     : T("Um arquivo só, com o que estiver marcado."));
		});
	}
	/* sem as cenas não existe projeto: vai sempre */
	itens[0]->setEnabled(false);
	colunaItens->addStretch(1);
	QHBoxLayout *linhaTotal = new QHBoxLayout();
	QLabel *rotuloTotal = new QLabel(T("Tamanho do arquivo"), this);
	rotuloTotal->setObjectName("projApoio");
	total = new QLabel(this);
	total->setObjectName("projTotal");
	linhaTotal->addWidget(rotuloTotal);
	linhaTotal->addStretch(1);
	linhaTotal->addWidget(total);
	levar->addLayout(linhaTotal);
	QLabel *nunca = new QLabel(T("<b style='color:#7FE0B0'>Nunca vai no arquivo:</b> chave de transmissão, senhas e endereços. Eles são "
				     "digitados em cada computador."),
				   this);
	nunca->setObjectName("projNunca");
	nunca->setWordWrap(true);
	levar->addWidget(nunca);

	/* ----- abrir ----- */
	QVBoxLayout *receber = lado(true, T("Ao abrir neste computador"));
	dica = new QLabel(this);
	dica->setObjectName("projApoio");
	dica->setWordWrap(true);
	receber->addWidget(dica);
	QScrollArea *rola = new QScrollArea(this);
	rola->setWidgetResizable(true);
	rola->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	QWidget *miolo = new QWidget(rola);
	miolo->setObjectName("projMiolo");
	linhas = new QVBoxLayout(miolo);
	linhas->setContentsMargins(0, 0, 0, 0);
	linhas->setSpacing(10);
	rola->setWidget(miolo);
	receber->addWidget(rola, 1);
	QHBoxLayout *pe = new QHBoxLayout();
	resumo = new QLabel(this);
	resumo->setObjectName("projNome");
	resumo->setWordWrap(true);
	naMesa = new QPushButton(T("Abrir na mesa"), this);
	naMesa->setObjectName("projForte");
	connect(naMesa, &QPushButton::clicked, this, &BWProjetoPainel::AbrirNaMesa);
	pe->addWidget(resumo, 1);
	pe->addWidget(naMesa);
	receber->addLayout(pe);

	QHBoxLayout *andamento = new QHBoxLayout();
	barra = new QProgressBar(this);
	barra->setRange(0, 1000);
	barra->setTextVisible(false);
	barra->setAccessibleName(T("Andamento"));
	cancelar = new QPushButton(T("Cancelar"), this);
	connect(cancelar, &QPushButton::clicked, this, [this]() {
		parar = true;
		Dizer(T("Cancelando..."));
	});
	andamento->addWidget(barra, 1);
	andamento->addWidget(cancelar);
	coluna->addLayout(andamento);

	aviso = new QLabel(this);
	aviso->setObjectName("projAviso");
	aviso->setWordWrap(true);
	aviso->setMinimumHeight(42);
	coluna->addWidget(aviso);
	Trabalhar(false);
}

BWProjetoPainel::~BWProjetoPainel()
{
	parar = true;
	if (trabalho.joinable()) {
		trabalho.join();
	}
}

void BWProjetoPainel::Dizer(const QString &texto)
{
	aviso->setText(texto);
}

void BWProjetoPainel::Trabalhar(bool sim)
{
	trabalhando = sim;
	barra->setVisible(sim);
	cancelar->setVisible(sim);
	barra->setValue(0);
	abrir->setEnabled(!sim);
	exportar->setEnabled(!sim);
	voltar->setEnabled(!sim);
	naMesa->setEnabled(!sim && !arquivoAberto.isEmpty());
	for (int i = 1; i < 6; i++) {
		itens[i]->setEnabled(!sim);
	}
}

BWEscolhasDoProjeto BWProjetoPainel::Escolhas() const
{
	BWEscolhasDoProjeto e;
	e.gc = itens[1]->isChecked();
	e.som = itens[2]->isChecked();
	e.saidas = itens[3]->isChecked();
	e.midias = itens[4]->isChecked();
	e.gravacao = itens[5]->isChecked();
	return e;
}

void BWProjetoPainel::Abrir()
{
	arquivoAberto.clear();
	aberto = BWConteudoDoProjeto();
	lembrados.clear();
	QFile f(ArquivoDosPapeis());
	if (f.open(QIODevice::ReadOnly)) {
		const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
		for (auto it = o.begin(); it != o.end(); ++it) {
			lembrados[it.key()] = it.value().toString();
		}
	}
	/* o programa grava o evento um instante depois de pedir: lê quando já está no disco */
	obs_frontend_save();
	LerEvento();
	QTimer::singleShot(400, this, [this]() {
		if (!trabalhando) {
			LerEvento();
		}
	});
	MostrarPapeis();
	Dizer(T("Um arquivo só. Dá para levar no pendrive ou guardar como reserva do evento."));
	setFocus();
	blog(LOG_INFO, "[BW projeto] tela aberta");
}

bool BWProjetoPainel::Fechar()
{
	if (trabalhando) {
		Dizer(T("Espere terminar, ou toque em Cancelar."));
		return false;
	}
	return true;
}

void BWProjetoPainel::LerEvento()
{
	QFile f(ArquivoDoEvento());
	evento = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
	nome->setText(evento["name"].toString());
	AcertarLista();
}

void BWProjetoPainel::AcertarLista()
{
	const BWEscolhasDoProjeto escolhas = Escolhas();
	conteudo = BWProjetoArquivo::Limpar(evento, escolhas);
	if (escolhas.gravacao) {
		QMap<QString, QString> ini;
		config_t *perfil = obs_frontend_get_profile_config();
		for (size_t s = 0; perfil && s < config_num_sections(perfil); s++) {
			const char *secao = config_get_section(perfil, s);
			for (const char *chave : {"BaseCX", "BaseCY", "OutputCX", "OutputCY", "FPSType", "FPSCommon", "FPSInt", "FPSNum", "FPSDen",
						  "ScaleType", "SampleRate", "ChannelSetup", "Mode", "RecQuality", "RecFormat2", "RecEncoder",
						  "RecTracks", "RecAudioEncoder", "Track1Bitrate", "RecSplitFile"}) {
				if (config_has_user_value(perfil, secao, chave)) {
					ini[QString("%1/%2").arg(QT_UTF8(secao), chave)] = QT_UTF8(config_get_string(perfil, secao, chave));
				}
			}
		}
		conteudo.gravacao = BWProjetoArquivo::LimparGravacao(ini);
	}
	/* o detalhe mostra o que existe, mesmo desmarcado */
	const BWConteudoDoProjeto tudo = BWProjetoArquivo::Limpar(evento, BWEscolhasDoProjeto());
	qint64 bytes = 0;
	int faltam = 0;
	for (const BWMidiaDoProjeto &m : tudo.midias) {
		bytes += m.tamanho;
		faltam += m.existe ? 0 : 1;
	}
	const int quantas = int(tudo.midias.size());
	detalhes[0]->setText(T("%1, com posições e recortes. Vai sempre.").arg(Quantos(tudo.cenas, "fonte ou cena", "fontes e cenas")));
	detalhes[1]->setText(T("%1, %2").arg(Quantos(tudo.pessoas, "pessoa", "pessoas"), Quantos(tudo.artes, "arte", "artes")));
	detalhes[2]->setText(T("Por papel, não por aparelho"));
	detalhes[3]->setText(T("As teclas que você escolheu"));
	detalhes[4]->setText(faltam ? T("%1, %2 não achei aqui").arg(Quantos(quantas, "arquivo", "arquivos")).arg(faltam)
				    : (quantas == 1 ? T("1 arquivo, copiado junto") : T("%1 arquivos, copiados junto").arg(quantas)));
	detalhes[5]->setText(T("Qualidade e formato, sem a pasta"));
	for (int i = 0; i < 6; i++) {
		tamanhos[i]->setText(Peso(i == 4 ? bytes : 0));
		QWidget *linha = itens[i]->parentWidget();
		linha->setProperty("on", itens[i]->isChecked());
		Repintar(linha);
	}
	total->setText(Peso(BWProjetoArquivo::Tamanho(conteudo, escolhas.midias)));
}

/* ----- exportar ----- */

void BWProjetoPainel::Exportar()
{
	if (conteudo.cenas == 0) {
		Dizer(T("O evento está vazio. Ponha pelo menos uma fonte na mesa."));
		return;
	}
	QFileDialog *janela = new QFileDialog(window(), T("Exportar o projeto"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setAcceptMode(QFileDialog::AcceptSave);
	janela->setNameFilter(T("Projeto do BW Estúdio (*.bwprojeto)"));
	janela->setDefaultSuffix("bwprojeto");
	QString sugestao = conteudo.nome;
	sugestao.replace(QRegularExpression("[^\\w \\-]", QRegularExpression::UseUnicodePropertiesOption), "");
	janela->selectFile((sugestao.isEmpty() ? T("Evento") : sugestao) + ".bwprojeto");
	janela->setModal(false);
	connect(janela, &QFileDialog::fileSelected, this, [this](const QString &arquivo) {
		ultimaPasta = QFileInfo(arquivo).absolutePath();
		Trabalhar(true);
		Dizer(T("Gravando o projeto. A mesa continua funcionando."));
		parar = false;
		if (trabalho.joinable()) {
			trabalho.join();
		}
		const BWConteudoDoProjeto oQue = conteudo;
		const bool comMidias = Escolhas().midias;
		trabalho = std::thread([this, arquivo, oQue, comMidias]() {
			QString erro;
			int visto = -1;
			const bool foi = BWProjetoArquivo::Gravar(
				arquivo, oQue, comMidias, erro,
				[this, &visto](double quanto) {
					const int v = int(quanto * 1000);
					if (v != visto) {
						visto = v;
						QMetaObject::invokeMethod(barra, [this, v]() { barra->setValue(v); });
					}
				},
				parar);
			QMetaObject::invokeMethod(this, [this, foi, erro, arquivo, avisos = oQue.avisos]() {
				Trabalhar(false);
				blog(LOG_INFO, "[BW projeto] exportar: %s", foi ? "pronto" : "nao terminou");
				Dizer(foi ? T("Projeto gravado: %1 (%2). ").arg(QFileInfo(arquivo).fileName(), Peso(QFileInfo(arquivo).size())) +
						    avisos.join(" ")
					  : erro);
			});
		});
	});
	janela->show();
}

/* ----- abrir ----- */

void BWProjetoPainel::AbrirArquivo()
{
	QFileDialog *janela = new QFileDialog(window(), T("Abrir um projeto"), ultimaPasta);
	janela->setAttribute(Qt::WA_DeleteOnClose);
	janela->setFileMode(QFileDialog::ExistingFile);
	janela->setNameFilter(T("Projeto do BW Estúdio (*.bwprojeto)"));
	janela->setModal(false);
	connect(janela, &QFileDialog::fileSelected, this, [this](const QString &arquivo) {
		ultimaPasta = QFileInfo(arquivo).absolutePath();
		QString erro;
		BWConteudoDoProjeto lido;
		if (!BWProjetoArquivo::LerCabecalho(arquivo, lido, erro)) {
			Dizer(erro);
			return;
		}
		aberto = lido;
		arquivoAberto = arquivo;
		AcharParecidos();
		MostrarPapeis();
		Trabalhar(false);
		Dizer(T("Projeto %1 lido. Confira os papéis e toque em Abrir na mesa.").arg(aberto.nome));
	});
	janela->show();
}

/* Primeiro o aparelho que já fez este papel neste computador. Depois, só quando não há dúvida: uma câmera para um
 * papel de câmera. Com dúvida, fica por escolher: palpite errado no evento é pior que pergunta. */
void BWProjetoPainel::AcharParecidos()
{
	for (int tipo = 0; tipo < 5; tipo++) {
		const std::vector<Aparelho> daqui = Listar(BWPapel::Tipo(tipo));
		std::vector<BWPapel *> papeis;
		QSet<QString> usados;
		for (BWPapel &p : aberto.papeis) {
			if (int(p.tipo) != tipo) {
				continue;
			}
			papeis.push_back(&p);
			for (const Aparelho &a : daqui) {
				if (lembrados.value(p.nome) == a.chave && !usados.contains(a.chave)) {
					p.aparelho = a.chave;
					p.nomeDoAparelho = a.nome;
					usados.insert(a.chave);
				}
			}
		}
		if (tipo == BWPapel::Microfone || tipo == BWPapel::SomDoPC) {
			/* o "Padrão" do computador serve para o primeiro */
			for (const Aparelho &a : daqui) {
				if (a.chave == "default" && !papeis.empty() && papeis.front()->aparelho.isEmpty() && !usados.contains(a.chave)) {
					papeis.front()->aparelho = a.chave;
					papeis.front()->nomeDoAparelho = a.nome;
				}
			}
		} else if (tipo == BWPapel::Camera && papeis.size() == 1 && daqui.size() == 1 && papeis.front()->aparelho.isEmpty()) {
			papeis.front()->aparelho = daqui.front().chave;
			papeis.front()->nomeDoAparelho = daqui.front().nome;
		}
	}
}

void BWProjetoPainel::MostrarPapeis()
{
	while (QLayoutItem *item = linhas->takeAt(0)) {
		if (item->widget()) {
			item->widget()->hide();
			item->widget()->deleteLater();
		}
		delete item;
	}
	const bool tem = !arquivoAberto.isEmpty();
	dica->setText(!tem ? T("Toque em Abrir projeto. Ele traz os papéis, e você diz qual aparelho daqui faz cada um. O evento que está aberto "
			       "agora continua guardado.")
			   : (aberto.papeis.empty() ? T("Este projeto não precisa de nenhum aparelho.")
						    : T("O projeto traz os papéis. Diga qual aparelho daqui faz cada um.")));
	int faltam = 0;
	for (int i = 0; tem && i < int(aberto.papeis.size()); i++) {
		const BWPapel &p = aberto.papeis[size_t(i)];
		const bool falta = p.aparelho.isEmpty();
		faltam += falta ? 1 : 0;
		QWidget *linha = new QWidget(linhas->parentWidget());
		linha->setObjectName("projLinha");
		linha->setAttribute(Qt::WA_StyledBackground, true);
		linha->setProperty("falta", falta);
		QHBoxLayout *l = new QHBoxLayout(linha);
		l->setContentsMargins(14, 9, 14, 9);
		l->setSpacing(12);
		QVBoxLayout *textos = new QVBoxLayout();
		textos->setSpacing(1);
		QLabel *dele = new QLabel(p.nome, linha);
		dele->setObjectName("projNome");
		QLabel *estado = new QLabel(falta ? T("Falta escolher") : T("Pronto"), linha);
		estado->setObjectName(falta ? "projFalta" : "projPronto");
		textos->addWidget(dele);
		textos->addWidget(estado);
		QLabel *aparelho = new QLabel(falta ? T("Nenhum aparelho escolhido") : p.nomeDoAparelho, linha);
		aparelho->setWordWrap(true);
		QPushButton *trocar = new QPushButton(falta ? T("Escolher") : T("Trocar"), linha);
		trocar->setObjectName("projTrocar");
		trocar->setAccessibleName(T("Escolher o aparelho de %1").arg(p.nome));
		connect(trocar, &QPushButton::clicked, this, [this, i, trocar]() { Trocar(i, trocar); });
		l->addLayout(textos, 1);
		l->addWidget(aparelho, 1);
		l->addWidget(trocar);
		linhas->addWidget(linha);
		linha->show();
	}
	linhas->addStretch(1);
	resumo->setText(!tem ? QString()
			     : (faltam == 0 ? T("Tudo pronto neste computador.")
					    : (faltam == 1 ? T("Falta 1 papel. O resto já funciona.")
							   : T("Faltam %1 papéis. O resto já funciona.").arg(faltam))));
	resumo->setStyleSheet(faltam ? "color: #FFB547;" : "color: #7FE0B0;");
	naMesa->setEnabled(tem && !trabalhando);
}

void BWProjetoPainel::Trocar(int qual, QPushButton *botao)
{
	if (qual < 0 || qual >= int(aberto.papeis.size()) || trabalhando) {
		return;
	}
	const std::vector<Aparelho> daqui = Listar(aberto.papeis[size_t(qual)].tipo);
	QMenu *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	const auto usar = [this, qual](const Aparelho &a) {
		BWPapel &p = aberto.papeis[size_t(qual)];
		p.aparelho = a.chave;
		p.nomeDoAparelho = a.nome;
		MostrarPapeis();
		Dizer(a.chave.isEmpty() ? T("%1 fica sem aparelho por enquanto. Nenhuma cena quebra.").arg(p.nome)
					: T("%1: %2. As cenas não mudam.").arg(p.nome, a.nome));
	};
	for (const Aparelho &a : daqui) {
		QAction *acao = menu->addAction(QString(a.nome).replace('&', "&&"));
		connect(acao, &QAction::triggered, this, [usar, a]() { usar(a); });
	}
	if (daqui.empty()) {
		menu->addAction(T("Não achei nenhum aparelho deste tipo"))->setEnabled(false);
	}
	menu->addSeparator();
	connect(menu->addAction(T("Hoje não vou usar")), &QAction::triggered, this, [usar]() { usar(Aparelho()); });
	menu->popup(botao->mapToGlobal(QPoint(0, botao->height())));
}

void BWProjetoPainel::AbrirNaMesa()
{
	if (arquivoAberto.isEmpty() || trabalhando) {
		return;
	}
	if (obs_frontend_recording_active() || obs_frontend_streaming_active()) {
		Dizer(T("Está gravando ou transmitindo. Pare antes de abrir outro projeto."));
		return;
	}
	QJsonObject guardar;
	for (const BWPapel &p : aberto.papeis) {
		if (!p.aparelho.isEmpty()) {
			lembrados[p.nome] = p.aparelho;
		}
	}
	for (auto it = lembrados.begin(); it != lembrados.end(); ++it) {
		guardar[it.key()] = it.value();
	}
	GravarTexto(ArquivoDosPapeis(), QJsonDocument(guardar).toJson(QJsonDocument::Compact));

	Trabalhar(true);
	Dizer(T("Abrindo o projeto e copiando os vídeos."));
	parar = false;
	if (trabalho.joinable()) {
		trabalho.join();
	}
	/* cada abertura numa pasta nova: abrir de novo não mexe nos vídeos da primeira vez */
	QString limpo = aberto.nome;
	limpo.replace(QRegularExpression("[^\\w \\-]", QRegularExpression::UseUnicodePropertiesOption), "");
	const QString base = Pasta("obs-studio/bw-projetos") + "/" + (limpo.trimmed().isEmpty() ? T("Evento") : limpo.trimmed());
	QString pasta = base;
	for (int n = 2; QFileInfo::exists(pasta) && n < 1000; n++) {
		pasta = QString("%1 %2").arg(base).arg(n);
	}
	trabalho = std::thread([this, arquivo = arquivoAberto, pasta]() {
		QMap<QString, QString> midias;
		QString erro;
		int visto = -1;
		const bool foi = BWProjetoArquivo::Extrair(
			arquivo, pasta, midias, erro,
			[this, &visto](double quanto) {
				const int v = int(quanto * 1000);
				if (v != visto) {
					visto = v;
					QMetaObject::invokeMethod(barra, [this, v]() { barra->setValue(v); });
				}
			},
			parar);
		if (!foi) {
			QDir(pasta).removeRecursively();
		}
		QMetaObject::invokeMethod(this, [this, foi, erro, midias]() {
			Trabalhar(false);
			if (!foi) {
				Dizer(erro);
				return;
			}
			Terminar(midias);
		});
	});
}

void BWProjetoPainel::Terminar(const QMap<QString, QString> &midias)
{
	/* nome livre, para não passar por cima de um evento que já existe aqui */
	QSet<QString> existem;
	char **nomes = obs_frontend_get_scene_collections();
	for (char **n = nomes; n && *n; n++) {
		existem.insert(QT_UTF8(*n).toLower());
	}
	bfree(nomes);
	const QString base = aberto.nome.isEmpty() ? T("Evento") : aberto.nome;
	QString novo = base;
	for (int n = 2; existem.contains(novo.toLower()) && n < 1000; n++) {
		novo = QString("%1 %2").arg(base).arg(n);
	}
	const QJsonObject colecao = BWProjetoArquivo::Montar(aberto, midias, novo);
	const QString pasta = Pasta("obs-studio/basic/scenes");
	QString arquivo;
	for (int n = 1; n < 10000; n++) {
		arquivo = QString("%1/Projeto_BW_%2.json").arg(pasta).arg(n);
		if (!QFileInfo::exists(arquivo)) {
			break;
		}
	}
	if (!GravarTexto(arquivo, QJsonDocument(colecao).toJson())) {
		Dizer(T("Não consegui gravar o evento neste computador."));
		return;
	}
	/* medidas da gravação, só se vieram no projeto. Codificador que este computador não tem fica como estava. */
	if (!aberto.gravacao.isEmpty()) {
		config_t *perfil = obs_frontend_get_profile_config();
		for (auto it = aberto.gravacao.begin(); perfil && it != aberto.gravacao.end(); ++it) {
			const QString secao = it.key().section('/', 0, 0), chave = it.key().section('/', 1);
			const QString valor = it.value().toString();
			if (chave == "RecEncoder") {
				bool existe = false;
				const char *id = nullptr;
				for (size_t i = 0; obs_enum_encoder_types(i, &id); i++) {
					existe = existe || valor == QT_UTF8(id);
				}
				if (!existe) {
					continue;
				}
			}
			config_set_string(perfil, QT_TO_UTF8(secao), QT_TO_UTF8(chave), QT_TO_UTF8(valor));
		}
		if (perfil) {
			config_save_safe(perfil, "tmp", nullptr);
			obs_frontend_reset_video();
		}
	}
	QMainWindow *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	const bool listou = QMetaObject::invokeMethod(janela, "RefreshSceneCollections", Qt::DirectConnection, Q_ARG(bool, true));
	bool achou = false;
	char **depois = obs_frontend_get_scene_collections();
	for (char **n = depois; n && *n; n++) {
		achou = achou || novo == QT_UTF8(*n);
	}
	bfree(depois);
	if (!listou || !achou) {
		QFile::remove(arquivo);
		blog(LOG_ERROR, "[BW projeto] o evento gravado nao entrou na lista (%d %d)", int(listou), int(achou));
		Dizer(T("Não consegui abrir o evento. O que estava na mesa continua igual."));
		return;
	}
	int faltam = 0;
	for (const BWPapel &p : aberto.papeis) {
		faltam += p.aparelho.isEmpty() ? 1 : 0;
	}
	int semVideo = 0;
	for (const BWMidiaDoProjeto &m : aberto.midias) {
		semVideo += m.existe ? 0 : 1;
	}
	blog(LOG_INFO, "[BW projeto] aberto: %d papeis, %d sem aparelho, %d arquivos, %d faltando", int(aberto.papeis.size()), faltam,
	     int(aberto.midias.size()), semVideo);
	const QString recado = T("Projeto %1 aberto. Nada foi para o ar.").arg(novo) +
			       (faltam ? T(" Sem aparelho: %1.").arg(faltam) : QString()) +
			       (semVideo ? T(" Vídeos ou imagens que não vieram: %1.").arg(semVideo) : QString());
	arquivoAberto.clear();
	emit Voltar();
	/* a troca do evento acontece com a mesa já na frente */
	const QByteArray nomeNovo = novo.toUtf8();
	QTimer::singleShot(0, this, [this, nomeNovo, recado]() {
		obs_frontend_set_current_scene_collection(nomeNovo.constData());
		BPtr<char> atual = obs_frontend_get_current_scene_collection();
		if (nomeNovo != static_cast<const char *>(atual)) {
			blog(LOG_ERROR, "[BW projeto] a mesa nao trocou para o evento aberto");
			emit Mudou(T("O evento foi copiado, mas a mesa não trocou para ele."));
			return;
		}
		emit Mudou(recado);
	});
}
