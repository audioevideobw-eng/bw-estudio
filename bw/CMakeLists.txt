# BW Estúdio ao vivo: passos próprios da edição BW (25/12/2026).
# Fica por último no CMakeLists.txt da raiz, para rodar depois que todos os arquivos já foram instalados.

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
