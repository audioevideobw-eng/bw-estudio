/******************************************************************************
    BW Estúdio ao vivo: cada mistura num aparelho de som (tarefa 3.9b-2).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Sala, Fone e Telão saem, cada uma, num aparelho de som escolhido. O som vem
    pronto da mistura (o mesmo que iria para a trilha daquela mistura numa
    gravação) e é tocado no aparelho por uma linha de trabalho própria, do jeito
    que o monitor de som do programa toca (WASAPI, modo compartilhado).
    Aparelho que some não derruba nada: a saída fica procurando e volta sozinha.
    Módulo separado: nada no núcleo. Com tudo desligado, nada roda.
******************************************************************************/
#pragma once

#include <obs.hpp>
#include <util/config-file.h>

#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <string>
#include <thread>
#include <vector>

class BWSaidaDeSom;

class BWSaidas : public QObject {
	Q_OBJECT

public:
	enum Estado { Desligada = 0, Procurando = 1, Tocando = 2 };

	struct Aparelho {
		std::string id;
		std::string nome;
	};

	static BWSaidas *Instalar(QObject *dono);
	static BWSaidas *Motor();

	/* a mistura pode sair num aparelho? Só Sala, Fone e Telão */
	static bool TemSaida(int mistura);
	/* D7: volume do MASTER numa saída de aparelho (1 = não mexe); muda em rampa de 10 ms, sem trava */
	static void GanhoDaSaida(int mistura, float ganho);
	/* 3.14: volume de UMA fonte numa saída de aparelho (Sala, Fone, Telão), de 0 a 1; 1 = o volume da fonte, sem mexer.
	 * Guardado com a fonte (private_settings/bw_volume_nas_saidas); o motor relê a cada 250 ms. */
	static float VolumeDaFonte(obs_source_t *fonte, int mistura);
	static void DefinirVolumeDaFonte(obs_source_t *fonte, int mistura, float volume);
	/* aparelhos de saída de som que o Windows mostra agora */
	static std::vector<Aparelho> Aparelhos();

	/* id do aparelho escolhido para a mistura; vazio = desligada */
	std::string AparelhoDa(int mistura) const;
	/* escolhe (ou, com id vazio, desliga) o aparelho da mistura; fica guardado neste PC */
	void DefinirAparelho(int mistura, const std::string &id);
	Estado EstadoDa(int mistura) const;
	/* A (28/12) · O som do OUT HDMI acompanha a imagem: quando uma tela é ligada em Saídas, o OUT HDMI passa para o
	 * aparelho de som DAQUELA tela. Ligado de fábrica. Aparelho escolhido à mão nunca é trocado; tela sem som avisa
	 * e não troca. A escolha do painel entra por EscolherAMao; o resto do programa continua em DefinirAparelho. */
	bool HdmiSegueATela() const;
	void DefinirHdmiSegueATela(bool segue);
	bool EscolhidoAMao(int mistura) const;
	void EscolherAMao(int mistura, const std::string &id);
	/* Casa a tela com o aparelho de som pelo nome que o Windows dá aos dois (o nome do monitor, lido do próprio
	 * monitor). Devolve o id do aparelho, ou vazio com o motivo em "porque". "iguais" = quantas telas ligadas ao
	 * computador têm esse mesmo nome. */
	static std::string AparelhoDaTela(const QString &nomeDoMonitor, int iguais, const std::vector<Aparelho> &aparelhos,
					  QString *porque);
	/* B2 · Escuta da conferência: toca UMA fonte particular direto no aparelho de uma saída (Sala, Fone ou Telão), sem
	 * passar por mistura nenhuma. Como ela não está em cena nem em canal, não há caminho para Gravação, Transmissão
	 * ou Reunião. mistura < 0, ou fonte vazia = calada. Fonte que não seja particular é recusada. */
	static bool DefinirEscuta(obs_source_t *fonte, int mistura, float volume);
	/* D7 · Ouvir: a mistura toca no aparelho do Fone no lugar do que ele tocava. -1 devolve o Fone.
	 * Falso se o Fone não tem aparelho. Só escuta: não muda a mistura nem o que é gravado. */
	static bool Ouvir(int mistura);
	static int Ouvindo();
	/* atraso medido da saída, da mistura até o aparelho, em milissegundos; -1 se não está tocando */
	int AtrasoMs(int mistura) const;

signals:
	void Mudou();
	/* frase curta para quem opera (a tela não tem som, o aparelho foi trocado...) */
	void Aviso(const QString &texto);

private:
	void OlharAsTelas();
	QStringList telasLigadas;
	bool olhandoTelas = false;

	explicit BWSaidas(QObject *dono);
	~BWSaidas();

	static void Evento(enum obs_frontend_event evento, void *dados);
	void Ligar();
	void Desligar();

	static const int kTotal = 6;
	std::unique_ptr<BWSaidaDeSom> saidas[kTotal];
	bool ligado = false;
	bool deBancada = false;
	/* 3.14: false (de fábrica) = o som das saídas sai direto de cada fonte; true = caminho antigo, pela mistura */
	bool pelaMistura = false;
	void BancadaDeSincronia(config_t *config);
	void FimDaBancadaDeSincronia();
	double relogioDeBancada = 0.0;
	uint32_t alvoMs = 60;
	std::thread linhaDoEnsaio;
};
