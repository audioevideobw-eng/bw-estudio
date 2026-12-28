/******************************************************************************
    BW Estúdio ao vivo: a janela dos botões personalizados.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
    Tocar num botão toca. Com Personalizar ligado, tocar escolhe o botão e o lado
    direito mostra o que ele faz.
******************************************************************************/
#pragma once

#include <QWidget>

#include <obs-hotkey.h>

#include <functional>
#include <vector>

struct BWPersonalizado;
class BWConferir;
class BWSaiEm;
class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QSlider;
class QSpinBox;
class QTimer;

/* um botão da grade: cor, nome, atalho, e a barra de quanto já tocou */
class BWTecla : public QWidget {
	Q_OBJECT

public:
	BWTecla(int qual, QWidget *pai);
	void Definir(const BWPersonalizado &b, const QString &atalho, bool falta);
	void Situacao(bool tocando, double andamento, bool escolhida);

signals:
	void Tocada(int qual);
	void Solta(int de, const QPoint &naGrade); /* arrastada sobre outra: trocam de lugar */
	void Arquivos(int qual, const QStringList &arquivos);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	const int qual;
	QString nome, atalho, oQue;
	QColor cor;
	bool vazio = true, falta = false, tocando = false, escolhida = false, apertada = false, arrastando = false;
	double andamento = -1;
	QPoint pegouEm;

public:
	bool podeArrastar = false;
};

/* pega a próxima tecla apertada e guarda como atalho */
class BWPegaTecla : public QWidget {
	Q_OBJECT

public:
	explicit BWPegaTecla(QWidget *pai);
	void Mostrar(const QString &atalho);

signals:
	void Pegou(obs_key_combination_t teclas);

protected:
	bool eventFilter(QObject *alvo, QEvent *evento) override;

private:
	void Esperar(bool sim);
	QPushButton *botao = nullptr, *apagar = nullptr;
	QString atual;
	bool esperando = false;
};

class BWBotoesTela : public QWidget {
	Q_OBJECT

public:
	explicit BWBotoesTela(QWidget *pai = nullptr);
	void Abrir();
	void Fechar();
	QSize minimumSizeHint() const override { return QSize(editando ? 940 : 420, editando ? 620 : 300); }

signals:
	void Voltar();
	void MudouTamanho();

protected:
	void resizeEvent(QResizeEvent *evento) override;

private:
	void Refazer();
	void Arrumar();
	void Atualizar();
	void MostrarBotao();
	void Personalizar(bool sim);
	void Escolher(int qual);
	void Guardar(std::function<void(BWPersonalizado &)> mudar);
	void PorArquivo(int qual, const QString &arquivo);
	void EscolherArquivo(bool som);
	void Dizer(const QString &texto);

	bool editando = false, acertando = false;
	int escolhido = 0, colunas = 0;
	std::vector<BWTecla *> teclas;
	QWidget *miolo = nullptr, *lado = nullptr;
	QScrollArea *rolagem = nullptr;
	QGridLayout *grade = nullptr;
	QPushButton *personalizar = nullptr, *mais = nullptr, *pararTudo = nullptr;
	QLabel *recado = nullptr, *titulo = nullptr;
	QLineEdit *nome = nullptr;
	std::vector<QPushButton *> cores;
	BWPegaTecla *atalho = nullptr;
	QComboBox *som = nullptr, *imagem = nullptr, *fundo = nullptr, *lugar = nullptr;
	QSlider *tamanho = nullptr, *volume = nullptr;
	QSpinBox *segundos = nullptr;
	QCheckBox *repetir = nullptr, *recomecar = nullptr;
	QWidget *linhaDaImagem = nullptr, *linhaDoTamanho = nullptr, *linhaDosSegundos = nullptr;
	BWConferir *conferir = nullptr;
	BWSaiEm *saiEm = nullptr;
	QString conferindo;
	QTimer *relogio = nullptr;
};
