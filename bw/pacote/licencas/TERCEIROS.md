# BW Estúdio: componentes de terceiros neste pacote

Levantado em 25/12/2026 pela BW Audiovisual. **Não é parecer jurídico.** A coluna "Conferida" diz como a licença foi verificada:
**repositório** = lida em 25/12/2026 no repositório do próprio projeto; **no código** = o arquivo de licença vem dentro do código do OBS Studio 32.2.2;
**a conferir** = anotada pelo que o projeto declara publicamente, ainda não relida por nós.

O BW Estúdio é uma versão modificada do OBS Studio 32.2.2. As bibliotecas prontas vêm do pacote `obs-deps` de 15/07/2026 (bibliotecas e Qt 6) e do CEF 6533, os mesmos do OBS oficial.
Como o FFmpeg deste pacote é compilado com as opções GPL e "versão 3", o conjunto distribuído segue a **GPL versão 3 ou posterior** (o "versão 2 ou posterior" do OBS permite).

| Componente | Versão neste pacote | Licença | Conferida | Texto nesta pasta | Arquivos no pacote |
|---|---|---|---|---|---|
| BW Estúdio (edição modificada do OBS Studio) | 0.2.0 teste, base 32.2.2 | GPL v2 ou posterior | no código | GPL-2.0.txt, GPL-3.0.txt | `bw-estudio.exe` `obs.dll` `libobs-*.dll` `obs-frontend-api.dll` `obs-scripting.dll` `obs-ffmpeg-mux.exe` `obs-amf-test.exe` `obs-nvenc-test.exe` `obs-qsv-test.exe` `obs-plugins/64bit/aja*.dll` `coreaudio-encoder.dll` `decklink*.dll` `frontend-tools.dll` `image-source.dll` `nv-filters.dll` `obs-browser.dll` `obs-browser-page.exe` `obs-ffmpeg.dll` `obs-filters.dll` `obs-nvenc.dll` `obs-outputs.dll` `obs-qsv11.dll` `obs-text.dll` `obs-transitions.dll` `obs-vst.dll` `obs-webrtc.dll` `obs-x264.dll` `rtmp-services.dll` `text-freetype2.dll` `vlc-video.dll` `win-capture.dll` `win-dshow.dll` `win-wasapi.dll` `graphics-hook*.dll` `get-graphics-offsets*.exe` `inject-helper*.exe` `obs-virtualcam-module*.dll` `obslua.dll` `_obspython.pyd` |
| Move Transition (Exeldro), modificado pela BW | 3.2.2 com as mudanças de `plugins/move-transition/BW-MODIFICADO.md` | GPL v2 ou posterior | no código | GPL-2.0.txt | `move-transition.dll` |
| obs-websocket (controle remoto) | a que vem no OBS 32.2.2 | GPL v2 ou posterior | no código | GPL-2.0.txt | `obs-websocket.dll` |
| Cabeçalhos do DeckLink (Blackmagic), dentro de decklink.dll | os do OBS 32.2.2 | Boost Software License 1.0 | no código | BSL-1.0.txt | - |
| w32-pthreads | a do OBS 32.2.2 | LGPL v2.1 | no código | LGPL-2.1-w32-pthreads.txt | `w32-pthreads.dll` |
| FFmpeg | avcodec 62.28.102 e irmãs | GPL v3 nesta compilação (o projeto é LGPL v2.1+ com partes GPL) | repositório | FFmpeg-LICENSE.md, GPL-3.0.txt | `avcodec-*.dll` `avdevice-*.dll` `avfilter-*.dll` `avformat-*.dll` `avutil-*.dll` `swresample-*.dll` `swscale-*.dll` |
| x264 | 0.164.3106 | GPL v2 ou posterior | repositório | GPL-2.0.txt | `libx264-*.dll` |
| Qt 6 | 6.11.1 | LGPL v3 | a conferir | LGPL-3.0.txt, GPL-3.0.txt | `Qt6*.dll` `qsvgicon.dll` `qgif.dll` `qicns.dll` `qico.dll` `qjpeg.dll` `qsvg.dll` `qtga.dll` `qtiff.dll` `qwbmp.dll` `qwebp.dll` `qminimal.dll` `qwindows.dll` `qmodernwindowsstyle.dll` |
| curl | 8.12.1 | licença curl (tipo MIT) | repositório | curl.txt | `libcurl.dll` |
| zlib | 1.3.1 | licença zlib | repositório | zlib.txt | `zlib.dll` |
| LuaJIT | a do obs-deps de 15/07/2026 | MIT | repositório | LuaJIT.txt | `lua51.dll` |
| SRT (Haivision) | a do obs-deps de 15/07/2026 | MPL 2.0 | repositório | MPL-2.0.txt | `srt.dll` |
| libdatachannel | a do obs-deps de 15/07/2026 | MPL 2.0 | repositório | MPL-2.0.txt | `datachannel.dll` |
| librist | a do obs-deps de 15/07/2026 | BSD de 2 cláusulas | a conferir | (falta o texto) | `librist.dll` |
| Mbed TLS (dentro de outras bibliotecas) | a do obs-deps de 15/07/2026 | Apache 2.0 ou GPL v2+ | repositório | mbedTLS.txt, Apache-2.0.txt | - |
| CEF (navegador embutido) | 127.145.7, Chromium 127.0.6533.120 | BSD de 3 cláusulas | repositório | CEF.txt | `libcef.dll` |
| Chromium | 127.0.6533.120 | BSD de 3 cláusulas e as de seus componentes | repositório (só a licença principal) | Chromium.txt | `chrome_elf.dll` |
| ANGLE | 2.1.23296 | BSD de 3 cláusulas | repositório | ANGLE.txt | `libEGL.dll` `libGLESv2.dll` |
| Letra Inter | 4.1 | SIL Open Font License 1.1 | repositório | OFL-1.1-Inter.txt | - |
| Letra Michroma | 1.100 | SIL Open Font License 1.1 | repositório | OFL-1.1-Michroma.txt | - |
| Letra Open Sans (do OBS) | a do OBS 32.2.2 | a conferir | a conferir | (falta o texto) | - |
| blake2, json11, libcaption, libnsgif, media-playback, QSV (dentro do programa) | as do OBS 32.2.2 | as de cada arquivo | no código | pasta `do-codigo-do-obs` | - |

## Pendências (escritas, não escondidas)
1. **Bibliotecas embutidas dentro das DLLs do FFmpeg e do CEF** (codificadores de som e vídeo, por exemplo): a lista exata e as licenças não foram levantadas. O Chromium traz centenas de componentes com avisos próprios; o arquivo de créditos completo dele não está nesta pasta.
2. **Qt, librist e Open Sans:** licença anotada pelo que o projeto declara; falta reler no repositório de cada um e trazer o texto que falta.
3. **Código-fonte correspondente das bibliotecas prontas** (FFmpeg, x264, Qt e as demais): hoje apontamos para o `obs-deps` de 15/07/2026, do OBS Project, de onde elas vêm sem mudança. Guardar uma cópia nossa desse código antes de distribuir para fora é decisão a tomar.
4. **Patentes de codecs (H.264, HEVC, AAC):** a licença do programa não trata disso. Assunto para advogado antes de vender.
5. **NDI e kit do Zoom:** NÃO estão neste pacote.
