#pragma once

/* TELA PRETA (3.12c): apaga a imagem do Master, o som continua. Apertar de novo volta como estava.
 * É uma fonte preta nossa no canal 31, acima da vinheta (30) e dos overlays (21 a 28): tudo o que está por cima do
 * programa some junto e volta sozinho, porque ninguém o tirou do lugar. O som não passa por esse canal.
 * Não é guardada: o programa sempre abre com a tela preta desligada. */
#include <functional>

namespace BWTelaPreta {
const int CANAL = 31;

bool Ligada();
/* devolve o estado novo */
bool Alternar();
void Desligar();
/* ligada pelo PROGRAMA (a única fonte do ar foi excluída): sai sozinha quando outra imagem entrar no ar.
 * A que o operador ligou só sai pelo botão. (Dono, 28/12: o NO AR ficou preto a sessão inteira e nada dizia.) */
void LigarSozinha();
void EntrouOutra(); /* a mesa avisa que o programa mudou */
/* o botão e o NO AR seguem o estado de verdade, venha de onde vier */
extern std::function<void(bool ligada, bool sozinha)> aoMudar;
} // namespace BWTelaPreta
