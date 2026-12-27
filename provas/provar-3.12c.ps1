# Prova da tarefa 3.12c (parte 1): TELA PRETA e OVERLAY de 3 a 8 na mesa. Maquina do GitHub.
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
function Dentro($e, $caixa) { try { $r = $e.Current.BoundingRectangle; return ($r.X -ge $caixa.X - 2 -and $r.Y -ge $caixa.Y - 2 -and ($r.X + $r.Width) -le ($caixa.X + $caixa.Width + 2) -and ($r.Y + $r.Height) -le ($caixa.Y + $caixa.Height + 2)) } catch { return $false } }
function QuadroDa([int]$idProcesso, [string]$fonte) {
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Fonte \d+: $([regex]::Escape($fonte));") { return $e } } catch {} }
    return $null
}
function NumeroNoQuadro([int]$idProcesso, [string]$fonte, [int]$n) {
    $q = QuadroDa $idProcesso $fonte; if (-not $q) { return $null }
    $caixa = $q.Current.BoundingRectangle
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Overlay $n(:|$)" -and (Dentro $e $caixa)) { return $e } } catch {} }
    return $null
}
function BotaoDaBarra([int]$idProcesso, [int]$n) {
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Overlay $n`: .*; (NO AR|fora do ar|livre)$") { return $e } } catch {} }
    return $null
}
$marcas = New-Object System.Collections.Generic.List[object]
function Ponto([string]$nome) { Start-Sleep -Milliseconds 1200; $marcas.Add(@{ nome = $nome; t = (Seg) }); Start-Sleep -Milliseconds 600 }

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

Diz "=== PROVA 3.12c parte 1 (TELA PRETA e OVERLAY 3 a 8) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
# uma placa magenta pequena no canto de cima, numa cena dela: e o que vai por cima do programa
Pede 'CreateScene' @{ sceneName = 'Placa' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Placa'; inputName = 'Cor da placa'; inputKind = 'color_source_v3'; inputSettings = @{ color = 4294902015; width = 320; height = 180 } } | Out-Null
# um tom de 1 kHz no programa, para provar que a TELA PRETA nao corta o som
Pede 'CreateInput' @{ sceneName = 'Palco aberto'; inputName = 'Tom da prova'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ($tom -replace '\\', '/'); is_local_file = $true; looping = $true } } | Out-Null
Pede 'CreateSceneItem' @{ sceneName = 'Plateia'; sourceName = 'Tom da prova' } | Out-Null
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
Start-Sleep 4
Foto 'mesa-antes'
Confere 'a mesa mostra a fonte Placa' ([bool](QuadroDa $id 'Placa'))
Confere 'cada fonte tem os numeros de overlay (o 5 dentro do quadro da Placa)' ([bool](NumeroNoQuadro $id 'Placa' 5))
Confere 'a barra OVERLAY mostra os 8, com 1 = Nome e 2 = Logo' ((Frase $id 'Overlay 1: Nome;') -and (Frase $id 'Overlay 2: Logo;') -and (Frase $id 'Overlay 8: Livre; livre'))
Confere 'a mesa tem o botao TELA PRETA' ([bool](Acha $id 'TELA PRETA: desligada'))

Grava
Ponto 'antes'
# 1o toque: so escolhe
Clica (NumeroNoQuadro $id 'Placa' 5) 600 | Out-Null
Ponto 'escolhido'
$escolheu = (Frase $id 'Overlay 5: Placa; fora do ar') -and (Frase $id 'Overlay 5: escolhido para esta fonte')
# 2o toque: no ar
Clica (NumeroNoQuadro $id 'Placa' 5) 600 | Out-Null
Ponto 'no-ar'
$noAr = (Frase $id 'Overlay 5: Placa; NO AR')
Foto 'mesa-overlay-no-ar'
# o overlay nao sai no corte
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
Ponto 'depois-do-corte'
# trava: fonte no ar nao troca de numero
Clica (NumeroNoQuadro $id 'Placa' 6) 600 | Out-Null
$travou = (Frase $id 'Overlay 5: Placa; NO AR') -and -not (Frase $id 'Overlay 6: Placa;')
# TELA PRETA: some tudo, o som continua; de novo, volta como estava
Clica (Acha $id 'TELA PRETA: desligada') 600 | Out-Null
Ponto 'tela-preta'
$pretaLigou = [bool](Acha $id 'TELA PRETA: LIGADA, a imagem está apagada')
Foto 'mesa-tela-preta'
Clica (Acha $id 'TELA PRETA: LIGADA, a imagem está apagada') 600 | Out-Null
Ponto 'voltou'
# tira pela barra
Clica (BotaoDaBarra $id 5) 600 | Out-Null
Ponto 'fora-do-ar'
$saiu = (Frase $id 'Overlay 5: Placa; fora do ar')
# ---------- MOVER: a mesma fonte nas duas cenas, uma vez a esquerda e outra a direita; o botao MOVER tem de fazer deslizar
Pede 'CreateScene' @{ sceneName = 'Mover A' } | Out-Null; Pede 'CreateScene' @{ sceneName = 'Mover B' } | Out-Null
$itA = Pede 'CreateInput' @{ sceneName = 'Mover A'; inputName = 'Caixa'; inputKind = 'color_source_v3'; inputSettings = @{ color = 4278255360; width = 200; height = 200 } }
$itB = Pede 'CreateSceneItem' @{ sceneName = 'Mover B'; sourceName = 'Caixa' }
$video = (Pede 'GetVideoSettings' $null).responseData
$larg = [int]$video.baseWidth; $alt = [int]$video.baseHeight
Pede 'SetSceneItemTransform' @{ sceneName = 'Mover A'; sceneItemId = [int]$itA.responseData.sceneItemId; sceneItemTransform = @{ positionX = 40; positionY = ($alt - 260) } } | Out-Null
Pede 'SetSceneItemTransform' @{ sceneName = 'Mover B'; sceneItemId = [int]$itB.responseData.sceneItemId; sceneItemTransform = @{ positionX = ($larg - 240); positionY = ($alt - 260) } } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Mover A' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Mover B' } | Out-Null; Start-Sleep 2
$temMover = [bool](Acha $id 'MOVER')
Ponto 'mover-antes'
Clica (Acha $id 'MOVER') 200 | Out-Null
$tMover = Seg
Start-Sleep 3
Ponto 'mover-depois'
Foto 'mesa-depois-do-mover'
$cenaDepois = "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)"
$transDepois = @((Pede 'GetSceneTransitionList' $null).responseData.transitions | ForEach-Object { "$($_.transitionName) [$($_.transitionKind)]" }) -join ', '
# ---------- D1 (teste do dono, 27/12): cortar para um video que JA esta no ar e ja acabou tem de tocar de novo, toda vez
& python -W ignore (Join-Path $PSScriptRoot 'gerar-videos.py') ($pasta -replace '\\', '/') | Out-Null
$vermelho = (Join-Path $pasta 'video-1-vermelho.mp4') -replace '\\', '/'
Pede 'CreateScene' @{ sceneName = 'Clipe' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Clipe'; inputName = 'Arquivo do clipe'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $vermelho; is_local_file = $true; looping = $false; restart_on_activate = $true } } | Out-Null
Start-Sleep 2
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe' } | Out-Null; Start-Sleep 1
$tD1 = Seg
Clica (Acha $id 'CORTAR') 300 | Out-Null     # 1a vez: entra no ar e toca (6 s)
Start-Sleep 9                                  # acabou, e continua no ar
for ($k = 0; $k -lt 5; $k++) {
    Pede 'SetCurrentPreviewScene' @{ sceneName = 'Clipe' } | Out-Null; Start-Sleep 1
    Clica (Acha $id 'CORTAR') 300 | Out-Null
    Start-Sleep 8
}
$tD1fim = Seg
$grav = ParaDeGravar
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | Set-Content (Join-Path $Saida 'registro.txt') -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW (overlay|tela preta)\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

Confere '1o toque no numero so ESCOLHE (a barra mostra a Placa no 5, fora do ar)' $escolheu
Confere '2o toque poe NO AR (a barra mostra NO AR)' $noAr
Confere 'trava: com a Placa no ar no 5, tocar no 6 nao troca o numero' $travou
Confere 'o botao TELA PRETA liga e mostra que esta ligada' $pretaLigou
Confere 'tocar no 5 da barra tira do ar' $saiu
Confere 'o registro anota o canal certo (overlay 5 = canal 25)' ([bool](@($reg | Where-Object { $_ -match "\[BW overlay\] 5 NO AR por cima do programa: 'Placa' \(canal 25\)" }).Count))

# o que foi para o ar, lido na gravacao
$lista = ($marcas | ForEach-Object { "$($_.nome)=$($_.t)" }) -join ','
$medidas = @(& python -W ignore (Join-Path $PSScriptRoot 'analisar-3.12c.py') $grav $lista 2>&1)
$medidas | ForEach-Object { Diz "  $_" }
function Medida([string]$nome) { $lin = "$(@($medidas | Where-Object { $_ -match "^MARCA $nome " })[0])"; $o = @{ placa = ($lin -match 'canto=placa'); preto = ($lin -match 'tudo=preto'); som = $(if ($lin -match 'som=(-?[\d.]+)') { [double]$Matches[1] } else { -999 }) }; return $o }
$mA = Medida 'antes'; $mE = Medida 'escolhido'; $mN = Medida 'no-ar'; $mC = Medida 'depois-do-corte'; $mP = Medida 'tela-preta'; $mV = Medida 'voltou'; $mF = Medida 'fora-do-ar'
Confere 'NA GRAVACAO: antes e so escolhido, a placa NAO aparece' (-not $mA.placa -and -not $mE.placa)
Confere 'NA GRAVACAO: no ar, a placa aparece por cima do programa' $mN.placa
Confere 'NA GRAVACAO: depois do corte para outra cena, a placa continua' $mC.placa
Confere 'NA GRAVACAO: com a TELA PRETA a imagem inteira fica preta, inclusive a placa' ($mP.preto -and -not $mP.placa)
Confere 'NA GRAVACAO: com a TELA PRETA o som continua (tom de 1 kHz no mesmo nivel de antes, ate 1 dB)' ($mP.som -gt -30 -and [Math]::Abs($mP.som - $mC.som) -le 1.0) "(antes $($mC.som) dB; com a tela preta $($mP.som) dB)"
Confere 'NA GRAVACAO: desligando a TELA PRETA volta como estava, com a placa' ($mV.placa -and -not $mV.preto)
Confere 'NA GRAVACAO: fora do ar, a placa some' (-not $mF.placa)

Confere 'a mesa tem o botao MOVER' $temMover
Confere 'a transicao Mover existe de fabrica na colecao' ($transDepois -match 'move_transition') "($transDepois)"
Confere 'o MOVER pos a previa no ar (Mover B)' ($cenaDepois -eq 'Mover B') "($cenaDepois)"
Confere 'o registro anota o corte pelo MOVER' ([bool](@($reg | Where-Object { $_ -match '\[BW mesa\] corte pedido \(move_transition\)' }).Count))
$mv = "$(@(& python -W ignore (Join-Path $PSScriptRoot 'analisar-3.12c.py') $grav "mover=$tMover" 2>&1 | Where-Object { $_ -match '^MOVER' })[0])"
Diz "  $mv"
$ini = if ($mv -match 'inicio=([\d.]+)') { [double]$Matches[1] } else { -1 }; $fim = if ($mv -match 'fim=([\d.]+)') { [double]$Matches[1] } else { -1 }; $meio = if ($mv -match 'no_meio=(\d+)') { [int]$Matches[1] } else { 0 }; $volta = if ($mv -match 'voltou=(\d+)') { [int]$Matches[1] } else { 99 }
Confere 'NA GRAVACAO: a caixa comeca a esquerda e termina a direita' ($ini -ge 0 -and $ini -lt 0.25 -and $fim -gt 0.75) "(centro da caixa: de $ini a $fim da largura)"
Confere 'NA GRAVACAO: a caixa DESLIZA (pelo menos 4 quadros com ela no meio do caminho, sem andar para tras)' ($meio -ge 4 -and $volta -eq 0) "($meio quadros no meio; $volta vezes para tras)"

$recomecos = @($reg | Where-Object { $_ -match "\[BW midia\] 'Clipe' ja estava no ar: recomeca" }).Count
Confere 'D1: nos 5 cortes para o video que ja estava no ar e acabado, o programa pediu o recomeco 5 vezes (registro)' ($recomecos -eq 5) "($recomecos)"
$d1 = "$(@(& python -W ignore (Join-Path $PSScriptRoot 'analisar-3.12c.py') $grav "vermelho=$tD1,fim=$tD1fim" 2>&1 | Where-Object { $_ -match '^VERMELHO' })[0])"
Diz "  $d1"
$inicios = if ($d1 -match 'inicios=(\d+)') { [int]$Matches[1] } else { 0 }
Confere 'D1, NA GRAVACAO: o video comecou 6 vezes (a 1a e mais 5 cortes com ele ja acabado no ar)' ($inicios -eq 6) "($inicios inicios)"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
