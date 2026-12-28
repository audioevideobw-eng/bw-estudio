/******************************************************************************
    BW Estúdio ao vivo: janela AJUSTES (item I da noite de 28/12).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    No lugar das Configurações do OBS, só com o que muda alguma coisa no BW:
    Evento (tamanho da imagem, quadros por segundo, idioma), Transmissão
    (serviço, servidor, qualidade; a chave fica escondida e quem digita é o
    dono), Som (taxa e canais), Atalhos (com aviso de tecla repetida) e
    Computador (placa, processador, disco). Três perfis prontos.
    Grava pelas MESMAS chaves das Configurações do OBS (perfil e serviço de
    transmissão): nada de arquivo paralelo. No ar ou gravando, o que derruba
    o sinal fica travado. A janela do OBS continua, atrás de "Avançado".

    Para a mesa: `new BWAjustes(dono)` é um QWidget comum. Sinais:
    PedirRec() (o botão que leva ao REC) e PedirAvancado() já abre sozinho.
******************************************************************************/
#pragma once

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTimer;

class BWAjustes : public QWidget {
	Q_OBJECT

public:
	explicit BWAjustes(QWidget *parent = nullptr);

	/* lê de novo o que está guardado (ao abrir a janela) */
	void Carregar();

signals:
	void PedirRec();
	void Aviso(const QString &texto);

private:
	void Montar();
	bool NoArOuGravando() const;
	void AcertarTravas();
	void UsarPerfil(int qual);
	void Aplicar();
	void AbrirAvancado();
	void EncherAtalhos();
	void EncherComputador();
	void Dizer(const QString &texto);

	QTabWidget *abas = nullptr;
	QComboBox *tamanho = nullptr, *quadros = nullptr, *idioma = nullptr;
	QComboBox *servico = nullptr, *taxa = nullptr, *canais = nullptr;
	QLineEdit *servidor = nullptr, *chave = nullptr;
	QSpinBox *qualidade = nullptr, *qualidadeDoSom = nullptr;
	QLabel *notaDaQualidade = nullptr, *notaDaChave = nullptr, *travado = nullptr, *dito = nullptr;
	QLabel *computador = nullptr, *resumoDosAtalhos = nullptr;
	QListWidget *atalhos = nullptr;
	QPushButton *aplicar = nullptr;
	QPushButton *perfis[3] = {};
	QTimer *relogio = nullptr;
	bool modoSimples = true;
	QString idiomaAoAbrir;
	int taxaAoAbrir = 0;
	QString canaisAoAbrir;
};
