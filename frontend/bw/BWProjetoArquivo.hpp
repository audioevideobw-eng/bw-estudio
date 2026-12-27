/******************************************************************************
    BW Estúdio ao vivo: Projeto do evento (3.18), o arquivo.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Um arquivo só (.bwprojeto) com o que o dono marcar: cenas, GC, som, atalhos,
    vídeos e imagens. Leva o PAPEL de cada fonte, nunca o aparelho.

    Nunca entra: chave de transmissão, senha, endereço de envio ou da rede,
    pasta deste computador, nome de aparelho. A limpeza é por lista do que PODE
    passar: o que não está na lista fica de fora, mesmo que ninguém tenha
    pensado nele.

    Este arquivo não conhece janela nem vídeo. O que vem de fora é conferido
    antes de usar: tamanho, conta do conteúdo e tipo.
******************************************************************************/
#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <vector>

struct BWPapel {
	enum Tipo { Camera = 0, Tela, Janela, Microfone, SomDoPC };
	QString nome;    /* "Câmera principal" */
	QString fonte;   /* nome da entrada dentro do projeto: por ele o aparelho escolhido chega ao lugar certo */
	Tipo tipo = Camera;
	/* preenchido ao abrir, no computador de quem abre */
	QString aparelho;     /* o que identifica o aparelho */
	QString nomeDoAparelho;
};

struct BWMidiaDoProjeto {
	QString caminho; /* neste computador; não vai no arquivo */
	QString nome;    /* só o nome, sem pasta */
	qint64 tamanho = 0;
	bool existe = false;
};

struct BWEscolhasDoProjeto {
	bool cenas = true;
	bool gc = true;
	bool som = true;
	bool saidas = true;
	bool midias = true;
	bool gravacao = false;
};

struct BWConteudoDoProjeto {
	QString nome;
	QJsonObject colecao;  /* já limpa */
	QJsonObject gravacao; /* qualidade e formato, sem a pasta */
	std::vector<BWPapel> papeis;
	std::vector<BWMidiaDoProjeto> midias;
	QStringList avisos; /* o que ficou de fora e por quê, em português de gente */
	int cenas = 0, pessoas = 0, artes = 0;
};

namespace BWProjetoArquivo {

/* tira da coleção tudo o que é deste computador e troca arquivo por "midia:N" */
BWConteudoDoProjeto Limpar(const QJsonObject &colecao, const BWEscolhasDoProjeto &escolhas);
/* só as medidas de imagem, de quadros e de qualidade */
QJsonObject LimparGravacao(const QMap<QString, QString> &ini);

qint64 Tamanho(const BWConteudoDoProjeto &conteudo, bool comMidias);

/* andou recebe de 0 a 1; parar em true desiste e não deixa arquivo pela metade */
bool Gravar(const QString &arquivo, const BWConteudoDoProjeto &conteudo, bool comMidias, QString &erro,
	    const std::function<void(double)> &andou, const std::atomic<bool> &parar);

/* lê só o começo: nome, papéis e o que tem dentro */
bool LerCabecalho(const QString &arquivo, BWConteudoDoProjeto &saida, QString &erro);
/* tira as mídias para a pasta e devolve onde cada uma ficou ("midia:0" -> caminho) */
bool Extrair(const QString &arquivo, const QString &pasta, QMap<QString, QString> &onde, QString &erro,
	     const std::function<void(double)> &andou, const std::atomic<bool> &parar);

/* põe na coleção os aparelhos e as pastas deste computador; o que falta fica sem aparelho, e a cena não quebra */
QJsonObject Montar(const BWConteudoDoProjeto &conteudo, const QMap<QString, QString> &midias, const QString &nomeNovo);

/* parece pasta, endereço ou coisa parecida? */
bool PareceCaminho(const QString &texto);

} // namespace BWProjetoArquivo
