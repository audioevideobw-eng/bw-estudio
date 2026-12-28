/******************************************************************************
    BW Estúdio ao vivo: controle remoto e atalhos (ver BWControle.hpp).
******************************************************************************/
#include "BWControle.hpp"
#include "BWEstilo.hpp"
#include "BWCamadas.hpp"
#include "BWPip.hpp"
#include "BWMusicas.hpp"
#include "BWVideos.hpp"
#include "BWVinheta.hpp"

#include <qt-wrappers.hpp>

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cstring>

namespace {

BWControle *oControle = nullptr;

QString T(const char *texto)
{
	return QString::fromUtf8(texto);
}

} // namespace

BWControle *BWControle::Instalar(QObject *dono)
{
	if (!oControle) {
		oControle = new BWControle(dono);
	}
	return oControle;
}

BWControle *BWControle::Motor()
{
	return oControle;
}

BWControle::BWControle(QObject *dono) : QObject(dono)
{
	/* Atalhos do BW. O nome é o que o Stream Deck usa (atalho por nome); a descrição aparece nos ajustes de atalhos. */
	atalhos = {
		{"BW.Vinheta.Trocar", "BW: trocar com vinheta", OBS_INVALID_HOTKEY_ID},
		{"BW.PIP.Alternar", "BW: PIP no ar / fora do ar", OBS_INVALID_HOTKEY_ID},
		{"BW.Nome.Alternar", "BW: nome e cargo no ar / fora do ar", OBS_INVALID_HOTKEY_ID},
		{"BW.Logo.Alternar", "BW: logo no ar / fora do ar", OBS_INVALID_HOTKEY_ID},
		{"BW.Cronometro.Alternar", "BW: cronômetro no ar / fora do ar", OBS_INVALID_HOTKEY_ID},
		{"BW.Cronometro.ComecarParar", "BW: cronômetro, começar / parar", OBS_INVALID_HOTKEY_ID},
		{"BW.Videos.TocarDoComeco", "BW: vídeos, tocar do começo", OBS_INVALID_HOTKEY_ID},
		{"BW.Videos.PausarContinuar", "BW: vídeos, pausar / continuar", OBS_INVALID_HOTKEY_ID},
		{"BW.Videos.Proximo", "BW: vídeos, próximo", OBS_INVALID_HOTKEY_ID},
		{"BW.Musicas.TocarPausar", "BW: lista de áudio, tocar / pausar", OBS_INVALID_HOTKEY_ID},
		{"BW.Musicas.Proxima", "BW: lista de áudio, próxima", OBS_INVALID_HOTKEY_ID},
		{"BW.Musicas.Baixar", "BW: lista de áudio, baixar para falar / voltar", OBS_INVALID_HOTKEY_ID},
		{"BW.Musicas.BaixarEParar", "BW: lista de áudio, baixar e parar", OBS_INVALID_HOTKEY_ID},
	};
	for (Atalho &a : atalhos) {
		a.id = obs_hotkey_register_frontend(a.nome, a.descricao, BWControle::Apertou, this);
	}
	obs_frontend_add_save_callback(BWControle::Guardar, this);
}

BWControle::~BWControle()
{
	obs_frontend_remove_save_callback(BWControle::Guardar, this);
	for (Atalho &a : atalhos) {
		if (a.id != OBS_INVALID_HOTKEY_ID) {
			obs_hotkey_unregister(a.id);
		}
	}
	if (oControle == this) {
		oControle = nullptr;
	}
}

/* as teclas que o operador escolher para cada atalho ficam salvas com o evento */
void BWControle::Guardar(obs_data_t *dados, bool salvando, void *ponteiro)
{
	BWControle *eu = static_cast<BWControle *>(ponteiro);
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		for (const Atalho &a : eu->atalhos) {
			OBSDataArrayAutoRelease teclas = obs_hotkey_save(a.id);
			if (teclas) {
				obs_data_set_array(meu, a.nome, teclas);
			}
		}
		obs_data_set_obj(dados, "bw_atalhos", meu);
		return;
	}
	OBSDataAutoRelease meu = obs_data_get_obj(dados, "bw_atalhos");
	for (const Atalho &a : eu->atalhos) {
		OBSDataArrayAutoRelease teclas = meu ? obs_data_get_array(meu, a.nome) : nullptr;
		OBSDataArrayAutoRelease nenhuma = obs_data_array_create();
		obs_hotkey_load(a.id, teclas ? teclas.Get() : nenhuma.Get());
	}
}

/* roda na linha dos atalhos: passa o pedido para a linha da tela */
void BWControle::Apertou(void *dados, obs_hotkey_id id, obs_hotkey_t *, bool apertado)
{
	if (!apertado) {
		return;
	}
	BWControle *eu = static_cast<BWControle *>(dados);
	for (const Atalho &a : eu->atalhos) {
		if (a.id == id) {
			const QString nome = QString::fromUtf8(a.nome);
			QMetaObject::invokeMethod(eu, [eu, nome]() { eu->Fazer(nome); }, Qt::QueuedConnection);
			return;
		}
	}
}

void BWControle::Fazer(const QString &nome)
{
	blog(LOG_INFO, "[BW controle] atalho: %s", QT_TO_UTF8(nome));
	BWVinheta *vinheta = BWVinheta::Motor();
	BWPip *pip = BWPip::Motor();
	BWCamadas *camadas = BWCamadas::Motor();
	BWVideos *videos = BWVideos::Motor();

	if (nome == QLatin1String("BW.Vinheta.Trocar") && vinheta) {
		vinheta->Trocar();
	} else if (nome == QLatin1String("BW.PIP.Alternar") && pip) {
		pip->PorNoAr(!pip->NoAr());
	} else if (nome == QLatin1String("BW.Nome.Alternar") && camadas) {
		camadas->PorNome(!camadas->NomeNoAr());
	} else if (nome == QLatin1String("BW.Logo.Alternar") && camadas) {
		camadas->PorLogo(!camadas->LogoNoAr());
	} else if (nome == QLatin1String("BW.Cronometro.Alternar") && camadas) {
		camadas->PorCrono(!camadas->CronoNoAr());
	} else if (nome == QLatin1String("BW.Cronometro.ComecarParar") && camadas) {
		if (camadas->Contando()) {
			camadas->Parar();
		} else {
			camadas->Comecar();
		}
	} else if (nome == QLatin1String("BW.Videos.TocarDoComeco") && videos) {
		videos->Tocar();
	} else if (nome == QLatin1String("BW.Videos.PausarContinuar") && videos) {
		videos->Pausar(videos->Estado() == OBS_MEDIA_STATE_PLAYING);
	} else if (nome == QLatin1String("BW.Videos.Proximo") && videos) {
		videos->Proximo();
	} else if (BWMusicas *musicas = nome.startsWith(QLatin1String("BW.Musicas.")) ? BWMusicas::Motor() : nullptr) {
		if (nome.endsWith(QLatin1String(".TocarPausar"))) {
			musicas->TocarPausar();
		} else if (nome.endsWith(QLatin1String(".Proxima"))) {
			musicas->Proxima();
		} else if (nome.endsWith(QLatin1String(".Baixar"))) {
			musicas->Baixar(!musicas->Baixa());
		} else {
			musicas->BaixarEParar();
		}
	}
}

BWControle::Estado BWControle::Ler() const
{
	Estado e;
	calldata_t cd = {};
	if (proc_handler_call(obs_get_proc_handler(), "bw_controle_ler", &cd)) {
		e.existe = true;
		e.ligado = calldata_bool(&cd, "ligado");
		e.porta = int(calldata_int(&cd, "porta"));
		const char *s = calldata_string(&cd, "senha");
		e.senha = s ? QString::fromUtf8(s) : QString();
		e.clientes = int(calldata_int(&cd, "clientes"));
	}
	calldata_free(&cd);
	return e;
}

void BWControle::Ligar(bool ligar)
{
	calldata_t cd = {};
	calldata_set_bool(&cd, "ligar", ligar);
	proc_handler_call(obs_get_proc_handler(), "bw_controle_ligar", &cd);
	calldata_free(&cd);
	emit Mudou();
}

/* ------------------------------------------------------------------ janela */

BWControlePainel::BWControlePainel(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(T("Controle remoto"));
	setObjectName("bwControle");
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(BWEstilos::Folha("bwControle"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setMinimumWidth(520);

	QVBoxLayout *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(16, 16, 16, 16);
	tudo->setSpacing(10);

	estado = new QLabel(this);
	estado->setObjectName("bwControleEstado");
	estado->setWordWrap(true);
	tudo->addWidget(estado);

	QHBoxLayout *linhaEstados = new QHBoxLayout();
	desligado = new QPushButton(T("Desligado"), this);
	desligado->setCheckable(true);
	desligado->setToolTip(T("Nenhum programa consegue comandar o BW"));
	soNestePc = new QPushButton(T("Só neste PC"), this);
	soNestePc->setCheckable(true);
	soNestePc->setToolTip(T("Só programas neste computador, e com a senha. Outros aparelhos da rede não conseguem ligar."));
	linhaEstados->addWidget(desligado);
	linhaEstados->addWidget(soNestePc);
	tudo->addLayout(linhaEstados);

	endereco = new QLabel(this);
	endereco->setObjectName("bwControleEndereco");
	tudo->addWidget(endereco);

	QHBoxLayout *linhaSenha = new QHBoxLayout();
	linhaSenha->addWidget(new QLabel(T("Senha"), this));
	senha = new QLineEdit(this);
	senha->setAccessibleName(T("Senha do controle remoto"));
	senha->setReadOnly(true);
	senha->setEchoMode(QLineEdit::Password);
	mostrar = new QPushButton(T("Mostrar a senha"), this);
	copiar = new QPushButton(T("Copiar a senha"), this);
	linhaSenha->addWidget(senha, 1);
	linhaSenha->addWidget(mostrar);
	linhaSenha->addWidget(copiar);
	tudo->addLayout(linhaSenha);

	QLabel *ajuda = new QLabel(this);
	ajuda->setWordWrap(true);
	QString texto = T("No Stream Deck, com o plugin do OBS: servidor 127.0.0.1, a porta e a senha acima. "
			  "A senha foi sorteada neste computador e só aparece aqui.\n\nAtalhos do BW (no Stream Deck, ação de atalho pelo nome; "
			  "no teclado, em Ajustes, Atalhos):");
	if (BWControle *motor = BWControle::Motor()) {
		for (const BWControle::Atalho &a : motor->Atalhos()) {
			texto += T("\n%1 · %2").arg(QString::fromUtf8(a.nome), QString::fromUtf8(a.descricao).mid(4));
		}
	}
	ajuda->setText(texto);
	ajuda->setTextInteractionFlags(Qt::TextSelectableByMouse);
	tudo->addWidget(ajuda);

	connect(desligado, &QPushButton::clicked, this, [this]() {
		if (BWControle *motor = BWControle::Motor()) {
			motor->Ligar(false);
		}
		Atualizar();
	});
	connect(soNestePc, &QPushButton::clicked, this, [this]() {
		if (BWControle *motor = BWControle::Motor()) {
			motor->Ligar(true);
		}
		Atualizar();
	});
	connect(mostrar, &QPushButton::clicked, this, [this]() {
		const bool escondida = senha->echoMode() == QLineEdit::Password;
		senha->setEchoMode(escondida ? QLineEdit::Normal : QLineEdit::Password);
		mostrar->setText(escondida ? T("Esconder a senha") : T("Mostrar a senha"));
	});
	connect(copiar, &QPushButton::clicked, this, [this]() {
		QApplication::clipboard()->setText(senha->text());
		copiar->setText(T("Copiada"));
		QTimer::singleShot(2000, this, [this]() { copiar->setText(T("Copiar a senha")); });
	});
	/* quantos programas estão ligados muda sem a janela saber: relê de 2 em 2 segundos */
	QTimer *relogio = new QTimer(this);
	relogio->setInterval(2000);
	connect(relogio, &QTimer::timeout, this, [this]() {
		if (isVisible()) {
			Atualizar();
		}
	});
	relogio->start();
}

void BWControlePainel::showEvent(QShowEvent *evento)
{
	QDialog::showEvent(evento);
	/* a senha volta a ficar escondida cada vez que a janela abre */
	senha->setEchoMode(QLineEdit::Password);
	mostrar->setText(T("Mostrar a senha"));
	Atualizar();
}

void BWControlePainel::Atualizar()
{
	BWControle *motor = BWControle::Motor();
	if (!motor) {
		return;
	}
	const BWControle::Estado e = motor->Ler();
	QString frase;
	if (!e.existe) {
		frase = T("Este programa veio sem o controle remoto.");
	} else if (e.ligado) {
		frase = e.clientes == 0 ? T("Controle remoto LIGADO: só neste PC, com senha. Nenhum programa ligado agora.")
					: T("Controle remoto LIGADO: só neste PC, com senha. Programas ligados agora: %1.").arg(e.clientes);
	} else {
		frase = T("Controle remoto desligado.");
	}
	if (estado->text() != frase) {
		estado->setText(frase);
		estado->setAccessibleName(frase);
	}
	desligado->setChecked(e.existe && !e.ligado);
	soNestePc->setChecked(e.ligado);
	desligado->setEnabled(e.existe);
	soNestePc->setEnabled(e.existe);
	const QString onde = e.existe ? T("Servidor 127.0.0.1 · porta %1").arg(e.porta) : QString();
	if (endereco->text() != onde) {
		endereco->setText(onde);
		endereco->setAccessibleName(onde);
	}
	if (senha->text() != e.senha) {
		senha->setText(e.senha);
	}
	mostrar->setEnabled(e.existe);
	copiar->setEnabled(e.existe);
}
