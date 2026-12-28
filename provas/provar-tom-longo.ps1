# Trava para evento (lider, 28/12 06h35): o som gravado ESCORREGA no tempo. E nosso, do OBS ou da maquina de teste?
# Na MESMA maquina e com a MESMA cena: OBS oficial 32.2.2, pacote 7 e pacote 8, gravacoes longas alternadas (oficial, 7, 8, oficial, 7, 8...),
# dois tons parados (440 e 1000 Hz), sem tocar em nada. Conta os escorregoes pela fase dos dois tons (analisar-tom-longo.py).
# Uso: powershell -File provar-tom-longo.ps1 -Oficial C:\p\oficial -P7 C:\p\p7 -P8 C:\p\p8 -Saida C:\p\saida [-Minutos 15] [-Vezes 3] [-Quais 'oficial,p7,p8'] [-SemSaida 'Sala,Fone,Telao']
param([string]$Oficial, [string]$P7, [string]$P8, [string]$Saida, [int]$Minutos = 15, [int]$Vezes = 3, [string]$Quais = 'oficial,p7,p8', [string]$SemSaida = '')
$ErrorActionPreference = 'Stop'
New-Item $Saida -ItemType Directory -Force | Out-Null
$resumo = Join-Path $Saida 'resumo.txt'
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Diz([string]$t) { Write-Host $t; Add-Content -Path $resumo -Value $t -Encoding UTF8 }
$pasta = Join-Path $env:TEMP 'bw-tom-longo'
New-Item $pasta -ItemType Directory -Force | Out-Null
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'
$arqFone = Join-Path $pasta 'fone.f32'; $arqTelao = Join-Path $pasta 'telao.f32'
$videos = Join-Path $pasta 'gravacoes'; New-Item $videos -ItemType Directory -Force | Out-Null

$programas = @{
    'oficial' = @{ nome = 'OBS oficial 32.2.2'; exe = (Join-Path $Oficial 'bin\64bit\obs64.exe'); app = (Join-Path $Oficial 'config\obs-studio'); bw = $false }
    'p7'      = @{ nome = 'BW pacote 7';        exe = (Join-Path $P7 'bin\64bit\bw-estudio.exe'); app = (Join-Path $env:APPDATA 'bw-estudio\obs-studio'); bw = $true }
    'p8'      = @{ nome = 'BW pacote 8';        exe = (Join-Path $P8 'bin\64bit\bw-estudio.exe'); app = (Join-Path $env:APPDATA 'bw-estudio\obs-studio'); bw = $true }
}

# tons de 25 minutos: nao dao a volta dentro de uma gravacao (a emenda do arquivo seria um escorregao falso)
$py = @"
import numpy as np, wave, sys
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0)):
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    for m in range(25):
        t = (np.arange(48000 * 60) + m * 48000 * 60) / 48000.0
        x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
        w.writeframes(np.column_stack([x, x]).tobytes())
    w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'tons.py'), $py, $utf8)
& python (Join-Path $pasta 'tons.py') $pasta

function Prepara($p) {
    $app = $p.app
    if ($p.bw) { Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue }
    else {
        Remove-Item (Join-Path $Oficial 'config') -Recurse -Force -ErrorAction SilentlyContinue
        New-Item (Join-Path $Oficial 'portable_mode.txt'), (Join-Path $Oficial 'disable_updater.txt') -ItemType File -Force | Out-Null   # configuracao propria, dentro da pasta dele
    }
    New-Item (Join-Path $app 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $app 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $app 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $app 'basic\scenes\Convencao.json')
    $bw = ''
    if ($p.bw) {
        $sem = @($SemSaida -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        $bw = "`n[BWEstudio]`nControleDeBancada=true`nSaidasDeBancada=true`nTelaDeBancada=40,40,480,270`n"
        # as mesmas saidas do controle da manha: Sala sem aparelho (procurando), Fone e Telao em arquivo de bancada. "Sem" = chave vazia (nenhum aparelho escolhido)
        $bw += "SaidaSala=$(if ($sem -contains 'Sala') { '' } else { $naoExiste })`n"
        $bw += "SaidaFone=$(if ($sem -contains 'Fone') { '' } else { 'arquivo:' + ($arqFone -replace '\\','/') })`n"
        $bw += "SaidaTelao=$(if ($sem -contains 'Telao') { '' } else { 'arquivo:' + ($arqTelao -replace '\\','/') })`n"
    }
    [System.IO.File]::WriteAllText((Join-Path $app 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n$bw", $utf8)
    $perfil = "[General]`nName=Rotas`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[Output]`nMode=Simple`n`n[SimpleOutput]`nFilePath=$($videos -replace '\\','/')`nRecFormat2=hybrid_mp4`nRecQuality=Small`nRecEncoder=x264`nRecAudioEncoder=aac`n"
    if ($p.bw) { $perfil += "`n[BWEstudio]`nSaidaInteiraConferida=true`n" }
    [System.IO.File]::WriteAllText((Join-Path $app 'basic\profiles\Rotas\basic.ini'), $perfil, $utf8)
    $cfg = @{ first_load = $false; server_enabled = $true; server_port = 4455; alerts_enabled = $false; auth_required = $true; server_password = $senha } | ConvertTo-Json
    [System.IO.File]::WriteAllText((Join-Path $app 'plugin_config\obs-websocket\config.json'), $cfg, $utf8)
}
function Registro($p) { $l = Get-ChildItem (Join-Path $p.app 'logs') -Filter *.txt -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1; if ($l) { Get-Content $l.FullName -Encoding UTF8 } else { @() } }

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

$script:tabela = @()
function Grava([string]$qual, [int]$n) {
    $p = $programas[$qual]
    Prepara $p
    Remove-Item $arqFone, $arqTelao -Force -ErrorAction SilentlyContinue
    $pb = Start-Process $p.exe -WorkingDirectory (Split-Path $p.exe) -ArgumentList '--multi', '--disable-shutdown-check', '--disable-missing-files-check' -PassThru
    Start-Sleep 25
    $linha = 'sem arquivo'; $seg = 0; $grav = $null
    try {
        if (-not (Liga)) { throw 'o controle remoto nao ligou' }
        Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
        Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
        Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
        Start-Sleep 30
        Pede 'StartRecord' $null | Out-Null
        foreach ($m in 1..$Minutos) { Start-Sleep 60; $st = (Pede 'GetRecordStatus' $null).responseData; if (-not $st.outputActive) { Diz "    (a gravacao parou sozinha no minuto $m)"; break } }
        $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 5
    } catch { Diz "    ($($p.nome) $n): $($_.Exception.Message)" }
    $reg = @(Registro $p)
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = @(& python (Join-Path $PSScriptRoot 'analisar-tom-longo.py') $grav 2>&1)
        $linha = "$(@($saidaPy | Where-Object { "$_" -match '^RESUMO' }) | Select-Object -First 1)"
        Diz ("  [{0} {1}] {2}" -f $p.nome, $n, $linha)
        foreach ($l in $saidaPy) { if ("$l" -notmatch '^RESUMO') { Diz "      $l" } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Diz ("  [{0} {1}] sem arquivo de gravacao" -f $p.nome, $n) }
    $atrasados = "$(@($reg | Where-Object { $_ -match 'Number of lagged frames' }) | Select-Object -Last 1)" -replace '^.*: ', ''
    $fila = @($reg | Where-Object { $_ -match 'adding \d+ milliseconds of audio buffering|Max audio buffering' })
    $relogio = @($reg | Where-Object { $_ -match 'timestamp|ts_smoothing|Source .* audio is lagging|audio is lagging' })
    Diz ("      quadros atrasados: {0} | avisos de fila de som: {1} | linhas de relogio de som no registro: {2} | som: {3}" -f $(if ($atrasados) { $atrasados } else { 'nenhum' }), $fila.Count, $relogio.Count, "$(@($reg | Where-Object { $_ -match 'aac encoder' }) | Select-Object -Last 1)" -replace '^[\d:.]+ ', '')
    foreach ($l in (@($fila) + @($relogio) | Select-Object -First 12)) { Diz "        $l" }
    if ($linha -match 'RESUMO: (\d+) s de som; escorregoes (\d+) \(os dois tons juntos (\d+), so o Tom A (\d+), so o Tom B (\d+)\); buracos A (\d+), B (\d+)') {
        $script:tabela += [pscustomobject]@{ qual = $qual; n = $n; seg = [int]$Matches[1]; esc = [int]$Matches[2]; juntos = [int]$Matches[3]; soA = [int]$Matches[4]; soB = [int]$Matches[5]; bur = [int]$Matches[6] + [int]$Matches[7] }
    }
    $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content (Join-Path $Saida "registro-$qual-$n.txt") -Encoding UTF8
    try { $script:ws.Dispose() } catch {}
    foreach ($i in 1..5) { $pb.Refresh(); try { $pb.CloseMainWindow() | Out-Null } catch {}; if ($pb.WaitForExit(6000)) { break } }
    if (-not $pb.HasExited) { try { Stop-Process -Id $pb.Id -Force } catch {}; Diz "      (encerrado a forca)" }
    Start-Sleep 5
}

Diz "=== TOM LONGO: o som gravado escorrega no tempo? Oficial x pacote 7 x pacote 8, em $(Get-Date -Format u) ==="
Diz "maquina do GitHub (sem placa de som, sem placa de video). $Vezes gravacoes de $Minutos min em cada programa, alternadas. Dois tons parados; ninguem toca em nada."
if ($SemSaida) { Diz "NESTA RODADA, no BW: sem a(s) saida(s) $SemSaida (nenhum aparelho escolhido)" }
$lista = @($Quais -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $programas.ContainsKey($_) })
foreach ($volta in 1..$Vezes) { foreach ($q in $lista) { Grava $q $volta } }
Diz "--- CONTA ---"
foreach ($q in $lista) {
    $l = @($script:tabela | Where-Object { $_.qual -eq $q })
    $seg = ($l | Measure-Object seg -Sum).Sum; $esc = ($l | Measure-Object esc -Sum).Sum
    Diz ("TOTAL {0}: {1} gravacoes, {2} s de som, {3} escorregoes (juntos {4}, so A {5}, so B {6}), {7} buracos; {8}" -f $programas[$q].nome, $l.Count, $seg, $esc, ($l | Measure-Object juntos -Sum).Sum, ($l | Measure-Object soA -Sum).Sum, ($l | Measure-Object soB -Sum).Sum, ($l | Measure-Object bur -Sum).Sum, $(if ($seg -and $esc) { "1 a cada $([int]($seg / $esc)) s" } elseif ($seg) { 'nenhum' } else { 'sem medida' }))
}
Diz "=== FIM ==="
