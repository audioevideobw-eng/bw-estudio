# Regua propria da 3.9b-2 (lider, 27/12 08h43): o mesmo som em duas fontes na mesma saida, cinco aberturas. Maquina do GitHub.
# O que da para provar aqui: o som certo chega a cada saida (por um "aparelho de bancada" que grava em arquivo),
# igual a trilha da mesma mistura, e um aparelho que nao existe nao derruba o programa nem as outras saidas.
# Relogio do aparelho: ensaio de 2 h em tempo simulado e 4 minutos em tempo real com um relogio de mentira.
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


Diz "=== REGUA da 3.9b-2: o mesmo som em duas fontes, na mesma saida, em cinco aberturas do programa; em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: a Sala sai para um arquivo de bancada, e a medida e feita nesse arquivo (um lado contra o outro)"
Diz "LIMITE (lider): ate 15 ms entre as fontes, e a diferenca parada dentro da rodada (ate 1 ms). 15 ms NAO e igual: com o mesmo som por duas fontes ainda da som de cano. Limite conhecido."
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
r = np.random.default_rng(20261227)
x = r.standard_normal(48000 * 180)
# chiado de 200 a 6000 Hz, o mesmo nas duas fontes; numa so no lado esquerdo, na outra so no direito
X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / 48000.0); X[(f < 200) | (f > 6000)] = 0; x = np.fft.irfft(X, len(x))
x = (0.2 * x / np.abs(x).max() * 32767.0).astype('<i2'); z = np.zeros_like(x)
for nome, par in (('par-e', (x, z)), ('par-d', (z, x))):
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack(par).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'par.py'), $py, $utf8)
& python (Join-Path $pasta 'par.py') $pasta
Confere 'os dois arquivos de prova existem (o mesmo chiado; num so no lado esquerdo, no outro so no direito)' ((Test-Path (Join-Path $pasta 'par-e.wav')) -and (Test-Path (Join-Path $pasta 'par-d.wav')))
$numeros = @()
foreach ($vez in 1..5) {
    Diz "--- abertura $vez de 5"
    Remove-Item $arqSala -Force -ErrorAction SilentlyContinue
    Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$($arqSala -replace '\\','/')`n"
    $pb = Abre; Start-Sleep 25
    if (-not (Liga)) { Confere "abertura $vez`: controle remoto ligou" $false; try { Fecha $pb | Out-Null } catch {}; continue }
    $script:recusados = 0
    foreach ($par in @(@('Par E', 'par-e.wav'), @('Par D', 'par-d.wav'))) {
        Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = $par[0]; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta $par[1]); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
    }
    # a fonte nova recebe as rotas de fabrica um instante depois de nascer (na rodada 52103715485 a rota posta na hora
    # foi coberta por elas em 8 de 10 fontes): espera, e so entao poe as seis chaves, uma a uma
    Start-Sleep 3
    foreach ($par in 'Par E', 'Par D') { Pede 'SetInputAudioTracks' @{ inputName = $par; inputAudioTracks = @{ '1' = $false; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null }
    Start-Sleep 1
    $te = Trilhas 'Par E'; $td = Trilhas 'Par D'
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 50
    try { $script:ws.Dispose() } catch {}
    $ok = Fecha $pb
    Confere "abertura $vez`: as duas fontes so na Sala, e o programa fechou sozinho" ($te -eq '4' -and $td -eq '4' -and $script:recusados -eq 0 -and $ok) "($te | $td)"
    $reg = Registro
    $reg | Where-Object { $_ -match 'hora escrita|BURACO|AJUSTE de uma vez|entrega o som em blocos' } | Select-Object -First 12 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
    if ($vez -eq 1) { $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-regua-1.txt" -Encoding UTF8 }
    if (Test-Path $arqSala) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-regua.py') $arqSala $vez 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) }; if ($l -match '^NUMERO abertura \d: (.*)$') { $numeros += $Matches[1] } }
    } else { Confere "abertura $vez`: o arquivo da Sala existe" $false }
}
Confere 'as cinco aberturas deram numero' ($numeros.Count -eq 5) "($($numeros.Count))"
Diz "OS CINCO NUMEROS (Par D contra Par E, na Sala): $($numeros -join ' | ')"
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
