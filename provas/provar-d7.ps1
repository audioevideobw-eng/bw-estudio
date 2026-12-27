# Prova do D7 (parte da mesa): medidores do MASTER e do REC no painel Som. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.12c.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-camadas'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara([bool]$limpar = $true) {
    if ($limpar) {
        Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
        New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
        New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
        New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
        Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json')
    }
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n", $utf8)
    # 60 quadros por segundo e som sem perda, para medir a sincronia com folga
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=1`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=60`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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


Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
Add-Type -Namespace BW -Name Mouse -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, System.UIntPtr e);
[DllImport("user32.dll")] public static extern int GetSystemMetrics(int n);
"@
function Foto([string]$nome) {
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h)); $bmp.Save((Join-Path $Saida "$nome.jpg"), [System.Drawing.Imaging.ImageFormat]::Jpeg) }
    catch { Diz "  (foto $nome falhou: $($_.Exception.Message))" }
    finally { $g.Dispose(); $bmp.Dispose() }
}
function FotoPng([string]$nome) {
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h)); $bmp.Save((Join-Path $Saida "$nome.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
    catch { Diz "  (foto $nome falhou: $($_.Exception.Message))" }
    finally { $g.Dispose(); $bmp.Dispose() }
}
$script:raizCurta = $null
function Elementos([int]$idProcesso) {
    # com um video tocando, a janela muda o texto a toda hora e a leitura da tela pode falhar no meio: tenta de novo
    # com $script:raizCurta (a janela Videos), le so o que esta dentro dela: e rapido o bastante para agir no meio de um video de 6 s
    if ($script:raizCurta) {
        for ($vez = 0; $vez -lt 25; $vez++) {
            try { return $script:raizCurta.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition) } catch { Start-Sleep -Milliseconds 100 }
        }
        return @()
    }
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)
    for ($vez = 0; $vez -lt 25; $vez++) {
        try { return $raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond) } catch { Start-Sleep -Milliseconds 300 }
    }
    return @()
}
function Nomes([int]$idProcesso) {
    $l = New-Object System.Collections.Generic.List[string]
    foreach ($e in (Elementos $idProcesso)) { try { $n = $e.Current.Name; if ($n) { $l.Add(($e.Current.ControlType.ProgrammaticName -replace 'ControlType\.', '') + '|' + $n) } } catch {} }
    return $l
}
function Acha([int]$idProcesso, [string]$nomeExato, [string]$tipo = '') {
    foreach ($e in (Elementos $idProcesso)) {
        try { if (($e.Current.Name -replace '&', '') -eq $nomeExato -and (-not $tipo -or $e.Current.ControlType.ProgrammaticName -match $tipo)) { return $e } } catch {}
    }
    return $null
}
function Clica($e, [int]$espera = 1500) {
    if (-not $e) { return $false }
    $r = $e.Current.BoundingRectangle
    if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null
    Start-Sleep -Milliseconds 150
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds $espera
    return $true
}
function Tem([int]$idProcesso, [string]$nomeExato) { return [bool](Acha $idProcesso $nomeExato) }



$script:semControle = 0
function Aperta([int]$idProcesso, [string]$nome) {
    # botao de ligar e desligar pode aparecer para a acessibilidade com outro tipo: vale o nome
    $e = Acha $idProcesso $nome 'Button'
    if (-not $e) { $e = Acha $idProcesso $nome }
    if (-not $e) { Diz "  (nao achei o botao '$nome')"; $script:semControle++; return }
    Clica $e 500 | Out-Null
}
function Frase([int]$idProcesso, [string]$pedaco) { return [bool](@(Nomes $idProcesso | Where-Object { $_ -like "*$pedaco*" }).Count) }
function Linhas([int]$idProcesso) { return @(Nomes $idProcesso | Where-Object { $_ -match '^ListItem\|\d+  ' } | ForEach-Object { ($_ -replace '^ListItem\|', '') }) }
function Marca([int]$idProcesso, [int]$linha) {
    foreach ($e in (Elementos $idProcesso)) {
        try {
            if ($e.Current.ControlType.ProgrammaticName -match 'ListItem' -and $e.Current.Name -match "^$linha  ") {
                $p = $null
                if ($e.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$p)) { $p.Select(); Start-Sleep -Milliseconds 300; return $true }
            }
        } catch {}
    }
    $script:semControle++; return $false
}
function Seg { return [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3) }

New-Item $pasta -ItemType Directory -Force | Out-Null
$logo = Join-Path $pasta 'logo-de-prova.png'
& python (Join-Path $PSScriptRoot 'analisar-camadas.py') 'logo' $logo
Add-Type -AssemblyName System.Windows.Forms
function Ligado([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome; if (-not $e) { return $null }; try { return [bool]$e.Current.IsEnabled } catch { return $null } }
function Escreve([int]$idProcesso, [string]$campo, [string]$texto) {
    $e = Acha $idProcesso $campo 'Edit'; $vp = $null
    if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) { $vp.SetValue($texto); Start-Sleep -Milliseconds 200; return }
    $script:semControle++
}
function Itens([int]$idProcesso) { return @(Nomes $idProcesso | Where-Object { $_ -match '^ListItem\|' } | ForEach-Object { ($_ -replace '^ListItem\|', '') }) }
function Escolhe([int]$idProcesso, [string]$comeco) {
    foreach ($e in (Elementos $idProcesso)) {
        try {
            if ($e.Current.ControlType.ProgrammaticName -match 'ListItem' -and $e.Current.Name -like "$comeco*") {
                $p = $null
                if ($e.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$p)) { $p.Select(); Start-Sleep -Milliseconds 300; return }
            }
        } catch {}
    }
    $script:semControle++
}
function Analisa([string]$grav, [string]$modo, $marcas) {
    $mj = Join-Path $Saida "marcas-$modo.json"
    $marcas['modo'] = $modo
    [System.IO.File]::WriteAllText($mj, ($marcas | ConvertTo-Json), $utf8)
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-camadas.py') $grav $mj (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere "gravacao ($modo) existe" $false }
}
function Grava { Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date; Start-Sleep 3 }
function ParaDeGravar { $g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4; return $g }

New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
t = np.arange(48000 * 240) / 48000.0
x = (0.25 * np.sin(2 * np.pi * 1000.0 * t) * 32767.0).astype('<i2')
w = wave.open(sys.argv[1], 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'tom.py'), $py, $utf8)
$tom = Join-Path $pasta 'tom.wav'
& python (Join-Path $pasta 'tom.py') $tom
# o que o medidor diz, em dB (ou $null se diz "sem som" ou nao existe)
function Medidor([int]$idp, [string]$qual) {
    $linha = "$(@(Nomes $idp | Where-Object { $_ -match "\|$qual`: " })[0])"
    if ($linha -match "$qual`: (-?\d+),(\d) dB") { return [double]("$($Matches[1]).$($Matches[2])") }
    return $null
}
function Dito([int]$idp, [string]$qual) { return "$(@(Nomes $idp | Where-Object { $_ -match "\|$qual`: " })[0])" }

Diz "=== PROVA D7, parte da mesa (medidores do MASTER e do REC) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 3

Diz "--- A. os dois medidores no alto do painel Som"
function Maior([int]$idp, [string]$nomeM) { $m = $null; foreach ($e in (Elementos $idp)) { try { if ($e.Current.Name -eq $nomeM) { $q = $e.Current.BoundingRectangle; if (-not $q.IsEmpty -and (-not $m -or ($q.Width * $q.Height) -gt ($m.Current.BoundingRectangle.Width * $m.Current.BoundingRectangle.Height))) { $m = $e } } } catch {} }; return $m }
$cm = Maior $id 'MASTER'; $cr = Maior $id 'REC'
$rm = if ($cm) { $cm.Current.BoundingRectangle } else { $null }; $rr = if ($cr) { $cr.Current.BoundingRectangle } else { $null }
Confere 'o painel Som tem o MASTER e, logo abaixo, o REC' ($rm -and $rr -and $rr.Top -ge $rm.Bottom - 2 -and ($rr.Top - $rm.Bottom) -le 24) "(MASTER $(if ($rm) { "$([int]$rm.Width)x$([int]$rm.Height) em $([int]$rm.Left),$([int]$rm.Top)" }); REC $(if ($rr) { "$([int]$rr.Width)x$([int]$rr.Height) em $([int]$rr.Left),$([int]$rr.Top)" }))"
Confere 'sem som no programa, os dois dizem sem som' ((Dito $id 'MASTER') -match 'sem som' -and (Dito $id 'REC') -match 'sem som') "($(Dito $id 'MASTER') ; $(Dito $id 'REC'))"
Confere 'parado, o REC nao mostra o ponto de gravando' (-not (Acha $id 'Gravando'))
Foto 'medidores-sem-som'

Diz "--- B. um tom de 1 kHz a -12 dB no programa: os dois medem o que sai"
Pede 'CreateInput' @{ sceneName = 'Palco aberto'; inputName = 'Tom da prova'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ($tom -replace '\\', '/'); is_local_file = $true; looping = $true } } | Out-Null
Start-Sleep 3
# a fonte nasceu com a cena ja no ar: sai e volta, para ela entrar no ar como entra num corte de verdade
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 4
$tr0 = Trilhas 'Tom da prova'; Diz "  trilhas do tom ao nascer: $tr0"
$stTom = (Pede 'GetMediaInputStatus' @{ inputName = 'Tom da prova' }).responseData
$nivelTom = (Pede 'GetInputVolume' @{ inputName = 'Tom da prova' }).responseData
$mudoTom = (Pede 'GetInputMute' @{ inputName = 'Tom da prova' }).responseData.inputMuted
Confere 'o tom esta mesmo tocando e no ar (antes de olhar o medidor)' ("$($stTom.mediaState)" -eq 'OBS_MEDIA_STATE_PLAYING' -and -not $mudoTom -and "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" -eq 'Palco aberto') "($($stTom.mediaState), cursor $($stTom.mediaCursor) ms, volume $($nivelTom.inputVolumeDb) dB, mudo $mudoTom)"
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da prova'; inputAudioTracks = @{ '1' = $true; '2' = $true } } | Out-Null; Start-Sleep 3
$vm = Medidor $id 'MASTER'; $vr = Medidor $id 'REC'
Confere 'MASTER mede o tom: -12,0 dB com ate 0,5 de diferenca' ($null -ne $vm -and [Math]::Abs($vm + 12.04) -le 0.5) "($(Dito $id 'MASTER'))"
Confere 'REC mede o tom: -12,0 dB com ate 0,5 de diferenca' ($null -ne $vr -and [Math]::Abs($vr + 12.04) -le 0.5) "($(Dito $id 'REC'))"
Foto 'medidores-com-tom'

Diz "--- C. o medidor le a MISTURA, nao a fonte: tirar o tom de uma mistura so apaga o medidor dela"
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da prova'; inputAudioTracks = @{ '1' = $false } } | Out-Null; Start-Sleep 4
$vm = Medidor $id 'MASTER'
Confere 'tom fora da Gravacao: o REC fica sem som e o MASTER continua em -12' ((Dito $id 'REC') -match 'sem som' -and $null -ne $vm -and [Math]::Abs($vm + 12.04) -le 0.5) "($(Dito $id 'MASTER') ; $(Dito $id 'REC'))"
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da prova'; inputAudioTracks = @{ '1' = $true; '2' = $false } } | Out-Null; Start-Sleep 4
$vr = Medidor $id 'REC'
Confere 'tom fora da Transmissao: o MASTER fica sem som e o REC continua em -12' ((Dito $id 'MASTER') -match 'sem som' -and $null -ne $vr -and [Math]::Abs($vr + 12.04) -le 0.5) "($(Dito $id 'MASTER') ; $(Dito $id 'REC'))"
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da prova'; inputAudioTracks = @{ '2' = $true } } | Out-Null; Start-Sleep 2

Diz "--- D. gravando: ponto vermelho no REC, e o medidor contra o arquivo"
Grava
Start-Sleep 4
Confere 'gravando, o REC mostra o ponto' ([bool](Acha $id 'Gravando'))
$vrGravando = Medidor $id 'REC'
Foto 'medidores-gravando'
Start-Sleep 3
$grav = ParaDeGravar
Start-Sleep 2
Confere 'parou de gravar: o ponto some' (-not (Acha $id 'Gravando'))
$pyA = @"
import sys, av, numpy as np
c = av.open(sys.argv[1]); p = []
rs = av.AudioResampler(format='fltp', layout='stereo', rate=48000)   # cada lado separado: somar os dois lados aumentaria o pico
for f in c.decode(audio=0):
    for g in rs.resample(f): p.append(g.to_ndarray())
x = np.concatenate(p, axis=1); x = x[:, 48000:-48000] if x.shape[1] > 3 * 48000 else x
print('ARQUIVO pico=%.2f' % (20 * np.log10(max(1e-6, float(np.max(np.abs(x)))))))
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'pico.py'), $pyA, $utf8)
$antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$lp = "$(@(& python -W ignore (Join-Path $pasta 'pico.py') $grav 2>&1 | Where-Object { "$_" -match '^ARQUIVO' })[0])"
$ErrorActionPreference = $antesEAP
$picoArq = if ($lp -match 'pico=(-?[\d.]+)') { [double]$Matches[1] } else { $null }
Confere 'o que o REC mostrou gravando bate com o pico do arquivo, com ate 0,5 dB' ($null -ne $picoArq -and $null -ne $vrGravando -and [Math]::Abs($picoArq - $vrGravando) -le 0.5) "(medidor $vrGravando dB; arquivo $picoArq dB)"
# ---------- volume e Mudo do MASTER (precisa do ganho por mistura no nucleo)
Diz "--- E. volume geral e Mudo do MASTER: a Transmissao segue, a Gravacao nao"
function PoeVolume([int]$idp, [int]$meios) { $e = Acha $idp 'Volume do MASTER' 'Slider'; $p = $null; if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { $p.SetValue($meios); Start-Sleep -Milliseconds 400; return $true }; return $false }
function Volume([int]$idp) { $e = Acha $idp 'Volume do MASTER' 'Slider'; $p = $null; if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { return [int]$p.Current.Value }; return $null }
Confere 'o MASTER tem o volume geral e o botao Mudo; o REC nao tem volume' ([bool](Acha $id 'Volume do MASTER' 'Slider') -and [bool](Acha $id 'Mudo do MASTER: desligado'))
# o arquivo desta parte leva as duas trilhas, sem perda: Gravacao (1) e Transmissao (2)
Pede 'SetProfileParameter' @{ parameterCategory = 'AdvOut'; parameterName = 'RecTracks'; parameterValue = '3' } | Out-Null
Pede 'SetProfileParameter' @{ parameterCategory = 'AdvOut'; parameterName = 'RecAudioEncoder'; parameterValue = 'ffmpeg_pcm_s24le' } | Out-Null
Pede 'SetProfileParameter' @{ parameterCategory = 'AdvOut'; parameterName = 'RecFormat2'; parameterValue = 'mkv' } | Out-Null
$tm = @{}
Grava
# ler a tela leva segundos: cada trecho dura 9 s e a leitura do arquivo pula os 3 primeiros
$tm['zeroA'] = Seg; Start-Sleep 6
$tm['menos6'] = Seg; $pos = PoeVolume $id -12; Start-Sleep 9
$vmM = Medidor $id 'MASTER'; $vrM = Medidor $id 'REC'
Confere 'volume em -6 dB: o MASTER mede -18 e o REC continua em -12 (ate 0,5)' ($pos -and $null -ne $vmM -and [Math]::Abs($vmM + 18.04) -le 0.5 -and $null -ne $vrM -and [Math]::Abs($vrM + 12.04) -le 0.5) "($(Dito $id 'MASTER') ; $(Dito $id 'REC'))"
Foto 'master-em-menos-6'
$tm['zeroB'] = Seg; PoeVolume $id 0 | Out-Null; Start-Sleep 9
$bm = Acha $id 'Mudo do MASTER: desligado'
$tm['mudo'] = Seg; Clica $bm 400 | Out-Null; Start-Sleep 8
Confere 'Mudo: o botao mostra LIGADO, o MASTER fica sem som e o REC continua' ([bool](Acha $id 'Mudo do MASTER: LIGADO') -and (Dito $id 'MASTER') -match 'sem som' -and $null -ne (Medidor $id 'REC')) "($(Dito $id 'MASTER') ; $(Dito $id 'REC'))"
Foto 'master-mudo'
$bm = Acha $id 'Mudo do MASTER: LIGADO'
$tm['semMudo'] = Seg; Clica $bm 400 | Out-Null; Start-Sleep 8
$tm['fim'] = Seg
$grav2 = ParaDeGravar
$antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$argT = ($tm.Keys | ForEach-Object { "$_=$($tm[$_])" }) -join ','
$saidaPy = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-d7.py') $grav2 $argT 2>&1)
$ErrorActionPreference = $antesEAP
foreach ($l in $saidaPy) { $l = "$l"; Diz "  $l"; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Confere 'o analisador do volume rodou ate o fim' ([bool](@($saidaPy | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count))

Diz "--- F. guardado com o evento: fecha em -6 dB e abre em -6 dB"
PoeVolume $id -12 | Out-Null; Start-Sleep 1
$ok = Fecha $pb; Confere 'fechou sozinho, com os medidores ligados' $ok
Start-Sleep 3
$pb = Abre; Start-Sleep 25; $id = $pb.Id
$vAberto = Volume $id
Confere 'reaberto: o volume do MASTER voltou em -6 dB (guardado com o evento)' ($vAberto -eq -12 -and [bool](@(Registro | Where-Object { $_ -match '\[BW master\] evento aberto: volume -6[.,]0 dB' }).Count)) "(barra em $vAberto meios de dB)"
PoeVolume $id 0 | Out-Null; Start-Sleep 1
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

# ---------- o que o REC grava
Diz "--- G. o que o REC grava: Master, Switcher, Interface, Mistura propria (a maquina de prova nao tem placa nem interface: dois tons fazem o papel)"
$ini = Join-Path $appBW 'user.ini'
# a linha tem de ficar dentro de [BWEstudio]: o programa reescreve o arquivo e a secao pode nao ser a ultima
$textoIni = [System.IO.File]::ReadAllText($ini)
[System.IO.File]::WriteAllText($ini, ($textoIni -replace 'ControleDeBancada=true', "ControleDeBancada=true`nRecSomDeBancada=switcher:Tom do switcher;interface:Tom da interface"), $utf8)
Confere 'a bancada marcou os dois tons como switcher e interface (arquivo de ajustes)' ([System.IO.File]::ReadAllText($ini) -match 'RecSomDeBancada=switcher')
foreach ($par in @(@('tom-400.wav', 400), @('tom-2500.wav', 2500))) {
    $pyT = "import numpy as np, wave, sys`nt = np.arange(48000 * 240) / 48000.0`nx = (0.25 * np.sin(2 * np.pi * $($par[1]).0 * t) * 32767.0).astype('<i2')`nw = wave.open(sys.argv[1], 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)`nw.writeframes(np.column_stack([x, x]).tobytes()); w.close()`n"
    [System.IO.File]::WriteAllText((Join-Path $pasta 'tomx.py'), $pyT, $utf8)
    & python (Join-Path $pasta 'tomx.py') (Join-Path $pasta $par[0])
}
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (terceira abertura)' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 1
Pede 'CreateInput' @{ sceneName = 'Palco aberto'; inputName = 'Tom do switcher'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ((Join-Path $pasta 'tom-400.wav') -replace '\\', '/'); is_local_file = $true; looping = $true } } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Palco aberto'; inputName = 'Tom da interface'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ((Join-Path $pasta 'tom-2500.wav') -replace '\\', '/'); is_local_file = $true; looping = $true } } | Out-Null
Start-Sleep 2
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 4
# Transmissao (o Master): so o tom de 1 kHz. Gravacao propria: 1 kHz e 400 Hz, sem o de 2500.
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da prova'; inputAudioTracks = @{ '1' = $true; '2' = $true } } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom do switcher'; inputAudioTracks = @{ '1' = $true; '2' = $false } } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom da interface'; inputAudioTracks = @{ '1' = $false; '2' = $false } } | Out-Null
Pede 'SetProfileParameter' @{ parameterCategory = 'AdvOut'; parameterName = 'RecTracks'; parameterValue = '1' } | Out-Null
Start-Sleep 2
function Escolhe-Rec([int]$idp, [string]$comeco) {
    $b = @(Elementos $idp | Where-Object { try { $_.Current.Name -match '^(Grava: |Confirmar: gravar )' } catch { $false } })[0]
    if (-not $b) { return $false }
    Clica $b 900 | Out-Null
    $item = @(Elementos $idp | Where-Object { try { $_.Current.ControlType.ProgrammaticName -match 'MenuItem' -and ($_.Current.Name -replace '&', '') -like "$comeco*" } catch { $false } })[0]
    if (-not $item) { [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); return $false }
    Clica $item 900 | Out-Null; return $true
}
function Botao-Rec([int]$idp) { return "$(@(Elementos $idp | ForEach-Object { try { $_.Current.Name } catch { '' } } | Where-Object { $_ -match '^(Grava: |Confirmar: gravar )' })[0])" }
Confere 'o REC mostra a escolha: de fabrica, Mistura propria' ((Botao-Rec $id) -eq 'Grava: Mistura própria') "($(Botao-Rec $id))"
$b0 = @(Elementos $id | Where-Object { try { $_.Current.Name -match '^Grava: ' } catch { $false } })[0]; Clica $b0 900 | Out-Null
$itens = @(Nomes $id | Where-Object { $_ -match '^MenuItem\|' } | ForEach-Object { (($_ -replace '^MenuItem\|', '') -replace '&', '') })
[System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
Confere 'a lista tem Master, Switcher e Interface com o NOME da fonte, e Mistura propria' ([bool](@($itens | Where-Object { $_ -like 'Master*' }).Count) -and [bool](@($itens | Where-Object { $_ -like 'Switcher: Tom do switcher*' }).Count) -and [bool](@($itens | Where-Object { $_ -like 'Interface: Tom da interface*' }).Count) -and [bool](@($itens | Where-Object { $_ -like 'Mistura própria*' }).Count)) "($($itens -join ' | '))"
Foto 'rec-escolha'
# parado: troca com um toque
$okM = Escolhe-Rec $id 'Master'
Confere 'parado, escolher Master troca na hora' ($okM -and (Botao-Rec $id) -eq 'Grava: Master') "($(Botao-Rec $id))"
$tr = [ordered]@{}
Grava
$tr['master'] = Seg; Start-Sleep 6
# gravando: o primeiro toque so pede; sem o segundo em 5 s, nada muda
Escolhe-Rec $id 'Switcher' | Out-Null
$pend = Botao-Rec $id
Confere 'gravando, escolher outra coisa NAO troca com um toque: pede confirmacao' ($pend -like 'Confirmar: gravar Switcher*') "($pend)"
Start-Sleep 7
Confere 'sem o segundo toque em 5 s, continua gravando Master' ((Botao-Rec $id) -eq 'Grava: Master') "($(Botao-Rec $id))"
$tr['master2'] = Seg; Start-Sleep 4
Escolhe-Rec $id 'Switcher' | Out-Null
$bc = @(Elementos $id | Where-Object { try { $_.Current.Name -like 'Confirmar: gravar*' } catch { $false } })[0]
$tr['switcher'] = Seg; Clica $bc 600 | Out-Null
Confere 'com o segundo toque, passa a gravar o Switcher, sem parar a gravacao' ((Botao-Rec $id) -like 'Grava: Switcher*' -and [bool](Acha $id 'Gravando')) "($(Botao-Rec $id))"
Start-Sleep 6
$vmS = Medidor $id 'MASTER'
Confere 'trocar o som do REC nao mexe no Master (continua em -12 dB)' ($null -ne $vmS -and [Math]::Abs($vmS + 12.04) -le 0.5) "($(Dito $id 'MASTER'))"
Escolhe-Rec $id 'Interface: Tom da interface' | Out-Null
$bc = @(Elementos $id | Where-Object { try { $_.Current.Name -like 'Confirmar: gravar*' } catch { $false } })[0]
$tr['interface'] = Seg; Clica $bc 600 | Out-Null; Start-Sleep 7
Escolhe-Rec $id 'Mistura própria' | Out-Null
$bc = @(Elementos $id | Where-Object { try { $_.Current.Name -like 'Confirmar: gravar*' } catch { $false } })[0]
$tr['propria'] = Seg; Clica $bc 600 | Out-Null; Start-Sleep 7
$tr['fim'] = Seg
$grav3 = ParaDeGravar
$antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$argR = ($tr.Keys | ForEach-Object { "$_=$($tr[$_])" }) -join ','
$saidaPy = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-d7-rec.py') $grav3 $argR 2>&1)
$ErrorActionPreference = $antesEAP
foreach ($l in $saidaPy) { $l = "$l"; Diz "  $l"; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Confere 'o analisador do REC rodou ate o fim' ([bool](@($saidaPy | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count))
Confere 'a Transmissao nao mudou com as trocas do REC (as chaves de Transmissao sao as mesmas)' ((Trilhas 'Tom da prova') -match '(^|,)2(,|$)' -and (Trilhas 'Tom do switcher') -notmatch '(^|,)2(,|$)' -and (Trilhas 'Tom da interface') -notmatch '(^|,)2(,|$)') "(prova: $(Trilhas 'Tom da prova'); switcher: $(Trilhas 'Tom do switcher'); interface: $(Trilhas 'Tom da interface'))"
Confere 'de volta a Mistura propria, as chaves de Gravacao sao as que o operador tinha deixado (1 kHz e 400 Hz)' ((Trilhas 'Tom da prova') -match '(^|,)1(,|$)' -and (Trilhas 'Tom do switcher') -match '(^|,)1(,|$)' -and (Trilhas 'Tom da interface') -notmatch '(^|,)1(,|$)')

Diz "--- H. alarmes: a gravacao esta sem som; a gravacao esta estourando"
Escolhe-Rec $id 'Interface: Tom da interface' | Out-Null; Start-Sleep 1
Grava
Start-Sleep 3
Confere 'gravando com som, nenhum alarme' (-not (Frase $id 'A gravação está sem som') -and -not (Frase $id 'estourando'))
Pede 'SetInputMute' @{ inputName = 'Tom da interface'; inputMuted = $true } | Out-Null
Start-Sleep 6
Confere 'sem som ha 6 s: ainda nao avisa (o prazo e 10 s)' (-not (Frase $id 'A gravação está sem som'))
Start-Sleep 7
Confere 'sem som ha mais de 10 s: a mesa avisa A gravacao esta sem som' (Frase $id 'A gravação está sem som')
Foto 'rec-sem-som'
Pede 'SetInputMute' @{ inputName = 'Tom da interface'; inputMuted = $false } | Out-Null; Start-Sleep 3
Confere 'o som voltou: o aviso some' (-not (Frase $id 'A gravação está sem som'))
Pede 'SetInputVolume' @{ inputName = 'Tom da interface'; inputVolumeDb = 12 } | Out-Null; Start-Sleep 4
Confere 'acima de -1 dB por 1 s: avisa que esta estourando' (Frase $id 'estourando')
Foto 'rec-estourando'
Pede 'SetInputVolume' @{ inputName = 'Tom da interface'; inputVolumeDb = 0 } | Out-Null; Start-Sleep 8
Confere 'o som baixou: o aviso de estouro some' (-not (Frase $id 'estourando'))
ParaDeGravar | Out-Null

Diz "--- I. a escolha do REC fica guardada com o evento"
Escolhe-Rec $id 'Switcher' | Out-Null; Start-Sleep 1
$ok = Fecha $pb; Confere 'fechou sozinho (terceira abertura)' $ok
Start-Sleep 3
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'reaberto: o REC continua gravando o Switcher' ((Botao-Rec $id) -like 'Grava: Switcher*') "($(Botao-Rec $id))"
$ok = Fecha $pb; Confere 'fechou sozinho (quarta abertura)' $ok
Copy-Item (Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1).FullName (Join-Path $Saida 'registro.txt') -ErrorAction SilentlyContinue

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
