/******************************************************************************
    BW Estúdio ao vivo: o motor da lista de áudio (ver BWMusicas.hpp).
******************************************************************************/
#include "BWMusicas.hpp"

#include <qt-wrappers.hpp>

#include <QFileInfo>
#include <QPointer>
#include <QRandomGenerator>
#include <QTimer>

#include <algorithm>

namespace {
QPointer<BWMusicas> oMotor;
constexpr uint32_t kCanal = 32; /* acima da tela preta (31): é só som */
QString T(const char *utf8)
{
	return QString::fromUtf8(utf8);
}
} // namespace

BWMusicas *BWMusicas::Instalar(QObject *dono)
{
	if (!oMotor) {
		oMotor = new BWMusicas(dono);
	}
	return oMotor;
}

BWMusicas *BWMusicas::Motor()
{
	return oMotor;
}

BWMusicas::BWMusicas(QObject *dono) : QObject(dono), vozes("Músicas", kCanal)
{
	relogio = new QTimer(this);
	relogio->setInterval(50);
	connect(relogio, &QTimer::timeout, this, &BWMusicas::Volta);
	obs_frontend_add_event_callback(Evento, this);
	obs_frontend_add_save_callback(Guardar, this);
}

BWMusicas::~BWMusicas()
{
	obs_frontend_remove_event_callback(Evento, this);
	obs_frontend_remove_save_callback(Guardar, this);
}

void BWMusicas::Evento(enum obs_frontend_event evento, void *dados)
{
	BWMusicas *eu = static_cast<BWMusicas *>(dados);
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN ||
	    evento == OBS_FRONTEND_EVENT_EXIT) {
		eu->Parar();
		eu->vozes.Soltar();
	}
}

void BWMusicas::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWMusicas *eu = static_cast<BWMusicas *>(ponteiro);
	if (salvando) {
		if (eu->lista.isEmpty()) {
			return;
		}
		OBSDataAutoRelease meu = obs_data_create();
		OBSDataArrayAutoRelease todas = obs_data_array_create();
		for (const QString &arquivo : eu->lista) {
			OBSDataAutoRelease uma = obs_data_create();
			obs_data_set_string(uma, "arquivo", QT_TO_UTF8(arquivo));
			obs_data_array_push_back(todas, uma);
		}
		obs_data_set_array(meu, "lista", todas);
		obs_data_set_int(meu, "atual", eu->atual);
		obs_data_set_bool(meu, "repetir", eu->repetir);
		obs_data_set_bool(meu, "embaralhar", eu->embaralhar);
		obs_data_set_int(meu, "fusao_ms", eu->fusaoMs);
		eu->vozes.Escrever(meu);
		obs_data_set_obj(dados, "bw_musicas", meu);
		return;
	}
	eu->Parar();
	eu->lista.clear();
	eu->tocadas.clear();
	eu->atual = -1;
	eu->repetir = true;
	eu->embaralhar = false;
	eu->fusaoMs = 3000;
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_musicas");
	if (meu) {
		OBSDataArrayAutoRelease todas = obs_data_get_array(meu, "lista");
		const size_t quantas = todas ? obs_data_array_count(todas) : 0;
		for (size_t i = 0; i < quantas; i++) {
			OBSDataAutoRelease uma = obs_data_array_item(todas, i);
			const QString arquivo = QT_UTF8(obs_data_get_string(uma, "arquivo"));
			if (!arquivo.isEmpty()) {
				eu->lista << arquivo;
			}
		}
		eu->atual = eu->lista.isEmpty() ? -1 : std::clamp(int(obs_data_get_int(meu, "atual")), 0, int(eu->lista.size()) - 1);
		eu->repetir = obs_data_get_bool(meu, "repetir");
		eu->embaralhar = obs_data_get_bool(meu, "embaralhar");
		eu->fusaoMs = std::clamp(int(obs_data_get_int(meu, "fusao_ms")), 0, 12000);
		eu->vozes.Ler(meu);
		if (!eu->lista.isEmpty()) {
			eu->vozes.Garantir();
		}
	} else {
		eu->vozes.Soltar();
	}
	eu->Sortear();
	emit eu->Mudou();
}

qint64 BWMusicas::PosicaoMs() const
{
	obs_source_t *m = BWVozes::Midia(voz);
	return m ? std::clamp<qint64>(obs_source_media_get_time(m), 0, std::max<qint64>(0, DuracaoMs())) : 0;
}

qint64 BWMusicas::DuracaoMs() const
{
	obs_source_t *m = BWVozes::Midia(voz);
	return m ? std::max<qint64>(0, obs_source_media_get_duration(m)) : 0;
}

/* quem entra depois da atual */
void BWMusicas::Sortear()
{
	const int total = int(lista.size());
	seguinte = -1;
	if (!total) {
		return;
	}
	if (!embaralhar) {
		seguinte = atual + 1 < total ? atual + 1 : (repetir ? 0 : -1);
		return;
	}
	const auto faltam = [&]() {
		std::vector<int> r;
		for (int i = 0; i < total; i++) {
			if (i != atual && !tocadas.contains(lista.at(i))) {
				r.push_back(i);
			}
		}
		return r;
	};
	std::vector<int> pode = faltam();
	if (pode.empty() && repetir) {
		tocadas.clear();
		pode = faltam();
		if (pode.empty()) {
			pode.push_back(atual); /* lista de uma música só */
		}
	}
	if (!pode.empty()) {
		seguinte = pode[size_t(QRandomGenerator::global()->bounded(int(pode.size())))];
	}
}

void BWMusicas::Adicionar(const QStringList &arquivos)
{
	if (arquivos.isEmpty()) {
		return;
	}
	lista << arquivos;
	if (atual < 0) {
		atual = 0;
	}
	vozes.Garantir(); /* a linha "Músicas" já aparece em Som e em Rotas de áudio */
	Sortear();
	emit Mudou();
	obs_frontend_save();
}

void BWMusicas::Tirar(int indice)
{
	if (indice < 0 || indice >= lista.size()) {
		return;
	}
	if (indice == atual && voz) {
		BWVozes::Tirar(voz, 600);
		voz.reset();
		pausada = false;
	}
	lista.removeAt(indice);
	if (indice < atual || atual >= lista.size()) {
		atual--;
	}
	if (lista.isEmpty()) {
		atual = -1;
	}
	Sortear();
	emit Mudou();
	obs_frontend_save();
}

void BWMusicas::MoverPara(int de, int para)
{
	if (de < 0 || de >= lista.size() || para < 0 || para >= lista.size() || de == para) {
		return;
	}
	lista.move(de, para);
	if (atual == de) {
		atual = para;
	} else if (de < atual && para >= atual) {
		atual--;
	} else if (de > atual && para <= atual) {
		atual++;
	}
	Sortear();
	emit Mudou();
	obs_frontend_save();
}

void BWMusicas::Por(int indice, int trocaMs)
{
	if (indice < 0 || indice >= lista.size()) {
		return;
	}
	const QString arquivo = lista.at(indice);
	const QString nome = QFileInfo(arquivo).completeBaseName();
	if (!QFileInfo::exists(arquivo)) {
		atual = indice;
		Sortear();
		blog(LOG_WARNING, "[BW musicas] a musica %d nao existe neste computador", indice + 1);
		emit Aviso(T("%1 não está neste computador.").arg(nome));
		if (++faltaram < int(lista.size()) && seguinte >= 0) {
			Por(seguinte, trocaMs);
		} else {
			Parar();
		}
		return;
	}
	const bool tinha = bool(voz);
	BWVozes::Tirar(voz, tinha ? std::max(80, trocaMs) : 0);
	OBSSource midia = BWVozes::Tocadora(arquivo, false, true);
	voz = vozes.Por(midia, Volume(), tinha ? trocaMs : 0, 250);
	pausada = false;
	faltaram = voz ? 0 : faltaram;
	atual = indice;
	if (!tocadas.contains(arquivo)) {
		tocadas << arquivo;
	}
	Sortear();
	relogio->start();
	blog(LOG_INFO, "[BW musicas] tocando a %d de %d (troca de %d ms)", indice + 1, int(lista.size()), tinha ? trocaMs : 0);
	emit Mudou();
}

void BWMusicas::Tocar(int indice)
{
	/* escolhida na mão: troca rápida, sem esperar a fusão da lista */
	Por(indice, std::min(800, fusaoMs));
}

void BWMusicas::TocarPausar()
{
	if (!voz) {
		Por(atual, 0);
		return;
	}
	pausada = !pausada;
	BWVozes::Pausar(voz, pausada);
	blog(LOG_INFO, "[BW musicas] %s", pausada ? "pausada" : "voltou a tocar");
	emit Mudou();
}

void BWMusicas::Proxima()
{
	if (seguinte < 0 && !lista.isEmpty()) {
		Por(0, std::min(800, fusaoMs));
		return;
	}
	Por(seguinte, std::min(800, fusaoMs));
}

void BWMusicas::Anterior()
{
	if (voz && PosicaoMs() > 3000) {
		IrPara(0);
		return;
	}
	const int total = int(lista.size());
	if (total) {
		Por(atual > 0 ? atual - 1 : (repetir ? total - 1 : 0), std::min(800, fusaoMs));
	}
}

void BWMusicas::IrPara(qint64 ms)
{
	if (voz) {
		BWVozes::IrPara(voz, std::clamp<qint64>(ms, 0, std::max<qint64>(0, DuracaoMs() - 200)));
	}
}

void BWMusicas::BaixarEParar()
{
	if (voz) {
		blog(LOG_INFO, "[BW musicas] baixa e para");
		BWVozes::Tirar(voz, pausada ? 0 : 3000);
		voz.reset();
		pausada = false;
		emit Mudou();
	}
}

void BWMusicas::Baixar(bool sim)
{
	if (baixa == sim) {
		return;
	}
	baixa = sim;
	BWVozes::Ganho(voz, Volume(), sim ? 500 : 1200);
	blog(LOG_INFO, "[BW musicas] %s", sim ? "baixinha para falar" : "volume normal");
	emit Mudou();
}

void BWMusicas::DefinirRepetir(bool sim)
{
	repetir = sim;
	Sortear();
	emit Mudou();
}

void BWMusicas::DefinirEmbaralhar(bool sim)
{
	embaralhar = sim;
	tocadas.clear();
	if (atual >= 0 && atual < lista.size()) {
		tocadas << lista.at(atual);
	}
	Sortear();
	emit Mudou();
}

void BWMusicas::DefinirFusao(int ms)
{
	fusaoMs = std::clamp(ms, 0, 12000);
	emit Mudou();
}

void BWMusicas::Parar()
{
	relogio->stop();
	BWVozes::Tirar(voz, 50);
	voz.reset();
	pausada = false;
}

void BWMusicas::Volta()
{
	if (!voz) {
		relogio->stop();
		return;
	}
	if (pausada) {
		return;
	}
	const qint64 total = DuracaoMs(), resta = total - PosicaoMs();
	/* música curta (vinheta de rádio): a troca não come mais que um terço dela */
	const int troca = int(std::min<qint64>(fusaoMs, total / 3));
	if (seguinte >= 0 && troca > 0 && total > 0 && resta <= troca && Tocando()) {
		Por(seguinte, troca);
		return;
	}
	if (BWVozes::Acabou(voz)) {
		voz.reset();
		if (seguinte >= 0) {
			Por(seguinte, 0);
			return;
		}
		blog(LOG_INFO, "[BW musicas] fim da lista");
		atual = lista.isEmpty() ? -1 : 0;
		tocadas.clear();
		Sortear();
		emit Mudou();
	}
}
