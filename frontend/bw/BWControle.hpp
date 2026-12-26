/******************************************************************************
    BW Estúdio ao vivo: controle remoto e atalhos (tarefa 3.8, Stream Deck).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    O controle remoto é o que já vem com o programa (obs-websocket 5, agora
    dentro do repositório e modificado: só atende em 127.0.0.1 e sempre com
    senha). Dois estados: Desligado (de fábrica) e Só neste PC.
    A senha é sorteada no computador de quem usa e só aparece nesta janela,
    quando o operador pede; nunca vai para o registro.
    Os atalhos do BW (vinheta, PIP, nome, logo, cronômetro, vídeos) entram na
    lista de atalhos do programa: valem para o teclado e para o Stream Deck.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QDialog>
#include <QObject>
#include <QString>

#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;

class BWControle : public QObject {
	Q_OBJECT

public:
	static BWControle *Instalar(QObject *dono);
	static BWControle *Motor();

	struct Estado {
		bool existe = false; /* o controle remoto está no programa */
		bool ligado = false;
		int porta = 0;
		QString senha;
		int clientes = 0;
	};
	Estado Ler() const;
	void Ligar(bool ligar);

	struct Atalho {
		const char *nome;      /* nome para o Stream Deck (atalho por nome) */
		const char *descricao; /* como aparece nos ajustes de atalhos do programa */
		obs_hotkey_id id;
	};
	const std::vector<Atalho> &Atalhos() const { return atalhos; }

signals:
	void Mudou();

private:
	explicit BWControle(QObject *dono);
	~BWControle();
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	static void Apertou(void *dados, obs_hotkey_id id, obs_hotkey_t *atalho, bool apertado);
	void Fazer(const QString &nome);

	std::vector<Atalho> atalhos;
};

class BWControlePainel : public QDialog {
	Q_OBJECT

public:
	explicit BWControlePainel(QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *evento) override;

private:
	void Atualizar();

	QLabel *estado = nullptr;
	QPushButton *desligado = nullptr;
	QPushButton *soNestePc = nullptr;
	QLabel *endereco = nullptr;
	QLineEdit *senha = nullptr;
	QPushButton *mostrar = nullptr;
	QPushButton *copiar = nullptr;
};
