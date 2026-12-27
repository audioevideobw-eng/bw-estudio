# Prova do D2 (controle da midia na mesa): barra na PREVIA e no NO AR, marca de entrada, pausa sem estalo, Repetir, teclas. Maquina do GitHub.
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

Diz "=== PROVA D2 (controle da midia na mesa) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
foreach ($par in @(@('Clipe', 'Arquivo do clipe'), @('Clipe 2', 'Arquivo do clipe 2'))) {
    Pede 'CreateScene' @{ sceneName = $par[0] } | Out-Null
    Pede 'CreateInput' @{ sceneName = $par[0]; inputName = $par[1]; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $relogio; is_local_file = $true; looping = $false; restart_on_activate = $true } } | Out-Null
}
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 3

Diz "--- A. a barra so aparece para video ou som"
Confere 'com camera na PREVIA e no ar, nenhuma barra de midia aparece' (-not (Acha $id 'Barra de mídia: PRÉVIA') -and -not (Acha $id 'Barra de mídia: NO AR'))
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe' } | Out-Null; Start-Sleep 3
$bp = Caixa $id 'Barra de mídia: PRÉVIA'; $qp = Caixa $id 'Quadro da PRÉVIA'
Confere 'com um video na PREVIA, a barra aparece na PREVIA e nao no NO AR' ([bool]$bp -and -not (Acha $id 'Barra de mídia: NO AR'))
$medidaBarra = if ($bp -and $qp) { "barra $([int]$bp.Width)x$([int]$bp.Height) em $([int]$bp.Left),$([int]$bp.Top); quadro $([int]$qp.Width)x$([int]$qp.Height) em $([int]$qp.Left),$([int]$qp.Top)" } else { 'nao achada' }
Confere 'a barra tem 44 de altura e fica dentro do quadro da PREVIA, embaixo da imagem' ($bp -and $qp -and [Math]::Abs($bp.Height - 44) -le 1 -and $bp.Left -ge $qp.Left - 1 -and $bp.Right -le $qp.Right + 1 -and [Math]::Abs($bp.Bottom - $qp.Bottom) -le 4) "($medidaBarra)"
Confere 'a barra tem: voltar ao inicio, tocar, ponto e Repetir' ((Tem $id 'Voltar ao início: PRÉVIA') -and (Tem $id 'Tocar: PRÉVIA') -and (Tem $id 'Ponto da mídia: PRÉVIA') -and (Tem $id 'Repetir: PRÉVIA: desligado'))
Confere 'a barra mostra o tempo e a duracao (0:00 / 2:40) antes de tocar' (Frase $id '0:00 / 2:40') "($(@(Nomes $id | Where-Object { $_ -match '\d:\d\d / ' }) -join ' ; '))"
Foto 'barra-na-previa'

Grava
Diz "--- B. PREVIA: tocar, parar num ponto (marca), ir a um ponto; nada vai ao ar"
Agora 'previaToca'; Clica (Acha $id 'Tocar: PRÉVIA') 300 | Out-Null
Start-Sleep 4
$m1 = Midia 'Arquivo do clipe'
Confere 'Tocar na PREVIA: a midia toca' ($m1.estado -eq 'PLAYING' -and $m1.ms -gt 1500) "($($m1.estado), $($m1.ms) ms)"
Confere 'e o programa continua o mesmo (Plateia): nada foi ao ar' ((NoAr) -eq 'Plateia')
Clica (Acha $id 'Pausar: PRÉVIA') 300 | Out-Null
Start-Sleep 2
$m2 = Midia 'Arquivo do clipe'
Confere 'Pausar na PREVIA: a midia para no ponto' ($m2.estado -eq 'PAUSED' -and $m2.ms -gt 2000) "($($m2.estado), $($m2.ms) ms)"
Confere 'a PREVIA diz de onde entra (Entra a partir de ...)' (Frase $id 'Entra a partir de 0:')
ClicaEm (Acha $id 'Ponto da mídia: PRÉVIA') 0.55 | Out-Null
Start-Sleep 2
$m3 = Midia 'Arquivo do clipe'
Confere 'tocar no trilho da PREVIA em 55%: a midia vai para perto de 88 s e continua parada' ($m3.estado -eq 'PAUSED' -and [Math]::Abs($m3.ms - 88000) -le 2500) "($($m3.estado), $($m3.ms) ms)"
$marcaDita = "$(@(Nomes $id | Where-Object { $_ -match 'Entra a partir de' })[0])"
Confere 'a marca acompanha: Entra a partir de 1:25 a 1:30' ($marcaDita -match 'Entra a partir de 1:(2[5-9]|30)') "($marcaDita)"
Foto 'previa-com-marca'

Diz "--- C. CORTAR com marca: entra no ar do ponto marcado; a barra passa para o NO AR"
$cortar = Acha $id 'CORTAR'
Agora 'corte'; Clica $cortar 300 | Out-Null; Start-Sleep 2
$m4 = Midia 'Arquivo do clipe'
Confere 'depois do CORTAR: Clipe no ar, tocando a partir do ponto marcado (nao do comeco)' ((NoAr) -eq 'Clipe' -and $m4.estado -eq 'PLAYING' -and $m4.ms -gt 86000 -and $m4.ms -lt 96000) "($(NoAr), $($m4.estado), $($m4.ms) ms)"

Diz "--- D. pausar no ar: segura o quadro e cala o som; voltar a tocar continua do mesmo ponto"
Agora 'arPausa'; Clica (Acha $id 'Pausar: NO AR') 300 | Out-Null
Start-Sleep 2
$m5 = Midia 'Arquivo do clipe'
Confere 'Pausar no ar: a midia para e continua NO AR' ($m5.estado -eq 'PAUSED' -and (NoAr) -eq 'Clipe' -and $m5.ms -lt 99000) "($($m5.estado), $($m5.ms) ms)"
# com a midia parada no ar, as conferencias que demoram (ler a tela leva segundos)
Confere 'o registro diz que entrou pela marca da previa' ([bool](@(Registro | Where-Object { $_ -match "\[BW tocador\] 'Clipe' entrou no ar a partir de \d+ ms" }).Count))
$ba = Caixa $id 'Barra de mídia: NO AR'; $qa = Caixa $id 'Quadro NO AR'
Confere 'a barra aparece no NO AR, com 44 de altura, dentro do quadro' ($ba -and $qa -and [Math]::Abs($ba.Height - 44) -le 1 -and $ba.Left -ge $qa.Left - 1 -and $ba.Right -le $qa.Right + 1 -and [Math]::Abs($ba.Bottom - $qa.Bottom) -le 4)
Confere 'a barra do NO AR diz o tempo e quanto falta' ([bool](@(Nomes $id | Where-Object { $_ -match '1:\d\d / 2:40 . faltam 1:\d\d' }).Count)) "($(@(Nomes $id | Where-Object { $_ -match ' / 2:40' }) -join ' ; '))"
Confere 'a marca foi usada e sumiu da PREVIA' (-not (Frase $id 'Entra a partir de'))
Foto 'barra-no-ar'
$m5b = Midia 'Arquivo do clipe'
Confere 'parada mesmo: segundos depois a midia continua no mesmo ponto' ($m5b.estado -eq 'PAUSED' -and [Math]::Abs($m5b.ms - $m5.ms) -le 200) "($($m5.ms) -> $($m5b.ms) ms)"
Agora 'arVolta'; Clica (Acha $id 'Tocar: NO AR') 300 | Out-Null
Start-Sleep 3
$m6 = Midia 'Arquivo do clipe'
Confere 'Tocar de novo: continua do ponto em que parou (nao recomeca)' ($m6.estado -eq 'PLAYING' -and $m6.ms -gt $m5.ms -and $m6.ms -lt ($m5.ms + 8000)) "($($m5.ms) -> $($m6.ms) ms)"
Start-Sleep 10   # deixa o video passar dos 100 s (a cor muda): a gravacao mostra que continuou do mesmo ponto

Diz "--- E. Repetir liga na hora, sem reiniciar; voltar ao inicio; ir a um ponto no ar"
$rep = Acha $id 'Repetir: NO AR: desligado'
$antesRep = (Midia 'Arquivo do clipe').ms
Clica $rep 600 | Out-Null
$depoisRep = (Midia 'Arquivo do clipe').ms
Confere 'Repetir ligado: o botao e o ajuste da midia mudam' ((Tem $id 'Repetir: NO AR: ligado') -and (Repete 'Arquivo do clipe'))
Confere 'ligar o Repetir NAO reinicia o video' ($depoisRep -ge $antesRep -and $depoisRep -lt ($antesRep + 3000)) "($antesRep -> $depoisRep ms)"
$ini = Acha $id 'Voltar ao início: NO AR'
Agora 'arInicio'; Clica $ini 300 | Out-Null
Start-Sleep 3
$m7 = Midia 'Arquivo do clipe'
Confere 'Voltar ao inicio no ar: toca do comeco' ($m7.estado -eq 'PLAYING' -and $m7.ms -lt 6000) "($($m7.estado), $($m7.ms) ms)"
$tri = Acha $id 'Ponto da mídia: NO AR'
Agora 'arVai'; ClicaEm $tri 0.9375 | Out-Null
$m8 = Midia 'Arquivo do clipe'
Confere 'tocar no trilho do NO AR em 93,75%: vai para perto de 150 s, tocando' ($m8.estado -eq 'PLAYING' -and $m8.ms -gt 147500 -and $m8.ms -lt 156000) "($($m8.estado), $($m8.ms) ms)"
Start-Sleep 13
$m9 = Midia 'Arquivo do clipe'
Confere 'com Repetir ligado, ao chegar no fim volta ao comeco sozinho' ($m9.estado -eq 'PLAYING' -and $m9.ms -lt 15000) "($($m9.estado), $($m9.ms) ms)"
$tileDiz = "$(@(Nomes $id | Where-Object { $_ -match 'faltam \d' -and $_ -notmatch ' / ' })[0])"
Confere 'o quadro da fonte mostra quanto falta e o sinal de repetir' ($tileDiz -match 'faltam \d+:\d\d') "($tileDiz)"
Clica (Acha $id 'Repetir: NO AR: ligado') 600 | Out-Null
Confere 'Repetir desligado de novo' ((Tem $id 'Repetir: NO AR: desligado') -and -not (Repete 'Arquivo do clipe'))

Diz "--- F. a mesma fonte na PREVIA e NO AR: a barra da PREVIA some e diz Ja esta no ar"
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe' } | Out-Null; Start-Sleep 2
Confere 'mesma fonte na PREVIA e NO AR: a PREVIA diz Ja esta no ar e nao tem botoes' ((Frase $id 'Já está no ar') -and -not (Acha $id 'Tocar: PRÉVIA') -and -not (Acha $id 'Pausar: PRÉVIA') -and -not (Acha $id 'Ponto da mídia: PRÉVIA'))
Foto 'previa-ja-esta-no-ar'

Diz "--- G. teclas: Espaco toca e pausa a PREVIA e nunca corta; Home volta ao inicio; R liga o Repetir da selecionada"
$q2 = QuadroDa $id 'Clipe 2'; Mostra $id $q2; Clica $q2 1200 | Out-Null
$arAntes = NoAr
[System.Windows.Forms.SendKeys]::SendWait(' '); Start-Sleep 3
$k1 = Midia 'Arquivo do clipe 2'
Confere 'Espaco: a midia da PREVIA toca' ($k1.estado -eq 'PLAYING') "($($k1.estado), $($k1.ms) ms)"
Confere 'Espaco NAO corta: o programa continua o mesmo' ((NoAr) -eq $arAntes) "($(NoAr))"
[System.Windows.Forms.SendKeys]::SendWait(' '); Start-Sleep 2
$k2 = Midia 'Arquivo do clipe 2'
Confere 'Espaco de novo: pausa, e a marca aparece' ($k2.estado -eq 'PAUSED' -and (Frase $id 'Entra a partir de')) "($($k2.estado), $($k2.ms) ms)"
[System.Windows.Forms.SendKeys]::SendWait('{HOME}'); Start-Sleep 2
$k3 = Midia 'Arquivo do clipe 2'
Confere 'Home: volta ao inicio e apaga a marca' ($k3.estado -notin 'PLAYING', 'PAUSED' -and -not (Frase $id 'Entra a partir de')) "($($k3.estado))"
[System.Windows.Forms.SendKeys]::SendWait('r'); Start-Sleep 2
Confere 'R: liga o Repetir da fonte selecionada' (Repete 'Arquivo do clipe 2')
[System.Windows.Forms.SendKeys]::SendWait('r'); Start-Sleep 2
Confere 'R de novo: desliga' (-not (Repete 'Arquivo do clipe 2'))
Confere 'as teclas nao mudaram o que esta no ar' ((NoAr) -eq $arAntes)
Agora 'fim'
$grav = ParaDeGravar

Diz "--- H. NA GRAVACAO (o que saiu de verdade)"
$antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$arg = ($tempos.Keys | ForEach-Object { "$_=$($tempos[$_])" }) -join ','
$saidaPy = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-d2.py') ler $grav $arg 2>&1)
$ErrorActionPreference = $antesEAP
foreach ($l in $saidaPy) { $l = "$l"; Diz "  $l"; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Confere 'o analisador da gravacao rodou ate o fim' ([bool](@($saidaPy | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count))

Diz "--- I. guardado no evento: a marca volta depois de fechar e abrir"
[System.Windows.Forms.SendKeys]::SendWait(' '); Start-Sleep 3; [System.Windows.Forms.SendKeys]::SendWait(' '); Start-Sleep 2
ClicaEm (Acha $id 'Ponto da mídia: PRÉVIA') 0.625 | Out-Null; Start-Sleep 2
Confere 'marca de 1:40 feita em Clipe 2 antes de fechar' (Frase $id 'Entra a partir de 1:')
Pede 'SetInputSettings' @{ inputName = 'Arquivo do clipe 2'; inputSettings = @{ looping = $true } } | Out-Null
Fecha $pb; Start-Sleep 3
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou de novo' (Liga)
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe 2' } | Out-Null; Start-Sleep 3
Confere 'reaberto: a marca de Clipe 2 continua (Entra a partir de ...)' (Frase $id 'Entra a partir de 1:')
Confere 'reaberto: o Repetir de Clipe 2 continua ligado' ((Repete 'Arquivo do clipe 2') -and (Tem $id 'Repetir: PRÉVIA: ligado'))
Aperta $id 'CORTAR'; Start-Sleep 4
$r1 = Midia 'Arquivo do clipe 2'
Confere 'reaberto: CORTAR entra pela marca guardada (nao do comeco)' ((NoAr) -eq 'Clipe 2' -and $r1.estado -eq 'PLAYING' -and $r1.ms -gt 95000 -and $r1.ms -lt 112000) "($(NoAr), $($r1.estado), $($r1.ms) ms)"
Foto 'reaberto-no-ar'
Fecha $pb
Copy-Item (Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1).FullName (Join-Path $Saida 'registro.txt') -ErrorAction SilentlyContinue

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
