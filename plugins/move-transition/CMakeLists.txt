cmake_minimum_required(VERSION 3.28...3.30)

# BW Estúdio: Move Transition (Exeldro, GPL v2) trazido para dentro do programa. Ver BW-MODIFICADO.md.
# Compila só o que a transição precisa; os filtros que dependem do kit da NVIDIA e do DirectShow ficaram de fora.
add_library(move-transition MODULE)
add_library(OBS::move-transition ALIAS move-transition)

target_sources(
  move-transition
  PRIVATE
    audio-move.c
    easing.c
    easing.h
    move-action-filter.c
    move-filter.c
    move-source-filter.c
    move-source-swap-filter.c
    move-transition-override-filter.c
    move-transition.c
    move-transition.h
    move-value-filter.c
    obs-websocket-api.h
    version.h
)

target_link_libraries(move-transition PRIVATE OBS::libobs OBS::frontend-api)

if(OS_WINDOWS)
  target_link_libraries(move-transition PRIVATE ws2_32)
endif()

# código de terceiros: os avisos dele não derrubam a nossa compilação
set_target_properties(move-transition PROPERTIES COMPILE_WARNING_AS_ERROR OFF)

set_target_properties_obs(move-transition PROPERTIES FOLDER plugins PREFIX "")
