# Prova da tarefa 3.17: Saidas de video. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.17.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-telas'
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
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`nTelaDeBancada=1390,40,200,113`n", $utf8)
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
function Toca([string]$nome, [int]$espera = 900) {
    $e = Acha $id $nome
    if (-not $e) { Diz "  (nao achei na tela: $nome)"; $script:semControle++; return $false }
    return (Clica $e $espera)
}
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1200 }
function CorEm([int]$x, [int]$y) {
    $b = New-Object System.Drawing.Bitmap 1, 1; $g = [System.Drawing.Graphics]::FromImage($b)
    try { $g.CopyFromScreen($x, $y, 0, 0, (New-Object System.Drawing.Size 1, 1)); $c = $b.GetPixel(0, 0) } finally { $g.Dispose(); $b.Dispose() }
    if ($c.R -gt 150 -and $c.G -gt 150) { return 'amarelo' }; if ($c.R -gt 150) { return 'vermelho' }; if ($c.G -gt 90 -and $c.B -lt 90) { return 'verde' }
    if ($c.R -lt 20 -and $c.G -lt 20 -and $c.B -lt 20) { return 'preto' }; return "outra($($c.R),$($c.G),$($c.B))"
}
function Telao { return (CorEm 1500 110) }
function Cena([string]$nome, [long]$cor) {
    Pede 'CreateScene' @{ sceneName = $nome } | Out-Null
    Pede 'CreateInput' @{ sceneName = $nome; inputName = "$nome (cor)"; inputKind = 'color_source_v3'; inputSettings = @{ color = $cor; width = 1920; height = 1080 } } | Out-Null
}

# com a saida ligada ha duas janelas do programa: fecha a da mesa, como o X dela
function Fecha($p) {
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $quem = New-Object System.Windows.Automation.PropertyCondition ([System.Windows.Automation.AutomationElement]::ProcessIdProperty), $p.Id
    foreach ($j in $raiz.FindAll([System.Windows.Automation.TreeScope]::Children, $quem)) {
        if ($j.Current.Name -match 'Cenas:') { $j.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).Close() }
    }
    if (-not $p.WaitForExit(25000)) { Diz '  (nao fechou sozinho em 25 s; encerrado a forca)'; try { Stop-Process -Id $p.Id -Force } catch {}; return $false }
    return $true
}

Diz "=== PROVA 3.17 (Saidas de video) em $(Get-Date -Format u) ==="
Diz "  A maquina de prova tem uma tela so: um canto dela faz as vezes do telao. Cabo que solta e tela de verdade NAO sao provados aqui."
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
Cena 'Verde' 4278235136; Cena 'Vermelha' 4278190335
Pede 'SetCurrentProgramScene' @{ sceneName = 'Verde' } | Out-Null
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Vermelha' } | Out-Null; Start-Sleep 2

Diz "--- 1. Abrir e ligar"
Aperta $id 'Saídas de vídeo'; Start-Sleep 3
Confere 'abre dentro da mesa, com a saida e a protecao' ((Tem $id 'Voltar para a mesa') -and (Tem $id 'Ligar Tela 2') -and (Frase $id 'nunca abre por cima da mesa'))
Foto '1-aberta'
$antes = Telao
Toca 'Ligar Tela 2' 1500 | Out-Null; Foto '2-ligada'
Confere 'ligada mostra o Master' ((Telao) -eq 'verde') "(antes $antes, agora $(Telao))"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Vermelha' } | Out-Null; Start-Sleep 2
Confere 'o Master acompanha o corte' ((Telao) -eq 'vermelho') "($(Telao))"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Verde' } | Out-Null; Start-Sleep 2

Diz "--- 2. O que aparece"
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Vermelha' } | Out-Null; Start-Sleep 1
Toca 'Mostrar: Prévia' 1200 | Out-Null; Confere 'Previa' ((Telao) -eq 'vermelho') "($(Telao))"
Toca 'Mostrar: Tela preta' 1200 | Out-Null; Confere 'Tela preta' ((Telao) -eq 'preto') "($(Telao))"
Toca 'Mostrar: Vermelha' 1200 | Out-Null; Confere 'uma fonte fixa' ((Telao) -eq 'vermelho') "($(Telao))"
Foto '3-fonte-fixa'
Pede 'SetCurrentProgramScene' @{ sceneName = 'Vermelha' } | Out-Null; Start-Sleep 1; Pede 'SetCurrentProgramScene' @{ sceneName = 'Verde' } | Out-Null; Start-Sleep 2
Confere 'o corte nao muda a fonte fixa' ((Telao) -eq 'vermelho') "($(Telao))"
Toca 'Tudo no Master' 1200 | Out-Null; Confere 'Tudo no Master' ((Telao) -eq 'verde') "($(Telao))"
Toca 'Mostrar: Master sem GC' 1200 | Out-Null; Confere 'Master sem GC mostra o que esta no ar' ((Telao) -eq 'verde') "($(Telao))"

Diz "--- 3. Fechar a tela, reabrir o programa"
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
Confere 'de volta na mesa, a saida continua' ((Telao) -eq 'verde') "($(Telao))"
Foto '4-mesa'
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb); Start-Sleep 1
Confere 'fechou: a janela da saida foi junto' ((Telao) -ne 'verde') "($(Telao))"
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
$pb = Abre; Start-Sleep 28; $id = $pb.Id
Confere 'controle ligou de novo' (Liga)
Confere 'reabriu: a saida voltou ligada' ((Telao) -eq 'verde') "($(Telao))"
Aperta $id 'Saídas de vídeo'; Start-Sleep 2
Toca 'Desligar Tela 2' 1200 | Out-Null; Confere 'desligar tira a imagem' ((Telao) -ne 'verde') "($(Telao))"
Foto '5-desligada'

Diz "--- 4. Peso: ligar e desligar 10 vezes"
for ($i = 0; $i -lt 10; $i++) { Toca 'Ligar Tela 2' 500 | Out-Null; Toca 'Desligar Tela 2' 500 | Out-Null }
Confere 'dez vezes, e o programa segue de pe' (-not $pb.HasExited)
Aperta $id 'Voltar para a mesa'; Start-Sleep 1
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho de novo' (Fecha $pb)
$mem = @(Registro | Where-Object { $_ -match 'Number of memory leaks: (\d+)' } | Select-Object -Last 1); Diz "  $mem"
Diz "=== FIM: $($falhas.Count) falha(s) ==="
Diz "  (controles que a prova nao achou: $($script:semControle))"
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
