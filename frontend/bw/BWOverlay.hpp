#pragma once

#include <obs.hpp>
#include <QString>

/* OVERLAY de 1 a 8 (3.12c, CONFERENCIA 26/12 15h00 e 16h35).
 * O overlay N é o canal 20 + N da saída do programa (21 a 28): o 8 fica por cima do 7 pela própria ordem dos canais.
 * PIP continua no 20, a vinheta no 30 (por cima de todos) e a TELA PRETA no 31.
 * De fábrica o 1 é o nome (GC) e o 2 é o logo: esses dois canais continuam com o motor das camadas (BWCamadas, 3.2),
 * e este motor cuida dos números 3 a 8. Juntar os oito num estado só é a parte seguinte (3.16).
 * O número de cada fonte fica guardado NA FONTE (ajuste privado "bw_overlay"), então vai junto com a coleção de cenas.
 * O que está no ar NÃO é guardado: o programa sempre abre com os overlays 3 a 8 fora do ar.
 * Pôr no ar não mexe no som: o som da fonte segue Som e rotas. */
namespace BWOverlay {
const int PRIMEIRO_LIVRE = 3;
const int ULTIMO = 8;

/* 0 = a fonte não tem número */
int NumeroDa(obs_source_t *fonte);
OBSSource FonteDo(int numero);
bool NoAr(int numero);

/* Dá (ou tira, com 0) o número de uma fonte. Recusa, com o motivo em "porque", se o número ou a fonte estão no ar. */
bool Definir(obs_source_t *fonte, int numero, QString *porque = nullptr);
/* Põe no ar ou tira. Devolve o estado novo; "porque" explica quando não fez nada. */
bool Alternar(int numero, QString *porque = nullptr);
void TirarTodos();
} // namespace BWOverlay
