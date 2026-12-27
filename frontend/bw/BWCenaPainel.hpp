/******************************************************************************
    BW Estúdio ao vivo: Montar cena (3.13b), a tela.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Fica no lugar da montagem do programa de origem. Trabalha numa cópia: nada
    do que se faz aqui aparece no ar nem na mesa até tocar em Pôr na mesa.
******************************************************************************/
#pragma once

#include "BWCenaDoc.hpp"

#include <obs.hpp>

#include <QAbstractButton>
#include <QPointer>
#include <QWidget>

#include <functional>
#include <mutex>
#include <vector>

class OBSQTDisplay;
class QBoxLayout;
class QGridLayout;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QPushButton;
class QScrollArea;
class QSlider;
class QStackedWidget;
class QTimer;
class QVBoxLayout;

/* a tela grande: mostra a cena de verdade e deixa pegar as janelas com o rato */
class BWCenaTela : public QWidget {
	Q_OBJECT

public:
	explicit BWCenaTela(QWidget *parent = nullptr);
	~BWCenaTela();

	void DefinirCena(obs_source_t *cena);
	void DefinirDoc(const BWCenaDoc &doc, int escolhida);
	QSize sizeHint() const override { return QSize(860, 484); }

signals:
	void Escolheu(int indice);
	void ComecouAMexer();
	/* medidas em % */
	void Mexeu(int indice, double x, double y, double l, double a);
	void ParouDeMexer();
	void Travada(int indice);

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;

private:
	enum Alca { Nada = 0, Mover = 1, Esq = 2, Dir = 4, Cima = 8, Baixo = 16 };

	static void Desenhar(void *dados, uint32_t cx, uint32_t cy);
	QPointF Ponto(const QMouseEvent *evento) const;
	int AlcaEm(const QPointF &onde) const;
	int JanelaEm(const QPointF &onde) const;
	void Cursor(const QPointF &onde);
	void Arrastar(const QPointF &onde, bool semIma);

	OBSQTDisplay *tela = nullptr;
	BWCenaDoc doc;
	int escolhida = -1;

	int alca = Nada;
	int presa = -1;
	QPointF pegou;
	BWCamada comoEra;

	/* o que a linha de vídeo desenha por cima */
	std::mutex trava;
	OBSSource cena;
	bool temMarca = false;
	bool marcaTravada = false;
	double mx = 0, my = 0, ml = 0, ma = 0;
	double guiaX = -1, guiaY = -1;
};

/* cartão de um modelo: desenho pequeno e nome */
class BWCenaModelo : public QAbstractButton {
	Q_OBJECT

public:
	BWCenaModelo(const QString &nome, const BWCenaDoc &cena, QWidget *parent = nullptr);
	QSize sizeHint() const override { return QSize(140, 126); }

protected:
	void paintEvent(QPaintEvent *evento) override;

private:
	BWCenaDoc cena;
};

class BWCenaPainel : public QWidget {
	Q_OBJECT

public:
	explicit BWCenaPainel(QWidget *parent = nullptr);
	~BWCenaPainel();

	/* cena = nullptr: cena nova (ou o rascunho que ficou). Com cena: editar aquela. */
	void Abrir(obs_source_t *cena = nullptr);
	void Fechar();
	/* já aberta: passa a editar outra cena, se nada ficou por guardar */
	void TrocarPara(obs_source_t *cena);
	/* uma fonte entrou ou saiu da mesa com a janela aberta */
	void MesaMudou();
	/* pasta dos modelos do usuário e das imagens que vieram em arquivos de cena */
	static QString Pasta();

	/* cabe num notebook de 1366 x 768: abaixo de 1480 de largura a tela aperta em vez de empurrar a janela */
	QSize minimumSizeHint() const override { return QSize(1120, 560); }

signals:
	void Voltar();
	/* uma cena entrou na mesa ou mudou */
	void Mudou(const QString &recado);

protected:
	bool event(QEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	bool eventFilter(QObject *alvo, QEvent *evento) override;

private:
	QPushButton *Botao(const QString &texto, const char *classe, QWidget *pai);
	QWidget *Linha(const QString &nome, QWidget *conteudo);
	void MontarModelos();
	void MontarEntradas();
	void MontarArtes();
	void AcertarAltura();
	void Apertar(bool sim);
	void MontarPropriedades();
	void MontarLado(QVBoxLayout *coluna);

	BWCamada *Escolhida();
	void Escolher(int indice);
	/* guarda como estava (para Ctrl+Z), muda e mostra */
	void Mudar(const std::function<void(BWCenaDoc &)> &como, const QString &recado = QString());
	void Guardar();
	void Desfazer();
	void Refazer();
	void Mostrar();
	void AcertarCamadas();
	void AcertarControles();
	void Dizer(const QString &texto);

	void UsarModelo(const BWCenaDoc &modelo);
	void TocarEntrada(const QString &uuid);
	void TocarArte(BWCamada::Tipo tipo);
	void Mascarar(int qual);
	void MontarEdicao();
	void PorDesenho(int qual);
	void PorEstilo(int qual);
	void EscolherCor(bool daBorda);
	void AcertarEdicao(const BWCamada &c);
	void MudarLugar(int de, int para);
	void TirarCamada(int indice);
	void Duplicar();
	void TrocarLado();
	void EscolherArquivo(bool video);
	void SalvarModelo();
	void Exportar();
	void Carregar();
	void PorNaMesa();

	BWCenaDoc doc;
	int escolhida = -1;
	bool alterada = false;
	bool nomeDele = false; /* o usuário escreveu o nome */
	OBSWeakSource editando;
	OBSSceneAutoRelease rascunho;
	bool aberta = false;
	bool acertando = false;
	bool trocandoFonte = false;
	std::vector<BWCenaDoc> passado, futuro;

	bool apertada = false;
	std::vector<QLabel *> rotulos;
	std::vector<QPushButton *> botoesDoTopo;
	QScrollArea *rolagemModelos = nullptr;
	QScrollArea *rolagemDoLado = nullptr;
	BWCenaTela *tela = nullptr;
	QLineEdit *nome = nullptr;
	QLabel *aviso = nullptr;
	QPushButton *por = nullptr;
	QTimer *tempoDoSim = nullptr;
	bool pediuSim = false;

	QGridLayout *gradeModelos = nullptr;
	QWidget *mioloModelos = nullptr;
	QScrollArea *rolagemEntradas = nullptr;
	QWidget *mioloEntradas = nullptr;
	QWidget *mioloArtes = nullptr;
	std::vector<QPushButton *> entradas;
	QPushButton *artes[6] = {};

	QStackedWidget *propriedades = nullptr;
	QPushButton *mascaras[5] = {};
	QPushButton *bordas[3] = {};
	QPushButton *sombra = nullptr;
	/* a edição da janela e da forma: uma aba por assunto, no mesmo espaço */
	enum Aba { AbaForma = 0, AbaBorda, AbaCor, AbaEnquadrar, AbaEfeitos, TotalDeAbas };
	enum Regua { Cantos = 0, Espessura, Furo, Aproximar, Lado, Altura, Suave, ForcaDaSombra, Opacidade, TotalDeReguas };
	static double *ValorDe(BWCamada &c, int qual);
	static double Escala(int qual) { return qual == Aproximar || qual == Lado || qual == Altura ? 100.0 : 1.0; }
	QWidget *NovaRegua(int qual, const char *rotulo, const char *lido, int de, int ate, QWidget *pai);
	QPushButton *abas[TotalDeAbas] = {};
	QStackedWidget *folhas = nullptr;
	QWidget *caixaDasReguas[TotalDeReguas] = {};
	QSlider *reguas[TotalDeReguas] = {};
	QLabel *valoresDasReguas[TotalDeReguas] = {};
	QPushButton *estilos[3] = {};
	QPushButton *desenhos[BWCamada::TotalDeDesenhos] = {};
	QPushButton *tintasDaBorda[12] = {};
	QPushButton *tintasDaForma[12] = {};
	QPushButton *espelhar = nullptr;
	QPushButton *fundos[16] = {};
	QPushButton *coresDoFundo[13] = {};
	QPushButton *deCliente = nullptr;
	QPushButton *deImagem = nullptr;
	QPushButton *deVideo = nullptr;
	QPushButton *arquivo = nullptr;
	QLabel *nomeDoArquivo = nullptr;
	QLineEdit *textoDaPlaca = nullptr;
	QLineEdit *textoNome = nullptr;
	QLineEdit *textoCargo = nullptr;
	bool escrevendo = false;

	QScrollArea *rolagemCamadas = nullptr;
	QWidget *mioloCamadas = nullptr;
	QVBoxLayout *linhasDasCamadas = nullptr;
	int levando = -1;
	QLabel *nomeDaEscolhida = nullptr;
	QSlider *medidas[4] = {};
	QLabel *valores[4] = {};
	QPushButton *acoes[4] = {};
	QPushButton *botoesDoSom[2] = {};
	QPushButton *somDaJanela = nullptr;
	QString ultimaPasta;
};
