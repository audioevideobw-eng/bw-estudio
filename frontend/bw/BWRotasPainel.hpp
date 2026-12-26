/******************************************************************************
    BW Estúdio ao vivo: painel Rotas de som (tarefa 3.9b-3).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Uma tabela: cada linha é um som, cada coluna é uma saída (Gravação,
    Transmissão, Reunião, Sala, Fone, Telão). Cada cruzamento liga ou desliga
    sozinho. Sala, Fone e Telão escolhem o aparelho em que tocam.
    O painel não tem regra própria: quem decide é o motor (BWRotas, com as
    travas) e quem toca são as saídas (BWSaidas).
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QDialog>

#include <string>
#include <vector>

class BWBotao;
class QComboBox;
class QGridLayout;
class QLabel;
class QTimer;

class BWRotasPainel : public QDialog {
	Q_OBJECT

public:
	explicit BWRotasPainel(QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;

private:
	struct Linha {
		OBSWeakSource fonte;
		QWidget *quadro = nullptr;
		QLabel *nome = nullptr;
		BWBotao *travar = nullptr;
		BWBotao *chaves[6] = {};
	};

	void Atualizar();
	void Refazer(const std::vector<OBSSource> &lista);
	void AcertarChaves();
	void AcertarSaidas();
	void EncherAparelhos(bool forcar);

	QGridLayout *grade = nullptr;
	QLabel *vazio = nullptr;
	QComboBox *aparelhos[6] = {};
	QLabel *estados[6] = {};
	QTimer *relogio = nullptr;
	std::vector<Linha> linhas;
	/* fonte cuja trava da Sala está na pergunta "Liberar mesmo?", e até quando (5 s) */
	OBSWeakSource pedindo;
	qint64 pedindoAte = 0;
	std::string retrato;
	std::string retratoDosAparelhos;
	int voltas = 0;
};
