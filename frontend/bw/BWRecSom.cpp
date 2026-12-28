#include "BWRecSom.hpp"
#include "BWReuniao.hpp"
#include "BWRotasDeVideo.hpp"
#include "BWRotas.hpp"
#include "BWMedidor.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QCoreApplication>
#include <QStringList>
#include <QTimer>

#include <cstring>

namespace {

BWRecSom::Escolha gAtual;
bool gInstalado = false;
QTimer *gVigia = nullptr;
/* só na bancada de provas: nomes de fontes que valem como switcher ou como interface (a máquina de prova não tem
 * placa de captura nem interface de áudio). Arquivo de ajustes, [BWEstudio] RecSomDeBancada=switcher:Nome;interface:Nome */
QStringList gSwitcherDeBancada, gInterfaceDeBancada;

const char *const kPropria = "bw_grav_propria"; /* a chave de Gravação que o operador deixou, guardada na fonte */

bool Do(obs_source_t *fonte, const char *tipoProcurado)
{
	const char *tipo = obs_source_get_unversioned_id(fonte);
	return tipo && strcmp(tipo, tipoProcurado) == 0;
}

bool EhSwitcher(obs_source_t *fonte)
{
	if (gSwitcherDeBancada.contains(QString::fromUtf8(obs_source_get_name(fonte)))) {
		return true;
	}
	/* placa de captura ou câmera com som: o som que vem junto com o vídeo */
	return Do(fonte, "dshow_input");
}

bool EhInterface(obs_source_t *fonte)
{
	if (gInterfaceDeBancada.contains(QString::fromUtf8(obs_source_get_name(fonte)))) {
		return true;
	}
	return Do(fonte, "wasapi_input_capture");
}

bool Quer(obs_source_t *fonte, const BWRecSom::Escolha &e, BWRotas *rotas)
{
	switch (e.tipo) {
	case BWRecSom::Master:
		return rotas->Ligada(fonte, BWRotas::Transmissao);
	case BWRecSom::Switcher:
		return EhSwitcher(fonte) && (e.uuid.empty() || e.uuid == obs_source_get_uuid(fonte));
	case BWRecSom::Interface:
		return EhInterface(fonte) && (e.uuid.empty() || e.uuid == obs_source_get_uuid(fonte));
	default:
		break;
	}
	OBSDataAutoRelease privado = obs_source_get_private_settings(fonte);
	if (obs_data_has_user_value(privado, kPropria)) {
		return obs_data_get_bool(privado, kPropria);
	}
	return rotas->Ligada(fonte, BWRotas::Gravacao);
}

/* põe as chaves de Gravação como a escolha manda. Só mexe na chave que está diferente; a virada tem a rampa das rotas. */
int Aplicar()
{
	BWRotas *rotas = BWRotas::Motor();
	if (!rotas) {
		return 0;
	}
	int viradas = 0;
	for (const OBSSource &fonte : rotas->Fontes()) {
		const bool quer = Quer(fonte, gAtual, rotas);
		if (rotas->Ligada(fonte, BWRotas::Gravacao) != quer) {
			rotas->Ligar(fonte, BWRotas::Gravacao, quer);
			viradas++;
		}
	}
	return viradas;
}

/* ao sair da Mistura própria, cada fonte guarda a chave que o operador tinha deixado; ao voltar, ela vale de novo */
void GuardarAsProprias()
{
	BWRotas *rotas = BWRotas::Motor();
	if (!rotas) {
		return;
	}
	for (const OBSSource &fonte : rotas->Fontes()) {
		OBSDataAutoRelease privado = obs_source_get_private_settings(fonte);
		obs_data_set_bool(privado, kPropria, rotas->Ligada(fonte, BWRotas::Gravacao));
	}
}

void EsquecerAsProprias()
{
	BWRotas *rotas = BWRotas::Motor();
	if (!rotas) {
		return;
	}
	for (const OBSSource &fonte : rotas->Fontes()) {
		OBSDataAutoRelease privado = obs_source_get_private_settings(fonte);
		obs_data_erase(privado, kPropria);
	}
}

void GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *)
{
	if (guardando) {
		OBSDataAutoRelease dados = obs_data_create();
		obs_data_set_int(dados, "tipo", int(gAtual.tipo));
		obs_data_set_string(dados, "fonte", gAtual.uuid.c_str());
		obs_data_set_obj(modulos, "bw_rec", dados);
		return;
	}
	gAtual = BWRecSom::Escolha();
	OBSDataAutoRelease dados = obs_data_get_obj(modulos, "bw_rec");
	if (dados) {
		const long long tipo = obs_data_get_int(dados, "tipo");
		gAtual.tipo = (tipo >= 0 && tipo <= 3) ? BWRecSom::Tipo(tipo) : BWRecSom::Propria;
		gAtual.uuid = obs_data_get_string(dados, "fonte");
	}
	blog(LOG_INFO, "[BW rec] evento aberto: o REC grava %s", BWRecSom::Titulo(gAtual).toUtf8().constData());
	/* as fontes do evento já existem, mas as rotas ainda podem estar se preparando: aplica logo depois */
	QTimer::singleShot(500, qApp, []() {
		Aplicar();
		BWMaster::DefinirSegue(-1, false); /* só para o MASTER refazer a conta com a Gravação seguindo ou não */
	});
}

} // namespace

namespace BWRecSom {

void Instalar()
{
	if (gInstalado) {
		return;
	}
	gInstalado = true;
	config_t *config = obs_frontend_get_user_config();
	if (config && config_get_bool(config, "BWEstudio", "ControleDeBancada")) {
		const char *texto = config_get_string(config, "BWEstudio", "RecSomDeBancada");
		for (const QString &parte : QString::fromUtf8(texto ? texto : "").split(';', Qt::SkipEmptyParts)) {
			const int doisPontos = int(parte.indexOf(':'));
			if (doisPontos <= 0) {
				continue;
			}
			const QString papel = parte.left(doisPontos).trimmed().toLower();
			const QString nome = parte.mid(doisPontos + 1).trimmed();
			if (papel == "switcher") {
				gSwitcherDeBancada << nome;
			} else if (papel == "interface") {
				gInterfaceDeBancada << nome;
			}
		}
		if (!gSwitcherDeBancada.isEmpty() || !gInterfaceDeBancada.isEmpty()) {
			blog(LOG_INFO, "[BW rec] bancada de provas: %d fonte(s) valem como switcher e %d como interface",
			     int(gSwitcherDeBancada.size()), int(gInterfaceDeBancada.size()));
		}
	}
	obs_frontend_add_save_callback(GuardarOuCarregar, nullptr);
	/* o bloco Reunião precisa ouvir o ABRIR do evento, e este é o ponto do programa que roda antes de o evento abrir
	 * (as rotas só ficam de pé depois): sem isso, evento salvo com o remoto no PA reabria com ele lá (rodada 52230244183) */
	BWReuniao::Instalar(qApp);
	/* a câmera virtual com imagem própria também precisa ouvir o ABRIR do evento (a escolha fica guardada nele) */
	BWCameraVirtual::Instalar(qApp);
	/* fonte nova, ou chave de Transmissão virada com o REC em "Master": a Gravação acompanha em até 1 s */
	gVigia = new QTimer(qApp);
	gVigia->setInterval(1000);
	QObject::connect(gVigia, &QTimer::timeout, qApp, []() {
		if (gAtual.tipo != Propria) {
			Aplicar();
		}
	});
	gVigia->start();
}

Escolha Atual()
{
	return gAtual;
}

bool SegueOMaster()
{
	return gAtual.tipo == Master;
}

QString Titulo(const Escolha &e)
{
	QString nome;
	if (!e.uuid.empty()) {
		OBSSourceAutoRelease fonte = obs_get_source_by_uuid(e.uuid.c_str());
		if (fonte) {
			nome = QString::fromUtf8(obs_source_get_name(fonte));
		}
	}
	switch (e.tipo) {
	case Master:
		return QString::fromUtf8("Master");
	case Switcher:
		return nome.isEmpty() ? QString::fromUtf8("Switcher") : QString::fromUtf8("Switcher: %1").arg(nome);
	case Interface:
		return nome.isEmpty() ? QString::fromUtf8("Interface de áudio") : QString::fromUtf8("Interface: %1").arg(nome);
	default:
		break;
	}
	return QString::fromUtf8("Som da gravação");
}

std::vector<Opcao> Opcoes()
{
	std::vector<Opcao> lista;
	lista.push_back({{Master, ""}, QString::fromUtf8("Master"), QString::fromUtf8("O mesmo som que sai para o evento")});
	BWRotas *rotas = BWRotas::Motor();
	std::vector<OBSSource> placas, entradas;
	if (rotas) {
		for (const OBSSource &fonte : rotas->Fontes()) {
			if (EhSwitcher(fonte)) {
				placas.push_back(fonte);
			} else if (EhInterface(fonte)) {
				entradas.push_back(fonte);
			}
		}
	}
	/* com mais de um aparelho, uma linha para cada, com o nome dele */
	for (const OBSSource &fonte : placas) {
		lista.push_back({{Switcher, placas.size() > 1 ? obs_source_get_uuid(fonte) : ""},
				 QString::fromUtf8("Switcher: %1").arg(QString::fromUtf8(obs_source_get_name(fonte))),
				 QString::fromUtf8("O som que vem junto com o vídeo, pela placa")});
	}
	for (const OBSSource &fonte : entradas) {
		lista.push_back({{Interface, entradas.size() > 1 ? obs_source_get_uuid(fonte) : ""},
				 QString::fromUtf8("Interface: %1").arg(QString::fromUtf8(obs_source_get_name(fonte))),
				 QString::fromUtf8("Só a entrada da interface, direto da mesa de som")});
	}
	lista.push_back({{Propria, ""}, QString::fromUtf8("Som da gravação"),
			 QString::fromUtf8("Você escolhe fonte por fonte, na janela Som da gravação")});
	return lista;
}

void Escolher(const Escolha &nova)
{
	if (nova == gAtual) {
		return;
	}
	if (gAtual.tipo == Propria && nova.tipo != Propria) {
		GuardarAsProprias();
	}
	gAtual = nova;
	const int viradas = Aplicar();
	if (nova.tipo == Propria) {
		EsquecerAsProprias(); /* de volta ao jeito de antes: quem manda é a chave de cada fonte */
	}
	BWMaster::DefinirSegue(-1, false); /* o MASTER refaz a conta: a Gravação segue só em "Master" */
	blog(LOG_INFO, "[BW rec] o REC passou a gravar %s (%d chave(s) de Gravacao viradas, com rampa)%s",
	     Titulo(gAtual).toUtf8().constData(), viradas, obs_frontend_recording_active() ? "; GRAVANDO, sem parar o arquivo" : "");
}

} // namespace BWRecSom
