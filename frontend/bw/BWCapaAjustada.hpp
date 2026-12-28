/******************************************************************************
    BW Estúdio ao vivo: a capa do vídeo parado com os ajustes da fonte.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Teste do dono (28/12): com o vídeo parado, a PREVIEW e o quadro mostravam o
    arquivo cru, sem recorte, cor, zoom nem posição, e parecia que nada tinha sido
    aplicado. A capa passa aqui pelos MESMOS ajustes (BWAjustar::Por), numa cena
    particular, uma vez só; o resultado fica guardado até a capa ou o ajuste mudar.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QImage>

#include <functional>

namespace BWCapaAjustada {
/* devolve a capa pronta; enquanto não está, devolve a crua e avisa por aoFicarPronta. Só na linha da tela. */
QImage De(obs_source_t *cena, const QImage &capa);
extern std::function<void()> aoFicarPronta;
void Soltar(); /* o programa está fechando */
} // namespace BWCapaAjustada
