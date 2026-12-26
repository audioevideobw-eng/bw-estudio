# Prova da tarefa 3.9b-2: cada mistura num aparelho. Maquina do GitHub, SEM aparelho de som.
# O que da para provar aqui: o som certo chega a cada saida (por um "aparelho de bancada" que grava em arquivo),
# igual a trilha da mesma mistura, e um aparelho que nao existe nao derruba o programa nem as outras saidas.
# O que NAO da: aparelho de verdade, tirar e por o cabo, atraso real. Para isso ha o roteiro do PC do dono.
# Uso: powershell -File provar-3.9b-2.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`n$saidas", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=63`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n", $utf8)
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

Diz "=== PROVA 3.9b-2 (cada mistura num aparelho) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: as saidas vao para arquivos de bancada e uma delas para um aparelho que nao existe"
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0), ('tom-c', 2500.0)):
    t = np.arange(48000 * 240) / 48000.0
    x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'tons.py'), $py, $utf8)
& python (Join-Path $pasta 'tons.py') $pasta

# ---------- 1. de fabrica: nenhuma saida escolhida, nada roda
Diz "--- 1. de fabrica"
Prepara ''
$pb = Abre; Start-Sleep 22
$reg = Registro
$lin = @($reg | Where-Object { $_ -match '\[BW saidas\] motor ligado; (\d+) de 3 saidas com aparelho escolhido.*mostra (\d+) aparelhos' })
$aparelhos = if ($lin.Count -eq 1 -and $lin[0] -match 'mostra (\d+) aparelhos') { [int]$Matches[1] } else { -1 }
Confere 'de fabrica: motor das saidas ligado, 0 de 3 saidas escolhidas' ($lin.Count -eq 1 -and $lin[0] -match 'ligado; 0 de 3')
Diz "  aparelhos de saida de som que o Windows desta maquina mostra: $aparelhos"
$ok = Fecha $pb; Confere 'de fabrica: fechou sozinho' $ok

# ---------- 2. Sala e Fone em arquivos de bancada, Telao num aparelho que nao existe; grava as 6 trilhas junto
Diz "--- 2. tres saidas: Sala e Fone tocando (em arquivo de bancada), Telao num aparelho que nao existe"
Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$($arqSala -replace '\\','/')`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`nSaidaTelao=$naoExiste`n"
$pb = Abre; Start-Sleep 25
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0
foreach ($t in $tons.Keys) { Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = $t; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta $tons[$t]); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null }
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
Start-Sleep 4
# Tom A so na Sala (4); Tom B so no Fone (5); Tom C na Sala (4) e no Telao (6). Nenhum na Gravacao nem na Transmissao.
Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '1' = $false; '2' = $false; '4' = $true } } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom B'; inputAudioTracks = @{ '1' = $false; '2' = $false; '5' = $true } } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom C'; inputAudioTracks = @{ '1' = $false; '2' = $false; '4' = $true; '6' = $true } } | Out-Null
$ta = Trilhas 'Tom A'; $tb = Trilhas 'Tom B'; $tc = Trilhas 'Tom C'
Confere 'rotas postas: Tom A so Sala, Tom B so Fone, Tom C na Sala e no Telao' ($ta -eq '4' -and $tb -eq '5' -and $tc -eq '4,6' -and $script:recusados -eq 0) "($ta | $tb | $tc)"
Pede 'StartRecord' $null | Out-Null
Start-Sleep 30
$gravando = (Pede 'GetRecordStatus' $null).responseData.outputActive
Confere 'com um aparelho que nao existe, o programa continua gravando depois de 30 s' ([bool]$gravando)
$vivo = -not $pb.HasExited
Confere 'e continua aberto e respondendo' $vivo
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho com as tres saidas ligadas' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-saidas.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW saidas\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'registro: Sala e Fone saindo' (@($reg | Where-Object { $_ -match '\[BW saidas\] (Sala|Fone): saindo para um arquivo de bancada' }).Count -eq 2)
Confere 'registro: Telao avisa uma vez que nao achou o aparelho e segue procurando' (@($reg | Where-Object { $_ -match '\[BW saidas\] Telao: aparelho nao encontrado; procurando de novo' }).Count -eq 1)
$atrasos = @($reg | Where-Object { $_ -match '\[BW saidas\] (Sala|Fone): atraso da saida (\d+) ms .*a mistura chega (\d+) ms depois.*; (\d+) ajustes de fila' })
Confere 'registro: atraso anotado para Sala e Fone ao fechar' ($atrasos.Count -eq 2)
$ajustes = 0; foreach ($l in $atrasos) { if ($l -match '; (\d+) ajustes de fila') { $ajustes += [int]$Matches[1] } }
Confere 'nenhum ajuste de fila (nenhum pedaco de som jogado fora) em 30 s' ($atrasos.Count -eq 2 -and $ajustes -eq 0) "($ajustes)"
if ($grav -and (Test-Path $grav) -and (Test-Path $arqSala) -and (Test-Path $arqFone)) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-saidas.py') $grav $arqSala $arqFone 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
} else { Confere 'gravacao e arquivos das saidas existem para comparar' $false }

# ---------- 3. sem a chave de bancada, "arquivo:" nao vale (no uso normal ninguem manda som para arquivo por engano)
Diz "--- 3. sem a chave de bancada"
Remove-Item $arqSala -Force -ErrorAction SilentlyContinue
Prepara "SaidaSala=arquivo:$($arqSala -replace '\\','/')`n"
$pb = Abre; Start-Sleep 22
$reg = Registro
Confere 'sem SaidasDeBancada, a saida para arquivo nao liga e nenhum arquivo e criado' ((-not (Test-Path $arqSala)) -and @($reg | Where-Object { $_ -match 'saindo para um arquivo' }).Count -eq 0)
$ok = Fecha $pb; Confere 'fechou sozinho' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
