/******************************************************************************
    BW Estúdio ao vivo: bloco REUNIÃO (item C da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
******************************************************************************/
#include "BWEstilo.hpp"
#include "BWReuniao.hpp"
#include "BWRotas.hpp"
#include "BWSaidas.hpp"
#include "BWSom.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <mutex>

namespace {
BWReuniao *gMotor = nullptr;
std::atomic<bool> gLigada{false};
std::atomic<bool> gLiberada{false};
std::mutex gTrinco;
std::string gRemoto, gMesa; /* uuid; vazio = sozinho */

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

std::string Uuid(obs_source_t *fonte)
{
	const char *uuid = fonte ? obs_source_get_uuid(fonte) : nullptr;
	return uuid ? uuid : "";
}

bool EhORemoto(obs_source_t *fonte)
{
	std::string escolhido;
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		escolhido = gRemoto;
	}
	return escolhido.empty() ? BWRotas::EhReuniao(fonte) : escolhido == Uuid(fonte);
}

bool EhDaMesa(obs_source_t *fonte)
{
	std::string escolhida;
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		escolhida = gMesa;
	}
	return escolhida.empty() ? BWRotas::EhMicrofone(fonte) : escolhida == Uuid(fonte);
}
} // namespace

BWReuniao::BWReuniao(QObject *dono) : QObject(dono) {}

void BWReuniao::Instalar(QObject *dono)
{
	if (gMotor) {
		return;
	}
	gMotor = new BWReuniao(dono);
	obs_frontend_add_save_callback(BWReuniao::GuardarOuCarregar, gMotor);
}

BWReuniao *BWReuniao::Motor()
{
	return gMotor;
}

void BWReuniao::GuardarOuCarregar(obs_data_t *modulos, bool guardando, void *)
{
	if (guardando) {
		OBSDataAutoRelease dados = obs_data_create();
		std::lock_guard<std::mutex> trinco(gTrinco);
		obs_data_set_bool(dados, "ligada", gLigada.load());
		obs_data_set_string(dados, "remoto", gRemoto.c_str());
		obs_data_set_string(dados, "mesa", gMesa.c_str());
		/* "liberada" não é guardado de propósito: todo evento abre com o PA fechado para o remoto. As chaves 4 e 6 do
		 * remoto, se ele está no PA agora, vão no arquivo junto com a fonte (o programa grava as fontes antes de
		 * chamar aqui, e mexer nelas na hora de salvar calaria o PA no meio do evento). Quem garante é o ABRIR, acima:
		 * por isso fica anotado que havia som no PA, para o registro de quem abrir. */
		obs_data_set_bool(dados, "salvo_com_o_remoto_no_pa", gLiberada.load());
		obs_data_set_obj(modulos, "bw_reuniao", dados);
		return;
	}
	OBSDataAutoRelease dados = obs_data_get_obj(modulos, "bw_reuniao");
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		gRemoto = dados ? obs_data_get_string(dados, "remoto") : "";
		gMesa = dados ? obs_data_get_string(dados, "mesa") : "";
	}
	gLigada.store(dados && obs_data_get_bool(dados, "ligada"));
	gLiberada.store(false);
	/* O evento pode ter sido salvo com o remoto no PA (salvar sozinho no meio do evento, queda, fechar sem tirar).
	 * Aqui as fontes já existem e as saídas de som ainda NÃO ligaram: as chaves travadas saem agora, antes de qualquer
	 * som chegar ao PA ou ao HDMI. Não espera as rotas ficarem de pé. */
	int tiradas = 0;
	if (gLigada.load()) {
		obs_enum_sources(
			[](void *conta, obs_source_t *fonte) {
				if ((obs_source_get_output_flags(fonte) & OBS_SOURCE_AUDIO) == 0) {
					return true;
				}
				const uint32_t tinha = obs_source_get_audio_mixers(fonte);
				uint32_t fica = tinha;
				for (int mistura : {int(BWRotas::Sala), int(BWRotas::Telao)}) {
					if ((fica & (1u << mistura)) != 0 && BWReuniao::Trava(fonte, mistura)) {
						fica &= ~(1u << mistura);
					}
				}
				if (fica != tinha) {
					obs_source_set_audio_mixers(fonte, fica);
					(*static_cast<int *>(conta))++;
				}
				return true;
			},
			&tiradas);
	}
	blog(LOG_INFO, "[BW reuniao] evento aberto: reuniao %s; remoto NAO liberado para o PA (sempre abre assim)%s",
	     gLigada.load() ? "ligada" : "desligada",
	     tiradas > 0 ? "; o evento tinha sido salvo com som da reuniao no PA: tirado antes de as saidas ligarem" : "");
	if (gMotor) {
		/* as fontes já existem, as rotas ainda podem estar se preparando */
		QTimer::singleShot(700, gMotor, []() {
			if (gMotor) {
				gMotor->Aplicar();
			}
		});
	}
}

bool BWReuniao::Ligada()
{
	return gLigada.load();
}

bool BWReuniao::Liberada()
{
	return gLigada.load() && gLiberada.load();
}

OBSSource BWReuniao::Remoto()
{
	std::string escolhido;
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		escolhido = gRemoto;
	}
	if (!escolhido.empty()) {
		OBSSourceAutoRelease fonte = obs_get_source_by_uuid(escolhido.c_str());
		return OBSSource(fonte);
	}
	if (BWRotas *rotas = BWRotas::Motor()) {
		for (const OBSSource &fonte : rotas->Fontes()) {
			if (BWRotas::EhReuniao(fonte)) {
				return fonte;
			}
		}
	}
	return nullptr;
}

OBSSource BWReuniao::Mesa()
{
	std::string escolhida;
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		escolhida = gMesa;
	}
	if (escolhida.empty()) {
		return nullptr;
	}
	OBSSourceAutoRelease fonte = obs_get_source_by_uuid(escolhida.c_str());
	return OBSSource(fonte);
}

void BWReuniao::DefinirRemoto(obs_source_t *fonte)
{
	/* trocar de remoto fecha o PA: o novo ainda não foi ouvido */
	if (gLiberada.load()) {
		Liberar(false);
	}
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		gRemoto = Uuid(fonte);
	}
	blog(LOG_INFO, "[BW reuniao] remoto: %s", fonte ? "fonte escolhida" : "sozinho (a fonte que captura Zoom ou Teams)");
	Aplicar();
}

void BWReuniao::DefinirMesa(obs_source_t *fonte)
{
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		gMesa = Uuid(fonte);
	}
	blog(LOG_INFO, "[BW reuniao] entrada da mesa de som: %s", fonte ? "fonte escolhida" : "toda entrada de microfone ou interface");
	Aplicar();
}

std::string BWReuniao::AparelhoDaMesa()
{
	config_t *config = obs_frontend_get_user_config();
	const char *id = config ? config_get_string(config, "BWEstudio", "ReuniaoAparelhoDaMesa") : nullptr;
	return id ? id : "";
}

void BWReuniao::DefinirAparelhoDaMesa(const std::string &id)
{
	config_t *config = obs_frontend_get_user_config();
	if (!config) {
		return;
	}
	config_set_string(config, "BWEstudio", "ReuniaoAparelhoDaMesa", id.c_str());
	config_save_safe(config, "tmp", nullptr);
	emit Mudou();
}

void BWReuniao::Ligar(bool ligar)
{
	if (gLigada.load() == ligar) {
		return;
	}
	gLiberada.store(false); /* ligar ou desligar a reunião nunca deixa o PA aberto para o remoto */
	gLigada.store(ligar);
	blog(LOG_INFO, "[BW reuniao] reuniao %s; remoto NAO liberado para o PA", ligar ? "LIGADA" : "desligada");
	Aplicar();
}

bool BWReuniao::Liberar(bool liberar)
{
	if (liberar && (!gLigada.load() || !Remoto())) {
		return false;
	}
	if (gLiberada.load() == liberar) {
		return true;
	}
	gLiberada.store(liberar);
	blog(LOG_INFO, "[BW reuniao] remoto %s", liberar ? "LIBERADO para o PA e o HDMI" : "fora do PA e do HDMI");
	Aplicar();
	return true;
}

/* põe as chaves como o estado manda. Fechar é pela trava (some na hora, com a rampa das rotas); abrir é ligar a chave. */
void BWReuniao::Aplicar()
{
	BWRotas *rotas = BWRotas::Motor();
	if (rotas) {
		rotas->ConferirAgora();
		OBSSource remoto = Remoto();
		if (remoto && gLigada.load() && gLiberada.load()) {
			rotas->Ligar(remoto, BWRotas::Sala, true);
			rotas->Ligar(remoto, BWRotas::Telao, true);
		}
	}
	emit Mudou();
}

const char *BWReuniao::Trava(obs_source_t *fonte, int mistura)
{
	if (!fonte || !gLigada.load()) {
		return nullptr;
	}
	if ((mistura == BWRotas::Sala || mistura == BWRotas::Telao) && !gLiberada.load() && EhORemoto(fonte)) {
		return "Reunião: o remoto só vai para o PA e o HDMI depois de LIBERAR PARA O PA.";
	}
	if (mistura == BWRotas::Sala && EhDaMesa(fonte) && !EhORemoto(fonte)) {
		return "Reunião ligada: a entrada da mesa de som não volta para o OUT PA SOM.";
	}
	return nullptr;
}

bool BWReuniao::AparelhoVaiParaAMesa(const std::string &id)
{
	if (id.empty() || !gLigada.load()) {
		return false;
	}
	if (id == AparelhoDaMesa()) {
		return true;
	}
	BWSaidas *saidas = BWSaidas::Motor();
	return saidas && saidas->AparelhoDa(BWRotas::Sala) == id;
}

/* ---------------------------------------------------------------- a tela */

BWReuniaoTela::BWReuniaoTela(QWidget *parent) : QWidget(parent)
{
	setObjectName("bwReuniao");
	setAccessibleName(T("Reunião"));
	setStyleSheet(BWEstilos::Folha("bwReuniao"));

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(14, 12, 14, 12);
	tudo->setSpacing(8);

	QHBoxLayout *topo = new QHBoxLayout();
	QLabel *titulo = new QLabel(T("Reunião"), this);
	titulo->setObjectName("bwTituloDaTela");
	topo->addWidget(titulo, 1);
	ligada = new QPushButton(T("Reunião ligada"), this);
	ligada->setCheckable(true);
	ligada->setFocusPolicy(Qt::NoFocus);
	ligada->setToolTip(T("Ligada: o remoto só vai ao PA depois de liberado, e a mesa de som não volta para o PA"));
	connect(ligada, &QPushButton::clicked, this, [this](bool ligar) {
		if (BWReuniao *motor = BWReuniao::Motor()) {
			motor->Ligar(ligar);
		}
		Acertar();
	});
	topo->addWidget(ligada);
	tudo->addLayout(topo);

	QGridLayout *grade = new QGridLayout();
	grade->setHorizontalSpacing(8);
	grade->setVerticalSpacing(6);
	grade->setColumnStretch(1, 1);
	int linha = 0;

	grade->addWidget(new QLabel(T("Programa da reunião"), this), linha, 0);
	QHBoxLayout *programas = new QHBoxLayout();
	programas->setSpacing(6);
	auto programa = [this, programas](const char *nome, const char *exes) {
		QPushButton *b = new QPushButton(T(nome), this);
		b->setFocusPolicy(Qt::NoFocus);
		b->setAccessibleName(T("Programa da reunião: %1").arg(T(nome)));
		connect(b, &QPushButton::clicked, this, [this, nome, exes]() { EscolherPrograma(exes, nome); });
		programas->addWidget(b);
		return b;
	};
	zoom = programa("Zoom", "zoom.exe;cpthost.exe");
	teams = programa("Teams", "ms-teams.exe;teams.exe");
	meet = programa("Meet", "chrome.exe;msedge.exe;firefox.exe;brave.exe;opera.exe");
	programas->addStretch(1);
	grade->addLayout(programas, linha++, 1);

	grade->addWidget(new QLabel(T("Som do remoto"), this), linha, 0);
	remoto = new QComboBox(this);
	remoto->setAccessibleName(T("Fonte de som do remoto"));
	remoto->setToolTip(T("A fonte de som de quem está longe. Sozinho: a fonte que captura o Zoom ou o Teams."));
	connect(remoto, &QComboBox::activated, this, [this](int indice) {
		BWReuniao *motor = BWReuniao::Motor();
		if (!motor || indice < 0) {
			return;
		}
		OBSSourceAutoRelease fonte = obs_get_source_by_uuid(remoto->itemData(indice).toString().toUtf8().constData());
		motor->DefinirRemoto(fonte);
		Acertar();
	});
	grade->addWidget(remoto, linha++, 1);

	grade->addWidget(new QLabel(T("Nível do remoto"), this), linha, 0);
	QHBoxLayout *nivel = new QHBoxLayout();
	barra = new BWNivel(this);
	barra->setAccessibleName(T("Nível do remoto"));
	barra->setMinimumWidth(160);
	nivel->addWidget(barra, 1);
	ouvir = new QPushButton(T("Ouvir no fone"), this);
	ouvir->setCheckable(true);
	ouvir->setFocusPolicy(Qt::NoFocus);
	ouvir->setToolTip(T("Põe o remoto no OUT P2 FONE, para ouvir antes de liberar para o PA"));
	connect(ouvir, &QPushButton::clicked, this, [this](bool quer) {
		OBSSource fonte = BWReuniao::Remoto();
		BWRotas *rotas = BWRotas::Motor();
		BWSaidas *saidas = BWSaidas::Motor();
		if (fonte && rotas) {
			if (quer && saidas && BWReuniao::AparelhoVaiParaAMesa(saidas->AparelhoDa(BWRotas::Fone))) {
				aviso->setText(T("O aparelho do OUT P2 FONE vai para a mesa de som: o remoto não toca nele."));
			} else {
				rotas->Ligar(fonte, BWRotas::Fone, quer);
				blog(LOG_INFO, "[BW reuniao] remoto %s no fone", quer ? "ouvido" : "calado");
			}
		}
		Acertar();
	});
	nivel->addWidget(ouvir);
	grade->addLayout(nivel, linha++, 1);

	grade->addWidget(new QLabel(T("Entrada da mesa de som"), this), linha, 0);
	mesa = new QComboBox(this);
	mesa->setAccessibleName(T("Entrada que vem da mesa de som"));
	mesa->setToolTip(T("Com a reunião ligada, esta entrada não volta para o OUT PA SOM"));
	connect(mesa, &QComboBox::activated, this, [this](int indice) {
		BWReuniao *motor = BWReuniao::Motor();
		if (!motor || indice < 0) {
			return;
		}
		OBSSourceAutoRelease fonte = obs_get_source_by_uuid(mesa->itemData(indice).toString().toUtf8().constData());
		motor->DefinirMesa(fonte);
		Acertar();
	});
	grade->addWidget(mesa, linha++, 1);

	grade->addWidget(new QLabel(T("Aparelho ligado na mesa"), this), linha, 0);
	aparelho = new QComboBox(this);
	aparelho->setAccessibleName(T("Aparelho de som ligado na mesa de som"));
	aparelho->setToolTip(T("Além do OUT PA SOM: a saída do computador que vai por cabo para a mesa (o P2, por exemplo). "
			       "Com a reunião ligada, Ouvir e a conferência não tocam nele."));
	connect(aparelho, &QComboBox::activated, this, [this](int indice) {
		if (BWReuniao *motor = BWReuniao::Motor()) {
			motor->DefinirAparelhoDaMesa(aparelho->itemData(indice).toString().toStdString());
		}
		Acertar();
	});
	grade->addWidget(aparelho, linha++, 1);
	tudo->addLayout(grade);

	liberar = new QPushButton(T("LIBERAR PARA O PA"), this);
	liberar->setObjectName("bwAoVivo");
	liberar->setCheckable(true);
	liberar->setFocusPolicy(Qt::NoFocus);
	connect(liberar, &QPushButton::clicked, this, [this](bool quer) {
		BWReuniao *motor = BWReuniao::Motor();
		if (motor && !motor->Liberar(quer) && quer) {
			aviso->setText(BWReuniao::Ligada() ? T("Escolha primeiro o som do remoto.") : T("Ligue a reunião primeiro."));
		}
		Acertar();
	});
	tudo->addWidget(liberar);

	estado = new QLabel(this);
	estado->setObjectName("bwRecado");
	estado->setWordWrap(true);
	tudo->addWidget(estado);
	aviso = new QLabel(this);
	aviso->setObjectName("bwNota");
	aviso->setWordWrap(true);
	tudo->addWidget(aviso);
	/* o limite, dito na própria tela (líder, 28/12 01h12): o bloco só segura o remoto que passa por dentro do BW */
	QLabel *ondeApontar = new QLabel(T("No Zoom, Teams ou Meet, aponte o alto-falante para um aparelho que NÃO vá para a mesa de som "
					   "(o fone do operador, por exemplo). Se o programa tocar direto no cabo da mesa, o BW não consegue segurar."),
					 this);
	ondeApontar->setObjectName("bwNota");
	ondeApontar->setAccessibleName(ondeApontar->text());
	ondeApontar->setWordWrap(true);
	tudo->addWidget(ondeApontar);
	tudo->addStretch(1);

	relogio = new QTimer(this);
	relogio->setInterval(100);
	connect(relogio, &QTimer::timeout, this, [this]() { Acertar(); });
	relogio->start();
	setMinimumSize(420, 380);
	Acertar();
}

BWReuniaoTela::~BWReuniaoTela()
{
	PrenderMedidor(nullptr);
}

void BWReuniaoTela::Medido(void *dados, const float[MAX_AUDIO_CHANNELS], const float pico[MAX_AUDIO_CHANNELS], const float[MAX_AUDIO_CHANNELS])
{
	BWReuniaoTela *eu = static_cast<BWReuniaoTela *>(dados);
	float maior = -96.0f;
	for (int canal = 0; canal < MAX_AUDIO_CHANNELS; canal++) {
		maior = std::max(maior, pico[canal]);
	}
	float atual = eu->pico.load();
	while (maior > atual && !eu->pico.compare_exchange_weak(atual, maior)) {
	}
}

void BWReuniaoTela::PrenderMedidor(obs_source_t *fonte)
{
	OBSSource tinha = OBSGetStrongRef(medida);
	if (medidor && tinha.Get() == fonte && fonte) {
		return;
	}
	if (medidor) {
		obs_volmeter_remove_callback(medidor, BWReuniaoTela::Medido, this);
		obs_volmeter_destroy(medidor);
		medidor = nullptr;
	}
	medida = fonte ? OBSGetWeakRef(fonte) : OBSWeakSource();
	if (fonte) {
		medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(medidor, BWReuniaoTela::Medido, this);
		obs_volmeter_attach_source(medidor, fonte);
	}
}

/* botão Zoom, Teams ou Meet: escolhe como remoto a fonte que captura o som daquele programa */
void BWReuniaoTela::EscolherPrograma(const char *programas, const char *nome)
{
	BWRotas *rotas = BWRotas::Motor();
	BWReuniao *motor = BWReuniao::Motor();
	if (!rotas || !motor) {
		return;
	}
	const QStringList lista = QString::fromUtf8(programas).split(';');
	for (const OBSSource &fonte : rotas->Fontes()) {
		if (lista.contains(QString::fromStdString(BWRotas::ProgramaDe(fonte)))) {
			motor->DefinirRemoto(fonte);
			aviso->setText(T("Remoto: %1 (som do %2).").arg(QString::fromUtf8(obs_source_get_name(fonte)), T(nome)));
			Acertar();
			return;
		}
	}
	aviso->setText(T("Não há fonte capturando o som do %1. Adicione em Adicionar fonte, \"Som de um programa\", com o %1 aberto.").arg(T(nome)));
}

void BWReuniaoTela::EncherListas()
{
	BWRotas *rotas = BWRotas::Motor();
	const std::vector<OBSSource> fontes = rotas ? rotas->Fontes() : std::vector<OBSSource>();
	const std::vector<BWSaidas::Aparelho> aparelhos = BWSaidas::Aparelhos();
	QString dita;
	for (const OBSSource &fonte : fontes) {
		dita += QString::fromUtf8(obs_source_get_uuid(fonte)) + QString::fromUtf8(obs_source_get_name(fonte)) + '|';
	}
	for (const BWSaidas::Aparelho &a : aparelhos) {
		dita += QString::fromStdString(a.id) + '|';
	}
	OBSSource oRemoto = BWReuniao::Remoto();
	OBSSource aMesa = BWReuniao::Mesa();
	dita += QString::fromUtf8(oRemoto ? obs_source_get_uuid(oRemoto) : "") + '|' + QString::fromUtf8(aMesa ? obs_source_get_uuid(aMesa) : "") + '|' +
		QString::fromStdString(BWReuniao::AparelhoDaMesa());
	if (dita == listaDita) {
		return;
	}
	listaDita = dita;

	QSignalBlocker q1(remoto), q2(mesa), q3(aparelho);
	remoto->clear();
	mesa->clear();
	aparelho->clear();
	remoto->addItem(T("Sozinho: a fonte que captura o Zoom ou o Teams"), QString());
	mesa->addItem(T("Toda entrada de microfone ou interface"), QString());
	for (const OBSSource &fonte : fontes) {
		const QString nome = QString::fromUtf8(obs_source_get_name(fonte));
		const QString uuid = QString::fromUtf8(obs_source_get_uuid(fonte));
		remoto->addItem(BWRotas::EhReuniao(fonte) ? T("%1 (reunião)").arg(nome) : nome, uuid);
		if (BWRotas::EhMicrofone(fonte)) {
			mesa->addItem(nome, uuid);
		}
	}
	/* só o remoto escolhido à mão aparece escolhido; o achado sozinho fica em "Sozinho" */
	std::string escolhidoAMao;
	{
		std::lock_guard<std::mutex> trinco(gTrinco);
		escolhidoAMao = gRemoto;
	}
	const int doRemoto = escolhidoAMao.empty() ? 0 : remoto->findData(QString::fromStdString(escolhidoAMao));
	remoto->setCurrentIndex(doRemoto > 0 ? doRemoto : 0);
	const int daMesa = mesa->findData(QString::fromUtf8(aMesa ? obs_source_get_uuid(aMesa) : ""));
	mesa->setCurrentIndex(daMesa > 0 ? daMesa : 0);
	aparelho->addItem(T("Só o OUT PA SOM"), QString());
	for (const BWSaidas::Aparelho &a : aparelhos) {
		aparelho->addItem(QString::fromStdString(a.nome), QString::fromStdString(a.id));
	}
	const int doAparelho = aparelho->findData(QString::fromStdString(BWReuniao::AparelhoDaMesa()));
	aparelho->setCurrentIndex(doAparelho > 0 ? doAparelho : 0);
}

void BWReuniaoTela::Acertar()
{
	if (!isVisible()) {
		return;
	}
	EncherListas();
	const bool on = BWReuniao::Ligada();
	const bool liberado = BWReuniao::Liberada();
	OBSSource fonte = BWReuniao::Remoto();
	BWRotas *rotas = BWRotas::Motor();
	PrenderMedidor(fonte);

	if (ligada->isChecked() != on) {
		ligada->setChecked(on);
	}
	ligada->setAccessibleName(on ? T("Reunião: ligada") : T("Reunião: desligada"));
	const QString textoDoBotao = liberado ? T("NO PA  ·  toque para tirar") : T("LIBERAR PARA O PA");
	if (liberar->property("ar").toBool() != liberado || liberar->text() != textoDoBotao) {
		liberar->setChecked(liberado);
		liberar->setText(textoDoBotao);
		liberar->setProperty("ar", liberado);
		liberar->style()->unpolish(liberar);
		liberar->style()->polish(liberar);
		estado->setProperty("ar", liberado);
		estado->style()->unpolish(estado);
		estado->style()->polish(estado);
	}
	liberar->setEnabled(on && fonte);
	liberar->setAccessibleName(liberado ? T("Remoto liberado para o PA: sim") : T("Remoto liberado para o PA: não"));
	const bool noFone = fonte && rotas && rotas->Ligada(fonte, BWRotas::Fone);
	if (ouvir->isChecked() != noFone) {
		ouvir->setChecked(noFone);
	}
	ouvir->setEnabled(bool(fonte));
	ouvir->setAccessibleName(noFone ? T("Ouvir o remoto no fone: ligado") : T("Ouvir o remoto no fone: desligado"));

	const float agora = pico.exchange(-96.0f);
	mostrado = std::max(agora, mostrado - 2.4f);
	barra->Definir(fonte ? mostrado : -96.0f);

	QString dito;
	if (!on) {
		dito = T("Reunião desligada: nada aqui trava as rotas.");
	} else if (!fonte) {
		dito = T("Reunião ligada, sem som do remoto escolhido.");
	} else if (liberado) {
		dito = T("%1 está no OUT PA SOM e no OUT HDMI. A mesa de som não volta para o PA.").arg(QString::fromUtf8(obs_source_get_name(fonte)));
	} else {
		dito = T("%1 NÃO vai para o PA nem para o HDMI. Ouça no fone e libere quando estiver bom.").arg(QString::fromUtf8(obs_source_get_name(fonte)));
	}
	if (estado->text() != dito) {
		estado->setText(dito);
		estado->setAccessibleName(dito);
	}
}
