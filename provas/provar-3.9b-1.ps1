# Prova da tarefa 3.9b-1: motor das rotas de som. Maquina do GitHub, sem aparelho de som.
# Tres tons conhecidos (440, 1000 e 2500 Hz) em tres fontes; gravacao sem perda com as 6 trilhas separadas;
# as rotas sao viradas pelo controle remoto do proprio programa, so neste PC, com senha sorteada na hora.
# Uso: powershell -File provar-3.9b-1.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$tons = [ordered]@{ 'Tom A' = 440; 'Tom B' = 1000; 'Tom C' = 2500 }
$pastaTons = Join-Path $env:TEMP 'bw-tons'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo

function Prepara([int]$rampaMs, [string]$perfil = 'trilhas') {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    # evento de exemplo + uma fonte "antiga": feita antes das rotas, com as trilhas 3 e 6 escolhidas a mao
    & python (Join-Path $pastaTons 'evento.py') (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json') (Join-Path $pastaTons 'tom-a.wav')
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`nRotaSuaveMs=$rampaMs`n", $utf8)
    $comum = "`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n"
    if ($perfil -eq 'trilhas') {
        # gravacao sem perda (PCM de 24 bits) com as 6 trilhas, para medir amostra por amostra
        $ini = "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=63`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n"
    } elseif ($perfil -eq 'simples') {
        # modo simples, gravacao na "mesma qualidade da transmissao" (o caso em que os dois dividiam o som)
        $ini = "[General]`nName=Rotas`n`n[Output]`nMode=Simple`n`n[SimpleOutput]`nRecQuality=Stream`nRecFormat2=mkv`nStreamEncoder=x264`nVBitrate=1500`n"
    } elseif ($perfil -eq 'srt') {
        # modo avancado com SRT, perfil ANTIGO: a soma de chaves da transmissao vale 1 (a mistura da Gravacao); 6 trilhas sem perda
        $ini = "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nStreamMultiTrackAudioMixes=1`nRecType=Standard`nRecFormat2=mkv`nRecTracks=63`nEncoder=obs_x264`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n"
    } else {
        # modo avancado, perfil ANTIGO: transmissao escolhida na trilha 1; gravacao usando o codificador da transmissao
        $ini = "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nTrackIndex=1`nRecType=Standard`nRecFormat2=mkv`nEncoder=obs_x264`nRecEncoder=none`n"
    }
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), $ini + $comum, $utf8)
    # receptor local: so nesta maquina; a "chave" e a palavra teste, nao e segredo
    $servico = if ($perfil -eq 'srt') { '{"type":"rtmp_custom","settings":{"server":"srt://127.0.0.1:9710","key":"","use_auth":false}}' } else { '{"type":"rtmp_custom","settings":{"server":"rtmp://127.0.0.1:1935/live","key":"teste","use_auth":false}}' }
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\service.json'), $servico, $utf8)
    $cfg = @{ first_load = $false; server_enabled = $true; server_port = 4455; alerts_enabled = $false; auth_required = $true; server_password = $senha } | ConvertTo-Json
    [System.IO.File]::WriteAllText((Join-Path $appBW 'plugin_config\obs-websocket\config.json'), $cfg, $utf8)
}
function Registro { $l = Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1; Get-Content $l.FullName -Encoding UTF8 }
function Abre { $p = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; return $p }
function Fecha($p) { $p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(25000)) { $p.Refresh(); Diz "  (nao fechou sozinho em 25 s; janela da frente: '$($p.MainWindowTitle)'; encerrado a forca)"; try { Stop-Process -Id $p.Id -Force } catch {}; return $false }; return $true }

# ---------- controle remoto (obs-websocket 5), so em 127.0.0.1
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
$script:n = 0
function Pede([string]$tipo, $dados) {
    $script:n++; $d = @{ requestType = $tipo; requestId = "p$($script:n)" }; if ($dados) { $d.requestData = $dados }
    Manda @{ op = 6; d = $d }
    for ($k = 0; $k -lt 20; $k++) { $r = Recebe; if ($r.op -eq 7 -and $r.d.requestId -eq "p$($script:n)") { if (-not $r.d.requestStatus.result) { Diz "  (pedido $tipo recusado: $($r.d.requestStatus.comment))" }; return $r.d } }
    throw "sem resposta para $tipo"
}
function Trilhas([string]$fonte) { $r = Pede 'GetInputAudioTracks' @{ inputName = $fonte }; if (-not $r.requestStatus.result) { return 'ERRO' }; return (1..6 | ForEach-Object { if ($r.responseData.inputAudioTracks."$_") { $_ } }) -join ',' }
function Vira([string]$fonte, [int]$mistura, [bool]$ligar) {
    $r = Pede 'SetInputAudioTracks' @{ inputName = $fonte; inputAudioTracks = @{ "$mistura" = $ligar } }
    if (-not $r.requestStatus.result) { $script:recusados++ }
    $script:eventos += , @{ t = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3); fonte = $fonte; mistura = $mistura; ligar = $ligar }
}

Diz "=== PROVA 3.9b-1 (motor das rotas de som) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: os tons vem de arquivos e a conferencia e feita na gravacao"

# ---------- tons
New-Item $pastaTons -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0), ('tom-c', 2500.0)):
    t = np.arange(48000 * 240) / 48000.0
    x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pastaTons 'tons.py'), $py, $utf8)
& python (Join-Path $pastaTons 'tons.py') $pastaTons
$py2 = @"
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
cena = [x for x in d['sources'] if x['name'] == 'Notebook do palco'][0]
item = json.loads(json.dumps(cena['settings']['items'][0])); item['name'] = 'Tom antigo'; item['id'] = 2
cena['settings']['items'].append(item); cena['settings']['id_counter'] = 2
d['sources'].insert(0, {'name': 'Tom antigo', 'id': 'ffmpeg_source', 'versioned_id': 'ffmpeg_source',
    'settings': {'local_file': sys.argv[3], 'is_local_file': True, 'looping': True}, 'mixers': 36, 'sync': 0, 'flags': 0, 'volume': 1.0, 'balance': 0.5,
    'enabled': True, 'muted': False, 'push-to-mute': False, 'push-to-mute-delay': 0, 'push-to-talk': False, 'push-to-talk-delay': 0,
    'hotkeys': {}, 'deinterlace_mode': 0, 'deinterlace_field_order': 0, 'monitoring_type': 0, 'private_settings': {}})
json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
"@
[System.IO.File]::WriteAllText((Join-Path $pastaTons 'evento.py'), $py2, $utf8)
Confere 'tres arquivos de tom criados (440, 1000 e 2500 Hz, 4 minutos, -12 dB)' (@(Get-ChildItem $pastaTons -Filter *.wav).Count -eq 3)
$arquivos = @{ 'Tom A' = 'tom-a.wav'; 'Tom B' = 'tom-b.wav'; 'Tom C' = 'tom-c.wav' }
$medidas = @{}

foreach ($rodada in @(@{ nome = 'rampa'; ms = 15 }, @{ nome = 'seco'; ms = 0 })) {
    $rot = $rodada.nome
    Diz "--- rodada '$rot': RotaSuaveMs=$($rodada.ms)"
    Prepara $rodada.ms
    $pb = Abre
    Start-Sleep 25
    Confere "[$rot] controle remoto ligou em 127.0.0.1 com senha" (Liga)
    $reg = Registro
    $lin = @($reg | Where-Object { $_ -match '\[BW rotas\] motor ligado; subida e descida de (\d+) ms' })
    Confere "[$rot] motor das rotas ligado com $($rodada.ms) ms" ($lin.Count -eq 1 -and $lin[0] -match "de $($rodada.ms) ms")
    # fontes novas: so Gravacao e Transmissao; som do PC inteiro: nada
    $script:recusados = 0
    $cena = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
    Confere "[$rot] abriu o evento de exemplo (cena 'Palco aberto')" ($cena -eq 'Palco aberto') "($cena)"
    foreach ($t in $tons.Keys) { $r = Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = $t; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pastaTons $arquivos[$t]); is_local_file = $true; looping = $true }; sceneItemEnabled = $true }; if (-not $r.requestStatus.result) { $script:recusados++ } }
    # a mesa trabalha com previa e programa: os tons entram numa cena fora do ar e vao ao ar com um corte
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 6
    $cena = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
    Confere "[$rot] a cena com os tres tons esta no ar" ($cena -eq 'Plateia') "($cena)"
    if ($rot -eq 'rampa') {
        foreach ($t in $tons.Keys) { $tr = Trilhas $t; Confere "fonte nova '$t' entra so em Gravacao e Transmissao (misturas 1 e 2)" ($tr -eq '1,2') "($tr)" }
        $trPc = Trilhas 'Som do computador'; Confere "captura do som do PC inteiro ('Som do computador'): nada ligado por padrao" ($trPc -eq '') "($trPc)"
        $trMesa = Trilhas 'Mesa de som'; Confere "entrada de som comum ('Mesa de som'): Gravacao e Transmissao" ($trMesa -eq '1,2') "($trMesa)"
        $trAnt = Trilhas 'Tom antigo'; $linAnt = @(Registro | Where-Object { $_ -match "\[BW rotas\] fonte 'Tom antigo' ja tinha rotas escolhidas \(0x24\): mantidas" })
        Confere "fonte de evento antigo com trilhas escolhidas a mao (3 e 6): ficam como estavam" ($trAnt -eq '3,6' -and $linAnt.Count -eq 1) "($trAnt; $($linAnt.Count) linha no registro)"
        Registro | Where-Object { $_ -match '\[BW rotas\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
    }
    $inicial = @{}; foreach ($t in $tons.Keys) { $inicial[$t] = @{}; $lig = (Trilhas $t) -split ','; foreach ($m in 1..6) { $inicial[$t]["$m"] = ($lig -contains "$m") } }
    $script:eventos = @()
    $r = Pede 'StartRecord' $null; $script:t0 = Get-Date
    Start-Sleep 4
    # 12 viradas do Tom B na mistura 5 (Fone), onde so ele entra: e ai que se mede o salto e o tempo
    for ($k = 0; $k -lt 6; $k++) { Vira 'Tom B' 5 $true; Start-Sleep -Milliseconds 700; Vira 'Tom B' 5 $false; Start-Sleep -Milliseconds 700 }
    Vira 'Tom A' 1 $false; Start-Sleep 3; Vira 'Tom A' 1 $true; Start-Sleep 3
    Vira 'Tom B' 2 $false; Start-Sleep 3; Vira 'Tom B' 2 $true; Start-Sleep 3
    Vira 'Tom C' 4 $true; Start-Sleep 3; Vira 'Tom C' 4 $false; Start-Sleep 3
    $fim = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3)
    Confere "[$rot] todos os comandos de rota foram aceitos" ($script:recusados -eq 0) "($($script:recusados) recusados)"
    # correcao 4: rota desligada com a fonte calada nao pode vazar a descida quando o som volta
    $v = @{}
    Pede 'SetInputAudioTracks' @{ inputName = 'Tom C'; inputAudioTracks = @{ '6' = $true } } | Out-Null
    $v.liga = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3); Start-Sleep 3
    $r = Pede 'TriggerMediaInputAction' @{ inputName = 'Tom C'; mediaAction = 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE' }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $v.pausa = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3); Start-Sleep -Milliseconds 1500
    Pede 'SetInputAudioTracks' @{ inputName = 'Tom C'; inputAudioTracks = @{ '6' = $false } } | Out-Null
    $v.desliga = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3); Start-Sleep -Milliseconds 1500
    $r = Pede 'TriggerMediaInputAction' @{ inputName = 'Tom C'; mediaAction = 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY' }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $v.volta = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3); Start-Sleep 4
    $v.fim = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3)
    Confere "[$rot] comandos de parar e voltar a fonte aceitos" ($script:recusados -eq 0) "($($script:recusados) recusados)"
    $r = Pede 'StopRecord' $null
    $grav = $r.responseData.outputPath
    Start-Sleep 4
    Confere "[$rot] gravacao feita" ([bool]$grav -and (Test-Path $grav) -and (Get-Item $grav).Length -gt 1MB) "($([IO.Path]::GetFileName($grav)), $([math]::Round((Get-Item $grav).Length / 1MB, 1)) MB)"
    if ($rot -eq 'rampa') {
        # para a prova de que salva com o evento: um desenho de rotas diferente do padrao
        Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '2' = $false; '6' = $true } } | Out-Null
        Start-Sleep 1
    }
    try { $script:ws.Dispose() } catch {}
    $ok = Fecha $pb
    Confere "[$rot] fechou sozinho" $ok
    Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-$rot.txt" -Encoding UTF8
    $ej = Join-Path $Saida "eventos-$rot.json"
    [System.IO.File]::WriteAllText($ej, (@{ eventos = $script:eventos; inicial = $inicial; fim = $fim; calada = $v } | ConvertTo-Json -Depth 6), $utf8)
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-rotas.py') $grav $ej $rot 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    $mj = $ej -replace '\.json$', '-medidas.json'
    if (Test-Path $mj) { $medidas[$rot] = Get-Content $mj -Raw | ConvertFrom-Json }
    Remove-Item $grav -Force -ErrorAction SilentlyContinue

    if ($rot -eq 'rampa') {
        Diz "--- salva com o evento: abre de novo e confere as rotas"
        $pb = Abre; Start-Sleep 25
        if (Liga) {
            $tr = Trilhas 'Tom A'; Confere "ao abrir de novo, as rotas do Tom A voltaram como ficaram (1 e 6; a 2 desligada)" ($tr -eq '1,6') "($tr)"
            $tr = Trilhas 'Tom B'; Confere "e as do Tom B tambem (1 e 2)" ($tr -eq '1,2') "($tr)"
            $novas = @(Registro | Where-Object { $_ -match "\[BW rotas\] fonte nova" })
            Confere 'fonte que a mesa ja conhece nao volta para as rotas de fonte nova' ($novas.Count -eq 0) "($($novas.Count) linhas de fonte nova)"
            try { $script:ws.Dispose() } catch {}
        } else { Confere 'controle remoto na segunda abertura' $false }
        $ok = Fecha $pb
    }
}

# ---------- correcao 1: a transmissao sai da mistura Transmissao e a gravacao da mistura Gravacao
foreach ($rodada in @(@{ nome = 'simples, transmissao antes'; perfil = 'simples'; ordem = 'T' }, @{ nome = 'simples, gravacao antes'; perfil = 'simples'; ordem = 'G' }, @{ nome = 'avancado, perfil antigo'; perfil = 'avancado'; ordem = 'T' })) {
    $rot = $rodada.nome
    Diz "--- transmissao para um receptor local, gravando junto: $rot"
    Prepara 15 $rodada.perfil
    $npy = Join-Path $env:TEMP 'bw-fluxo.npy'; Remove-Item $npy -Force -ErrorAction SilentlyContinue
    $pb = Abre
    Start-Sleep 25
    if (-not (Liga)) { Confere "[$rot] controle remoto ligou" $false; try { Stop-Process -Id $pb.Id -Force } catch {}; continue }
    $script:recusados = 0
    foreach ($t in $tons.Keys) { $r = Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = $t; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pastaTons $arquivos[$t]); is_local_file = $true; looping = $true }; sceneItemEnabled = $true }; if (-not $r.requestStatus.result) { $script:recusados++ } }
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 4
    # Tom A so na Gravacao; Tom B so na Transmissao; Tom C nas duas
    $r = Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '2' = $false } }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $r = Pede 'SetInputAudioTracks' @{ inputName = 'Tom B'; inputAudioTracks = @{ '1' = $false } }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $ta = Trilhas 'Tom A'; $tb = Trilhas 'Tom B'; $tc = Trilhas 'Tom C'
    Confere "[$rot] rotas postas: Tom A so Gravacao, Tom B so Transmissao, Tom C nas duas" ($ta -eq '1' -and $tb -eq '2' -and $tc -eq '1,2' -and $script:recusados -eq 0) "($ta | $tb | $tc)"
    $rx = Start-Process python -ArgumentList "`"$(Join-Path $PSScriptRoot 'receber-transmissao.py')`" `"$npy`"" -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $env:TEMP 'bw-rx.txt') -RedirectStandardError (Join-Path $env:TEMP 'bw-rx-erro.txt')
    Start-Sleep 5
    if ($rodada.ordem -eq 'T') {
        Pede 'StartStream' $null | Out-Null; Start-Sleep 7
        $noAr = (Pede 'GetStreamStatus' $null).responseData.outputActive
        Pede 'StartRecord' $null | Out-Null; Start-Sleep 14
    } else {
        Pede 'StartRecord' $null | Out-Null; Start-Sleep 5
        Pede 'StartStream' $null | Out-Null; Start-Sleep 14
        $noAr = (Pede 'GetStreamStatus' $null).responseData.outputActive
    }
    Confere "[$rot] transmissao no ar para o receptor local" ([bool]$noAr)
    if ($rodada.ordem -eq 'T') {
        $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 3
        Pede 'StopStream' $null | Out-Null
    } else {
        Pede 'StopStream' $null | Out-Null; Start-Sleep 3
        $grav = (Pede 'StopRecord' $null).responseData.outputPath
    }
    # fechar com a gravacao ainda terminando faz o programa perguntar "tem saida ativa, quer mesmo sair?": espera acabar
    Start-Sleep 5
    $rec = (Pede 'GetRecordStatus' $null).responseData.outputActive; $str = (Pede 'GetStreamStatus' $null).responseData.outputActive
    Confere "[$rot] gravacao e transmissao pararam de verdade antes de fechar" (-not $rec -and -not $str) "(gravando: $rec; transmitindo: $str)"
    if (-not $rx.WaitForExit(40000)) { Diz '  (o receptor nao terminou em 40 s; encerrado)'; try { Stop-Process -Id $rx.Id -Force } catch {} }
    Get-Content (Join-Path $env:TEMP 'bw-rx.txt') -ErrorAction SilentlyContinue | ForEach-Object { Diz "    $_" }
    try { $script:ws.Dispose() } catch {}
    $ok = Fecha $pb
    Confere "[$rot] fechou sozinho" $ok
    $marca = $rot -replace '[^a-z]', '-'
    Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-$marca.txt" -Encoding UTF8
    if ($grav -and (Test-Path $grav) -and (Test-Path $npy)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-transmissao.py') $grav $npy $rot 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere "[$rot] gravacao e transmissao recebida existem para comparar" $false }
    if ($rodada.perfil -eq 'avancado') {
        $iniDepois = Get-Content (Join-Path $appBW 'basic\profiles\Rotas\basic.ini') -Raw
        Confere "[$rot] o perfil antigo (transmissao na trilha 1) passou para a trilha 2" ($iniDepois -match '(?m)^TrackIndex=2\s*$' -and $iniDepois -match 'BWTransmissaoNaMistura2=true')
    }
}

# ---------- SRT no modo avancado (falta apontada pelo lider): o receptor e o proprio programa
$rot = 'avancado com SRT, perfil antigo'
Diz "--- transmissao SRT para um receptor local (uma fonte do proprio programa, que so entra na 6a trilha da gravacao): $rot"
Prepara 15 'srt'
$pb = Abre
Start-Sleep 25
if (Liga) {
    $script:recusados = 0
    foreach ($t in $tons.Keys) { $r = Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = $t; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pastaTons $arquivos[$t]); is_local_file = $true; looping = $true }; sceneItemEnabled = $true }; if (-not $r.requestStatus.result) { $script:recusados++ } }
    $r = Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Retorno SRT'; inputKind = 'ffmpeg_source'; inputSettings = @{ is_local_file = $false; input = 'srt://127.0.0.1:9710?mode=listener'; input_format = 'mpegts'; restart_on_activate = $false; reconnect_delay_sec = 2; clear_on_media_end = $false }; sceneItemEnabled = $true }; if (-not $r.requestStatus.result) { $script:recusados++ }
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 4
    $r = Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '2' = $false } }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $r = Pede 'SetInputAudioTracks' @{ inputName = 'Tom B'; inputAudioTracks = @{ '1' = $false } }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $r = Pede 'SetInputAudioTracks' @{ inputName = 'Retorno SRT'; inputAudioTracks = @{ '1' = $false; '2' = $false; '6' = $true } }; if (-not $r.requestStatus.result) { $script:recusados++ }
    $ta = Trilhas 'Tom A'; $tb = Trilhas 'Tom B'; $tc = Trilhas 'Tom C'; $tr = Trilhas 'Retorno SRT'
    Confere "[$rot] rotas postas: Tom A so Gravacao, Tom B so Transmissao, Tom C nas duas, retorno so na 6a trilha" ($ta -eq '1' -and $tb -eq '2' -and $tc -eq '1,2' -and $tr -eq '6' -and $script:recusados -eq 0) "($ta | $tb | $tc | $tr)"
    Pede 'StartRecord' $null | Out-Null; Start-Sleep 3
    $noAr = $false
    for ($vez = 1; $vez -le 3 -and -not $noAr; $vez++) { Pede 'StartStream' $null | Out-Null; Start-Sleep 8; $noAr = [bool](Pede 'GetStreamStatus' $null).responseData.outputActive }
    Confere "[$rot] transmissao SRT no ar para o receptor local" $noAr "(tentativas: $($vez - 1))"
    Start-Sleep 22
    $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 2
    Pede 'StopStream' $null | Out-Null
    Start-Sleep 6
    $rec = (Pede 'GetRecordStatus' $null).responseData.outputActive; $str = (Pede 'GetStreamStatus' $null).responseData.outputActive
    Confere "[$rot] gravacao e transmissao pararam de verdade antes de fechar" (-not $rec -and -not $str) "(gravando: $rec; transmitindo: $str)"
    try { $script:ws.Dispose() } catch {}
    $ok = Fecha $pb
    Confere "[$rot] fechou sozinho" $ok
    Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-srt.txt" -Encoding UTF8
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-transmissao.py') $grav 'trilha6' $rot 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere "[$rot] gravacao existe para comparar" $false }
    $iniDepois = Get-Content (Join-Path $appBW 'basic\profiles\Rotas\basic.ini') -Raw
    Confere "[$rot] o perfil antigo (soma de chaves 1) passou para 2, so a mistura Transmissao" ($iniDepois -match '(?m)^StreamMultiTrackAudioMixes=2\s*$')
} else { Confere "[$rot] controle remoto ligou" $false; try { Stop-Process -Id $pb.Id -Force } catch {} }

# ---------- comparacao: com rampa e com corte seco
Diz "--- comparacao do salto entre amostras ao ligar e desligar"
$r = $medidas['rampa']; $s = $medidas['seco']
if ($r -and $s -and $r.saltos.Count -and $s.saltos.Count) {
    $piorR = ($r.saltos | Measure-Object -Maximum).Maximum; $piorS = ($s.saltos | Measure-Object -Maximum).Maximum
    $medS = ($s.saltos | Sort-Object)[[int]($s.saltos.Count / 2)]
    Diz ("  com rampa: pior salto {0:n2}x a onda parada; corte seco: pior {1:n2}x, mediana {2:n2}x" -f $piorR, $piorS, $medS)
    Confere 'com rampa as 12 viradas foram achadas na gravacao' ($r.viradas -eq 12) "($($r.viradas))"
    Confere 'com rampa, nenhum salto maior que o da propria onda (ate 1,10x)' ($piorR -le 1.10) ("({0:n2}x)" -f $piorR)
    Confere 'corte seco, para comparar: da salto de verdade (pior acima de 2x)' ($piorS -gt 2.0) ("({0:n2}x)" -f $piorS)
    $tmin = ($r.tempos | Measure-Object -Minimum).Minimum; $tmax = ($r.tempos | Measure-Object -Maximum).Maximum
    Confere 'subida e descida entre 10 e 20 ms (medida de 2% a 98%)' ($r.tempos.Count -ge 10 -and $tmin -ge 10.0 -and $tmax -le 20.0) ("(de {0:n1} a {1:n1} ms em {2} viradas)" -f $tmin, $tmax, $r.tempos.Count)
} else { Confere 'medidas das duas rodadas disponiveis' $false }

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
