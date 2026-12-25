/******************************************************************************
    BW Estúdio ao vivo: nomes próprios desta edição.
    Versão modificada do OBS Studio 32.2.2 (GPL v2 ou posterior).
    Criado em 25/12/2026 pela BW Audiovisual. Tudo que identifica o programa
    para o usuário ou para o Windows fica aqui, num lugar só.
******************************************************************************/
#pragma once

/* Nome na tela (UTF-8) e nome sem acento, para as APIs do Windows que não aceitam UTF-8 */
#define BW_NOME "BW Est\xC3\xBA" "dio"
#define BW_NOME_ASCII "BW Estudio"
#define BW_EMPRESA "BW Audiovisual"

/* Versão desta edição, mostrada na janela. A base (OBS Studio) e o commit ficam no Sobre e no registro. */
#define BW_VERSAO "0.2.0 teste"

/* Raiz própria em %APPDATA% e %ProgramData%. O programa nunca lê nem grava na pasta do OBS. */
#define BW_PASTA_CONFIG "bw-estudio"

/* Trava de "já está aberto": nome próprio, para abrir ao lado do OBS */
#define BW_MUTEX_NORMAL "BWEstudioCore"
#define BW_MUTEX_PORTATIL "BWEstudioPortable"

/* Onde está o código-fonte desta edição */
#define BW_URL_CODIGO "https://github.com/audioevideobw-eng/bw-estudio"

/* Tipos de fonte fora da primeira versão (lista fechada pelo líder em 25/12/2026).
 * O código continua no programa; só não aparecem para adicionar. Cenas antigas que usem um deles ainda abrem. */
#include <string.h>
static inline bool BWFonteForaDaPrimeiraVersao(const char *id)
{
	static const char *const fora[] = {"game_capture", "browser_source", "vlc_source"};
	for (size_t i = 0; id && i < sizeof(fora) / sizeof(fora[0]); i++) {
		if (strcmp(id, fora[i]) == 0) {
			return 1;
		}
	}
	return 0;
}
