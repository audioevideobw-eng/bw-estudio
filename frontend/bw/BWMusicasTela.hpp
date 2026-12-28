/******************************************************************************
    BW Estúdio ao vivo: a janela da lista de áudio.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
    Irmã da janela Vídeos: a mesma linha, o mesmo arrastar, a mesma conferência.
******************************************************************************/
#pragma once

#include <QStringList>
#include <QWidget>

#include <vector>

class BWConferir;
class BWLinhaDeVideo;
class BWSaiEm;
class QLabel;
class QPushButton;
class QScrollArea;
class QSlider;
class QTimer;
class QVBoxLayout;

class BWMusicasTela : public QWidget {
	Q_OBJECT

public:
	explicit BWMusicasTela(QWidget *pai = nullptr);
	void Abrir();
	void Fechar();
	QSize minimumSizeHint() const override { return QSize(menorLargura, 520); }

signals:
	void Voltar();

protected:
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	void Refazer();
	void Atualizar();
	void Escolher(int indice);
	void EscolherArquivos();
	void Por(const QStringList &arquivos);
	void Dizer(const QString &texto);
	void AvisarOnde();

	int menorLargura = 900, escolhida = -1;
	QString conferindo;
	bool puxando = false;
	std::vector<BWLinhaDeVideo *> todas;
	QWidget *caixa = nullptr, *miolo = nullptr, *ondeSolta = nullptr;
	QScrollArea *rolagem = nullptr;
	QVBoxLayout *linhas = nullptr;
	QLabel *selo = nullptr, *nome = nullptr, *depois = nullptr, *falta = nullptr, *vazia = nullptr, *recado = nullptr;
	QSlider *trilho = nullptr;
	QPushButton *anterior = nullptr, *tocar = nullptr, *proxima = nullptr, *baixar = nullptr, *parar = nullptr;
	QPushButton *subir = nullptr, *descer = nullptr, *tirar = nullptr, *repetir = nullptr, *embaralhar = nullptr;
	std::vector<QPushButton *> fusoes;
	BWConferir *conferir = nullptr;
	BWSaiEm *saiEm = nullptr;
	QTimer *relogio = nullptr;
};
