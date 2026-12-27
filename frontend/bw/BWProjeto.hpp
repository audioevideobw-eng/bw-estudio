/******************************************************************************
    BW Estúdio ao vivo: Projeto do evento (3.18), a tela.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Exporta o evento num arquivo só e abre em outro computador, perguntando qual
    aparelho de lá faz cada papel. Abrir cria um evento novo: o que está aberto
    agora continua guardado, inteiro.
******************************************************************************/
#pragma once

#include "BWProjetoArquivo.hpp"

#include <QMap>
#include <QWidget>

#include <atomic>
#include <thread>

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

class BWProjetoPainel : public QWidget {
	Q_OBJECT

public:
	explicit BWProjetoPainel(QWidget *parent = nullptr);
	~BWProjetoPainel();

	void Abrir();
	/* false = ainda está copiando; a tela não fecha no meio */
	bool Fechar();
	QSize minimumSizeHint() const override { return QSize(1000, 540); }

	struct Aparelho {
		QString chave;
		QString nome;
	};
	static std::vector<Aparelho> Listar(BWPapel::Tipo tipo);

signals:
	void Voltar();
	void Mudou(const QString &recado);

private:
	void LerEvento();
	void AcertarLista();
	void MostrarPapeis();
	void AcharParecidos();
	void Trocar(int qual, QPushButton *botao);
	void Exportar();
	void AbrirArquivo();
	void AbrirNaMesa();
	void Terminar(const QMap<QString, QString> &midias);
	void Trabalhar(bool sim);
	void Dizer(const QString &texto);
	BWEscolhasDoProjeto Escolhas() const;

	QJsonObject evento;
	BWConteudoDoProjeto conteudo;
	BWConteudoDoProjeto aberto;
	QString arquivoAberto;
	QMap<QString, QString> lembrados; /* papel -> aparelho usado da última vez neste computador */

	QLabel *nome = nullptr;
	QLabel *aviso = nullptr;
	QCheckBox *itens[6] = {};
	QLabel *detalhes[6] = {};
	QLabel *tamanhos[6] = {};
	QLabel *total = nullptr;
	QLabel *dica = nullptr;
	QLabel *resumo = nullptr;
	QVBoxLayout *linhas = nullptr;
	QPushButton *exportar = nullptr;
	QPushButton *abrir = nullptr;
	QPushButton *voltar = nullptr;
	QPushButton *naMesa = nullptr;
	QPushButton *cancelar = nullptr;
	QProgressBar *barra = nullptr;
	QString ultimaPasta;

	std::thread trabalho;
	std::atomic<bool> parar{false};
	bool trabalhando = false;
};
