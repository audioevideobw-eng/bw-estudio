/******************************************************************************
    BW Estúdio ao vivo: uma fonte de som que junta vários arquivos tocando.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    A lista de áudio e os botões tocam vários arquivos ao mesmo tempo (uma música
    entrando enquanto a outra sai, duas risadas juntas). Para o operador cada um
    deles é UMA fonte só: uma linha em Som, uma linha em Rotas de áudio.
    A fonte mora num canal de saída próprio: cortar câmeras não mexe nela.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QString>

#include <memory>
#include <vector>

class BWVoz;

/* um som curto já aberto na memória: toca no instante do toque */
struct BWSomPronto {
	std::vector<float> amostras; /* canais intercalados, na taxa do programa */
	uint32_t canais = 2;
	uint32_t taxa = 48000;
	qint64 duracaoMs() const { return canais && taxa ? qint64(amostras.size() / canais) * 1000 / taxa : 0; }
};

class BWVozes {
public:
	using Voz = std::shared_ptr<BWVoz>;

	static void Registrar(); /* o tipo da fonte; antes de o evento abrir */
	BWVozes(const char *nome, uint32_t canal);
	~BWVozes();

	OBSSource Fonte() const { return fonte; }
	bool Garantir(); /* cria a fonte se ainda não existe e põe no canal */
	void Soltar();   /* cala tudo e desfaz a fonte (evento fechando) */
	/* volume, rotas e nome da fonte, guardados com o evento ou no computador */
	void Escrever(obs_data_t *dados) const;
	void Ler(obs_data_t *dados);

	/* a mídia é particular e já está tocando; o som dela entra na mistura desta fonte */
	/* folgaMs: quanto junta antes de tocar. Botão: pouco, para sair logo. Música: mais, para nunca faltar. */
	Voz Por(obs_source_t *midia, float ganho, int subidaMs, int folgaMs = 60);
	Voz Por(std::shared_ptr<const BWSomPronto> som, float ganho, bool repetir);
	static void Ganho(const Voz &voz, float ganho, int ms);
	static void Pausar(const Voz &voz, bool sim); /* sem estalo nas duas pontas */
	static void IrPara(const Voz &voz, qint64 ms);
	static void Tirar(const Voz &voz, int descidaMs); /* desce e sai sozinha */
	static bool Acabou(const Voz &voz);
	static obs_source_t *Midia(const Voz &voz);

	/* abre o arquivo inteiro na memória; vazio se não tem som ou passa de 'maximo' segundos. Demora: fora da linha da tela. */
	static std::shared_ptr<const BWSomPronto> Abrir(const QString &arquivo, int maximo);
	/* mídia particular tocando um arquivo do computador */
	static OBSSource Tocadora(const QString &arquivo, bool repetir, bool some);

private:
	QByteArray nome;
	uint32_t canal;
	OBSSource fonte;
};
