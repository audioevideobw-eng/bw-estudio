# Prova da tarefa 3.13b: tela Montar cena. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.13b.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-montar'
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
    # 1080p a 30 quadros por segundo e som sem perda, para medir a sincronia com folga
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=1`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1920`nBaseCY=1080`nOutputCX=1280`nOutputCY=720`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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
function Arrasta($e, [double]$x0, [double]$y0, [double]$x1, [double]$y1) {
    # em % do elemento, com o rato de verdade
    $r = $e.Current.BoundingRectangle
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width * $x0 / 100), [int]($r.Y + $r.Height * $y0 / 100)) | Out-Null; Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 150
    for ($k = 1; $k -le 20; $k++) {
        [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width * ($x0 + ($x1 - $x0) * $k / 20) / 100), [int]($r.Y + $r.Height * ($y0 + ($y1 - $y0) * $k / 20) / 100)) | Out-Null
        Start-Sleep -Milliseconds 40
    }
    [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 500
}
function BotaoDireito($e) {
    if (-not $e) { return }
    $r = $e.Current.BoundingRectangle
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 3)) | Out-Null; Start-Sleep -Milliseconds 150
    [BW.Mouse]::mouse_event(8, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(16, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 900
}
function QuadroDa([int]$idProcesso, [string]$fonte) {
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Fonte \d+: $([regex]::Escape($fonte));") { return $e } } catch {} }
    return $null
}
function RolaAte([int]$idProcesso, [string]$fonte) {
    # a grade das fontes rola: desce ate o quadro caber inteiro na area
    for ($k = 0; $k -lt 14; $k++) {
        $q = QuadroDa $idProcesso $fonte; if (-not $q) { return $null }
        $area = Acha $idProcesso 'Fontes da mesa'; if (-not $area) { return $q }
        $r = $q.Current.BoundingRectangle; $a = $area.Current.BoundingRectangle
        if (-not $r.IsEmpty -and $r.Y -ge $a.Y - 2 -and ($r.Y + $r.Height * 0.6) -le ($a.Y + $a.Height)) { return $q }
        [BW.Mouse]::SetCursorPos([int]($a.X + $a.Width / 2), [int]($a.Y + $a.Height / 2)) | Out-Null
        $giro = if ($r.IsEmpty -or $r.Y -gt $a.Y) { [uint32]4294967176 } else { [uint32]120 }
        [BW.Mouse]::mouse_event(0x0800, 0, 0, $giro, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 350
    }
    return (QuadroDa $idProcesso $fonte)
}
function Toca([string]$nome, [int]$espera = 500) {
    $e = Acha $id $nome
    if (-not $e) { Diz "  (nao achei na tela: $nome)"; $script:semControle++; return $false }
    return (Clica $e $espera)
}
function Retrato([string]$cena, [string]$nome) {
    $r = Pede 'GetSourceScreenshot' @{ sourceName = $cena; imageFormat = 'png'; imageWidth = 1920; imageHeight = 1080 }
    if (-not $r.requestStatus.result) { return $null }
    $arq = Join-Path $Saida "$nome.png"
    [IO.File]::WriteAllBytes($arq, [Convert]::FromBase64String(($r.responseData.imageData -replace '^data:image/png;base64,', '')))
    return $arq
}
function Editar([string]$cena) {
    $abriu = $false
    for ($vez = 0; $vez -lt 4 -and -not $abriu; $vez++) { Start-Sleep 2; BotaoDireito (RolaAte $id $cena); $m = Acha $id 'Editar cena'; if ($m) { $abriu = Clica $m 2500 } }
    return ($abriu -and [bool](Acha $id 'Atualizar na mesa'))
}
function NoArAgora { return "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" }
$cenaNova = 'Completa, pessoa à esquerda'
$marcas = New-Object System.Collections.Generic.List[object]
function Ponto([string]$nome) { Start-Sleep -Milliseconds 1200; $marcas.Add(@{ nome = $nome; t = (Seg) }); Start-Sleep -Milliseconds 2500 }
$analisar = Join-Path $PSScriptRoot 'analisar-3.13b.py'

New-Item $pasta -ItemType Directory -Force | Out-Null
& python -W ignore $analisar gerar $pasta
function Arq([string]$n) { return ((Join-Path $pasta $n) -replace '\\', '/') }

Diz "=== PROVA 3.13b (tela Montar cena) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
# tres fontes com imagem conhecida; a camera e a tela tem som proprio (1 kHz e 2,5 kHz)
foreach ($f in @(@('Câmera principal', 'palco.png', 'tom-1000.wav'), @('Tela do palestrante', 'slides.png', 'tom-2500.wav'), @('Intérprete', 'libras.png', ''))) {
    Pede 'CreateScene' @{ sceneName = $f[0] } | Out-Null
    Pede 'CreateInput' @{ sceneName = $f[0]; inputName = "$($f[0]) (entrada)"; inputKind = 'image_source'; inputSettings = @{ file = (Arq $f[1]) } } | Out-Null
    if ($f[2]) { Pede 'CreateInput' @{ sceneName = $f[0]; inputName = "Som de $($f[0])"; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Arq $f[2]); is_local_file = $true; looping = $true } } | Out-Null }
}
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 3
Foto '1-mesa'

# ---------- montar
Confere 'a mesa tem o botao Montar cena' ([bool](Acha $id 'Montar cena'))
Grava; Ponto 'antes'
Toca 'Montar cena' 3000 | Out-Null
Foto '2-montar'
Confere 'abre a tela nossa, com Por na mesa' ([bool](Acha $id 'Pôr na mesa'))
$nomes = Nomes $id
Confere 'as 7 camadas do modelo do dono estao na lista' (@($nomes | Where-Object { $_ -match '\|Camada ' }).Count -eq 7) "($(@($nomes | Where-Object { $_ -match '\|Camada ' }).Count))"
Toca 'Intérprete' 900 | Out-Null
Confere 'tocar numa entrada poe ela na janela vazia (Libras)' (Frase $id 'Intérprete faz o papel de Libras')
Toca 'Camada Câmera principal' | Out-Null; Toca 'Redonda' | Out-Null; if (Tem $id 'Editar: Borda') { Toca 'Editar: Borda' | Out-Null }; Toca 'Borda azul' | Out-Null
Toca 'Camada Fundo' | Out-Null; Toca 'Fundo Liso' | Out-Null; Toca 'Cor Verde' | Out-Null
Foto '3-fundo'
Toca 'Camada Libras' | Out-Null
$tela = Acha $id 'Tela da cena'
Confere 'a tela da cena existe' ([bool]$tela)
if ($tela) { Arrasta $tela 15 79 35 59 }
Toca 'Topo' 700 | Out-Null
Foto '4-montada'
Ponto 'montando'
Toca 'Pôr na mesa' 2500 | Out-Null
Foto '5-na-mesa'
Confere 'a cena virou um quadro da mesa' ([bool](QuadroDa $id $cenaNova))
$ar = NoArAgora
Confere 'montar e por na mesa nao mudou o ar' ($ar -eq 'Plateia') "($ar)"
Ponto 'na-mesa'
$r1 = Retrato $cenaNova 'cena-1'
Pede 'SetCurrentProgramScene' @{ sceneName = $cenaNova } | Out-Null
Ponto 'no-ar'; Ponto 'som-da-cena'

# ---------- esconder e mostrar com a cena no ar
# a pergunta "Esta no ar" some sozinha em segundos; em maquina lenta a foto demora mais que isso: toca ate a tela fechar
function Confirma {
    for ($k = 0; $k -lt 6; $k++) {
        $b = Acha $id 'Está no ar. Trocar agora?'; if (-not $b) { $b = Acha $id 'Atualizar na mesa' }
        if (-not $b) { return }
        Clica $b 700 | Out-Null
    }
}
$e1 = Editar $cenaNova
Confere 'botao direito tem Editar cena, e abre com Atualizar na mesa' $e1
Toca 'Esconder Libras' 700 | Out-Null
$bt = Acha $id 'Atualizar na mesa'; Clica $bt 500 | Out-Null
$pediu = ($bt -and $bt.Current.Name -eq 'Está no ar. Trocar agora?')
$rNo = Retrato $cenaNova 'cena-pediu'
Confere 'no ar, o primeiro toque so pergunta' $pediu
$tSome = Seg
Confirma
Start-Sleep 2; $tSome2 = Seg
$r2 = Retrato $cenaNova 'cena-sem-libras'

# ---------- som principal: a cena vira so imagem
$e2 = Editar $cenaNova
Toca 'Mostrar Libras' 700 | Out-Null; Toca 'Som principal' 700 | Out-Null
Confirma; Start-Sleep 2
Ponto 'som-principal'
$r3 = Retrato $cenaNova 'cena-de-novo'

# ---------- modelo salvo
$e3 = Editar $cenaNova
Toca 'Salvar como modelo' 1500 | Out-Null
$modelos = @(Get-ChildItem (Join-Path $appBW 'bw-cenas\modelos') -Filter *.bwcena -ErrorAction SilentlyContinue)
Confere 'Salvar como modelo grava o arquivo' ($modelos.Count -eq 1) "($($modelos.Count))"
if ($modelos.Count) {
    $txt = [IO.File]::ReadAllText($modelos[0].FullName)
    Confere 'o arquivo leva o papel, e nao a fonte nem pasta deste PC' (($txt -match '"papel":"Libras"') -and ($txt -notmatch 'Intérprete') -and ($txt -notmatch 'fonteUuid') -and ($txt -notmatch 'bw-montar'))
}
Toca 'Voltar para a mesa' 1500 | Out-Null

# ---------- MOVER da camera em tela cheia para a cena
Pede 'SetCurrentProgramScene' @{ sceneName = 'Câmera principal' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = $cenaNova } | Out-Null; Start-Sleep 2
# nesta maquina (sem placa de video) um quadro da cena leva uns 55 ms e o primeiro leva mais: com 300 ms o movimento cabe
# em poucos quadros e as vezes em nenhum. 1,5 s mostra se ele existe; a duracao de fabrica se confere no PC do dono.
Pede 'SetCurrentSceneTransitionDuration' @{ transitionDuration = 1500 } | Out-Null
$bm = Acha $id 'MOVER'; $tMover = Seg; Clica $bm 200 | Out-Null; Start-Sleep 5
$grav = ParaDeGravar

# ---------- peso: 7 camadas no ar por 2 minutos, contra uma fonte simples
function Peso([string]$cena) {
    Pede 'SetCurrentProgramScene' @{ sceneName = $cena } | Out-Null; Start-Sleep 5
    $a = (Pede 'GetStats' $null).responseData; $soma = 0; $n = 0
    for ($k = 0; $k -lt 24; $k++) { Start-Sleep 5; $s = (Pede 'GetStats' $null).responseData; $soma += $s.averageFrameRenderTime; $n++ }
    return @{ ms = [Math]::Round($soma / $n, 2); atrasados = ($s.renderSkippedFrames - $a.renderSkippedFrames); quadros = ($s.renderTotalFrames - $a.renderTotalFrames) }
}
$pSimples = Peso 'Câmera principal'; $pCena = Peso $cenaNova
Diz "  PESO (maquina sem placa de video, desenho por programa): fonte simples $($pSimples.ms) ms, $($pSimples.atrasados) de $($pSimples.quadros) atrasados; cena de 7 camadas $($pCena.ms) ms, $($pCena.atrasados) de $($pCena.quadros) atrasados"

# ---------- fechar e abrir: a cena volta igual
$r4 = Retrato $cenaNova 'cena-antes-de-fechar'
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro; $reg | Set-Content (Join-Path $Saida 'registro.txt') -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW cena\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'o desenho das janelas abriu na placa de video (sem erro de efeito)' (-not (@($reg | Where-Object { $_ -match 'desenho das janelas nao abriu' }).Count))
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'abriu de novo e ligou o controle' (Liga)
Start-Sleep 3
Confere 'depois de reabrir, a cena esta na mesa' ([bool](QuadroDa $id $cenaNova))
$r5 = Retrato $cenaNova 'cena-depois-de-reabrir'
Foto '6-reaberto'
# modelo salvo: refaz a cena do zero
Toca 'Montar cena' 3000 | Out-Null
$cartoes = @(Elementos $id | Where-Object { try { $_.Current.Name -eq $cenaNova -and $_.Current.ControlType.ProgrammaticName -match 'Button|CheckBox|RadioButton' } catch { $false } })
Diz "  cartoes com o nome do modelo: $($cartoes.Count)"
if ($cartoes.Count) { Clica $cartoes[0] 1500 | Out-Null }
Foto '7-modelo'
Toca 'Pôr na mesa' 2500 | Out-Null
$r6 = Retrato "$cenaNova 2" 'cena-do-modelo'
# apagar a fonte que esta dentro da cena nao derruba o programa
Pede 'RemoveScene' @{ sceneName = 'Intérprete' } | Out-Null; Start-Sleep 2
$r7 = Retrato $cenaNova 'cena-fonte-apagada'
Confere 'apagar uma fonte usada na cena nao derruba o programa' ((-not $pb.HasExited) -and [bool]$r7)
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho de novo' (Fecha $pb)
$reg2 = Registro
Diz "    vazamentos na 1a vez: $(@($reg | Where-Object { $_ -match 'memory leaks' })[0]); na 2a: $(@($reg2 | Where-Object { $_ -match 'memory leaks' })[0])"

# ---------- medidas
function Mede { $l = @(& python -W ignore $analisar @args 2>&1); $l | ForEach-Object { Diz "  $_" }; $script:lido = ($l -join "`n") }
Mede cena "$r1"; $m1 = $script:lido
Confere 'mascara redonda: circulo de verdade (largura e altura iguais, ate 2 pontos)' ($m1 -match 'circulo=ok')
Confere 'a imagem dentro da mascara nao foi esticada' ($m1 -match 'esticada=nao')
Confere 'a Libras arrastada esta por cima da tela, no lugar em que o rato soltou' ($m1 -match 'libras=por_cima')
Confere 'o fundo e o liso verde escolhido' ($m1 -match 'fundo=verde')
Mede igual "$r1" "$rNo"; Confere 'o primeiro toque no ar nao mudou a imagem' ($script:lido -match '^IGUAL')
Mede cena "$r2"; Confere 'esconder tira so a Libras' (($script:lido -match 'libras=nao') -and ($script:lido -match 'circulo=ok'))
Mede igual "$r1" "$r3"; Confere 'mostrar de novo volta igual' ($script:lido -match '^IGUAL')
Mede igual "$r4" "$r5"; Confere 'reabrir o programa: a cena volta igual' ($script:lido -match '^IGUAL')
Mede igual "$r4" "$r6"; Confere 'a cena feita do modelo salvo e igual' ($script:lido -match '^IGUAL')
Mede cena "$r7"; Confere 'sem a fonte apagada, o resto da cena continua' (($script:lido -match 'libras=nao') -and ($script:lido -match 'circulo=ok'))
$lista = ($marcas | ForEach-Object { "$($_.nome)=$($_.t)" }) -join ','
Mede gravacao "$grav" $lista; $g = $script:lido
Confere 'NA GRAVACAO: enquanto monta, o ar nao muda' ($g -match 'montagem=igual')
Confere 'NA GRAVACAO: a cena no ar tem o som das duas fontes, uma vez cada (-12 dB)' ($g -match 'som-da-cena t1000=-1[12]\.\d t2500=-1[12]\.\d')
Confere 'NA GRAVACAO: com Som principal, a cena e so imagem' ($g -match 'som-principal t1000=-([6-9]\d|1\d\d)\.\d t2500=-([6-9]\d|1\d\d)\.\d')
Mede piscar "$grav" "$tSome" "$tSome2"
Confere 'NA GRAVACAO: esconder com a cena no ar nao pisca' ($script:lido -match 'PISCAR quadros_ruins=0 de [1-9]\d*; a Libras mudou 1 ')
Mede mover "$grav" "$tMover"
Confere 'NA GRAVACAO: MOVER leva a camera da tela cheia para a janela, deslizando' ($script:lido -match 'MOVER no_meio=([5-9]|\d\d) ')
Diz "=== FIM: $($falhas.Count) falha(s) ==="
Diz "  (controles que a prova nao achou: $($script:semControle))"
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
