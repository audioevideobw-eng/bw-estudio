/******************************************************************************
    BW Estúdio ao vivo: vinheta animada na troca (ver BWVinheta.hpp).
******************************************************************************/
#include "BWVinheta.hpp"

#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>
#include <widgets/OBSBasic.hpp>

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cstring>

namespace {

BWVinheta *motorDaVinheta = nullptr;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

} // namespace

BWVinheta *BWVinheta::Instalar(QObject *dono)
{
	if (!motorDaVinheta) {
		motorDaVinheta = new BWVinheta(dono);
	}
	return motorDaVinheta;
}

BWVinheta *BWVinheta::Motor()
{
	return motorDaVinheta;
}

BWVinheta::BWVinheta(QObject *dono) : QObject(dono) {}

BWVinheta::~BWVinheta()
{
	OBSSource antiga = OBSGetStrongRef(ligada);
	if (antiga) {
		signal_handler_disconnect(obs_source_get_signal_handler(antiga), "transition_stop", BWVinheta::Parou, this);
	}
	if (motorDaVinheta == this) {
		motorDaVinheta = nullptr;
	}
}

/* A transição de vinheta do evento. 'criar' só na hora de guardar um arquivo: evento que nunca usou vinheta
 * não ganha transição nova. */
OBSSource BWVinheta::Transicao(bool criar) const
{
	OBSBasic *janela = OBSBasic::Get();
	return janela ? janela->BWTransicaoDaVinheta(criar) : OBSSource();
}

QString BWVinheta::Arquivo() const
{
	OBSSource t = Transicao(false);
	if (!t) {
		return QString();
	}
	OBSDataAutoRelease ajustes = obs_source_get_settings(t);
	return QT_UTF8(obs_data_get_string(ajustes, "path"));
}

int BWVinheta::PontoMs() const
{
	OBSSource t = Transicao(false);
	if (!t) {
		return 1000;
	}
	OBSDataAutoRelease ajustes = obs_source_get_settings(t);
	return obs_data_has_user_value(ajustes, "transition_point") ? int(obs_data_get_int(ajustes, "transition_point")) : 1000;
}

bool BWVinheta::Pronta() const
{
	const QString arquivo = Arquivo();
	return !arquivo.isEmpty() && QFileInfo::exists(arquivo);
}

void BWVinheta::DefinirArquivo(const QString &arquivo)
{
	if (tocando) {
		return;
	}
	OBSSource t = Transicao(true);
	if (!t) {
		emit Aviso(T("Não consegui preparar a vinheta."));
		return;
	}
	const int pontoDeAntes = PontoMs();
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_string(ajustes, "path", QT_TO_UTF8(arquivo));
	/* o ponto da troca é sempre em tempo (0), não em número de quadro */
	obs_data_set_int(ajustes, "tp_type", 0);
	obs_data_set_int(ajustes, "transition_point", pontoDeAntes);
	/* o som da vinheta sai junto, sem retorno à parte */
	obs_data_set_int(ajustes, "audio_monitoring", 0);
	obs_source_update(t, ajustes);
	blog(LOG_INFO, "[BW vinheta] arquivo escolhido: '%s'", QT_TO_UTF8(QFileInfo(arquivo).fileName()));
	emit Mudou();
}

void BWVinheta::DefinirPontoMs(int ms)
{
	if (tocando) {
		return;
	}
	ms = qBound(0, ms, 20000);
	OBSSource t = Transicao(false);
	if (!t || ms == PontoMs()) {
		return;
	}
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_int(ajustes, "tp_type", 0);
	obs_data_set_int(ajustes, "transition_point", ms);
	obs_source_update(t, ajustes);
	blog(LOG_INFO, "[BW vinheta] a troca passa a ser aos %d ms da vinheta", ms);
	emit Mudou();
}

void BWVinheta::Parou(void *dados, calldata_t *)
{
	BWVinheta *eu = static_cast<BWVinheta *>(dados);
	QMetaObject::invokeMethod(eu, [eu]() { eu->AoParar(); }, Qt::QueuedConnection);
}

void BWVinheta::AoParar()
{
	if (!tocando) {
		return;
	}
	blog(LOG_INFO, "[BW vinheta] acabou");
	Voltar();
}

/* depois da vinheta, a transição escolhida volta a ser a de antes (na mesa, o corte seco) */
void BWVinheta::Voltar()
{
	OBSSource de = OBSGetStrongRef(anterior);
	OBSSource vinheta = Transicao(false);
	if (de && de != vinheta) {
		obs_frontend_set_current_transition(de);
	}
	OBSSourceAutoRelease agora = obs_frontend_get_current_transition();
	if (vinheta && agora.Get() == vinheta.Get() && de && de != vinheta) {
		/* o programa recusa trocar de transição enquanto a atual ainda não parou de todo: tenta de novo já já */
		QTimer::singleShot(100, this, [this]() { Voltar(); });
		return;
	}
	tocando = false;
	anterior = nullptr;
	emit Mudou();
}

bool BWVinheta::Trocar()
{
	if (tocando) {
		return false;
	}
	if (!Pronta()) {
		emit Aviso(Arquivo().isEmpty() ? T("Escolha o arquivo da vinheta. Nada foi para o ar.")
					       : T("Não achei o arquivo da vinheta. Nada foi para o ar."));
		return false;
	}
	if (!obs_frontend_preview_program_mode_active()) {
		emit Aviso(T("A vinheta troca a prévia pelo que está no ar. Use um formato com prévia."));
		return false;
	}
	OBSSource t = Transicao(false);
	if (!t) {
		return false;
	}
	OBSSourceAutoRelease noAr = obs_get_output_source(0);
	if (noAr && obs_source_get_type(noAr) == OBS_SOURCE_TYPE_TRANSITION && obs_transition_is_active(noAr)) {
		emit Aviso(T("Espere a troca que está acontecendo acabar."));
		return false;
	}

	OBSSource antiga = OBSGetStrongRef(ligada);
	if (antiga != t) {
		if (antiga) {
			signal_handler_disconnect(obs_source_get_signal_handler(antiga), "transition_stop", BWVinheta::Parou, this);
		}
		signal_handler_connect(obs_source_get_signal_handler(t), "transition_stop", BWVinheta::Parou, this);
		ligada = OBSGetWeakRef(t);
	}

	OBSSourceAutoRelease escolhida = obs_frontend_get_current_transition();
	anterior = OBSGetWeakRef(escolhida);
	obs_frontend_set_current_transition(t);
	OBSSourceAutoRelease conferida = obs_frontend_get_current_transition();
	if (conferida.Get() != t.Get()) {
		blog(LOG_WARNING, "[BW vinheta] o programa nao aceitou a transicao de vinheta; nada foi para o ar");
		emit Aviso(T("Não consegui usar a vinheta agora. Nada foi para o ar."));
		anterior = nullptr;
		return false;
	}
	tocando = true;
	obs_frontend_preview_program_trigger_transition();
	blog(LOG_INFO, "[BW vinheta] troca pedida: '%s', cena entra aos %d ms", QT_TO_UTF8(QFileInfo(Arquivo()).fileName()), PontoMs());
	emit Mudou();
	/* se por algum motivo o aviso de fim não vier (arquivo que não abre), não fica presa em "tocando" */
	QTimer::singleShot(30000, this, [this]() {
		if (tocando) {
			blog(LOG_WARNING, "[BW vinheta] 30 s sem o aviso de fim: voltando para a transicao de antes");
			Voltar();
		}
	});
	return true;
}

/* ------------------------------------------------------------------ janela */

BWVinhetaPainel::BWVinhetaPainel(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(T("Vinheta"));
	setObjectName("bwVinheta");
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setMinimumWidth(460);

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(16, 16, 16, 16);
	tudo->setSpacing(10);

	estado = new QLabel(this);
	estado->setObjectName("bwVinhetaEstado");
	estado->setWordWrap(true);
	tudo->addWidget(estado);

	QHBoxLayout *linhaArquivo = new QHBoxLayout();
	arquivo = new QLabel(this);
	arquivo->setObjectName("bwVinhetaArquivo");
	linhaArquivo->addWidget(arquivo, 1);
	QPushButton *escolher = new QPushButton(T("Escolher arquivo"), this);
	escolher->setToolTip(T("Vídeo curto da vinheta. Com transparência (MOV ou WebM com canal alfa), a troca aparece por baixo."));
	linhaArquivo->addWidget(escolher);
	tudo->addLayout(linhaArquivo);

	QHBoxLayout *linhaPonto = new QHBoxLayout();
	linhaPonto->addWidget(new QLabel(T("A cena troca aos"), this));
	ponto = new QDoubleSpinBox(this);
	ponto->setAccessibleName(T("A cena troca aos (segundos)"));
	ponto->setDecimals(1);
	ponto->setRange(0.0, 20.0);
	ponto->setSingleStep(0.1);
	ponto->setSuffix(T(" s"));
	ponto->setToolTip(T("Quanto tempo depois do começo da vinheta a prévia entra no ar. Use o instante em que a vinheta cobre a tela inteira."));
	linhaPonto->addWidget(ponto);
	linhaPonto->addStretch(1);
	tudo->addLayout(linhaPonto);

	trocar = new QPushButton(T("TROCAR COM VINHETA"), this);
	trocar->setObjectName("bwVinhetaTrocar");
	trocar->setMinimumHeight(44);
	trocar->setToolTip(T("Põe a prévia no ar com a vinheta passando por cima"));
	tudo->addWidget(trocar);

	connect(escolher, &QPushButton::clicked, this, [this]() {
		BWVinheta *motor = BWVinheta::Motor();
		if (!motor) {
			return;
		}
		const QString de = motor->Arquivo().isEmpty() ? QString() : QFileInfo(motor->Arquivo()).absolutePath();
		const QString escolhido = QFileDialog::getOpenFileName(
			this, T("Escolher a vinheta"), de, T("Vídeos (*.mov *.webm *.mp4 *.mkv *.avi *.m4v);;Todos os arquivos (*.*)"));
		if (!escolhido.isEmpty()) {
			motor->DefinirArquivo(escolhido);
		}
	});
	connect(ponto, &QDoubleSpinBox::valueChanged, this, [this](double segundos) {
		if (montando) {
			return;
		}
		if (BWVinheta *motor = BWVinheta::Motor()) {
			motor->DefinirPontoMs(int(segundos * 1000.0 + 0.5));
		}
	});
	connect(trocar, &QPushButton::clicked, this, []() {
		if (BWVinheta *motor = BWVinheta::Motor()) {
			motor->Trocar();
		}
	});
	if (BWVinheta *motor = BWVinheta::Motor()) {
		connect(motor, &BWVinheta::Mudou, this, [this]() {
			if (isVisible()) {
				Atualizar();
			}
		});
	}
	/* o arquivo pode sumir do computador com a janela aberta (pendrive tirado): confere uma vez por segundo */
	QTimer *relogio = new QTimer(this);
	relogio->setInterval(1000);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (isVisible()) {
			Atualizar();
		}
	});
	relogio->start();
}

void BWVinhetaPainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	Atualizar();
}

void BWVinhetaPainel::Atualizar()
{
	BWVinheta *motor = BWVinheta::Motor();
	if (!motor) {
		return;
	}
	const QString caminho = motor->Arquivo();
	const bool pronta = motor->Pronta();

	const QString nome = caminho.isEmpty() ? T("Nenhum arquivo escolhido")
					       : (pronta ? QFileInfo(caminho).fileName()
							 : T("%1 (não encontrado)").arg(QFileInfo(caminho).fileName()));
	if (arquivo->text() != nome) {
		arquivo->setText(nome);
		arquivo->setAccessibleName(nome);
		arquivo->setToolTip(caminho);
	}

	montando = true;
	const double segundos = double(motor->PontoMs()) / 1000.0;
	if (qAbs(ponto->value() - segundos) > 0.049) {
		ponto->setValue(segundos);
	}
	montando = false;
	ponto->setEnabled(!caminho.isEmpty() && !motor->Tocando());

	QString frase;
	if (motor->Tocando()) {
		frase = T("Vinheta NO AR");
	} else if (caminho.isEmpty()) {
		frase = T("Escolha o arquivo da vinheta.");
	} else if (!pronta) {
		frase = T("ATENÇÃO: o arquivo da vinheta não foi encontrado.");
	} else if (!obs_frontend_preview_program_mode_active()) {
		frase = T("Vinheta pronta. Para usar, escolha um formato com prévia.");
	} else {
		frase = T("Vinheta pronta: a prévia entra no ar aos %1 s.").arg(segundos, 0, 'f', 1);
	}
	if (estado->text() != frase) {
		estado->setText(frase);
		estado->setAccessibleName(frase);
	}
	trocar->setEnabled(pronta && !motor->Tocando() && obs_frontend_preview_program_mode_active());
}
