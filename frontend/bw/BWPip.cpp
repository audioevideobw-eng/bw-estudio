/******************************************************************************
    BW Estúdio ao vivo: PIP (ver BWPip.hpp).
******************************************************************************/
#include "BWPip.hpp"
#include "BWArraste.hpp"
#include "BWCena.hpp"
#include "BWCenaPainel.hpp"
#include "BWEstilo.hpp"
#include "BWOverlay.hpp"

#include <qt-wrappers.hpp>

#include <QAbstractItemView>
#include <QComboBox>
#include <QFile>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

BWPip *motorDoPip = nullptr;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

double MargemY()
{
	const QSize t = BWCena::TelaBase();
	return 3.0 * t.width() / t.height();
}

/* canto: 0 e 1 em cima, 2 e 3 embaixo; pares à esquerda */
void PorNoCanto(BWCamada &c, int canto)
{
	c.x = canto % 2 ? 97 - c.l : 3;
	c.y = canto < 2 ? MargemY() : 100 - MargemY() - c.a;
}

BWCamada DeFabrica()
{
	BWCamada c;
	c.id = "pip";
	c.tipo = BWCamada::Fonte;
	c.l = c.a = 25;
	PorNoCanto(c, 3);
	return c;
}

QByteArray Texto(const BWCamada &c)
{
	BWCenaDoc doc;
	doc.som = BWCenaDoc::SomPrincipal;
	doc.camadas.push_back(c);
	return doc.Texto();
}

bool DoTexto(const QByteArray &texto, BWCamada &c)
{
	BWCenaDoc doc;
	if (!BWCenaDoc::DoTexto(texto, doc) || doc.camadas.empty() || doc.camadas[0].tipo != BWCamada::Fonte) {
		return false;
	}
	c = doc.camadas[0];
	c.id = "pip";
	c.oculta = c.travada = false;
	return true;
}

QStringList FontesDaMesa()
{
	QStringList nomes;
	for (const OBSSource &f : BWCena::FontesDaMesa()) {
		nomes << QT_UTF8(obs_source_get_name(f));
	}
	return nomes;
}

struct Modelo {
	QString nome;
	BWCamada c;
	bool meu = false;
};

QString Arquivo()
{
	return BWCenaPainel::Pasta() + "/modelos/pip.json";
}

QJsonArray LerMeus()
{
	QFile f(Arquivo());
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
}

bool GravarMeus(const QJsonArray &todos)
{
	QSaveFile f(Arquivo());
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(todos).toJson()) > 0 && f.commit();
}

std::vector<Modelo> Modelos()
{
	std::vector<Modelo> todos;
	const auto novo = [&](const char *nome, const std::function<void(BWCamada &)> &como) {
		Modelo m;
		m.nome = T(nome);
		m.c = DeFabrica();
		como(m.c);
		todos.push_back(m);
	};
	novo("Simples", [](BWCamada &) {});
	novo("Cantos arredondados com sombra", [](BWCamada &c) {
		c.mascara = BWCamada::Curva;
		c.cantos = 18;
		c.sombra = true;
	});
	novo("Moldura branca", [](BWCamada &c) { c.espessura = 5; });
	novo("Redondo (rosto)", [](BWCamada &c) {
		c.mascara = BWCamada::Redonda;
		c.corte[0] = c.corte[2] = 21.875;
		c.l = 18;
		c.a = BWPip::AlturaPara(c, c.l);
		c.espessura = 6;
		PorNoCanto(c, 3);
	});
	novo("Em pé (celular)", [](BWCamada &c) {
		c.corte[0] = c.corte[2] = 34;
		c.l = 16;
		c.a = BWPip::AlturaPara(c, c.l);
		c.mascara = BWCamada::Curva;
		c.cantos = 14;
		PorNoCanto(c, 3);
	});
	for (const QJsonValue &v : LerMeus()) {
		Modelo m;
		m.nome = v.toObject().value("nome").toString().left(60);
		m.meu = true;
		if (!m.nome.isEmpty() && DoTexto(QJsonDocument(v.toObject().value("pip").toObject()).toJson(), m.c)) {
			todos.push_back(m);
		}
	}
	return todos;
}

} // namespace

double BWPip::AlturaPara(const BWCamada &c, double largura)
{
	return largura * (100.0 - c.corte[1] - c.corte[3]) / std::max(4.0, 100.0 - c.corte[0] - c.corte[2]);
}

BWPip *BWPip::Instalar(QObject *dono)
{
	if (!motorDoPip) {
		motorDoPip = new BWPip(dono);
	}
	return motorDoPip;
}

BWPip *BWPip::Motor()
{
	return motorDoPip;
}

BWPip::BWPip(QObject *dono) : QObject(dono)
{
	noArAgora = rascunho = DeFabrica();
	BWOverlay::Peca peca;
	peca.imagem = [this]() -> OBSSource {
		if (!FonteExiste()) {
			return OBSSource();
		}
		if (!NoAr()) {
			noArAgora = rascunho;
		}
		Montar();
		Pintar(true);
		return viva ? OBSSource(obs_scene_get_source(viva)) : OBSSource();
	};
	peca.onde = [this]() { return QRectF(noArAgora.x, noArAgora.y, noArAgora.l, noArAgora.a); };
	BWOverlay::Registrar(BWOverlay::Pip, peca);
	if (BWOverlay::Sinais()) {
		connect(BWOverlay::Sinais(), &BWOverlaySinais::Mudou, this, &BWPip::Mudou);
	}
	obs_frontend_add_event_callback(BWPip::Evento, this);
	obs_frontend_add_save_callback(BWPip::Guardar, this);
}

BWPip::~BWPip()
{
	obs_frontend_remove_event_callback(BWPip::Evento, this);
	obs_frontend_remove_save_callback(BWPip::Guardar, this);
	if (motorDoPip == this) {
		motorDoPip = nullptr;
	}
}

void BWPip::Evento(enum obs_frontend_event evento, void *dados)
{
	BWPip *eu = static_cast<BWPip *>(dados);
	switch (evento) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_EXIT:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		/* as fontes do evento vão ser destruídas: a camada solta tudo antes */
		eu->Desmontar();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		eu->LerAntigo();
		if (eu->NoAr() && !eu->FonteExiste()) {
			blog(LOG_WARNING, "[BW pip] a fonte do PIP nao existe mais: PIP fora do ar");
			eu->PorNoAr(false);
		}
		/* a fonte pode ter trocado de nome, voltado ou sumido */
		eu->Pintar(true);
		eu->Pintar(false);
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		break; /* o aviso de "mesma fonte grande e pequena" pode ter mudado */
	default:
		return;
	}
	emit eu->Mudou();
}

/* Salvo com o evento. O PIP NUNCA volta no ar sozinho ao abrir. */
void BWPip::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWPip *eu = static_cast<BWPip *>(ponteiro);
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		obs_data_set_string(meu, "janela", Texto(eu->rascunho).constData());
		obs_data_set_obj(dados, "bw_pip", meu);
		return;
	}
	eu->Desmontar();
	eu->rascunho = DeFabrica();
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_pip");
	eu->eventoAntigo = !meu;
	if (meu) {
		DoTexto(QByteArray(obs_data_get_string(meu, "janela")), eu->rascunho);
	}
	eu->noArAgora = eu->rascunho;
	emit eu->Mudou();
}

/* até 27/12 a escolha ficava marcada na própria fonte: qual, em que canto e de que tamanho */
void BWPip::LerAntigo()
{
	if (!eventoAntigo) {
		return;
	}
	eventoAntigo = false;
	for (const OBSSource &f : BWCena::FontesDaMesa()) {
		OBSDataAutoRelease guardado = obs_source_get_private_settings(f);
		if (!obs_data_get_bool(guardado, "bw_pip")) {
			continue;
		}
		rascunho.fonte = QT_UTF8(obs_source_get_name(f));
		rascunho.fonteUuid = QT_UTF8(obs_source_get_uuid(f));
		const int t = int(obs_data_get_int(guardado, "bw_pip_tamanho"));
		rascunho.l = rascunho.a = (t == 33 || t == 40) ? t : 25;
		PorNoCanto(rascunho, obs_data_has_user_value(guardado, "bw_pip_canto")
					     ? std::clamp(int(obs_data_get_int(guardado, "bw_pip_canto")), 0, 3)
					     : 3);
		noArAgora = rascunho;
		blog(LOG_INFO, "[BW pip] escolha de antes de 28/12 trazida");
		break;
	}
}

void BWPip::Montar()
{
	if (viva && ensaio) {
		return;
	}
	OBSSceneAutoRelease a = obs_scene_create_private("BW PIP"), b = obs_scene_create_private("BW PIP (como vai ficar)");
	viva = a.Get();
	ensaio = b.Get();
}

void BWPip::Pintar(bool aDoAr)
{
	const OBSScene &cena = aDoAr ? viva : ensaio;
	if (!cena || !BWCena::Motor()) {
		return;
	}
	BWCenaDoc doc;
	doc.som = BWCenaDoc::SomPrincipal; /* só a imagem */
	doc.camadas.push_back(aDoAr ? noArAgora : rascunho);
	BWCena::Motor()->Aplicar(obs_scene_get_source(cena), doc, false);
}

void BWPip::Desmontar()
{
	BWOverlay::TirarTodos();
	viva = nullptr;
	ensaio = nullptr;
}

bool BWPip::NoAr() const
{
	return BWOverlay::PecaNoAr(BWOverlay::Pip);
}

bool BWPip::Pendente() const
{
	return NoAr() && Texto(noArAgora) != Texto(rascunho);
}

void BWPip::DefinirJanela(const BWCamada &nova)
{
	rascunho = nova;
	rascunho.id = "pip";
	rascunho.tipo = BWCamada::Fonte;
	if (!NoAr()) {
		noArAgora = rascunho;
	}
	Pintar(false);
	emit Mudou();
}

void BWPip::Aplicar()
{
	if (!Pendente()) {
		return;
	}
	noArAgora = rascunho;
	Pintar(true);
	blog(LOG_INFO, "[BW pip] mudanca aplicada no ar");
	emit Mudou();
}

void BWPip::Descartar()
{
	rascunho = noArAgora;
	Pintar(false);
	emit Mudou();
}

bool BWPip::FonteExiste() const
{
	if (rascunho.fonte.isEmpty()) {
		return false;
	}
	OBSSourceAutoRelease porUuid = rascunho.fonteUuid.isEmpty() ? nullptr : obs_get_source_by_uuid(QT_TO_UTF8(rascunho.fonteUuid));
	if (porUuid && !obs_source_removed(porUuid)) {
		return true;
	}
	OBSSourceAutoRelease porNome = obs_get_source_by_name(QT_TO_UTF8(rascunho.fonte));
	return porNome && !obs_source_removed(porNome);
}

bool BWPip::MesmaDoAr() const
{
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	return doAr && !rascunho.fonte.isEmpty() && rascunho.fonte == QT_UTF8(obs_source_get_name(doAr));
}

void BWPip::DefinirFonte(const QString &nome)
{
	OBSSourceAutoRelease existe = nome.isEmpty() ? nullptr : obs_get_source_by_name(QT_TO_UTF8(nome));
	if (!existe || !obs_source_is_scene(existe)) {
		return; /* só vale nome de fonte que existe na mesa */
	}
	BWCamada nova = rascunho;
	nova.fonte = nome;
	nova.fonteUuid = QT_UTF8(obs_source_get_uuid(existe));
	DefinirJanela(nova);
}

bool BWPip::PorNoAr(bool sim)
{
	if (sim == NoAr()) {
		return true;
	}
	if (sim && !FonteExiste()) {
		blog(LOG_WARNING, "[BW pip] sem fonte escolhida (ou ela nao existe mais): PIP nao foi para o ar");
		return false;
	}
	const bool deu = BWOverlay::PorPeca(BWOverlay::Pip, sim);
	blog(LOG_INFO, "[BW pip] %s: '%s', %.0f%% da tela", !deu ? "nao entrou" : (sim ? "NO AR" : "fora do ar"), QT_TO_UTF8(noArAgora.fonte),
	     noArAgora.l);
	emit Mudou();
	return deu;
}

OBSSource BWPip::ComoVaiFicar()
{
	if (!ensaio) {
		Montar();
		Pintar(false);
	}
	return ensaio ? OBSSource(obs_scene_get_source(ensaio)) : OBSSource();
}

/* ------------------------------------------------------------------ janela */

BWPipPainel::BWPipPainel(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwPip");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWEstilos::Folha("bwPip"));

	QHBoxLayout *tudo = new QHBoxLayout(this);
	tudo->setContentsMargins(16, 14, 16, 14);
	tudo->setSpacing(14);

	QVBoxLayout *esquerda = new QVBoxLayout();
	esquerda->setSpacing(10);
	QHBoxLayout *topo = new QHBoxLayout();
	topo->addWidget(new QLabel(T("Input que aparece pequeno"), this));
	fontes = new QComboBox(this);
	fontes->setAccessibleName(T("Input que aparece pequeno"));
	fontes->setMinimumWidth(220);
	topo->addWidget(fontes, 1);
	esquerda->addLayout(topo);
	tela = new BWArraste(this);
	esquerda->addWidget(tela, 1);
	QLabel *dica = new QLabel(T("Arraste a imagem para o lugar e puxe pela ponta para mudar o tamanho. Alt solta o ímã. O PIP leva só a imagem, sem som."), this);
	dica->setObjectName("bwNota");
	dica->setWordWrap(true);
	esquerda->addWidget(dica);
	recado = new QLabel(this);
	recado->setObjectName("bwRecado");
	recado->setWordWrap(true);
	esquerda->addWidget(recado);
	QHBoxLayout *botoes = new QHBoxLayout();
	botoes->setSpacing(8);
	noAr = new QPushButton(this);
	noAr->setObjectName("bwAoVivo");
	botoes->addWidget(noAr, 1);
	aplicar = new QPushButton(T("Aplicar no ar"), this);
	aplicar->setObjectName("bwForte");
	aplicar->setToolTip(T("Com o PIP no ar, o que você muda só aparece para o público aqui"));
	botoes->addWidget(aplicar);
	descartar = new QPushButton(T("Descartar"), this);
	descartar->setToolTip(T("Volta para o que está no ar"));
	botoes->addWidget(descartar);
	esquerda->addLayout(botoes);
	tudo->addLayout(esquerda, 1);

	QWidget *lado = new QWidget(this);
	lado->setObjectName("bwLado");
	lado->setAttribute(Qt::WA_StyledBackground, true);
	lado->setFixedWidth(352);
	QVBoxLayout *daRolagem = new QVBoxLayout(lado);
	daRolagem->setContentsMargins(12, 8, 6, 8);
	QScrollArea *rolagem = new QScrollArea(lado);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	daRolagem->addWidget(rolagem);
	QWidget *miolo = new QWidget(rolagem);
	miolo->setObjectName("bwMiolo");
	rolagem->setWidget(miolo);
	QVBoxLayout *coluna = new QVBoxLayout(miolo);
	coluna->setContentsMargins(0, 0, 8, 0);
	coluna->setSpacing(7);
	tudo->addWidget(lado);

	const auto parte = [miolo, coluna](const char *texto) {
		QLabel *r = new QLabel(T(texto), miolo);
		r->setObjectName("bwParte");
		coluna->addWidget(r);
	};
	const auto botao = [this, miolo](const char *texto, const char *nome, const std::function<void(BWCamada &)> &como) {
		QPushButton *b = new QPushButton(T(texto), miolo);
		b->setAccessibleName(T(nome));
		b->setToolTip(T(nome));
		connect(b, &QPushButton::clicked, this, [this, como]() { Mudar(como); });
		return b;
	};
	const auto regua = [this, miolo, coluna](int qual, const char *nome, double de, double ate, double passo, const char *sufixo,
						 const std::function<void(BWCamada &, double)> &como) {
		BWRegua *r = new BWRegua(T(nome), de, ate, passo, T(sufixo), miolo);
		connect(r, &BWRegua::Mudou, this, [this, como](double v) { Mudar([como, v](BWCamada &c) { como(c, v); }); });
		coluna->addWidget(r);
		reguas[qual] = r;
	};

	parte("Modelo");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		modelos = new QComboBox(miolo);
		modelos->setAccessibleName(T("Modelo do PIP"));
		modelos->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		l->addWidget(modelos, 1);
		QPushButton *salvar = new QPushButton(T("Salvar"), miolo);
		salvar->setToolTip(T("Guarda este jeito de PIP com um nome, para usar em outros eventos"));
		l->addWidget(salvar);
		apagar = new QPushButton(T("Apagar"), miolo);
		l->addWidget(apagar);
		coluna->addLayout(l);
		connect(modelos, &QComboBox::activated, this, [this](int i) {
			const auto todos = Modelos();
			if (i < 1 || i > int(todos.size())) {
				return;
			}
			const Modelo m = todos[size_t(i - 1)];
			Mudar([m](BWCamada &c) {
				const QString fonte = c.fonte, uuid = c.fonteUuid;
				c = m.c;
				c.fonte = fonte;
				c.fonteUuid = uuid;
			});
			apagar->setEnabled(m.meu);
		});
		connect(salvar, &QPushButton::clicked, this, [this]() {
			QInputDialog *d = new QInputDialog(window());
			d->setAttribute(Qt::WA_DeleteOnClose);
			d->setWindowTitle(T("Salvar modelo"));
			d->setLabelText(T("Nome do modelo"));
			connect(d, &QInputDialog::textValueSelected, this, [this](const QString &t) {
				const QString nome = t.trimmed().left(60);
				BWPip *motor = BWPip::Motor();
				if (nome.isEmpty() || !motor) {
					return;
				}
				BWCamada c = motor->Janela();
				c.fonte.clear(); /* o modelo não leva a fonte deste evento */
				c.fonteUuid.clear();
				QJsonArray todos;
				for (const QJsonValue &v : LerMeus()) {
					if (v.toObject().value("nome").toString() != nome) {
						todos.append(v);
					}
				}
				QJsonObject um;
				um["nome"] = nome;
				um["pip"] = QJsonDocument::fromJson(Texto(c)).object();
				todos.append(um);
				const bool deu = GravarMeus(todos);
				RefazerModelos();
				if (deu) {
					modelos->setCurrentIndex(modelos->count() - 1);
					apagar->setEnabled(true);
				}
				Dizer(deu ? T("Modelo %1 guardado.").arg(nome) : T("Não consegui guardar o modelo."));
			});
			d->open();
		});
		connect(apagar, &QPushButton::clicked, this, [this]() {
			const QString nome = modelos->currentText();
			QJsonArray ficam;
			for (const QJsonValue &v : LerMeus()) {
				if (v.toObject().value("nome").toString() != nome) {
					ficam.append(v);
				}
			}
			GravarMeus(ficam);
			RefazerModelos();
			Dizer(T("Modelo %1 apagado. O PIP de agora não mudou.").arg(nome));
		});
	}

	parte("Lugar e tamanho");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(4);
		const char *const sinais[4] = {"↖", "↗", "↙", "↘"};
		const char *const nomes[4] = {"Em cima, à esquerda", "Em cima, à direita", "Embaixo, à esquerda", "Embaixo, à direita"};
		for (int i = 0; i < 4; i++) {
			l->addWidget(botao(sinais[i], nomes[i], [i](BWCamada &c) { PorNoCanto(c, i); }), 1);
		}
		const char *const letras[3] = {"P", "M", "G"};
		const char *const tamanhos[3] = {"Pequeno", "Médio", "Grande"};
		const double quanto[3] = {25, 33, 40};
		l->addSpacing(8);
		for (int i = 0; i < 3; i++) {
			const double t = quanto[i];
			l->addWidget(botao(letras[i], tamanhos[i],
					   [t](BWCamada &c) {
						   /* cresce a partir do lado em que está encostado */
						   const bool direita = c.x + c.l / 2 > 50, embaixo = c.y + c.a / 2 > 50;
						   const double a = c.a * t / c.l;
						   c.x = direita ? c.x + c.l - t : c.x;
						   c.y = embaixo ? c.y + c.a - a : c.y;
						   c.l = t;
						   c.a = a;
					   }),
				     1);
		}
		coluna->addLayout(l);
	}
	regua(Largura, "Tamanho", 4, 100, 0.1, "%", [](BWCamada &c, double v) {
		c.a = c.a * v / c.l;
		c.l = v;
	});
	regua(Esquerda, "Da esquerda", 0, 98, 0.1, "%", [](BWCamada &c, double v) { c.x = v; });
	regua(Alto, "Do alto", 0, 98, 0.1, "%", [](BWCamada &c, double v) { c.y = v; });

	parte("Cortar as beiradas");
	const char *const lados[4] = {"Esquerda", "Em cima", "Direita", "Embaixo"};
	for (int i = 0; i < 4; i++) {
		regua(CorteE + i, lados[i], 0, 48, 0.5, "%", [i](BWCamada &c, double v) {
			/* o que sobra da imagem fica no mesmo lugar e do mesmo tamanho; a caixa é que encolhe */
			const bool deLado = i == 0 || i == 2;
			const double outro = c.corte[(i + 2) % 4];
			const double era = std::max(4.0, 100 - c.corte[i] - outro), fica = std::max(4.0, 100 - v - outro);
			double &tamanho = deLado ? c.l : c.a, &onde = deLado ? c.x : c.y;
			const double novo = std::max(2.0, tamanho * fica / era);
			if (i < 2) {
				onde += tamanho - novo;
			}
			tamanho = novo;
			c.corte[i] = v;
		});
	}
	regua(Aproximar, "Aproximar", 100, 400, 1, "%", [](BWCamada &c, double v) { c.zoom = v / 100; });

	parte("Moldura");
	{
		QHBoxLayout *l = new QHBoxLayout();
		l->setSpacing(6);
		redondo = botao("Redondo", "Máscara redonda", [](BWCamada &c) {
			if (c.mascara == BWCamada::Redonda) {
				c.mascara = c.cantos > 0 ? BWCamada::Curva : BWCamada::Inteira;
				return;
			}
			/* a caixa vira um quadrado no meio da de antes: círculo de verdade, e não ovo */
			const QSize t = BWCena::TelaBase();
			const double lado = std::min(c.l * t.width(), c.a * t.height()), cx = c.x + c.l / 2, cy = c.y + c.a / 2;
			c.l = lado / t.width();
			c.a = lado / t.height();
			c.x = cx - c.l / 2;
			c.y = cy - c.a / 2;
			c.mascara = BWCamada::Redonda;
		});
		sombra = botao("Sombra", "Sombra atrás do PIP", [](BWCamada &c) { c.sombra = !c.sombra; });
		espelhar = botao("Espelhar", "Inverte a imagem, esquerda com direita", [](BWCamada &c) { c.espelhar = !c.espelhar; });
		for (QPushButton *b : {redondo, sombra, espelhar}) {
			b->setCheckable(true);
			l->addWidget(b);
		}
		corDaBorda = BWEstilos::BotaoDeCor(T("Cor da borda"), miolo, [this](const QString &cor) {
			Mudar([cor](BWCamada &c) {
				c.corDaBorda = cor;
				if (c.espessura <= 0) {
					c.espessura = 6;
				}
			});
		});
		l->addStretch(1);
		l->addWidget(corDaBorda);
		coluna->addLayout(l);
	}
	regua(Borda, "Borda", 0, 40, 1, "", [](BWCamada &c, double v) { c.espessura = v; });
	regua(Cantos, "Cantos", 0, 100, 1, "%", [](BWCamada &c, double v) {
		c.cantos = v;
		c.mascara = v > 0 ? BWCamada::Curva : BWCamada::Inteira;
	});
	regua(Opacidade, "Opacidade", 5, 100, 1, "%", [](BWCamada &c, double v) { c.opacidade = v; });
	coluna->addStretch(1);

	connect(tela, &BWArraste::Mexeu, this, [this](int, const QRectF &r) {
		Mudar([r](BWCamada &c) {
			c.x = r.x();
			c.y = r.y();
			c.l = r.width();
			c.a = r.height();
		});
	});
	connect(fontes, &QComboBox::activated, this, [this]() {
		if (BWPip *motor = BWPip::Motor()) {
			motor->DefinirFonte(fontes->currentText());
		}
	});
	connect(noAr, &QPushButton::clicked, this, [this]() {
		BWPip *motor = BWPip::Motor();
		if (motor && !motor->PorNoAr(!motor->NoAr())) {
			Dizer(T("Escolha o input que aparece pequeno. Nada foi para o ar."));
		}
	});
	connect(aplicar, &QPushButton::clicked, this, []() { BWPip::Motor()->Aplicar(); });
	connect(descartar, &QPushButton::clicked, this, []() { BWPip::Motor()->Descartar(); });
	if (BWPip *motor = BWPip::Motor()) {
		connect(motor, &BWPip::Mudou, this, &BWPipPainel::Atualizar);
	}
	relogio = new QTimer(this);
	relogio->setInterval(500);
	connect(relogio, &QTimer::timeout, this, &BWPipPainel::Atualizar);
}

void BWPipPainel::Dizer(const QString &texto)
{
	recado->setProperty("fixo", texto);
	Atualizar();
	QTimer::singleShot(4000, this, [this, texto]() {
		if (recado->property("fixo").toString() == texto) {
			recado->setProperty("fixo", QString());
			Atualizar();
		}
	});
}

void BWPipPainel::Mudar(const std::function<void(BWCamada &)> &como)
{
	BWPip *motor = BWPip::Motor();
	if (!motor || acertando) {
		return;
	}
	BWCamada c = motor->Janela();
	como(c);
	c.l = std::clamp(c.l, 2.0, 400.0);
	c.a = std::clamp(c.a, 2.0, 400.0);
	motor->DefinirJanela(c);
}

void BWPipPainel::RefazerModelos()
{
	modelos->clear();
	modelos->addItem(T("Escolher um modelo"));
	for (const Modelo &m : Modelos()) {
		modelos->addItem(m.nome);
	}
	apagar->setEnabled(false);
}

void BWPipPainel::Abrir()
{
	aberta = true;
	RefazerModelos();
	Atualizar();
	relogio->start();
}

void BWPipPainel::Fechar()
{
	aberta = false;
	relogio->stop();
	tela->DefinirImagens({});
}

void BWPipPainel::Atualizar()
{
	BWPip *motor = BWPip::Motor();
	if (!motor || !aberta) {
		return;
	}
	const BWCamada &c = motor->Janela();
	acertando = true;

	QStringList queria = FontesDaMesa();
	const bool semEscolha = !motor->FonteExiste();
	if (semEscolha) {
		queria.prepend(T("Escolha o input"));
	}
	QStringList naCaixa;
	for (int i = 0; i < fontes->count(); i++) {
		naCaixa << fontes->itemText(i);
	}
	if (naCaixa != queria) {
		fontes->clear();
		fontes->addItems(queria);
	}
	if (!fontes->view()->isVisible()) {
		fontes->setCurrentIndex(semEscolha ? 0 : int(queria.indexOf(c.fonte)));
	}

	/* atrás, a cena que está no ar (sem as camadas); por cima, o PIP como vai ficar */
	OBSSourceAutoRelease doAr = obs_frontend_get_current_scene();
	tela->DefinirImagens({OBSSource(doAr.Get()), motor->ComoVaiFicar()});
	BWArraste::Peca peca;
	peca.nome = T("PIP");
	peca.caixa = QRectF(c.x, c.y, c.l, c.a);
	peca.sempre = c.mascara == BWCamada::Redonda;
	tela->DefinirPecas({peca}, 0);

	reguas[Largura]->Por(c.l);
	reguas[Esquerda]->Por(c.x);
	reguas[Alto]->Por(c.y);
	for (int i = 0; i < 4; i++) {
		reguas[CorteE + i]->Por(c.corte[i]);
	}
	reguas[Aproximar]->Por(c.zoom * 100);
	reguas[Borda]->Por(c.espessura);
	reguas[Cantos]->Por(c.mascara == BWCamada::Curva ? std::max(0.0, c.cantos) : 0);
	reguas[Cantos]->setEnabled(c.mascara != BWCamada::Redonda);
	reguas[Opacidade]->Por(c.opacidade);
	redondo->setChecked(c.mascara == BWCamada::Redonda);
	sombra->setChecked(c.sombra);
	espelhar->setChecked(c.espelhar);
	BWEstilos::Colorir(corDaBorda, c.corDaBorda);
	acertando = false;

	const bool ar = motor->NoAr(), pendente = motor->Pendente();
	QString frase = recado->property("fixo").toString();
	if (frase.isEmpty()) {
		if (pendente) {
			frase = T("Mudança pronta, ainda não foi para o ar. Toque em Aplicar no ar.");
		} else if (ar) {
			frase = T("PIP NO AR: %1").arg(motor->FonteNoAr());
		} else if (semEscolha) {
			frase = T("PIP fora do ar. Escolha o input que aparece pequeno.");
		} else {
			frase = T("PIP fora do ar. Pronto: %1").arg(c.fonte);
		}
		if (!semEscolha && motor->MesmaDoAr()) {
			frase += T(" · Atenção: esse também é o input que está no ar em tela cheia.");
		}
	}
	if (recado->text() != frase || recado->property("ar").toBool() != ar) {
		recado->setText(frase);
		recado->setAccessibleName(frase);
		recado->setProperty("ar", ar);
		recado->style()->unpolish(recado);
		recado->style()->polish(recado);
	}
	const QString rotulo = ar ? T("Tirar o PIP do ar") : T("Pôr o PIP no ar");
	if (noAr->text() != rotulo) {
		noAr->setText(rotulo);
		noAr->setProperty("ar", ar);
		noAr->style()->unpolish(noAr);
		noAr->style()->polish(noAr);
	}
	noAr->setEnabled(ar || !semEscolha);
	aplicar->setEnabled(pendente);
	descartar->setEnabled(pendente);
}
