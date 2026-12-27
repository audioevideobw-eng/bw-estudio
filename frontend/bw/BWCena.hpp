/******************************************************************************
    BW Estúdio ao vivo: Montar cena (3.13b), o motor.
    Criado em 27/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    A cena montada é uma cena comum da mesa. O documento dela (BWCenaDoc) fica
    guardado na própria cena e é a verdade; as peças são refeitas a partir dele.
    Cada janela é uma fonte particular que desenha a IMAGEM de uma fonte da mesa
    com máscara, borda e sombra, sem abrir o aparelho de novo e sem som. O som
    da cena entra por uma peça à parte, com a fonte de verdade.
    Nada no núcleo do programa.
******************************************************************************/
#pragma once

#include "BWCenaDoc.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QObject>
#include <QString>

class BWCena : public QObject {
	Q_OBJECT

public:
	static BWCena *Instalar(QObject *dono);
	static BWCena *Motor();

	static bool Montada(obs_source_t *cena);
	static bool Ler(obs_source_t *cena, BWCenaDoc &saida);
	/* monta ou atualiza a cena inteira de uma vez, entre um quadro de vídeo e outro */
	bool Aplicar(obs_source_t *cena, BWCenaDoc doc, bool rascunho);
	/* cena nova na mesa; o nome é acertado se já existir */
	OBSSource Criar(BWCenaDoc doc);

	/* fontes da mesa, na ordem da mesa */
	static std::vector<OBSSource> FontesDaMesa();
	/* acha quem faz o papel de cada camada neste evento */
	static void Resolver(BWCenaDoc &doc, obs_source_t *menosEsta);
	/* guarda na fonte o papel que ela faz: o próximo modelo já vem com ela no lugar */
	static void MarcarPapel(obs_source_t *fonte, const QString &papel);
	/* pôr 'fonte' dentro de 'cena' faria a cena se conter? */
	static bool FariaVolta(obs_source_t *cena, obs_source_t *fonte);

	/* margem e medidas usadas também pela tela de montagem */
	static QSize TelaBase();

private:
	explicit BWCena(QObject *dono);
	~BWCena();

	static void Evento(enum obs_frontend_event evento, void *dados);
	void Refazer();
	bool fechando = false;
	bool refazendo = false;
};
