# BW Estúdio ao vivo: módulos próprios da edição BW (25/12/2026)
target_sources(
  obs-studio
  PRIVATE
    bw/BWAbertura.cpp
    bw/BWAbertura.hpp
    bw/BWAjustes.cpp
    bw/BWAjustes.hpp
    bw/BWAjustesBlocos.cpp
    bw/BWAjustesBlocos.hpp
    bw/BWCapaAjustada.cpp
    bw/BWCapaAjustada.hpp
    bw/BWAjustar.cpp
    bw/BWAjustar.hpp
    bw/BWCamadas.cpp
    bw/BWCamadas.hpp
    bw/BWCena.cpp
    bw/BWCena.hpp
    bw/BWCenaDoc.cpp
    bw/BWCenaDoc.hpp
    bw/BWCenaPainel.cpp
    bw/BWCenaPainel.hpp
    bw/BWControle.cpp
    bw/BWControle.hpp
    bw/BWFontes.cpp
    bw/BWFontes.hpp
    bw/BWMedidor.cpp
    bw/BWMedidor.hpp
    bw/BWRecSom.cpp
    bw/BWRecSom.hpp
    bw/BWGC.cpp
    bw/BWGC.hpp
    bw/BWMesa.cpp
    bw/BWMistura.cpp
    bw/BWMistura.hpp
    bw/BWMidia.cpp
    bw/BWMidia.hpp
    bw/BWMesa.hpp
    bw/BWPip.cpp
    bw/BWPip.hpp
    bw/BWProjeto.cpp
    bw/BWProjeto.hpp
    bw/BWProjetoArquivo.cpp
    bw/BWProjetoArquivo.hpp
    bw/BWReuniao.cpp
    bw/BWReuniao.hpp
    bw/BWRotas.cpp
    bw/BWRotas.hpp
    bw/BWRotasDeVideo.cpp
    bw/BWRotasDeVideo.hpp
    bw/BWRotasPainel.cpp
    bw/BWRotasPainel.hpp
    bw/BWRec.cpp
    bw/BWRec.hpp
    bw/BWRecTela.cpp
    bw/BWRecTela.hpp
    bw/BWTelas.cpp
    bw/BWTelas.hpp
    bw/BWTelasTela.cpp
    bw/BWTelasTela.hpp
    bw/BWSessao.cpp
    bw/BWSessao.hpp
    bw/BWSaidas.cpp
    bw/BWSaidas.hpp
    bw/BWSom.cpp
    bw/BWSom.hpp
    bw/BWVideos.cpp
    bw/BWVideos.hpp
    bw/BWVideosTela.cpp
    bw/BWVideosTela.hpp
    bw/BWOverlay.cpp
    bw/BWOverlay.hpp
    bw/BWTocador.cpp
    bw/BWTocador.hpp
    bw/BWTelaPreta.cpp
    bw/BWTelaPreta.hpp
    bw/BWJanela.cpp
    bw/BWJanela.hpp
    bw/BWFila.cpp
    bw/BWFila.hpp
    bw/BWArraste.cpp
    bw/BWArraste.hpp
    bw/BWEstilo.cpp
    bw/BWEstilo.hpp
    bw/BWOverlayTela.cpp
    bw/BWOverlayTela.hpp
    bw/BWPorta.cpp
    bw/BWPorta.hpp
    bw/BWCor.cpp
    bw/BWCor.hpp
    bw/BWVinheta.cpp
    bw/BWVinheta.hpp
    bw/bw-marca.hpp
)

# 3.12b: a capa do vídeo parado é tirada com o ffmpeg que já vem no programa (falta só a parte que muda o tamanho)
find_package(FFmpeg REQUIRED COMPONENTS swscale)
target_link_libraries(obs-studio PRIVATE FFmpeg::swscale)

# 27/12: tocar e pausar a mídia de outro programa pelo controle do Windows (BWSessao)
if(OS_WINDOWS)
  target_link_libraries(obs-studio PRIVATE windowsapp)
  set_property(
    SOURCE bw/BWSessao.cpp
    APPEND
    PROPERTY COMPILE_DEFINITIONS _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS NOMINMAX
  )
endif()
