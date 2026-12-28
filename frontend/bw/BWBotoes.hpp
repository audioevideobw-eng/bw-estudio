/******************************************************************************
    BW Estúdio ao vivo: os botões personalizados (pedido do dono, 28/12 16h51).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Cada botão tem nome, cor, atalho de teclado, um som, uma imagem ou vídeo por
    cima do programa, ou os dois. Tocar de novo para. Os botões ficam guardados
    neste computador: valem para todos os eventos.
    Som: uma fonte só, "Botões", com volume em Som e destino em Rotas de áudio.
    Imagem: canal 29, acima dos overlays e abaixo da vinheta e da tela preta.
******************************************************************************/
#pragma once

#include "BWVozes.hpp"

#include <obs-frontend-api.h>

#include <QHash>
#include <QObject>
#include <QStringList>

#include <vector>

class QTimer;

struct BWPersonalizado {
	enum Fundo { ComoEsta = 0, TirarPreto, TirarVerde, TotalDeFundos };
	enum Lugar { TelaInteira = 0, Centro, CimaEsquerda, CimaDireita, BaixoEsquerda, BaixoDireita, TotalDeLugares };

	QString nome;
	QString cor = "#3A404D";
	QString som, imagem; /* "bw:nome.webm" = efeito que vem com o programa */
	int fundo = ComoEsta;
	int lugar = TelaInteira;
	int tamanho = 35;  /* % da tela, fora da tela inteira */
	int volume = 100;
	int segundos = 5;  /* figura parada: quanto tempo fica */
	bool repetir = false;
	bool recomecar = false; /* tocar de novo: recomeça em vez de parar */

	bool Vazio() const { return som.isEmpty() && imagem.isEmpty(); }
};

class BWBotoes : public QObject {
	Q_OBJECT

public:
	static constexpr int MAXIMO = 32;
	static BWBotoes *Instalar(QObject *dono);
	static BWBotoes *Motor();

	int Total() const { return int(todos.size()); }
	const BWPersonalizado &Ler(int qual) const { return todos[size_t(qual)]; }
	void Mudar(int qual, const BWPersonalizado &novo);
	bool Acrescentar();
	void Trocar(int a, int b); /* os dois trocam de lugar; o atalho fica com o lugar */

	void Tocar(int qual);
	void Parar(int qual);
	void PararTudo();
	bool Tocando(int qual) const { return ativos.contains(qual); }
	double Andamento(int qual) const; /* 0 a 1; -1 se não se sabe */
	void Preparar(); /* a janela abriu: a fonte de som passa a existir */
	OBSSource Fonte() const { return vozes.Fonte(); }

	/* atalho de teclado */
	QString Atalho(int qual) const;
	/* tecla = 0 apaga. Devolve o número do botão que já usa essa tecla (e não muda nada), ou -1 */
	int DefinirAtalho(int qual, obs_key_combination_t teclas);

	/* o arquivo de verdade; vazio se não existe */
	static QString Arquivo(const QString &guardado);
	static QString NomeDoArquivo(const QString &guardado);
	/* os efeitos que vêm com o programa: nome para ler, nome para guardar */
	static std::vector<std::pair<QString, QString>> Prontos(bool sons);
	/* mídia ou figura particular, já com o fundo tirado: para o ar e para conferir */
	static OBSSource Abrir(const BWPersonalizado &b, bool repetir);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWBotoes(QObject *dono);
	~BWBotoes();
	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Apertou(void *dados, obs_hotkey_id id, obs_hotkey_t *, bool apertado);
	void DeFabrica();
	void Carregar();
	void Gravar();
	void PreAbrir(int qual);
	void Volta();
	void SoltarTudo();
	bool PorNaTela(int qual, const BWPersonalizado &b);
	void TirarDaTela(OBSSceneItem item);

	struct Ativo {
		BWVozes::Voz som, somDaImagem;
		OBSSource imagem;
		OBSSceneItem item;
		qint64 comecou = 0;
		qint64 duraMs = 0;
		bool figura = false;
		bool viuTocar = false;
	};
	std::vector<BWPersonalizado> todos;
	QHash<int, Ativo> ativos;
	QHash<QString, std::shared_ptr<const BWSomPronto>> prontos;
	std::vector<obs_hotkey_id> atalhos;
	BWVozes vozes;
	OBSScene cena;
	int naTela = 0; /* peças na cena, contando as que ainda estão saindo */
	QTimer *relogio = nullptr;
	bool fechando = false;
};
