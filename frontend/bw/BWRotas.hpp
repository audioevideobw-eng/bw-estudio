/******************************************************************************
    BW Estúdio ao vivo: motor das rotas de som (tarefa 3.9b-1).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Cada fonte de som liga ou desliga, sozinha, em cada uma das 6 misturas:
    Gravação, Transmissão, Reunião, Sala, Fone e Telão. As 6 misturas são as
    6 trilhas de som que o programa já tem; o motor só vira as chaves de cada
    fonte e liga a rampa (10 a 20 ms) para a virada não estalar.
    O que é salvo é o que o programa já salvava: as chaves de cada fonte, junto
    com a coleção de cenas (o evento).
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QObject>
#include <QTimer>

#include <string>
#include <vector>

class BWRotas : public QObject {
	Q_OBJECT

public:
	enum Mistura { Gravacao = 0, Transmissao = 1, Reuniao = 2, Sala = 3, Fone = 4, Telao = 5, TotalDeMisturas = 6 };

	static BWRotas *Instalar(QObject *dono);
	static BWRotas *Motor();

	/* nome de operador da mistura */
	static const char *Nome(int mistura);
	/* a mistura já sai para algum lugar? Reunião ainda não: vai "pelo microfone da interface" */
	static bool Envia(int mistura);
	/* texto para a tela não fingir que envia; vazio quando não há o que avisar */
	static const char *Aviso(int mistura);

	/* Trava: a fonte NÃO pode entrar nessa mistura. Devolve o motivo, para a tela dizer; nullptr se pode.
	 * Interface (microfone, mesa) na Sala dá microfonia; reunião na Reunião faz a pessoa ouvir a própria voz.
	 * Vale para qualquer caminho: painel, janela de som do programa e controle remoto. */
	static const char *Trava(obs_source_t *fonte, int mistura);
	/* A trava da Sala pode ser liberada, fonte por fonte: pela mesma entrada de som chega também o notebook do
	 * palestrante, que precisa ir para a Sala. A da Reunião não se libera. */
	static bool PodeLiberar(obs_source_t *fonte, int mistura);
	static bool Liberada(obs_source_t *fonte);
	/* libera (ou trava de novo) a Sala para esta fonte; fica salvo com o evento */
	void Liberar(obs_source_t *fonte, bool liberar);
	/* a fonte é o som de uma reunião (Zoom, Teams) capturado por aplicativo? */
	static bool EhReuniao(obs_source_t *fonte);

	/* C (28/12), para o bloco Reunião: a fonte é entrada de microfone ou interface? Que programa ela captura
	 * ("zoom.exe"), se for captura por aplicativo? E confere as travas agora, sem esperar os 2 s do vigia. */
	static bool EhMicrofone(obs_source_t *fonte);
	static std::string ProgramaDe(obs_source_t *fonte);
	void ConferirAgora();

	/* fontes de som do evento, na ordem do programa */
	std::vector<OBSSource> Fontes() const;
	bool Ligada(obs_source_t *fonte, int mistura) const;
	/* vira UMA chave; as outras 5 daquela fonte e todas as das outras fontes ficam como estão */
	void Ligar(obs_source_t *fonte, int mistura, bool ligar);
	/* tempo da subida e da descida, em milissegundos (0 = corte seco, só para medir) */
	int RampaMs() const { return rampaMs; }

signals:
	void Mudou();

private:
	explicit BWRotas(QObject *dono);
	~BWRotas();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void FonteCriada(void *dados, calldata_t *chamada);
	static void TrilhasMudando(void *dados, calldata_t *chamada);
	void ConferirTravas();
	void PrepararTodas();
	void Preparar(obs_source_t *fonte);
	void PrepararFonte(OBSWeakSource fraca);

	QTimer vigia;
	int rampaMs = 15;
	bool ligado = false;
};
