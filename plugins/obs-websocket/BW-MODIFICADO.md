# obs-websocket dentro do BW Estúdio: versão MODIFICADA

Este diretório é uma cópia do **obs-websocket 5.7.4** (commit `1ef34bf48110c2a18184e50e41cd0b1a855e2147` de
https://github.com/obsproject/obs-websocket), trazida para dentro do repositório do BW Estúdio em 26/12/2026.
Licença: **GPL v2 ou posterior** (arquivo `LICENSE`, mantido). Autoria e créditos dos autores originais mantidos.
Antes era um submódulo apontando para o repositório original; passou a ser cópia para o código-fonte do BW Estúdio
ficar completo num lugar só.

## O que a BW Audiovisual mudou (26/12/2026)
1. **Só neste computador.** O servidor escuta apenas em 127.0.0.1 (`src/websocketserver/WebSocketServer.cpp`).
   No original ele atende a rede inteira.
2. **Senha sempre.** Ajuste com a senha desligada ou vazia não vale: a senha é ligada e, se faltar, sorteada no
   computador de quem usa (`src/Config.cpp`). A senha nunca é escrita no registro.
3. **A janela de ajustes original saiu do menu** (ela oferece desligar a senha e mostra o endereço na rede).
   Entraram dois comandos internos, `bw_controle_ler` e `bw_controle_ligar`, usados pela janela "Controle remoto"
   da mesa (`src/obs-websocket.cpp`).
4. Saiu a pasta `.github` (automação do repositório original).
5. **Fechar não fica preso.** Ao parar o servidor, o programa espera até 3 s pelas ligações; a que não fechar é
   cortada (`WebSocketServer::Stop`). No original a espera não tinha fim: um programa de fora que deixasse a ligação
   aberta segurava o fechamento.
6. **O endereço do computador na rede não vai para o registro** (`WebSocketServer::Start`).
7. A contagem de "programas ligados" só inclui quem entrou com a senha (`bw_controle_ler`).

O protocolo não mudou: programas feitos para o obs-websocket 5 (o plugin do OBS para Stream Deck, por exemplo)
ligam em 127.0.0.1, na porta e com a senha mostradas na janela "Controle remoto".
