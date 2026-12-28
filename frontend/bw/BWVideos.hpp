/******************************************************************************
    BW Estúdio ao vivo: vídeos e playlist (tarefa 3.6).
    Criado em 26/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Uma lista de vídeos que toca por UMA fonte da mesa, chamada "Vídeos". Cortar
    para ela põe no ar o vídeo escolhido, do começo. Em sequência, quando um
    acaba entra o próximo. A lista fica salva com o evento, na própria fonte.
    Usa a fonte de mídia que o programa já tem; nada no núcleo.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QHash>
#include <QObject>
#include <QStringList>

#include <functional>
#include <vector>

class BWVideos : public QObject {
	Q_OBJECT

public:
	/* B2 · o que cada vídeo faz ao entrar no ar e ao acabar. Vale a regra geral da lista; um vídeo pode ter a dele. */
	enum Entrar { TocarDoComeco = 0, EsperarToque = 1, ContinuarDeOndeParou = 2 };
	enum Acabar { IrParaOProximo = 0, SegurarOUltimo = 1, RepetirEste = 2, VoltarParaACamera = 3, TelaPreta = 4 };
	enum Som { SomPrincipal = 0, SemSom = 1 };
	enum Qual { AoEntrar = 0, AoAcabar_ = 1, SomNoAr = 2 };

	static BWVideos *Instalar(QObject *dono);
	static BWVideos *Motor();

	/* a cena "Vídeos" da mesa e a fonte de mídia dentro dela (vazias enquanto a lista nunca recebeu vídeo) */
	OBSSource Cena() const;
	OBSSource Entrada() const;

	QStringList Lista() const;
	int Atual() const;
	void Adicionar(const QStringList &arquivos);
	void Tirar(int indice);
	void Mover(int indice, int passo);
	void MoverPara(int indice, int destino);
	/* o que vale para este vídeo (a regra dele ou a geral); indice -1 = a geral */
	int Regra(int indice, Qual qual) const;
	/* a regra própria do vídeo; -1 = segue a geral */
	int RegraPropria(int indice, Qual qual) const;
	/* indice -1 muda a geral; valor -1 faz o vídeo voltar a seguir a geral */
	void DefinirRegra(int indice, Qual qual, int valor);
	/* no ar, parado no primeiro quadro, esperando o toque do operador */
	bool Esperando() const;
	/* deixa o vídeo pronto; com 'tocar', começa do começo agora (se a fonte estiver no ar, o público vê) */
	void Escolher(int indice, bool tocar, bool pelaRegra = false);
	void Tocar();
	void Pausar(bool pausar);
	void Parar();
	void Proximo();

	bool EmSequencia() const;
	void DefinirEmSequencia(bool sim);
	bool Repetir() const;
	void DefinirRepetir(bool sim);
	/* no fim da lista (ou de um vídeo, fora da sequência): segura o último quadro (de fábrica) ou vai para tela preta */
	bool FimPreto() const;
	void DefinirFimPreto(bool sim);
	/* vídeo marcado para entrar depois do que está no ar; -1 se não há */
	int Proximo_() const;
	/* o arquivo deste item da lista existe no computador? */
	bool Existe(int indice) const;
	int Faltando() const;

	bool NoAr() const;
	enum obs_media_state Estado() const;
	int64_t TempoMs() const;
	int64_t DuracaoMs() const;

signals:
	void Mudou();
	/* recado curto para a mesa mostrar (arquivo que sumiu) */
	void Aviso(const QString &texto);
	/* a fonte Vídeos acabou de nascer na mesa (a mesa refaz os quadros) */
	void Criada();
	/* "Ao acabar: voltar para a câmera": a mesa põe no ar, com fusão, o que estava antes dos vídeos */
	void VoltarPara(OBSSource cena);

private:
	explicit BWVideos(QObject *dono);
	~BWVideos();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Acabou(void *dados, calldata_t *chamada);
	static void Comecou(void *dados, calldata_t *chamada);
	static void SaiuDoAr(void *dados, calldata_t *chamada);
	static void EntrouNoAr(void *dados, calldata_t *chamada);
	void AoEntrarNoAr();
	void Soltar(obs_source_t *entrada);
	/* fora do ar: deixa o vídeo parado no ponto em que ele vai entrar */
	void Preparar();
	void PararEm(qint64 ms, bool devolverSom);
	void AplicarSom(bool calarJa = false);
	void GuardarPonto(qint64 ms);
	qint64 Ponto(int indice) const;
	OBSWeakSource antesDosVideos;
	bool pausarAoComecar = false;
	qint64 irAoComecar = 0;
	quint64 preparo = 0;
	void AoComecar();
	void AoSairDoAr();
	void Segurar(bool segurarNoFim);
	void MarcarProximo(int indice);
	int SeguinteQueExiste(int depoisDe) const;
	void ConferirArquivos();
	bool ExisteArquivo(const QString &arquivo) const;
	void Conferir(std::function<void()> depois);
	void DepoisDoFim();

	QHash<QString, bool> existe; /* último resultado da conferência no disco */
	std::vector<std::function<void()>> esperando;
	bool conferindo = false;
	bool fechando = false; /* o programa está fechando: recado atrasado não mexe em mais nada */
	bool refazer = false;
	quint64 fimEmCurso = 0; /* conta os fins de vídeo: resposta atrasada de um fim antigo é ignorada */
	bool fimResolvido = true;
	qint64 trocouEm = 0; /* quando a lista pôs outro arquivo na fonte */
	void Religar();
	void AoAcabar();
	void Guardar(const QStringList &lista, int atual);
	bool Carregar(const QString &arquivo);
	bool Criar();

	OBSWeakSource ligada; /* a fonte de mídia em que o aviso de "acabou" está ligado */
};
