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
& python -W ignore (Join-Path $PSScriptRoot 'gerar-videos.py') ($pasta -replace '\\', '/') 'longa' | Out-Null
$videoCurto = Join-Path $pasta 'sincronia-30.mkv'          # 12 s, repetindo: a cada volta a imagem cai num ponto diferente do quadro do programa
$videoLongo = Join-Path $pasta 'sincronia-30-longa.mkv'    # 80 s sem repetir: uma fase so, para ver se a diferenca cresce
$video = $videoLongo
$arqClaroes = Join-Path $pasta 'claroes.txt'
$arqBips = "$arqSala.bips.txt"
Confere 'video de prova gerado (um clarao e um bip no mesmo instante, a cada segundo)' (Test-Path $video)

function Horas([string]$arq) { if (-not (Test-Path $arq)) { return @() }; return @(Get-Content $arq | Where-Object { $_ -match '^\d+$' } | ForEach-Object { [double]$_ / 1e6 }) }
# para cada bip, o clarao mais perto: diferenca em ms (positivo = o som saiu DEPOIS da imagem)
function Diferencas($bips, $claroes) {
    $d = New-Object System.Collections.Generic.List[double]
    foreach ($b in $bips) {
        $melhor = $null
        foreach ($c in $claroes) { $x = $b - $c; if ($null -eq $melhor -or [Math]::Abs($x) -lt [Math]::Abs($melhor)) { $melhor = $x } }
        if ($null -ne $melhor -and [Math]::Abs($melhor) -le 500) { $d.Add([Math]::Round($melhor, 1)) }
    }
    return $d
}
function Media($l) { if (-not $l -or $l.Count -eq 0) { return 0 }; return [Math]::Round((($l | Measure-Object -Average).Average), 1) }

function Roda([string]$nome, [string]$mais, [string]$video = $videoLongo, [int]$atrasoDaFonteMs = 0) {
    Diz "--- $nome"
    Remove-Item $arqSala, $arqClaroes, $arqBips -Force -ErrorAction SilentlyContinue
    Prepara ("SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`nSaidasDeBancadaClaroes=$arqClaroes`nSaidasDeBancadaReservaMs=600`n" + $mais)
    $pb = Abre; Start-Sleep 25
    $ligou = Liga
    # cena so com o video de prova, esticado na tela inteira (o clarao tem de clarear a imagem toda)
    Pede 'CreateScene' @{ sceneName = 'Sinc' } | Out-Null
    $criada = Pede 'CreateInput' @{ sceneName = 'Sinc'; inputName = 'Sincronia'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ($video -replace '\\', '/'); is_local_file = $true; looping = $true; restart_on_activate = $false } }
    Pede 'SetSceneItemTransform' @{ sceneName = 'Sinc'; sceneItemId = [int]$criada.responseData.sceneItemId; sceneItemTransform = @{ boundsType = 'OBS_BOUNDS_STRETCH'; boundsWidth = 1280; boundsHeight = 720; boundsAlignment = 0 } } | Out-Null
    if ($atrasoDaFonteMs -gt 0) { Pede 'SetInputAudioSyncOffset' @{ inputName = 'Sincronia'; inputAudioSyncOffset = $atrasoDaFonteMs } | Out-Null }
    Pede 'SetInputAudioTracks' @{ inputName = 'Sincronia'; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null
    Start-Sleep 14
    $reserva = 0
    foreach ($l in (Registro)) { if ($l -match 'total audio buffering is now (\d+) milliseconds') { $reserva = [Math]::Max($reserva, [int]$Matches[1]) } }
    $antes = (Horas $arqBips).Count
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Sinc' } | Out-Null
    Start-Sleep 64
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 2
    $noCorte = (Horas $arqBips).Count
    Start-Sleep 6
    $depois = (Horas $arqBips).Count
    try { $script:ws.Dispose() } catch {}
    $fechou = Fecha $pb
    $reg = Registro
    $reg | Set-Content (Join-Path $Saida "registro-$($nome -replace '[^a-z0-9]', '').txt") -Encoding UTF8
    Copy-Item $arqClaroes (Join-Path $Saida "claroes-$($nome -replace '[^a-z0-9]', '').txt") -ErrorAction SilentlyContinue
    Copy-Item $arqBips (Join-Path $Saida "bips-$($nome -replace '[^a-z0-9]', '').txt") -ErrorAction SilentlyContinue
    $bips = @(Horas $arqBips); $claroes = @(Horas $arqClaroes)
    $bipsNoAr = @($bips | Select-Object -Skip $antes -First ($noCorte - $antes))
    $dif = Diferencas $bipsNoAr $claroes
    $ord = @($dif | Sort-Object)
    return @{
        ligou = $ligou; fechou = $fechou; reserva = $reserva; claroes = $claroes.Count; bips = $bipsNoAr.Count; antes = $antes; depoisDoCorte = ($depois - $noCorte)
        dif = $dif; menor = $(if ($ord.Count) { $ord[0] } else { 0 }); maior = $(if ($ord.Count) { $ord[-1] } else { 0 }); mediana = $(if ($ord.Count) { $ord[[int]($ord.Count / 2)] } else { 0 })
        primeiros = (Media @($dif | Select-Object -First 5)); ultimos = (Media @($dif | Select-Object -Last 5)); media = (Media $dif)
        buracos = @($reg | Where-Object { $_ -match '\[BW saidas\] Sala: (BURACO|AJUSTE)' }).Count
        caminho = "$(@($reg | Where-Object { $_ -match '\[BW saidas\] Sala: (som tirado direto de cada fonte|caminho ANTIGO)' })[0])" -replace '^[\d:.]+ ', ''
        resumo = "$(@($reg | Where-Object { $_ -match '\[BW saidas\] Sala: atraso da saida' })[-1])" -replace '^[\d:.]+ ', ''
    }
}

$novo = Roda 'caminho novo, video de 80 s sem repetir' ''
Diz "  $($novo.caminho)"
Diz "  reserva da mistura do programa, forcada: $($novo.reserva) ms; claroes anotados: $($novo.claroes); bips no ar: $($novo.bips)"
Diz "  som menos imagem, em ms (positivo = som depois): menor $($novo.menor); mediana $($novo.mediana); maior $($novo.maior); media dos 5 primeiros $($novo.primeiros); dos 5 ultimos $($novo.ultimos)"
Diz "  todas: $($novo.dif -join ' ')"
Diz "  $($novo.resumo)"
Confere 'controle remoto da prova ligou' $novo.ligou
Confere 'a saida da Sala esta no caminho novo (som direto de cada fonte)' ($novo.caminho -match 'som tirado direto de cada fonte')
Confere 'a reserva da mistura do programa cresceu a 550 ms ou mais (o defeito do PC do dono, de proposito)' ($novo.reserva -ge 550) "($($novo.reserva) ms)"
Confere 'pelo menos 50 bips medidos em 64 s no ar' ($novo.bips -ge 50 -and $novo.dif.Count -ge 50) "($($novo.bips) bips; $($novo.dif.Count) com clarao por perto)"
Confere 'ALVO DO LIDER: em todos os bips o som esta a no maximo 40 ms da imagem' ($novo.dif.Count -ge 50 -and [Math]::Abs($novo.menor) -le 40 -and [Math]::Abs($novo.maior) -le 40) "(de $($novo.menor) a $($novo.maior) ms)"
Confere 'a diferenca NAO cresce com o tempo (5 ultimos contra 5 primeiros: ate 5 ms; do menor ao maior: ate 8 ms)' ($novo.dif.Count -ge 50 -and [Math]::Abs($novo.ultimos - $novo.primeiros) -le 5 -and ($novo.maior - $novo.menor) -le 8) "($($novo.primeiros) -> $($novo.ultimos) ms; espalhamento $([Math]::Round($novo.maior - $novo.menor, 1)) ms)"
Confere 'fora do ar a fonte nao soa na Sala: nenhum bip antes de ir para o ar' ($novo.antes -eq 0) "($($novo.antes))"
Confere 'cortou para outra fonte: nenhum bip na Sala depois do corte (o video continuava tocando fora do ar)' ($novo.depoisDoCorte -eq 0) "($($novo.depoisDoCorte))"
Confere 'nenhum buraco nem ajuste de uma vez na Sala' ($novo.buracos -eq 0) "($($novo.buracos))"
Confere 'fechou sozinho' $novo.fechou

# o mesmo video de 12 s repetindo: a cada volta a imagem cai noutro ponto do quadro do programa (a imagem so muda de 33 em 33 ms).
# Serve para ver a faixa inteira em que a diferenca pode cair, e nao so a sorte de uma rodada.
$voltas = Roda 'caminho novo, video de 12 s repetindo (varias fases da imagem)' '' $videoCurto 0
Diz "  som menos imagem: menor $($voltas.menor); mediana $($voltas.mediana); maior $($voltas.maior); media $($voltas.media)"
Diz "  todas: $($voltas.dif -join ' ')"
Confere 'fonte solta, todas as fases: o som fica a no maximo 40 ms da imagem' ($voltas.dif.Count -ge 45 -and [Math]::Abs($voltas.menor) -le 40 -and [Math]::Abs($voltas.maior) -le 40) "(de $($voltas.menor) a $($voltas.maior) ms; $($voltas.dif.Count) bips)"
Confere 'fonte solta repetindo: nenhum buraco nem ajuste' ($voltas.buracos -eq 0) "($($voltas.buracos))"

# a lista de Videos poe 35 ms de atraso no som da fonte dela (acerto feito para a gravacao). Aqui a MESMA fonte de video
# com os mesmos 35 ms (posta pelo controle remoto, nao pela janela Videos): mede o que esse atraso faz nas saidas.
$com35 = Roda 'caminho novo, a mesma fonte com os 35 ms de atraso que a lista de Videos usa' '' $videoCurto 35
Diz "  som menos imagem: menor $($com35.menor); mediana $($com35.mediana); maior $($com35.maior); media $($com35.media)"
Diz "  todas: $($com35.dif -join ' ')"
Confere 'com os 35 ms da lista de Videos: o som fica a no maximo 40 ms da imagem' ($com35.dif.Count -ge 45 -and [Math]::Abs($com35.menor) -le 40 -and [Math]::Abs($com35.maior) -le 40) "(de $($com35.menor) a $($com35.maior) ms; $($com35.dif.Count) bips)"
Diz "  o atraso de 35 ms deslocou a media em $([Math]::Round($com35.media - $voltas.media, 1)) ms (esperado: perto de +35)"

$velho = Roda 'caminho antigo (pela mistura), para conferir a medida' "SaidasPelaMistura=true`n"
Diz "  $($velho.caminho)"
Diz "  reserva forcada: $($velho.reserva) ms; bips no ar: $($velho.bips)"
Diz "  som menos imagem (o clarao mais perto; com 600 ms de atraso o mais perto e o SEGUINTE, e a conta da uns -400): menor $($velho.menor); mediana $($velho.mediana); maior $($velho.maior)"
Confere 'o caminho antigo esta mesmo ligado nesta rodada' ($velho.caminho -match 'caminho ANTIGO')
Confere 'A MEDIDA ENXERGA O DEFEITO: pelo caminho antigo o som fica a mais de 300 ms da imagem' ($velho.dif.Count -ge 30 -and [Math]::Abs($velho.mediana) -ge 300) "(mediana $($velho.mediana) ms)"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
