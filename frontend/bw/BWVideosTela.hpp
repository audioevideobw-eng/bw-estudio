/******************************************************************************
    BW Estúdio ao vivo: tela Vídeos (B2). Criado em 27/12/2026 pela BW Audiovisual.
    GPL v2 ou posterior, como o resto. Desenho: docs/estudio-bw/desenho/Videos.dc.html

    À esquerda, a lista do evento. No meio, a conferência: só o operador vê, por
    uma cópia particular do vídeo que não está em cena nenhuma. O som dela toca
    direto no aparelho escolhido e não tem caminho para mistura nenhuma.
    Embaixo, o que cada vídeo faz ao entrar no ar e ao acabar.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QHash>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <vector>

class BWCapa;
class BWVideo;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QSlider;
class QTimer;
class QVBoxLayout;

/* a aparência desta tela, para as telas irmãs (lista de áudio, botões) */
QString BWFolhaDaLista(const char *tela);

/* uma linha da lista: capa, nome, regra e duração; arrasta para mudar a ordem */
class BWLinhaDeVideo : public QWidget {
	Q_OBJECT

public:
	BWLinhaDeVideo(int indice, QWidget *parent);
	void Definir(const QString &arquivo, const QString &regra, bool existe);
	void SemCapa(); /* lista de áudio: linha baixa, só texto */
	void Marcar(bool escolhida, bool noAr, bool proxima);
	QString Nome() const { return nome; }
	const QString &Arquivo() const { return caminho; }

signals:
	void Tocada(int indice);
	void DoisToques(int indice);
	void Arrastando(int indice, int y);
	void Solta(int indice, int y);

protected:
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;
	void mouseDoubleClickEvent(QMouseEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;

private:
	const int indice;
	QString caminho, nome, aviso;
	BWCapa *capa = nullptr;
	QLabel *rotulo = nullptr;
	QLabel *regra = nullptr;
	QLabel *duracao = nullptr;
	int pegouEm = -1;
	bool arrastando = false;
	bool existe = true;

public:
	void AcertarCapa();
};

class BWVideosTela : public QWidget {
	Q_OBJECT

public:
	explicit BWVideosTela(QWidget *parent = nullptr);
	~BWVideosTela();

	void Abrir();
	void Fechar();
	/* com um dos lados escondido pela divisória, a janela pode ficar estreita */
	QSize minimumSizeHint() const override { return QSize(menorLargura, 540); }

signals:
	void Voltar();

protected:
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	int menorLargura = 1000;
	void Refazer();   /* a lista mudou */
	void Atualizar(); /* a cada volta do relógio */
	void AcertarRegras();
	void AcertarEscuta();
	void Escolher(int indice);
	void EscolherArquivos();
	void Por(const QStringList &arquivos);
	void Dizer(const QString &texto);
	QString TextoDaRegra(int indice) const;

	void AbrirConferencia();
	void FecharConferencia();
	void TocarConferencia();
	void MandarSom();
	void PedirEscuta(int saida);

	QVBoxLayout *linhas = nullptr;
	QScrollArea *rolagem = nullptr;
	QWidget *miolo = nullptr;
	QLabel *vazia = nullptr;
	std::vector<BWLinhaDeVideo *> todas;
	QWidget *ondeSolta = nullptr;

	QWidget *doAr = nullptr;
	QLabel *selo = nullptr, *nomeDoAr = nullptr, *depois = nullptr, *falta = nullptr;
	QPushButton *tocarNoAr = nullptr, *proximo = nullptr;
	QPushButton *pronto = nullptr, *subir = nullptr, *descer = nullptr, *tirar = nullptr;

	BWVideo *quadro = nullptr;
	QPushButton *tocar = nullptr;
	QSlider *trilho = nullptr;
	QLabel *tempo = nullptr;
	std::vector<QPushButton *> saidas; /* Mudo, Fone, Telão, Sala */
	QSlider *volume = nullptr;
	QLabel *semAparelho = nullptr;
	QPushButton *todos = nullptr, *soEste = nullptr;
	QButtonGroup *grupos[3] = {};
	std::vector<QPushButton *> fim;
	QLabel *recado = nullptr;
	QTimer *relogio = nullptr;

	int escolhido = -1;
	bool regraSoDele = false;
	QString retrato;
	QString conferindo; /* arquivo aberto na conferência */
	OBSSource particular;
	bool tocandoConferencia = false;
	bool mexendoNoTrilho = false;
	quint64 vezDaConferencia = 0;
	int escutaEm = -1;  /* mistura (BWRotas) em que a conferência toca; -1 = mudo. Nasce muda a cada abertura. */
	int pedindoEm = -1; /* a Sala pede um segundo toque */
	QTimer *tempoDoPedido = nullptr;
};
