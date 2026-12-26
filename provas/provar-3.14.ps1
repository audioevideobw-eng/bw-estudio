# Prova da 3.14 fase 1 (A2): som na saida do aparelho contra a IMAGEM do programa, com a reserva da mistura forcada a 600 ms.
# Maquina do GitHub, sem aparelho de som: a saida e o aparelho de bancada (arquivo), que anota a hora de cada bip.
# Uso: powershell -File provar-3.14.ps1 -Bw C:\p\bw -Saida C:\p\saida
param([string]$Bw, [string]$Saida)
$ErrorActionPreference = 'Stop'
New-Item $Saida -ItemType Directory -Force | Out-Null
$resumo = Join-Path $Saida 'resumo.txt'
$falhas = New-Object System.Collections.Generic.List[string]
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Diz([string]$t) { Write-Host $t; Add-Content -Path $resumo -Value $t -Encoding UTF8 }
function Confere([string]$nome, [bool]$ok, [string]$detalhe = '') {
    $s = if ($ok) { 'PASSOU' } else { 'FALHOU' }
    Diz ("[{0}] {1} {2}" -f $s, $nome, $detalhe)
    if (-not $ok) { $falhas.Add($nome) }
}
$exe = Join-Path $Bw 'bin\64bit'
$appBW = Join-Path $env:APPDATA 'bw-estudio\obs-studio'
$tons = [ordered]@{ 'Tom A' = 'tom-a.wav'; 'Tom B' = 'tom-b.wav'; 'Tom C' = 'tom-c.wav' }
$pasta = Join-Path $env:TEMP 'bw-saidas'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara([string]$saidas) {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json')
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n$saidas", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=63`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
    $cfg = @{ first_load = $false; server_enabled = $true; server_port = 4455; alerts_enabled = $false; auth_required = $true; server_password = $senha } | ConvertTo-Json
    [System.IO.File]::WriteAllText((Join-Path $appBW 'plugin_config\obs-websocket\config.json'), $cfg, $utf8)
}
function Registro { $l = Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1; Get-Content $l.FullName -Encoding UTF8 }
function Abre { return (Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru) }
function Fecha($p) { $p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(25000)) { $p.Refresh(); Diz "  (nao fechou sozinho em 25 s; janela da frente: '$($p.MainWindowTitle)'; encerrado a forca)"; try { Stop-Process -Id $p.Id -Force } catch {}; return $false }; return $true }

$ct = [Threading.CancellationToken]::None
function Recebe {
    $buf = New-Object byte[] 262144; $ms = New-Object IO.MemoryStream
    do { $seg = New-Object 'ArraySegment[byte]' (, $buf); $t = $script:ws.ReceiveAsync($seg, $ct); if (-not $t.Wait(15000)) { throw 'controle remoto nao respondeu' }; $ms.Write($buf, 0, $t.Result.Count) } while (-not $t.Result.EndOfMessage)
    return ([Text.Encoding]::UTF8.GetString($ms.ToArray()) | ConvertFrom-Json)
}
function Manda($obj) { $b = [Text.Encoding]::UTF8.GetBytes(($obj | ConvertTo-Json -Depth 8 -Compress)); $seg = New-Object 'ArraySegment[byte]' (, $b); $script:ws.SendAsync($seg, [Net.WebSockets.WebSocketMessageType]::Text, $true, $ct).Wait(5000) | Out-Null }
function Sha([string]$t) { $h = [Security.Cryptography.SHA256]::Create(); return [Convert]::ToBase64String($h.ComputeHash([Text.Encoding]::UTF8.GetBytes($t))) }
function Liga {
    for ($vez = 0; $vez -lt 20; $vez++) {
        try {
            $script:ws = New-Object Net.WebSockets.ClientWebSocket
            if ($script:ws.ConnectAsync([Uri]'ws://127.0.0.1:4455', $ct).Wait(4000)) {
                $ola = Recebe; $id = @{ rpcVersion = 1; eventSubscriptions = 0 }
                if ($ola.d.authentication) { $id.authentication = Sha ((Sha ($senha + $ola.d.authentication.salt)) + $ola.d.authentication.challenge) }
                Manda @{ op = 1; d = $id }; $r = Recebe
                if ($r.op -eq 2) { return $true }
            }
        } catch {}
        Start-Sleep 3
    }
    return $false
}
$script:n = 0; $script:recusados = 0
function Pede([string]$tipo, $dados) {
    $script:n++; $d = @{ requestType = $tipo; requestId = "p$($script:n)" }; if ($dados) { $d.requestData = $dados }
    Manda @{ op = 6; d = $d }
    for ($k = 0; $k -lt 20; $k++) { $r = Recebe; if ($r.op -eq 7 -and $r.d.requestId -eq "p$($script:n)") { if (-not $r.d.requestStatus.result) { $script:recusados++; Diz "  (pedido $tipo recusado: $($r.d.requestStatus.comment))" }; return $r.d } }
    throw "sem resposta para $tipo"
}
function Trilhas([string]$fonte) { $r = Pede 'GetInputAudioTracks' @{ inputName = $fonte }; if (-not $r.requestStatus.result) { return 'ERRO' }; return (1..6 | ForEach-Object { if ($r.responseData.inputAudioTracks."$_") { $_ } }) -join ',' }
Diz "=== PROVA 3.14 fase 1 (saidas direto da fonte: som contra imagem) em $(Get-Date -Format u) ==="
New-Item $pasta -ItemType Directory -Force | Out-Null
& python -W ignore (Join-Path $PSScriptRoot 'gerar-videos.py') ($pasta -replace '\\', '/') 'longa' 630 | Out-Null
$videoCurto = Join-Path $pasta 'sincronia-30.mkv'          # 12 s, repetindo
$videoLongo = Join-Path $pasta 'sincronia-30-longa.mkv'    # 10 minutos e meio sem repetir
$arqClaroes = Join-Path $pasta 'claroes.txt'
$arqBips = "$arqSala.bips.txt"
Confere 'videos de prova gerados (um clarao e um bip no mesmo instante, a cada segundo)' ((Test-Path $videoCurto) -and (Test-Path $videoLongo))

function Num([string]$texto, [string]$chave) { if ($texto -match "$chave=(-?[\d.]+)") { return [double]$Matches[1] }; return $null }
function Roda([string]$nome, [string]$mais, [string]$video, [int]$segundos, [int]$atrasoDaFonteMs = 0) {
    Diz "--- $nome"
    $curto = ($nome -replace '[^a-z0-9]', ''); if ($curto.Length -gt 28) { $curto = $curto.Substring(0, 28) }
    Remove-Item $arqSala, $arqClaroes, $arqBips -Force -ErrorAction SilentlyContinue
    Prepara ("SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`nSaidasDeBancadaClaroes=$arqClaroes`nSaidasDeBancadaReservaMs=600`n" + $mais)
    $pb = Abre; Start-Sleep 25
    $ligou = Liga
    # cena so com o video de prova, esticado na tela inteira (o clarao tem de clarear a imagem toda)
    Pede 'CreateScene' @{ sceneName = 'Sinc' } | Out-Null
    $criada = Pede 'CreateInput' @{ sceneName = 'Sinc'; inputName = 'Sincronia'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ($video -replace '\\', '/'); is_local_file = $true; looping = $true; restart_on_activate = $false } }
    Pede 'SetSceneItemTransform' @{ sceneName = 'Sinc'; sceneItemId = [int]$criada.responseData.sceneItemId; sceneItemTransform = @{ boundsType = 'OBS_BOUNDS_STRETCH'; boundsWidth = 1280; boundsHeight = 720; boundsAlignment = 0 } } | Out-Null
    if ($atrasoDaFonteMs -gt 0) {
        # como a lista de Videos faz: 35 ms de atraso no som da fonte, marcado como "so na mistura" (gravacao e transmissao)
        Pede 'SetInputAudioSyncOffset' @{ inputName = 'Sincronia'; inputAudioSyncOffset = $atrasoDaFonteMs } | Out-Null
        Pede 'SetSourcePrivateSettings' @{ sourceName = 'Sincronia'; sourceSettings = @{ bw_atraso_so_na_mistura = $true } } | Out-Null
    }
    Pede 'SetInputAudioTracks' @{ inputName = 'Sincronia'; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null
    Start-Sleep 14
    $reserva = 0
    foreach ($l in (Registro)) { if ($l -match 'total audio buffering is now (\d+) milliseconds') { $reserva = [Math]::Max($reserva, [int]$Matches[1]) } }
    $antes = @(Get-Content $arqBips -ErrorAction SilentlyContinue).Count
    $e0 = (Pede 'GetStats' $null).responseData
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Sinc' } | Out-Null
    # a GRAVACAO do programa roda junto: se o som sair do lugar na Sala, o mesmo instante na gravacao diz se o defeito
    # ja vem da fonte (aparece nos dois) ou e do caminho novo das saidas (so na Sala)
    Start-Sleep 2; Pede 'StartRecord' $null | Out-Null
    Start-Sleep ($segundos - 6)
    $gravado = "$((Pede 'StopRecord' $null).responseData.outputPath)"
    Start-Sleep 4
    $e1 = (Pede 'GetStats' $null).responseData
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 3
    $noCorte = @(Get-Content $arqBips -ErrorAction SilentlyContinue).Count
    Start-Sleep 6
    $depois = @(Get-Content $arqBips -ErrorAction SilentlyContinue).Count
    try { $script:ws.Dispose() } catch {}
    $fechou = Fecha $pb
    $reg = Registro
    $reg | Set-Content (Join-Path $Saida "registro-$curto.txt") -Encoding UTF8
    Copy-Item $arqClaroes (Join-Path $Saida "claroes-$curto.txt") -ErrorAction SilentlyContinue
    Copy-Item $arqBips (Join-Path $Saida "bips-$curto.txt") -ErrorAction SilentlyContinue
    $linhas = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-som-imagem.py') $arqClaroes $arqBips)
    $linhas | Set-Content (Join-Path $Saida "analise-$curto.txt") -Encoding UTF8
    $r = "$(@($linhas | Where-Object { $_ -match '^RESULTADO' })[0])"
    Diz "  reserva da mistura do programa, forcada: $reserva ms"
    $linhas | Select-Object -First 14 | ForEach-Object { Diz "  $_" }
    $linhas | Where-Object { $_ -match '^(QUEM|PATAMARES|POR MINUTO|TRANCO|VIRADAS)' } | ForEach-Object { Diz "  $_" }
    $tranco = "$(@($linhas | Where-Object { $_ -match '^TRANCO' })[0])"
    $naGravacao = ''
    if ($gravado -and (Test-Path $gravado)) {
        $gc = Join-Path $pasta 'grav-claroes.txt'; $gb = Join-Path $pasta 'grav-bips.txt'
        $leu = "$(@(& python -W ignore (Join-Path $PSScriptRoot 'gravacao-claroes-e-bips.py') $gravado $gc $gb 2>&1)[-1])"
        $lg = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-som-imagem.py') $gc $gb)
        $lg | Set-Content (Join-Path $Saida "analise-da-gravacao-$curto.txt") -Encoding UTF8
        $naGravacao = "$(@($lg | Where-Object { $_ -match '^RESULTADO' })[0])"
        Diz "  NA GRAVACAO do programa, no mesmo periodo ($leu): $naGravacao"
        $lg | Where-Object { $_ -match '^(POR MINUTO|TRANCO|VIRADAS)' } | ForEach-Object { Diz "    $_" }
        Remove-Item $gravado -Force -ErrorAction SilentlyContinue
    } else { Diz "  (sem gravacao nesta rodada: '$gravado')" }
    $atrasados = [int]$e1.renderSkippedFrames - [int]$e0.renderSkippedFrames; $desenhados = [int]$e1.renderTotalFrames - [int]$e0.renderTotalFrames
    Diz "  quadros da imagem no periodo: $desenhados desenhados, $atrasados atrasados (a maquina de prova nao tem placa de video)"
    $resumoDaSaida = "$(@($reg | Where-Object { $_ -match '\[BW saidas\] Sala: atraso da saida' })[-1])" -replace '^[\d:.]+ ', ''
    Diz "  $resumoDaSaida"
    return @{
        ligou = $ligou; fechou = $fechou; reserva = $reserva; antes = $antes; depoisDoCorte = ($depois - $noCorte)
        pares = (Num $r 'pares'); menor = (Num $r 'menor'); maior = (Num $r 'maior'); media = (Num $r 'media'); tendencia = (Num $r 'tendencia_ms_por_minuto'); minutos = (Num $r 'minutos')
        buracos = @($reg | Where-Object { $_ -match '\[BW saidas\] Sala: (BURACO|AJUSTE)' }).Count
        caminho = "$(@($reg | Where-Object { $_ -match '\[BW saidas\] Sala: (som tirado direto de cada fonte|caminho ANTIGO)' })[0])" -replace '^[\d:.]+ ', ''
        atrasados = $atrasados; tranco = $tranco; naGravacao = $naGravacao
        soBuracos = @($reg | Where-Object { $_ -match '\[BW saidas\] Sala: BURACO' }).Count; soAjustes = @($reg | Where-Object { $_ -match '\[BW saidas\] Sala: AJUSTE' }).Count
        trancoNoRegistro = @($reg | Where-Object { $_ -match '\[BW saidas\] Sala: TRANCO DE BANCADA' }).Count
    }
}
function Dentro($x) { return ($null -ne $x.menor -and [Math]::Abs($x.menor) -le 40 -and [Math]::Abs($x.maior) -le 40) }

# 1) 10 minutos, video sem repetir: uma fase so. Cresce ou nao cresce?
$longo = Roda 'novo: 10 minutos sem repetir' '' $videoLongo 605
Confere 'controle remoto da prova ligou' $longo.ligou
Confere 'a saida da Sala esta no caminho novo (som direto de cada fonte)' ($longo.caminho -match 'som tirado direto de cada fonte')
Confere 'a reserva da mistura do programa cresceu a 550 ms ou mais (o defeito do PC do dono, de proposito)' ($longo.reserva -ge 550) "($($longo.reserva) ms)"
Confere '10 minutos: pelo menos 580 pares de clarao e bip' ($longo.pares -ge 580) "($($longo.pares))"
Confere 'CRITERIO DO LIDER (10 minutos sem repetir): todos os pares dentro de 40 ms' (Dentro $longo) "(de $($longo.menor) a $($longo.maior) ms)"
Confere 'CRITERIO DO LIDER (10 minutos sem repetir): tendencia menor que 1 ms por minuto' ($null -ne $longo.tendencia -and [Math]::Abs($longo.tendencia) -lt 1.0) "($($longo.tendencia) ms por minuto)"
Confere 'fora do ar a fonte nao soa na Sala: nenhum bip antes de ir para o ar' ($longo.antes -eq 0) "($($longo.antes))"
Confere 'cortou para outra fonte: nenhum bip na Sala depois do corte' ($longo.depoisDoCorte -eq 0) "($($longo.depoisDoCorte))"
Confere 'nenhum buraco nem ajuste de uma vez na Sala em 10 minutos' ($longo.buracos -eq 0) "($($longo.buracos))"
Confere 'fechou sozinho' $longo.fechou

# 2) 10 minutos, video de 12 s repetindo: a cada volta o video recomeca noutro ponto do quadro do programa (o dente de serra)
$voltas = Roda 'novo: 10 minutos, video de 12 s repetindo' '' $videoCurto 605
Confere '10 minutos repetindo: pelo menos 450 pares' ($voltas.pares -ge 450) "($($voltas.pares))"
Confere 'CRITERIO DO LIDER (repetindo, todas as fases): todos os pares dentro de 40 ms' (Dentro $voltas) "(de $($voltas.menor) a $($voltas.maior) ms)"
Confere 'CRITERIO DO LIDER (repetindo): tendencia menor que 1 ms por minuto' ($null -ne $voltas.tendencia -and [Math]::Abs($voltas.tendencia) -lt 1.0) "($($voltas.tendencia) ms por minuto)"
Confere 'repetindo: nenhum buraco nem ajuste' ($voltas.buracos -eq 0) "($($voltas.buracos))"

# 3) a lista de Videos poe 35 ms de atraso no som da fonte dela. Aqui a MESMA fonte de video com os mesmos 35 ms
#    (postos pelo controle remoto, nao pela janela Videos): o que esse atraso faz nas saidas.
$com35 = Roda 'novo: com os 35 ms de atraso da lista de Videos' '' $videoCurto 125 35
Confere 'fonte com os 35 ms da lista de Videos (marcados so para a mistura): todos os pares dentro de 40 ms' (Dentro $com35) "(de $($com35.menor) a $($com35.maior) ms; $($com35.pares) pares)"
Diz "  media com os 35 ms marcados: $($com35.media) ms; sem atraso nenhum: $($voltas.media) ms (as saidas fisicas nao aplicam os 35 ms; a gravacao continua aplicando)"

# 3b) o MESMO clarao e bip em MOV com som PCM de 24 bits (camera, e o "Maior qualidade" do REC) e em MP4 com AAC.
#     Os dois repetindo 10 voltas, para passar por todas as fases do quadro do programa.
$pcm = Roda 'novo: MOV com som PCM 24' '' (Join-Path $pasta 'sincronia-30-pcm24.mov') 125
$aac = Roda 'novo: MP4 com som AAC' '' (Join-Path $pasta 'sincronia-30-aac.mp4') 125
foreach ($l in @(Get-Content (Join-Path $Saida 'registro-novoMOV*.txt') -ErrorAction SilentlyContinue | Where-Object { $_ -match 'entrega o som em blocos' } | Select-Object -First 1)) { Diz "  MOV PCM 24: $($l -replace '^[\d:.]+ ', '')" }
Confere 'MOV com PCM 24: todos os pares dentro de 40 ms' ((Dentro $pcm) -and $pcm.pares -ge 90) "(de $($pcm.menor) a $($pcm.maior) ms; media $($pcm.media); $($pcm.pares) pares)"
Confere 'MP4 com AAC: todos os pares dentro de 40 ms' ((Dentro $aac) -and $aac.pares -ge 90) "(de $($aac.menor) a $($aac.maior) ms; media $($aac.media); $($aac.pares) pares)"
Diz "  CONHECIDO (lider, 26/12 16h35: nao e criterio): o som AAC sai $([Math]::Round($aac.media - $pcm.media, 1)) ms depois do PCM do MOV; vem do leitor de midia, antes das saidas"
# o MOV e entregue em blocos de 21 ms (o leitor de MOV corta o PCM em 1024 amostras). Video com som em bloco de 85 ms de verdade: MKV com PCM 24.
$grande = Roda 'novo: MKV com PCM 24 em blocos de 85 ms' '' (Join-Path $pasta 'sincronia-30-pcm24-bloco-grande.mkv') 125
$blocoVisto = "$(@(Get-Content (Join-Path $Saida 'registro-novoMKV*.txt') -ErrorAction SilentlyContinue | Where-Object { $_ -match 'entrega o som em blocos' })[0])" -replace '^[\d:.]+ ', ''
Diz "  $blocoVisto"
Confere 'o video de bloco grande chegou mesmo em blocos de 80 ms ou mais' ($blocoVisto -match 'blocos de (8\d|9\d|1\d\d) ms') "($blocoVisto)"
Confere 'video com som em blocos de 85 ms: todos os pares dentro de 40 ms' ((Dentro $grande) -and $grande.pares -ge 90) "(de $($grande.menor) a $($grande.maior) ms; media $($grande.media); $($grande.pares) pares)"
Confere 'CRITERIO DO LIDER: bloco de 85 ms (MKV) contra bloco de 21 ms (MOV), o mesmo PCM 24: menos de 15 ms entre as medias' ($null -ne $grande.media -and $null -ne $pcm.media -and [Math]::Abs($grande.media - $pcm.media) -lt 15) "($([Math]::Round($grande.media - $pcm.media, 1)) ms)"
Confere 'video com som em blocos de 85 ms: nenhum buraco nem ajuste' ($grande.buracos -eq 0) "($($grande.buracos))"
Confere 'MOV PCM 24 e MP4 AAC: nenhum buraco nem ajuste' (($pcm.buracos + $aac.buracos) -eq 0) "($($pcm.buracos) e $($aac.buracos))"

# 3c) TRANCO: aos 80 s o aparelho de bancada para 130 ms e nao recupera (o som fica 130 ms atrasado de uma vez).
#     Pedido do lider (26/12 15h15): voltar para dentro de 40 ms em ate 3 s, com a emenda de 10 ms (o estalo e medido na 3.14b, com tom).
$tr = Roda 'novo: tranco de 130 ms no aparelho' "SaidasDeBancadaTrancoMs=130`nSaidasDeBancadaTrancoAosS=80`n" $videoLongo 75
Confere 'o tranco de bancada aconteceu (registro) e a medida o enxergou (degrau de 100 ms ou mais)' ($tr.trancoNoRegistro -eq 1 -and (Num $tr.tranco 'degrau') -ge 100) "($($tr.tranco))"
Confere 'depois do tranco, o som volta para dentro de 40 ms da imagem em ate 3 s e fica' ((Num $tr.tranco 'voltou_em_s') -ge 0 -and (Num $tr.tranco 'voltou_em_s') -le 3.0 -and (Num $tr.tranco 'pares_depois') -ge 20) "(voltou em $(Num $tr.tranco 'voltou_em_s') s; depois: de $(Num $tr.tranco 'depois_da_volta_menor') a $(Num $tr.tranco 'depois_da_volta_maior') ms em $(Num $tr.tranco 'pares_depois') pares)"
Confere 'a volta foi UM ajuste de uma vez, sem buraco' ($tr.soAjustes -eq 1 -and $tr.soBuracos -eq 0) "($($tr.soAjustes) ajuste(s), $($tr.soBuracos) buraco(s))"

# 3d) TRAVAMENTO DA LINHA DE DESENHO por 2 s, de proposito, com o video repetindo (passo b do lider, 26/12 16h35).
#     Pergunta: depois do travamento, a IMAGEM da fonte volta ao lugar ou fica atrasada para sempre? E na gravacao?
#     Nao e criterio do nosso som: e a medida que diz de quem e o defeito. O tamanho da fila de quadros da fonte nao e lido
#     (campo interno da libobs, sem funcao publica); o atraso da imagem e medido pela virada do video.
$trava = Roda 'novo: desenho travado 2 s' "SaidasDeBancadaTravarDesenhoAosS=75`n" $videoCurto 110
$nTrava = @(Get-Content (Join-Path $Saida 'registro-novodesenho*.txt') -ErrorAction SilentlyContinue | Where-Object { $_ -match 'TRAVANDO A LINHA DE DESENHO' }).Count
Confere 'o travamento do desenho aconteceu, uma vez (registro)' ($nTrava -eq 1) "($nTrava)"
Diz "  NA SALA: $(@(Get-Content (Join-Path $Saida 'analise-novodesenho*.txt') | Where-Object { $_ -match '^VIRADAS' })[0])"
Diz "  (a lista de cada virada, antes e depois do travamento, esta em analise-novodesenhotravado2s.txt e analise-da-gravacao-novodesenhotravado2s.txt)"

# 4) o caminho antigo, para conferir que a medida enxerga o defeito
$velho = Roda 'antigo: pela mistura do programa' "SaidasPelaMistura=true`n" $videoCurto 64
Confere 'o caminho antigo esta mesmo ligado nesta rodada' ($velho.caminho -match 'caminho ANTIGO')
Confere 'A MEDIDA ENXERGA O DEFEITO: pelo caminho antigo o som fica a mais de 300 ms da imagem' ($velho.pares -ge 30 -and [Math]::Abs($velho.media) -ge 300) "(media $($velho.media) ms; o clarao mais perto de um bip 600 ms atrasado e o SEGUINTE, por isso o sinal)"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
