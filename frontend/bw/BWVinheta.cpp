/******************************************************************************
    BW Estúdio ao vivo: vinheta animada na troca (ver BWVinheta.hpp).
******************************************************************************/
#include "BWVinheta.hpp"

#include <qt-wrappers.hpp>

#include <QApplication>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cstring>
#include <thread>

namespace {

BWVinheta *motorDaVinheta = nullptr;

/* Ordem das camadas do programa (canais de saída, desenhados do menor para o maior):
 * 0 programa · 20 PIP · 21 nome e cargo · 22 logo · 30 vinheta, por cima de tudo. */
const uint32_t CANAL_DA_VINHETA = 30;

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

BWVinheta::BWVinheta(QObject *dono) : QObject(dono)
{
	vigia = new QTimer(this);
	vigia->setTimerType(Qt::PreciseTimer);
	vigia->setInterval(4);
	connect(vigia, &QTimer::timeout, this, [this]() { Vigiar(); });

	/* o arquivo é conferido a cada 5 s, fora da linha da tela (pendrive tirado, pasta de rede lenta) */
	QTimer *relogio = new QTimer(this);
	relogio->setInterval(5000);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (!arquivo.isEmpty() && !tocando) {
			Conferir();
		}
	});
	relogio->start();

	obs_frontend_add_event_callback(BWVinheta::Evento, this);
	obs_frontend_add_save_callback(BWVinheta::Guardar, this);
}

BWVinheta::~BWVinheta()
{
	obs_frontend_remove_event_callback(BWVinheta::Evento, this);
	obs_frontend_remove_save_callback(BWVinheta::Guardar, this);
	if (motorDaVinheta == this) {
		motorDaVinheta = nullptr;
	}
}

void BWVinheta::Evento(enum obs_frontend_event evento, void *dados)
{
	BWVinheta *eu = static_cast<BWVinheta *>(dados);
	if (evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || evento == OBS_FRONTEND_EVENT_EXIT ||
	    evento == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		if (evento != OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
			/* a conferência do arquivo pode voltar agora (pendrive, disco de rede): não prepara a fonte de novo */
			eu->fechando = true;
		}
		/* o evento está fechando: a camada sai do ar e a fonte particular é solta */
		if (eu->tocando) {
			eu->Terminar(false);
		}
		eu->Soltar();
	} else if (evento == OBS_FRONTEND_EVENT_FINISHED_LOADING || evento == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		eu->Conferir();
		emit eu->Mudou();
	}
}

/* salvo com o evento: o arquivo e o ponto da troca */
void BWVinheta::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWVinheta *eu = static_cast<BWVinheta *>(ponteiro);
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		obs_data_set_string(meu, "arquivo", QT_TO_UTF8(eu->arquivo));
		obs_data_set_int(meu, "ponto_ms", eu->pontoMs);
		obs_data_set_obj(dados, "bw_vinheta", meu);
		return;
	}
	if (eu->tocando) {
		eu->Terminar(false);
	}
	eu->Soltar();
	eu->arquivo.clear();
	eu->pontoMs = 1000;
	eu->existe = false;
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_vinheta");
	if (meu) {
		eu->arquivo = QT_UTF8(obs_data_get_string(meu, "arquivo"));
		if (obs_data_has_user_value(meu, "ponto_ms")) {
			eu->pontoMs = qBound(0, int(obs_data_get_int(meu, "ponto_ms")), 20000);
		}
	}
	eu->Conferir();
	emit eu->Mudou();
}

void BWVinheta::Conferir()
{
	if (conferindo || fechando) {
		return;
	}
	if (arquivo.isEmpty()) {
		if (existe) {
			existe = false;
			emit Mudou();
		}
		return;
	}
	conferindo = true;
	const QString qual = arquivo;
	QPointer<BWVinheta> eu(this);
	std::thread([eu, qual]() {
		const bool achou = QFileInfo::exists(qual);
		if (!QCoreApplication::instance()) {
			return;
		}
		QMetaObject::invokeMethod(
			qApp,
			[eu, qual, achou]() {
				if (!eu || eu->fechando) {
					return;
				}
				eu->conferindo = false;
				if (eu->arquivo != qual) {
					eu->Conferir();
					return;
				}
				if (achou && !eu->camada && !eu->tocando) {
					/* deixa a fonte pronta (arquivo aberto) para a vinheta começar sem demora */
					eu->Preparar();
				}
				if (eu->existe != achou) {
					eu->existe = achou;
					if (!achou) {
						blog(LOG_WARNING, "[BW vinheta] arquivo nao encontrado: '%s'", QT_TO_UTF8(QFileInfo(qual).fileName()));
					}
					emit eu->Mudou();
				}
			},
			Qt::QueuedConnection);
	}).detach();
}

void BWVinheta::Soltar()
{
	camada = nullptr;
}

/* A fonte de mídia particular da vinheta, com o arquivo escolhido. Fica pronta (arquivo aberto, primeiro quadro
 * guardado) para a vinheta começar sem demora. */
void BWVinheta::Preparar()
{
	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "is_local_file", true);
	obs_data_set_string(ajustes, "local_file", QT_TO_UTF8(arquivo));
	obs_data_set_bool(ajustes, "looping", false);
	obs_data_set_bool(ajustes, "restart_on_activate", false);
	obs_data_set_bool(ajustes, "close_when_inactive", false);
	/* quando acaba, a imagem some: nada da vinheta fica na tela */
	obs_data_set_bool(ajustes, "clear_on_media_end", true);
	if (!camada) {
		OBSSourceAutoRelease nova = obs_source_create_private("ffmpeg_source", "Vinheta BW", ajustes);
		camada = nova.Get();
		if (camada) {
			/* o som da vinheta sai como o de uma fonte nova: Gravação e Transmissão */
			obs_source_set_audio_mixers(camada, (1 << 0) | (1 << 1));
		}
	} else {
		obs_source_update(camada, ajustes);
	}
}

void BWVinheta::DefinirArquivo(const QString &novo)
{
	if (tocando || novo == arquivo) {
		return;
	}
	arquivo = novo;
	existe = false;
	Soltar();
	if (!arquivo.isEmpty()) {
		Preparar();
	}
	blog(LOG_INFO, "[BW vinheta] arquivo escolhido: '%s'", QT_TO_UTF8(QFileInfo(arquivo).fileName()));
	Conferir();
	emit Mudou();
}

void BWVinheta::DefinirPontoMs(int ms)
{
	ms = qBound(0, ms, 20000);
	if (tocando || ms == pontoMs) {
		return;
	}
	pontoMs = ms;
	blog(LOG_INFO, "[BW vinheta] a troca passa a ser aos %d ms da vinheta", ms);
	emit Mudou();
}

bool BWVinheta::Trocar()
{
	if (tocando) {
		return false;
	}
	if (!Pronta()) {
		emit Aviso(arquivo.isEmpty() ? T("Escolha o arquivo da vinheta. Nada foi para o ar.")
					     : T("Não achei o arquivo da vinheta. Nada foi para o ar."));
		return false;
	}
	if (!obs_frontend_preview_program_mode_active()) {
		emit Aviso(T("A vinheta troca a prévia pelo que está no ar. Use um formato com prévia."));
		return false;
	}
	OBSSourceAutoRelease programa = obs_get_output_source(0);
	if (programa && obs_source_get_type(programa) == OBS_SOURCE_TYPE_TRANSITION && obs_transition_is_active(programa)) {
		emit Aviso(T("Espere a troca que está acontecendo acabar."));
		return false;
	}
	Preparar();
	if (!camada) {
		emit Aviso(T("Não consegui preparar a vinheta. Nada foi para o ar."));
		return false;
	}

	tocando = true;
	comecou = false;
	cortou = false;
	inicio = QDateTime::currentMSecsSinceEpoch();
	obs_set_output_source(CANAL_DA_VINHETA, camada);
	obs_source_media_restart(camada);
	vigia->start();
	blog(LOG_INFO, "[BW vinheta] no ar: '%s', a previa entra aos %d ms", QT_TO_UTF8(QFileInfo(arquivo).fileName()), pontoMs);
	emit Mudou();
	return true;
}

/* Roda a cada 4 ms enquanto a vinheta toca: corta no ponto, e garante que nada fica preso se o arquivo não toca. */
void BWVinheta::Vigiar()
{
	if (!tocando || !camada) {
		vigia->stop();
		return;
	}
	const enum obs_media_state situacao = obs_source_media_get_state(camada);
	const int64_t tempo = obs_source_media_get_time(camada);
	const qint64 passou = QDateTime::currentMSecsSinceEpoch() - inicio;

	if (!comecou) {
		if (situacao == OBS_MEDIA_STATE_PLAYING && tempo > 0) {
			comecou = true;
		} else if (passou > 1500) {
			/* arquivo ruim, ou que não é vídeo: a vinheta não começou. Nada troca e nada fica preso. */
			blog(LOG_WARNING, "[BW vinheta] a vinheta nao comecou a tocar em 1,5 s: cancelada, nada foi para o ar");
			Terminar(false);
			emit Aviso(T("A vinheta não tocou (arquivo com defeito?). Nada foi para o ar."));
			return;
		} else {
			return;
		}
	}

	if (!cortou && situacao == OBS_MEDIA_STATE_PLAYING && tempo >= pontoMs) {
		Cortar();
	}
	if (situacao == OBS_MEDIA_STATE_ENDED || situacao == OBS_MEDIA_STATE_STOPPED || situacao == OBS_MEDIA_STATE_ERROR ||
	    situacao == OBS_MEDIA_STATE_NONE) {
		/* vinheta mais curta que o ponto escolhido: a troca acontece no fim dela, para nunca ficar sem trocar */
		if (!cortou) {
			Cortar();
		}
		blog(LOG_INFO, "[BW vinheta] acabou");
		Terminar(true);
		return;
	}
	if (passou > 60000) {
		blog(LOG_WARNING, "[BW vinheta] 60 s no ar: tirada a forca");
		if (!cortou) {
			Cortar();
		}
		Terminar(true);
	}
}

/* a prévia entra no ar por baixo da vinheta, com corte seco (o mesmo caminho do botão de corte da mesa) */
void BWVinheta::Cortar()
{
	cortou = true;
	OBSSourceAutoRelease escolhida = obs_frontend_get_current_transition();
	anterior = OBSGetWeakRef(escolhida);

	bool achou = false;
	obs_frontend_source_list lista = {};
	obs_frontend_get_transitions(&lista);
	for (size_t i = 0; i < lista.sources.num; i++) {
		obs_source_t *t = lista.sources.array[i];
		const char *tipo = obs_source_get_unversioned_id(t);
		if (tipo && strcmp(tipo, "cut_transition") == 0) {
			obs_frontend_set_current_transition(t);
			achou = true;
			break;
		}
	}
	obs_frontend_source_list_free(&lista);
	if (!achou) {
		blog(LOG_WARNING, "[BW vinheta] corte seco nao encontrado: a troca usa a transicao escolhida");
	}
	obs_frontend_preview_program_trigger_transition();
	blog(LOG_INFO, "[BW vinheta] previa no ar aos %lld ms da vinheta", (long long)obs_source_media_get_time(camada));
}

void BWVinheta::Terminar(bool voltarTransicao)
{
	vigia->stop();
	obs_set_output_source(CANAL_DA_VINHETA, nullptr);
	if (camada) {
		obs_source_media_stop(camada);
	}
	tocando = false;
	if (voltarTransicao) {
		/* a transição escolhida volta a ser a de antes do corte */
		OBSSource de = OBSGetStrongRef(anterior);
		if (de) {
			obs_frontend_set_current_transition(de);
		}
	}
	anterior = nullptr;
	emit Mudou();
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
	/* o motor confere o arquivo a cada 5 s fora da linha da tela; aqui a janela só relê a memória dele */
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
	if (BWVinheta *motor = BWVinheta::Motor()) {
		motor->Conferir();
	}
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
