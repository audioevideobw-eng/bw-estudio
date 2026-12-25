# BW Estúdio ao vivo: passos próprios da edição BW (25/12/2026).
# Fica por último no CMakeLists.txt da raiz, para rodar depois que todos os arquivos já foram instalados.

# Licenças, créditos e endereço do código-fonte na raiz do pacote (tarefa 2.5).
find_package(Git QUIET)
set(BW_COMMIT "desconhecido")
if(Git_FOUND)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE BW_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
endif()
set(BW_VERSAO_PACOTE "0.2.0 teste")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/pacote/LEIA-ME.txt.in" "${CMAKE_CURRENT_BINARY_DIR}/LEIA-ME.txt" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LEIA-ME.txt" DESTINATION "." COMPONENT Runtime)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/pacote/licencas/" DESTINATION "licencas" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/COPYING" DESTINATION "licencas" RENAME "GPL-2.0.txt" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/AUTHORS" DESTINATION "licencas" RENAME "AUTORES-DO-OBS.txt" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/plugins/decklink/LICENSE.decklink-sdk" DESTINATION "licencas" RENAME "BSL-1.0.txt" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/deps/w32-pthreads/COPYING.LIB" DESTINATION "licencas" RENAME "LGPL-2.1-w32-pthreads.txt" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/frontend/data/bw/licencas/OFL-Inter.txt" DESTINATION "licencas" RENAME "OFL-1.1-Inter.txt" COMPONENT Runtime)
install(FILES "${CMAKE_SOURCE_DIR}/frontend/data/bw/licencas/OFL-Michroma.txt" DESTINATION "licencas" RENAME "OFL-1.1-Michroma.txt" COMPONENT Runtime)
install(
  FILES
    "${CMAKE_SOURCE_DIR}/deps/blake2/LICENSE.blake2"
    "${CMAKE_SOURCE_DIR}/deps/libcaption/LICENSE.txt"
    "${CMAKE_SOURCE_DIR}/libobs/graphics/libnsgif/LICENSE.libnsgif"
    "${CMAKE_SOURCE_DIR}/shared/media-playback/LICENSE.media-playback"
    "${CMAKE_SOURCE_DIR}/plugins/obs-qsv11/obs-qsv11-LICENSE.txt"
    "${CMAKE_SOURCE_DIR}/plugins/obs-qsv11/QSV11-License-Clarification-Email.txt"
  DESTINATION "licencas/do-codigo-do-obs"
  COMPONENT Runtime
)
install(FILES "${CMAKE_SOURCE_DIR}/deps/json11/LICENSE.txt" DESTINATION "licencas/do-codigo-do-obs" RENAME "LICENSE.json11.txt" COMPONENT Runtime)

if(OS_WINDOWS)
  # Troca o nome "OBS"/"OBS Studio" pelo nome desta edição nos textos de TODOS os idiomas,
  # do programa e dos módulos, sem editar os ~70 arquivos de tradução do OBS (facilita receber correções).
  install(
    CODE "
      execute_process(
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File \"${CMAKE_CURRENT_SOURCE_DIR}/marca-textos.ps1\" -Raiz \"\${CMAKE_INSTALL_PREFIX}\"
        RESULT_VARIABLE bw_resultado
      )
      if(NOT bw_resultado EQUAL 0)
        message(FATAL_ERROR \"BW: a troca de nome nos textos falhou (\${bw_resultado})\")
      endif()
    "
    COMPONENT Runtime
  )
endif()
