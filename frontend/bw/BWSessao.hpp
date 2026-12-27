#pragma once

/* Tocar e pausar o vídeo de OUTRO programa que está numa fonte de janela (YouTube no navegador, por exemplo).
 * Pedido do dono (27/12, 16h30). O Windows já oferece isso: é o mesmo controle que aparece no volume e nas teclas de mídia
 * do teclado. Aqui só se usa esse controle, para o programa da janela capturada; nada é clicado nem digitado nele.
 *
 * Limites do próprio Windows: o navegador oferece uma mídia por vez (a última que tocou), qualquer que seja a aba.
 * Fora do Windows, nada existe: Ler devolve vazio. Tudo roda numa linha própria; a tela nunca espera. */

#include <QString>

namespace BWSessao {

struct Estado {
	bool existe = false;
	bool tocando = false;
	bool podeIr = false; /* aceita ir a um ponto */
	qint64 posMs = 0;
	qint64 durMs = 0;
};

/* programa: sem ".exe" e em minúsculas ("chrome", "msedge"), como BWAdicionarFonte::ProgramaDaJanela devolve */
Estado Ler(const QString &programa);
void TocarPausar(const QString &programa);
void IrPara(const QString &programa, qint64 ms);
void Fechar(); /* o programa vai fechar */

} // namespace BWSessao
