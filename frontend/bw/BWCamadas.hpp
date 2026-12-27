/******************************************************************************
    BW Estúdio ao vivo: nome e cargo, logo e cronômetro (tarefa 3.2).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Três coisas que ficam por cima do programa, cada uma ligada e desligada por
    um botão, sem mexer nas cenas do evento:
      nome e cargo ........ camada 21 (acima do PIP, que é a 20)
      logo e cronômetro ... camada 22
    A vinheta (30) passa por cima de tudo. Usa as fontes de texto, de imagem e
    de cor que o programa já tem, em cenas particulares. Nada no núcleo.
    Tudo fica salvo com o evento; nada volta no ar sozinho ao abrir.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QDialog>
#include <QList>
#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTimer;
class OBSQTDisplay;

class BWCamadas : public QObject {
	Q_OBJECT

public:
	struct Pessoa {
		QString nome;
		QString cargo;
	};

	static BWCamadas *Instalar(QObject *dono);
	static BWCamadas *Motor();

	/* nome e cargo */
	QList<Pessoa> Pessoas() const { return pessoas; }
	int Atual() const { return atual; }
	void Adicionar(const QString &nome, const QString &cargo);
	void Tirar(int indice);
	void Escolher(int indice);
	bool NomeNoAr() const { return nomeNoAr; }
	bool PorNome(bool sim);
	/* 3.16 (GC): modelo do nome (0 Barra, 1 Faixa inteira), entrada e saída (0 Deslizar, 1 Fusão, 2 Seco) e tempo no ar
	 * em segundos (0 = até eu tirar). Guardados com o evento. */
	int Modelo() const { return modelo; }
	void DefinirModelo(int novo);
	int Entrada() const { return entrada; }
	void DefinirEntrada(int nova);
	int TempoNoAr() const { return tempoNoAr; }
	void DefinirTempoNoAr(int segundos);
	/* a cena particular do nome, para a tela do GC mostrar "como vai ficar" (monta se preciso) */
	OBSSource CenaDoNome();
	/* troca a lista inteira (lista colada de planilha) */
	int TrazerLista(const QString &texto);

	/* logo: canto 0 a 3 (em cima à esquerda, em cima à direita, embaixo à esquerda, embaixo à direita); tamanho em % da largura */
	QString Logo() const { return logo; }
	void DefinirLogo(const QString &arquivo);
	int CantoDoLogo() const { return cantoDoLogo; }
	void DefinirCantoDoLogo(int canto);
	int TamanhoDoLogo() const { return tamanhoDoLogo; }
	void DefinirTamanhoDoLogo(int porCento);
	bool LogoNoAr() const { return logoNoAr; }
	bool PorLogo(bool sim);

	/* cronômetro regressivo */
	int Minutos() const { return minutos; }
	void DefinirMinutos(int quantos);
	bool Contando() const { return contando; }
	void Comecar();
	void Parar();
	void Zerar();
	QString Relogio() const;
	bool CronoNoAr() const { return cronoNoAr; }
	bool PorCrono(bool sim);

	void Previa(bool sim);
	static void DesenharPrevia(void *dados, uint32_t cx, uint32_t cy);
	static QString NomeDoCanto(int canto);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWCamadas(QObject *dono);
	~BWCamadas();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	void Montar();
	void Desmontar();
	void Arrumar();
	void Escrever();
	void Canais();
	qint64 RestamMs() const;

	/* camada 21 */
	OBSSource cenaNome, barra, faixa, textoNome, textoCargo;
	obs_sceneitem_t *itemBarra = nullptr, *itemFaixa = nullptr, *itemNome = nullptr, *itemCargo = nullptr;
	/* camada 22 */
	OBSSource cenaLogo, imagemDoLogo, fundoDoCrono, textoDoCrono;
	obs_sceneitem_t *itemLogo = nullptr, *itemFundo = nullptr, *itemCrono = nullptr;
	std::mutex trava; /* a telinha lê as duas cenas na linha de vídeo */
	std::atomic<bool> camada21NoAr{false}, camada22NoAr{false};

	QList<Pessoa> pessoas;
	int atual = -1;
	bool nomeNoAr = false;
	int modelo = 0;
	int entrada = 0;
	int tempoNoAr = 0;
	/* animação de entrada e saída do nome: 0 = no lugar; 1 = todo fora (embaixo da tela, ou transparente) */
	float fora = 0.0f;
	bool saindo = false;
	QTimer *animacao = nullptr;
	QTimer *prazo = nullptr;
	qint64 animacaoComecou = 0;
	OBSSource filtroDaFusao;
	void Animar(bool entrando);
	void PassoDaAnimacao();
	void PorOpacidade(float quanto);

	QString logo;
	int cantoDoLogo = 1;
	int tamanhoDoLogo = 15;
	bool logoNoAr = false;

	int minutos = 5;
	bool contando = false;
	qint64 restavam = 5 * 60 * 1000; /* quanto faltava quando começou ou parou */
	qint64 comecou = 0;              /* relógio do computador no instante em que começou */
	bool cronoNoAr = false;
	QString escrito;
	QTimer *relogio = nullptr;
	bool previa = false;
};

class BWCamadasPainel : public QDialog {
	Q_OBJECT

public:
	explicit BWCamadasPainel(QWidget *parent = nullptr);
	~BWCamadasPainel();

protected:
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;

private:
	void Atualizar();

	OBSQTDisplay *tela = nullptr;
	QLabel *estado = nullptr;
	QListWidget *lista = nullptr;
	QLineEdit *campoNome = nullptr;
	QLineEdit *campoCargo = nullptr;
	QPushButton *nomeNoAr = nullptr;
	QLabel *arquivoDoLogo = nullptr;
	QComboBox *cantoDoLogo = nullptr;
	QComboBox *tamanhoDoLogo = nullptr;
	QPushButton *logoNoAr = nullptr;
	QSpinBox *minutos = nullptr;
	QLabel *relogio = nullptr;
	QPushButton *comecar = nullptr;
	QPushButton *cronoNoAr = nullptr;
	QString retrato;
	bool montando = false;
};
