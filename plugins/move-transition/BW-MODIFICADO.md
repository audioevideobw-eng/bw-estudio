# Move Transition dentro do BW Estúdio

| | |
|---|---|
| Projeto | obs-move-transition |
| Autor | Exeldro |
| Origem | https://github.com/exeldro/obs-move-transition |
| Versão | 3.2.2, commit `dcb4333586c9bb9ee7f2dd177c37ab0bb62af081` (12/12/2026) |
| Licença | GNU GPL versão 2 (arquivo `LICENSE` desta pasta, igual ao do projeto). Compatível com a do OBS (GPL v2 ou posterior). |
| Trazido em | 26/12/2026, tarefa 3.12c (botão MOVER da mesa) |

Esta é uma **versão modificada**. O que mudou em relação ao original:
1. Só a transição `move_transition` é registrada. Os filtros do projeto (mover fonte, trocar fontes, mover valor, ação, som, NVIDIA, DirectShow) não são registrados; `nvidia-move-filter.c`, `nvar-load.h` e `move-directshow-filter.cpp` não foram trazidos.
2. Não registra pedidos próprios ("vendor") no controle remoto.
3. `CMakeLists.txt` e `version.h` escritos por nós, para compilar junto com o programa (o original compila como plugin à parte).
4. Das traduções, vieram só `en-US` e `pt-BR` (quando existe).
5. `move-transition.c`: quando a mesma peça tem imagens de tamanhos diferentes nas duas cenas, o tamanho na tela é misturado aos poucos (o original misturava só a escala). Com tamanhos iguais, a conta é a do original (27/12/2026).

Nada do kit da NVIDIA entra no repositório.
