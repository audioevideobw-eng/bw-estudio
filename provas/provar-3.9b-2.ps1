# Prova da tarefa 3.9b-2: cada mistura num aparelho. Maquina do GitHub, SEM aparelho de som.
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
$atrasos = @($reg | Where-Object { $_ -match '\[BW saidas\] (Sala|Fone): atraso da saida de (\d+) a (\d+) ms .*a mistura chega (\d+) ms depois.*; (\d+) ajustes de uma vez; (\d+) buracos; relogio do aparelho igual ao do programa, som entregue sem mexer' })
Confere 'registro: atraso anotado para Sala e Fone ao fechar; sem diferenca de relogio, o som sai sem mexer' ($atrasos.Count -eq 2)
$ajustes = 0; $buracos = 0; foreach ($l in $atrasos) { if ($l -match '; (\d+) ajustes de uma vez; (\d+) buracos') { $ajustes += [int]$Matches[1]; $buracos += [int]$Matches[2] } }
Confere 'nenhum ajuste de uma vez e nenhum buraco em 30 s' ($atrasos.Count -eq 2 -and $ajustes -eq 0 -and $buracos -eq 0) "($ajustes ajustes, $buracos buracos)"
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

# ---------- 4. relogio do aparelho: ensaio em tempo simulado (2 horas em segundos), com a mesma classe que toca de verdade
Diz "--- 4. relogio do aparelho, 2 h em tempo simulado (aparelho a 48.000, 47.990 e 48.010 Hz)"
Prepara "SaidasDeBancada=true`nSaidasEnsaioDeRelogio=48000,47990,48010`nSaidasEnsaioSegundos=7200`n"
$pb = Abre
$ens = @()
for ($k = 0; $k -lt 60 -and $ens.Count -lt 3; $k++) { Start-Sleep 5; try { $ens = @(Registro | Where-Object { $_ -match '\[BW saidas\] ensaio de relogio' }) } catch { $ens = @() } }
Confere 'os tres ensaios terminaram' ($ens.Count -eq 3) "($($ens.Count))"
foreach ($l in $ens) {
    Diz ("    " + ($l -replace '^[\d:.]+ ', ''))
    if ($l -match 'aparelho a (\d+) Hz, (\d+) s simulados em ([\d.]+) s: (\d+) ajustes de uma vez, (\d+) buracos, atraso medio de ([\d.]+) a ([\d.]+) ms \(alvo (\d+)\), fila nunca abaixo de ([\d.]+) ms, maior salto ([\d.]+)x .* em (\d+) amostras, reamostragem de ([+-][\d.]+)% a ([+-][\d.]+)%, relogio (.+)$') {
        $hz = [int]$Matches[1]; $seg = [int]$Matches[2]; $aj = [int]$Matches[4]; $bu = [int]$Matches[5]
        $de = [double]::Parse($Matches[6], [Globalization.CultureInfo]::InvariantCulture); $ate = [double]::Parse($Matches[7], [Globalization.CultureInfo]::InvariantCulture); $alvo = [int]$Matches[8]
        $salto = [double]::Parse($Matches[10], [Globalization.CultureInfo]::InvariantCulture)
        $r1 = [double]::Parse($Matches[12], [Globalization.CultureInfo]::InvariantCulture); $r2 = [double]::Parse($Matches[13], [Globalization.CultureInfo]::InvariantCulture); $rel = $Matches[14]
        Confere "aparelho a $hz Hz, $seg s: 0 ajuste de uma vez e 0 buraco" ($seg -eq 7200 -and $aj -eq 0 -and $bu -eq 0) "($aj ajustes, $bu buracos)"
        Confere "aparelho a $hz Hz: atraso dentro de 20 ms do alvo do comeco ao fim" ($de -ge ($alvo - 20) -and $ate -le ($alvo + 20)) "(de $de a $ate ms; alvo $alvo)"
        Confere "aparelho a $hz Hz: tom de 1 kHz sem salto maior que 1,10x" ($salto -le 1.10 -and $salto -gt 0.5) "($($salto)x em $($Matches[11]) amostras)"
        Confere "aparelho a $hz Hz: reamostragem nunca passa de 0,1%" ($r1 -ge -0.1001 -and $r2 -le 0.1001) "(de $r1% a $r2%)"
        if ($hz -eq 48000) { Confere 'aparelho no mesmo relogio do programa: o som sai sem mexer' ($rel -match '^igual') "($rel)" }
        else { Confere "aparelho a $hz Hz: o relogio foi seguido" ($rel -match '^seguido') "($rel)" }
    } else { Confere 'linha do ensaio no formato esperado' $false }
}
$ok = Fecha $pb; Confere 'fechou sozinho depois do ensaio' $ok

# ---------- 5. relogio do aparelho no programa de verdade, em tempo real: 4 minutos com o aparelho de bancada fora de 48.000 Hz
foreach ($hz in @(47990, 48010)) {
    Diz "--- 5. tempo real, 4 minutos, aparelho de bancada a $hz Hz: tom de 1 kHz so no Fone"
    Remove-Item $arqFone -Force -ErrorAction SilentlyContinue
    Prepara "SaidasDeBancada=true`nSaidasRelogioDeBancada=$hz`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`n"
    $pb = Abre; Start-Sleep 25
    if (-not (Liga)) { Confere "[$hz] controle remoto ligou" $false; try { Stop-Process -Id $pb.Id -Force } catch {}; continue }
    $script:recusados = 0
    Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep 3
    Pede 'SetInputAudioTracks' @{ inputName = 'Tom B'; inputAudioTracks = @{ '1' = $false; '2' = $false; '5' = $true } } | Out-Null
    $tb = Trilhas 'Tom B'
    Confere "[$hz] Tom B so no Fone" ($tb -eq '5' -and $script:recusados -eq 0) "($tb)"
    Start-Sleep 240
    Confere "[$hz] o programa continua aberto depois de 4 minutos" (-not $pb.HasExited)
    try { $script:ws.Dispose() } catch {}
    $ok = Fecha $pb; Confere "[$hz] fechou sozinho" $ok
    $reg = Registro
    $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-relogio-$hz.txt" -Encoding UTF8
    $lin = @($reg | Where-Object { $_ -match '\[BW saidas\] Fone: atraso da saida de (\d+) a (\d+) ms .*; (\d+) ajustes de uma vez; (\d+) buracos; relogio do aparelho (seguido|igual)' })
    $lin | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
    if ($lin.Count -eq 1 -and $lin[0] -match 'atraso da saida de (\d+) a (\d+) ms .*; (\d+) ajustes de uma vez; (\d+) buracos; relogio do aparelho (seguido|igual)') {
        $de = [int]$Matches[1]; $ate = [int]$Matches[2]
        Confere "[$hz] 0 ajuste de uma vez e 0 buraco em 4 minutos" ([int]$Matches[3] -eq 0 -and [int]$Matches[4] -eq 0) "($($Matches[3]) ajustes, $($Matches[4]) buracos)"
        Confere "[$hz] atraso dentro de 20 ms do alvo (50), depois do arranque" ($de -ge 30 -and $ate -le 70) "(de $de a $ate ms)"
        Confere "[$hz] o relogio do aparelho foi seguido" ($Matches[5] -eq 'seguido')
    } else { Confere "[$hz] linha de resumo da saida no registro" $false "($($lin.Count))" }
    if (Test-Path $arqFone) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-relogio.py') $arqFone $hz "$hz" 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    } else { Confere "[$hz] arquivo da saida existe" $false }
}

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
