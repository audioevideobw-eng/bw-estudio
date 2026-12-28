/******************************************************************************
    BW Estúdio ao vivo: nome e cargo, logo e cronômetro (ver BWCamadas.hpp).
******************************************************************************/
#include "BWCamadas.hpp"
#include "BWOverlay.hpp"

#include <qt-wrappers.hpp>

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <string>

namespace {

BWCamadas *motorDasCamadas = nullptr;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

QSize Tela()
{
	struct obs_video_info ovi = {};
	return obs_get_video_info(&ovi) && ovi.base_width ? QSize(int(ovi.base_width), int(ovi.base_height)) : QSize(1920, 1080);
}

const int kTipos[BWEstilo::TotalDePecas] = {BWOverlay::Nome, BWOverlay::Logo, BWOverlay::Crono};

} // namespace

BWCamadas *BWCamadas::Instalar(QObject *dono)
{
	if (!motorDasCamadas) {
		motorDasCamadas = new BWCamadas(dono);
	}
	return motorDasCamadas;
}

BWCamadas *BWCamadas::Motor()
{
	return motorDasCamadas;
}

BWCamadas::BWCamadas(QObject *dono) : QObject(dono)
{
	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (contando && RestamMs() <= 0) {
			/* chegou a zero: para em 00:00 */
			contando = false;
			restavam = 0;
			blog(LOG_INFO, "[BW camadas] cronometro chegou a zero");
			relogio->stop();
			emit Mudou();
		}
		const QString agora = Relogio();
		if (agora != escrito) {
			escrito = agora;
			Pintar(BWEstilo::Crono);
			emit Mudou();
		}
	});
	for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
		noAr[p] = rascunho[p] = BWEstilo::DeFabrica(p);
		BWOverlay::Peca peca;
		peca.imagem = [this, p]() {
			Montar(p);
			return viva[p];
		};
		peca.onde = [this, p]() { return noAr[p].caixa; };
		BWOverlay::Registrar(kTipos[p], peca);
	}
	if (BWOverlay::Sinais()) {
		connect(BWOverlay::Sinais(), &BWOverlaySinais::Mudou, this, &BWCamadas::Mudou);
	}
	obs_frontend_add_event_callback(BWCamadas::Evento, this);
	obs_frontend_add_save_callback(BWCamadas::Guardar, this);
}

BWCamadas::~BWCamadas()
{
	obs_frontend_remove_event_callback(BWCamadas::Evento, this);
	obs_frontend_remove_save_callback(BWCamadas::Guardar, this);
	if (motorDasCamadas == this) {
		motorDasCamadas = nullptr;
	}
}

void BWCamadas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWCamadas *eu = static_cast<BWCamadas *>(dados);
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		eu->Desmontar();
		emit eu->Mudou();
	} else if (evento == OBS_FRONTEND_EVENT_PROFILE_CHANGED || evento == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		eu->PintarTudo(); /* a tela do evento pode ter mudado de tamanho */
	}
}

/* Salvo com o evento: as pessoas, o logo, os minutos e a aparência. Nada volta no ar sozinho ao abrir. */
void BWCamadas::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	static const char *const chaves[BWEstilo::TotalDePecas] = {"estilo_nome", "estilo_logo", "estilo_cronometro"};
	BWCamadas *eu = static_cast<BWCamadas *>(ponteiro);
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const Pessoa &p : eu->pessoas) {
			OBSDataAutoRelease um = obs_data_create();
			obs_data_set_string(um, "nome", QT_TO_UTF8(p.nome));
			obs_data_set_string(um, "cargo", QT_TO_UTF8(p.cargo));
			obs_data_array_push_back(lista, um);
		}
		obs_data_set_array(meu, "pessoas", lista);
		obs_data_set_int(meu, "atual", eu->atual);
		obs_data_set_string(meu, "logo", QT_TO_UTF8(eu->logo));
		obs_data_set_int(meu, "minutos", eu->minutos);
		for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
			OBSDataAutoRelease um = eu->rascunho[p].Dados();
			obs_data_set_obj(meu, chaves[p], um);
		}
		obs_data_set_obj(dados, "bw_camadas", meu);
		return;
	}

	eu->Desmontar();
	eu->pessoas.clear();
	eu->atual = -1;
	eu->logo.clear();
	eu->imagemDoLogo = QImage();
	eu->minutos = 5;
	for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
		eu->rascunho[p] = BWEstilo::DeFabrica(p);
	}
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_camadas");
	if (meu) {
		OBSDataArrayAutoRelease lista = obs_data_get_array(meu, "pessoas");
		const size_t quantas = lista ? obs_data_array_count(lista) : 0;
		for (size_t i = 0; i < quantas; i++) {
			OBSDataAutoRelease um = obs_data_array_item(lista, i);
			eu->pessoas.append(Pessoa{QT_UTF8(obs_data_get_string(um, "nome")), QT_UTF8(obs_data_get_string(um, "cargo"))});
		}
		const int a = int(obs_data_get_int(meu, "atual"));
		eu->atual = a >= 0 && a < eu->pessoas.size() ? a : (eu->pessoas.isEmpty() ? -1 : 0);
		eu->logo = QT_UTF8(obs_data_get_string(meu, "logo"));
		eu->LerLogo();
		const int m = int(obs_data_get_int(meu, "minutos"));
		eu->minutos = m >= 1 && m <= 180 ? m : 5;
		/* evento de antes de 28/12: o modelo do nome e o canto e o tamanho do logo viram aparência */
		if (obs_data_get_int(meu, "modelo") == 1) {
			eu->rascunho[BWEstilo::Nome].caixa = QRectF(0, 80, 100, 14);
			eu->rascunho[BWEstilo::Nome].faixa = 1.2;
		}
		if (obs_data_has_user_value(meu, "canto_do_logo")) {
			const int t = std::clamp(int(obs_data_get_int(meu, "tamanho_do_logo")), 5, 50);
			const int c = std::clamp(int(obs_data_get_int(meu, "canto_do_logo")), 0, 3);
			const double my = 3.0 * Tela().width() / Tela().height();
			eu->rascunho[BWEstilo::Logo].caixa = QRectF(c == 0 || c == 2 ? 3 : 97 - t, c < 2 ? my : 100 - my - t, t, t);
			eu->AcertarCaixaDoLogo();
		}
		for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
			OBSDataAutoRelease um = obs_data_get_obj(meu, chaves[p]);
			eu->rascunho[p] = BWEstilo::DosDados(um, eu->rascunho[p]);
		}
	}
	for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
		eu->noAr[p] = eu->rascunho[p];
	}
	eu->contando = false;
	eu->relogio->stop();
	eu->restavam = qint64(eu->minutos) * 60000;
	eu->escrito.clear();
	eu->PintarTudo();
	emit eu->Mudou();
}

void BWCamadas::Montar(int p)
{
	if (viva[p]) {
		return;
	}
	const char *const nomes[BWEstilo::TotalDePecas] = {"BW nome e cargo", "BW logo", "BW cronometro"};
	viva[p] = BWPintura::Criar(nomes[p]);
	ensaio[p] = BWPintura::Criar((std::string(nomes[p]) + " (como vai ficar)").c_str());
	Pintar(p);
}

/* as portas já foram fechadas por BWOverlay, que ouve o mesmo aviso; aqui só se soltam as imagens */
void BWCamadas::Desmontar()
{
	BWOverlay::TirarTodos();
	contando = false;
	relogio->stop();
	for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
		viva[p] = nullptr;
		ensaio[p] = nullptr;
	}
}

void BWCamadas::PintarTudo()
{
	for (int p = 0; p < BWEstilo::TotalDePecas; p++) {
		Pintar(p);
	}
}

/* Pinta a imagem que vai para o ar e a da telinha. A troca é inteira: nome novo nunca aparece com o cargo velho. */
void BWCamadas::Pintar(int p)
{
	if (!viva[p]) {
		return;
	}
	QString um, dois;
	const bool temPessoa = atual >= 0 && atual < pessoas.size();
	bool fim = false;
	if (p == BWEstilo::Nome && temPessoa) {
		um = pessoas.at(atual).nome;
		dois = pessoas.at(atual).cargo;
	} else if (p == BWEstilo::Crono) {
		um = Relogio();
	}
	const auto pintar = [&](const OBSSource &onde, const BWEstilo &estilo, bool exemplo) {
		if (p == BWEstilo::Crono) {
			fim = estilo.alerta > 0 && RestamMs() <= qint64(estilo.alerta) * 1000;
		}
		QString a = um, b = dois;
		if (exemplo && p == BWEstilo::Nome && !temPessoa) {
			a = T("Nome da pessoa");
			b = T("Cargo ou empresa");
		} else if (exemplo && p == BWEstilo::Logo && imagemDoLogo.isNull()) {
			a = T("LOGO");
		}
		const bool vazia = !exemplo && ((p == BWEstilo::Nome && !temPessoa) || (p == BWEstilo::Logo && imagemDoLogo.isNull()));
		QPoint lugar;
		const QImage img = vazia ? QImage() : BWEstilos::Pintar(p, estilo, Tela(), a, b, imagemDoLogo, fim, lugar);
		BWPintura::Por(onde, img, lugar);
	};
	pintar(viva[p], noAr[p], false);
	pintar(ensaio[p], rascunho[p], true);
}

bool BWCamadas::NoAr(int p) const
{
	return BWOverlay::PecaNoAr(kTipos[p]);
}

/* no ar, a mudança fica no rascunho até tocar em Aplicar; fora do ar, vale na hora */
void BWCamadas::DefinirEstilo(int p, const BWEstilo &estilo)
{
	if (rascunho[p] == estilo) {
		return;
	}
	rascunho[p] = estilo;
	if (!NoAr(p)) {
		noAr[p] = estilo;
	}
	Pintar(p);
	emit Mudou();
}

bool BWCamadas::Pendente(int p) const
{
	return NoAr(p) && rascunho[p] != noAr[p];
}

void BWCamadas::Aplicar(int p)
{
	if (rascunho[p] == noAr[p]) {
		return;
	}
	noAr[p] = rascunho[p];
	Pintar(p);
	const char *const nomes[BWEstilo::TotalDePecas] = {"nome", "logo", "cronometro"};
	blog(LOG_INFO, "[BW camadas] aparencia aplicada no ar: %s", nomes[p]);
	emit Mudou();
}

void BWCamadas::Descartar(int p)
{
	if (rascunho[p] == noAr[p]) {
		return;
	}
	rascunho[p] = noAr[p];
	Pintar(p);
	emit Mudou();
}

OBSSource BWCamadas::ComoVaiFicar(int p)
{
	Montar(p);
	return ensaio[p];
}

bool BWCamadas::Por(int p, bool sim)
{
	if (sim && !NoAr(p)) {
		noAr[p] = rascunho[p];
		Montar(p);
		Pintar(p);
	}
	const bool deu = BWOverlay::PorPeca(kTipos[p], sim);
	const char *const nomes[BWEstilo::TotalDePecas] = {"nome e cargo", "logo", "cronometro"};
	blog(LOG_INFO, "[BW camadas] %s %s", nomes[p], !deu ? "nao entrou" : (sim ? "NO AR" : "fora do ar"));
	if (!sim) {
		/* o que estava só no rascunho passa a valer para a próxima entrada */
		noAr[p] = rascunho[p];
	}
	emit Mudou();
	return deu;
}

qint64 BWCamadas::RestamMs() const
{
	if (!contando) {
		return restavam;
	}
	const qint64 r = restavam - (QDateTime::currentMSecsSinceEpoch() - comecou);
	return r > 0 ? r : 0;
}

QString BWCamadas::Relogio() const
{
	/* arredonda para cima: mostra 05:00 até completar o primeiro segundo e só chega a 00:00 no fim */
	const qint64 segundos = (RestamMs() + 999) / 1000;
	return QString("%1:%2").arg(segundos / 60, 2, 10, QChar('0')).arg(segundos % 60, 2, 10, QChar('0'));
}

void BWCamadas::Adicionar(const QString &nome, const QString &cargo)
{
	if (nome.trimmed().isEmpty()) {
		return;
	}
	pessoas.append(Pessoa{nome.trimmed(), cargo.trimmed()});
	if (atual < 0) {
		atual = 0;
		Pintar(BWEstilo::Nome);
	}
	blog(LOG_INFO, "[BW camadas] nome e cargo: %d na lista", int(pessoas.size()));
	emit Mudou();
}

void BWCamadas::Tirar(int indice)
{
	if (indice < 0 || indice >= pessoas.size()) {
		return;
	}
	if (indice == atual && NomeNoAr()) {
		emit Aviso(T("Esse nome está no ar. Tire do ar antes de apagar da lista."));
		return;
	}
	pessoas.removeAt(indice);
	if (indice < atual) {
		atual--;
	} else if (indice == atual) {
		atual = pessoas.isEmpty() ? -1 : std::min(atual, int(pessoas.size()) - 1);
	}
	Pintar(BWEstilo::Nome);
	emit Mudou();
}

void BWCamadas::Corrigir(int indice, const QString &nome, const QString &cargo)
{
	if (indice < 0 || indice >= pessoas.size() || nome.trimmed().isEmpty()) {
		return;
	}
	pessoas[indice] = Pessoa{nome.trimmed(), cargo.trimmed()};
	Pintar(BWEstilo::Nome);
	blog(LOG_INFO, "[BW camadas] pessoa %d corrigida%s", indice + 1, indice == atual && NomeNoAr() ? " com o nome no ar" : "");
	emit Mudou();
}

void BWCamadas::Escolher(int indice)
{
	if (indice < 0 || indice >= pessoas.size() || indice == atual) {
		return;
	}
	atual = indice;
	Pintar(BWEstilo::Nome);
	if (NomeNoAr()) {
		blog(LOG_INFO, "[BW camadas] nome trocado com o nome no ar: pessoa %d de %d", atual + 1, int(pessoas.size()));
	}
	emit Mudou();
}

bool BWCamadas::PorNome(bool sim)
{
	if (sim == NomeNoAr()) {
		return true;
	}
	if (sim && (atual < 0 || atual >= pessoas.size())) {
		emit Aviso(T("Escreva um nome antes. Nada foi para o ar."));
		return false;
	}
	return Por(BWEstilo::Nome, sim);
}

/* Lista colada de planilha: uma pessoa por linha; nome e cargo separados por TAB, ponto e vírgula ou " - ".
 * A lista é dado de cliente: não vai para o registro (só a quantidade). */
int BWCamadas::TrazerLista(const QString &texto)
{
	QList<Pessoa> novas;
	for (QString linha : texto.split('\n')) {
		linha = linha.trimmed();
		if (linha.isEmpty()) {
			continue;
		}
		QString nome = linha, cargo;
		for (const QString &separador : {QString("\t"), QString(";"), QString(" - ")}) {
			const int onde = int(linha.indexOf(separador));
			if (onde > 0) {
				nome = linha.left(onde).trimmed();
				cargo = linha.mid(onde + separador.size()).trimmed();
				break;
			}
		}
		if (!nome.isEmpty() && novas.size() < 200) {
			novas.append(Pessoa{nome.left(80), cargo.left(80)});
		}
	}
	if (novas.isEmpty()) {
		return 0;
	}
	for (const Pessoa &p : novas) {
		pessoas.append(p);
	}
	if (atual < 0) {
		atual = 0;
		Pintar(BWEstilo::Nome);
	}
	blog(LOG_INFO, "[BW camadas] lista de nomes trazida: %d pessoas a mais (%d na lista)", int(novas.size()), int(pessoas.size()));
	emit Mudou();
	return int(novas.size());
}

void BWCamadas::LerLogo()
{
	imagemDoLogo = QImage();
	if (!logo.isEmpty()) {
		QImageReader leitor(logo);
		leitor.setAutoTransform(true);
		imagemDoLogo = leitor.read();
	}
}

/* a caixa fica com a proporção do arquivo e encostada no mesmo canto em que estava */
void BWCamadas::AcertarCaixaDoLogo()
{
	if (imagemDoLogo.isNull()) {
		return;
	}
	QRectF &c = rascunho[BWEstilo::Logo].caixa;
	const QSize t = Tela();
	const double razao = double(imagemDoLogo.height()) / imagemDoLogo.width() * t.width() / t.height();
	double l = c.width(), a = l * razao;
	if (a > c.height() && a > 25) { /* logo em pé não pode tomar a tela */
		a = std::max(c.height(), 25.0);
		l = a / razao;
	}
	const bool direita = c.center().x() > 55, meioX = !direita && c.center().x() > 45;
	const bool embaixo = c.center().y() > 55, meioY = !embaixo && c.center().y() > 45;
	const double x = direita ? c.right() - l : (meioX ? c.center().x() - l / 2 : c.left());
	const double y = embaixo ? c.bottom() - a : (meioY ? c.center().y() - a / 2 : c.top());
	c = QRectF(x, y, l, a);
}

void BWCamadas::DefinirLogo(const QString &arquivo)
{
	if (arquivo == logo) {
		return;
	}
	logo = arquivo;
	LerLogo();
	AcertarCaixaDoLogo();
	noAr[BWEstilo::Logo] = rascunho[BWEstilo::Logo];
	Pintar(BWEstilo::Logo);
	blog(LOG_INFO, "[BW camadas] logo escolhido (%d x %d)", imagemDoLogo.width(), imagemDoLogo.height());
	emit Mudou();
}

bool BWCamadas::PorLogo(bool sim)
{
	if (sim == LogoNoAr()) {
		return true;
	}
	if (sim) {
		if (imagemDoLogo.isNull()) {
			LerLogo(); /* o arquivo pode ter voltado (pendrive, rede) */
		}
		if (imagemDoLogo.isNull()) {
			emit Aviso(logo.isEmpty() ? T("Escolha o arquivo do logo. Nada foi para o ar.")
						  : T("Não achei o arquivo do logo. Nada foi para o ar."));
			return false;
		}
	}
	return Por(BWEstilo::Logo, sim);
}

void BWCamadas::DefinirMinutos(int quantos)
{
	quantos = std::max(1, std::min(180, quantos));
	if (quantos == minutos) {
		return;
	}
	minutos = quantos;
	if (!contando) {
		restavam = qint64(minutos) * 60000;
		Pintar(BWEstilo::Crono);
	}
	emit Mudou();
}

void BWCamadas::Comecar()
{
	if (contando) {
		return;
	}
	if (restavam <= 0) {
		restavam = qint64(minutos) * 60000;
	}
	comecou = QDateTime::currentMSecsSinceEpoch();
	contando = true;
	relogio->start();
	blog(LOG_INFO, "[BW camadas] cronometro contando a partir de %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

void BWCamadas::Parar()
{
	if (!contando) {
		return;
	}
	restavam = RestamMs();
	contando = false;
	relogio->stop();
	Pintar(BWEstilo::Crono);
	blog(LOG_INFO, "[BW camadas] cronometro parado em %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

void BWCamadas::Zerar()
{
	contando = false;
	relogio->stop();
	restavam = qint64(minutos) * 60000;
	Pintar(BWEstilo::Crono);
	blog(LOG_INFO, "[BW camadas] cronometro de volta a %s", QT_TO_UTF8(Relogio()));
	emit Mudou();
}

bool BWCamadas::PorCrono(bool sim)
{
	return sim == CronoNoAr() || Por(BWEstilo::Crono, sim);
}
