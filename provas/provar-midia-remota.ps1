# Prova do item 4 do ramo proximo/depois-do-3: controle remoto da barra de midia (pausar, voltar ao comeco, ir a um ponto, Repetir).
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

# ---------- ajudantes desta prova
function ClicaEm($e, [double]$parte) {
    if (-not $e) { return $false }
    $r = $e.Current.BoundingRectangle; if ($r.IsEmpty -or $r.Width -lt 20) { return $false }
    # o trilho tem 8 de folga de cada lado (metade da bolinha)
    [BW.Mouse]::SetCursorPos([int]($r.X + 8 + ($r.Width - 16) * $parte), [int]($r.Y + $r.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 900; return $true
}
function Midia([string]$entrada) { $r = (Pede 'GetMediaInputStatus' @{ inputName = $entrada }).responseData; return @{ estado = "$($r.mediaState)" -replace 'OBS_MEDIA_STATE_', ''; ms = [int]$r.mediaCursor } }
function NoAr { return "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" }
function Repete([string]$entrada) { return [bool](Pede 'GetInputSettings' @{ inputName = $entrada }).responseData.inputSettings.looping }
function QuadroDa([int]$idProcesso, [string]$fonte) { foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Fonte \d+: $([regex]::Escape($fonte));") { return $e } } catch {} }; return $null }
function Caixa([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome; if ($e) { return $e.Current.BoundingRectangle }; return $null }
function Mostra([int]$idp, $e) {
    if (-not $e) { return }
    $area = Acha $idp 'Fontes da mesa'; if (-not $area) { return }
    for ($volta = 0; $volta -lt 70; $volta++) {
        $r = $e.Current.BoundingRectangle; $a = $area.Current.BoundingRectangle
        $meioY = ($r.Top + $r.Bottom) / 2
        if ($r.IsEmpty -or ($r.Top -ge $a.Top - 1 -and $r.Bottom -le $a.Bottom + 1) -or ($r.Height -gt $a.Height - 2 -and $meioY -ge $a.Top + 40 -and $meioY -le $a.Bottom - 40)) { return }
        [BW.Mouse]::SetCursorPos([int]($a.X + $a.Width / 2), [int]($a.Y + $a.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 60
        $giro = if (($r.Top + $r.Bottom) / 2 -lt ($a.Top + $a.Bottom) / 2) { [uint32]120 } else { [uint32]4294967176 }
        [BW.Mouse]::mouse_event(0x0800, 0, 0, $giro, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 220
    }
}
$tempos = @{}
function Agora([string]$nome) { $tempos[$nome] = (Seg) }

New-Item $pasta -ItemType Directory -Force | Out-Null
# video de 160 s em 8 trechos de 20 s, cada um de uma cor (a cor diz o ponto do video); tom de 440 Hz o tempo todo
$relogio = (Join-Path $pasta 'relogio-d2.mp4') -replace '\\', '/'
& python -W ignore (Join-Path $PSScriptRoot 'analisar-d2.py') gerar $relogio | Out-Null
# o pedido como um controle de fora faria: devolve se foi aceito e o codigo da resposta
function Remoto([string]$tipo, $dados) { $r = Pede $tipo $dados; return @{ ok = [bool]$r.requestStatus.result; codigo = [int]$r.requestStatus.code; dados = $r.responseData } }
function Acao([string]$nome, [string]$acao) { return (Remoto 'TriggerMediaInputAction' @{ inputName = $nome; mediaAction = $acao }) }
function Lida([string]$nome) {
    $r = Remoto 'GetMediaInputStatus' @{ inputName = $nome }
    return @{ ok = $r.ok; codigo = $r.codigo; estado = "$($r.dados.mediaState)" -replace 'OBS_MEDIA_STATE_', ''; ms = [int]$r.dados.mediaCursor; temRepete = ($null -ne $r.dados.bwRepete); repete = [bool]$r.dados.bwRepete; entra = [int]$r.dados.bwEntraMs }
}

Diz "=== PROVA MIDIA REMOTA (controle remoto da barra de midia) em $(Get-Date -Format u) ==="
Diz "tudo e pedido pelo controle remoto que ja existe (127.0.0.1, com senha sorteada nesta maquina); nenhum toque na barra da mesa"
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou (127.0.0.1, com senha)' (Liga)
foreach ($par in @(@('Clipe', 'Arquivo do clipe'), @('Clipe 2', 'Arquivo do clipe 2'))) {
    Pede 'CreateScene' @{ sceneName = $par[0] } | Out-Null
    Pede 'CreateInput' @{ sceneName = $par[0]; inputName = $par[1]; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $relogio; is_local_file = $true; looping = $false; restart_on_activate = $true } } | Out-Null
}
# uma cena montada (duas pecas): a midia dentro dela NAO e "midia da mesa"; o pedido tem de seguir como no OBS
Pede 'CreateScene' @{ sceneName = 'Montada' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Montada'; inputName = 'Arquivo solto'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $relogio; is_local_file = $true; looping = $false } } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Montada'; inputName = 'Cor da montada'; inputKind = 'color_source_v3'; inputSettings = @{ color = 4278190335 } } | Out-Null
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe' } | Out-Null; Start-Sleep 3

Diz "--- A. ler: pelo nome da fonte da mesa e pelo nome da entrada; o que nao e midia e recusado"
$a1 = Lida 'Clipe'; $a2 = Lida 'Arquivo do clipe'
Confere 'ler pelo nome da FONTE DA MESA (Clipe) funciona e traz Repetir e a marca' ($a1.ok -and $a1.temRepete -and -not $a1.repete -and $a1.entra -eq 0) "(codigo $($a1.codigo); $($a1.estado))"
Confere 'ler pelo nome da entrada de midia continua funcionando e traz o mesmo' ($a2.ok -and $a2.temRepete -and $a2.estado -eq $a1.estado) "(codigo $($a2.codigo); $($a2.estado))"
$a3 = Lida 'Plateia'; $a4 = Lida 'Nao existe'
Confere 'fonte da mesa que nao e midia (Plateia): recusado, tipo errado (codigo 602)' (-not $a3.ok -and $a3.codigo -eq 602) "(codigo $($a3.codigo))"
Confere 'nome que nao existe: recusado, nao achado (codigo 600)' (-not $a4.ok -and $a4.codigo -eq 600) "(codigo $($a4.codigo))"

Grava
Diz "--- B. PREVIA pelo controle remoto: toca, para (marca), vai a um ponto, volta ao comeco; nada vai ao ar"
$b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY'; Start-Sleep 4
$m1 = Lida 'Clipe'
Confere 'tocar (pelo nome da fonte da mesa): a midia toca na PREVIA' ($b.ok -and $m1.estado -eq 'PLAYING' -and $m1.ms -gt 1500) "(codigo $($b.codigo); $($m1.estado), $($m1.ms) ms)"
Confere 'o programa continua o mesmo (Plateia): nada foi ao ar' ((NoAr) -eq 'Plateia')
$b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE'; Start-Sleep 2
$m2 = Lida 'Clipe'
Confere 'pausar na PREVIA: para no ponto e o ponto vira a marca de entrada (como na barra da mesa)' ($b.ok -and $m2.estado -eq 'PAUSED' -and $m2.ms -gt 2000 -and [Math]::Abs($m2.entra - $m2.ms) -le 400) "($($m2.estado), $($m2.ms) ms; marca $($m2.entra) ms)"
Confere 'a mesa mostra a marca (Entra a partir de 0:...)' (Frase $id 'Entra a partir de 0:')
$b = Remoto 'SetMediaInputCursor' @{ inputName = 'Clipe'; mediaCursor = 88000 }; Start-Sleep 2
$m3 = Lida 'Clipe'
Confere 'ir a um ponto (88 s) na PREVIA: vai, continua parada e a marca acompanha' ($b.ok -and $m3.estado -eq 'PAUSED' -and [Math]::Abs($m3.ms - 88000) -le 2500 -and [Math]::Abs($m3.entra - 88000) -le 10) "($($m3.estado), $($m3.ms) ms; marca $($m3.entra) ms)"
$marcaDita = "$(@(Nomes $id | Where-Object { $_ -match 'Entra a partir de' })[0])"
Confere 'a mesa diz Entra a partir de 1:28' ($marcaDita -match 'Entra a partir de 1:28') "($marcaDita)"
$b = Remoto 'OffsetMediaInputCursor' @{ inputName = 'Arquivo do clipe'; mediaCursorOffset = -8000 }; Start-Sleep 2
$m3b = Lida 'Clipe'
Confere 'andar 8 s para tras (pelo nome da entrada): fica perto de 80 s, parada, com a marca junto' ($b.ok -and $m3b.estado -eq 'PAUSED' -and [Math]::Abs($m3b.ms - 80000) -le 3000 -and [Math]::Abs($m3b.entra - $m3.ms + 8000) -le 3000) "($($m3b.ms) ms; marca $($m3b.entra) ms)"
$b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_RESTART'; Start-Sleep 2
$m3c = Lida 'Clipe'
Confere 'voltar ao comeco na PREVIA: a marca some (entra do comeco) e nada toca' ($b.ok -and $m3c.entra -eq 0 -and $m3c.estado -ne 'PLAYING' -and -not (Frase $id 'Entra a partir de')) "($($m3c.estado); marca $($m3c.entra))"
$b = Remoto 'SetMediaInputCursor' @{ inputName = 'Clipe'; mediaCursor = 88000 }; Start-Sleep 3
$m3d = Lida 'Clipe'
Confere 'ir a um ponto com a midia FECHADA: abre, vai e fica parada (no OBS puro este pedido e recusado)' ($b.ok -and $m3d.estado -eq 'PAUSED' -and [Math]::Abs($m3d.ms - 88000) -le 2500 -and [Math]::Abs($m3d.entra - 88000) -le 10) "(codigo $($b.codigo); $($m3d.estado), $($m3d.ms) ms; marca $($m3d.entra))"
Confere 'ate aqui o programa nao mudou (Plateia)' ((NoAr) -eq 'Plateia')

Diz "--- C. no ar: pausar e tocar pelo controle remoto, com a rampa de som da mesa"
Agora 'corte'; Clica (Acha $id 'CORTAR') 300 | Out-Null; Start-Sleep 4
$m4 = Lida 'Clipe'
Confere 'CORTAR: Clipe no ar, tocando do ponto marcado pelo controle remoto' ((NoAr) -eq 'Clipe' -and $m4.estado -eq 'PLAYING' -and $m4.ms -gt 86000 -and $m4.ms -lt 98000) "($(NoAr), $($m4.estado), $($m4.ms) ms)"
Agora 'arPausa'; $b = Acao 'Arquivo do clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE'; Start-Sleep 2
$m5 = Lida 'Clipe'
Confere 'pausar no ar (pelo nome da entrada): para e continua NO AR' ($b.ok -and $m5.estado -eq 'PAUSED' -and (NoAr) -eq 'Clipe') "($($m5.estado), $($m5.ms) ms)"
Confere 'registro: a pausa passou pela mesa (quadro parado, som calado com rampa) e veio do controle remoto' (([bool](@(Registro | Where-Object { $_ -match "\[BW tocador\] NO AR: 'Clipe' pausada \(quadro parado, som calado com rampa\)" }).Count)) -and ([bool](@(Registro | Where-Object { $_ -match "\[BW tocador\] controle remoto: pausar em 'Clipe' \(NO AR\)" }).Count)))
Confere 'a barra da mesa acompanha: mostra Tocar no NO AR' (Tem $id 'Tocar: NO AR')
$b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PAUSE'; Start-Sleep 2
$m5b = Lida 'Clipe'
Confere 'pausar de novo NAO volta a tocar (pausar e pausar, nao e trocar)' ($b.ok -and $m5b.estado -eq 'PAUSED' -and [Math]::Abs($m5b.ms - $m5.ms) -le 200) "($($m5.ms) -> $($m5b.ms) ms)"
Agora 'arVolta'; $b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY'; Start-Sleep 3
$m6 = Lida 'Clipe'
Confere 'tocar: continua do ponto em que parou' ($b.ok -and $m6.estado -eq 'PLAYING' -and $m6.ms -gt $m5.ms -and $m6.ms -lt ($m5.ms + 8000)) "($($m5.ms) -> $($m6.ms) ms)"
$b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_PLAY'; Start-Sleep 2
$m6b = Lida 'Clipe'
Confere 'tocar de novo NAO pausa nem recomeca' ($b.ok -and $m6b.estado -eq 'PLAYING' -and $m6b.ms -gt $m6.ms -and $m6b.ms -lt ($m6.ms + 6000)) "($($m6.ms) -> $($m6b.ms) ms)"
Start-Sleep 3

Diz "--- D. no ar: ir a um ponto, Repetir e voltar ao comeco"
Agora 'arVai'; $b = Remoto 'SetMediaInputCursor' @{ inputName = 'Clipe'; mediaCursor = 130000 }; Start-Sleep 3
$m7 = Lida 'Clipe'
Confere 'ir a 130 s no ar: vai e continua tocando, no ar' ($b.ok -and $m7.estado -eq 'PLAYING' -and $m7.ms -ge 130000 -and $m7.ms -lt 137000 -and (NoAr) -eq 'Clipe') "($($m7.estado), $($m7.ms) ms)"
$b = Acao 'Clipe' 'BW_MEDIA_INPUT_ACTION_REPEAT_ON'; Start-Sleep 2
$m8 = Lida 'Clipe'
Confere 'Repetir ligado pelo controle remoto: a leitura, o ajuste da midia e o botao da mesa mudam' ($b.ok -and $m8.repete -and (Repete 'Arquivo do clipe') -and (Tem $id 'Repetir: NO AR: ligado')) "(codigo $($b.codigo))"
$b = Acao 'Arquivo do clipe' 'BW_MEDIA_INPUT_ACTION_REPEAT_OFF'; Start-Sleep 2
$m9 = Lida 'Clipe'
Confere 'Repetir desligado (pelo nome da entrada)' ($b.ok -and -not $m9.repete -and -not (Repete 'Arquivo do clipe') -and (Tem $id 'Repetir: NO AR: desligado')) "(codigo $($b.codigo))"
Confere 'ligar e desligar o Repetir nao interrompeu o que toca' ($m9.estado -eq 'PLAYING' -and $m9.ms -gt $m7.ms) "($($m7.ms) -> $($m9.ms) ms)"
Agora 'arInicio'; $b = Acao 'Clipe' 'OBS_WEBSOCKET_MEDIA_INPUT_ACTION_RESTART'; Start-Sleep 3
$m10 = Lida 'Clipe'
Confere 'voltar ao comeco no ar: toca do comeco e continua no ar' ($b.ok -and $m10.estado -eq 'PLAYING' -and $m10.ms -lt 6000 -and (NoAr) -eq 'Clipe') "($($m10.estado), $($m10.ms) ms)"
Start-Sleep 2

Diz "--- E. o que NAO e midia da mesa"
$e1 = Acao 'Plateia' 'BW_MEDIA_INPUT_ACTION_REPEAT_ON'
Confere 'Repetir numa fonte que nao e midia: recusado (codigo 602), nada muda' (-not $e1.ok -and $e1.codigo -eq 602) "(codigo $($e1.codigo))"
$e2 = Acao 'Arquivo solto' 'BW_MEDIA_INPUT_ACTION_REPEAT_ON'
Confere 'Repetir numa midia que esta dentro de cena montada (nao e fonte de midia da mesa): recusado (602)' (-not $e2.ok -and $e2.codigo -eq 602 -and -not (Repete 'Arquivo solto')) "(codigo $($e2.codigo))"
$e3 = Acao 'Clipe' 'ACAO_INVENTADA'
Confere 'acao que nao existe: recusada como no OBS, e a midia continua tocando' (-not $e3.ok -and (Lida 'Clipe').estado -eq 'PLAYING') "(codigo $($e3.codigo))"
$e4 = Lida 'Arquivo solto'
Confere 'midia fora da mesa: a leitura segue como no OBS (sem os campos da mesa)' ($e4.ok -and -not $e4.temRepete) "(codigo $($e4.codigo))"
$e5 = Lida 'Montada'
Confere 'cena montada pelo nome: recusado (602)' (-not $e5.ok -and $e5.codigo -eq 602) "(codigo $($e5.codigo))"
$e6 = Remoto 'SetMediaInputCursor' @{ inputName = 'Clipe'; mediaCursor = -5 }
Confere 'ponto negativo: recusado como no OBS' (-not $e6.ok) "(codigo $($e6.codigo))"
Agora 'fim'
$grav = ParaDeGravar

Diz "--- F. NA GRAVACAO (o que saiu de verdade)"
$antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$arg = ($tempos.Keys | ForEach-Object { "$_=$($tempos[$_])" }) -join ','
$saidaPy = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-midia-remota.py') $grav $arg 2>&1)
$ErrorActionPreference = $antesEAP
foreach ($l in $saidaPy) { $l = "$l"; Diz "  $l"; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Confere 'o analisador da gravacao rodou ate o fim' ([bool](@($saidaPy | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count))
Remove-Item $grav -Force -ErrorAction SilentlyContinue

try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-midia-remota.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW tocador\] controle remoto' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'registro: a senha do controle remoto nao aparece' (@($reg | Where-Object { $_ -match [regex]::Escape($senha) }).Count -eq 0)
Diz "NAO PROVADO AQUI: um controle de verdade (Stream Deck, Companion) falando com o programa; midia so de som; o que os pedidos de Parar, Proxima e Anterior fazem numa midia da mesa (ficaram como no OBS, de proposito); pedido chegando no meio do fechamento do programa."
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
