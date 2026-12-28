# Item M (desenho do dono, 28/12 08h44): MULT REC. Um arquivo por input marcado, liga e desliga a qualquer momento, com ou sem o REC.
# No meio de um REC, liga e desliga tres vezes: o REC nao pode perder quadro nem parar, e os trechos abrem inteiros, com som e imagem juntos.
# Uso: powershell -File provar-mult.ps1 -Bw C:\p\bw -Saida C:\p\saida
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


Diz "=== PROVA DO MULT REC (item M) em $(Get-Date -Format u) ==="
New-Item $pasta -ItemType Directory -Force | Out-Null
function Escreve([int]$idProcesso, [string]$campo, [string]$texto) {
    $e = Acha $idProcesso $campo 'Edit'; $vp = $null
    if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) { $vp.SetValue($texto); Start-Sleep -Milliseconds 200; return }
    $script:semControle++
}
function Grava { Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date; Start-Sleep 3 }
function ParaDeGravar { $g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4; return $g }

function Janela([int]$idProcesso, [string]$titulo, [int]$vezes = 10) {
    $c = New-Object System.Windows.Automation.AndCondition((New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)), (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, $titulo)), (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Window)))
    for ($v = 0; $v -lt $vezes; $v++) { try { $j = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c); if ($j) { return $j } } catch {}; Start-Sleep -Milliseconds 400 }
    return $null
}
function AchaComeco2([string]$comeco) { foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -like "$comeco*" -and $e.Current.ControlType.ProgrammaticName -match 'Button|CheckBox') { return $e } } catch {} }; return $null }
function FechaJanela($j) { $wp = $null; try { if ($j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.Close(); Start-Sleep 1; return $true } } catch {}; return $false }
# a cor de um ponto da tela, dentro de um elemento (0 a 1)
function CorNaTela($e, [double]$x, [double]$y) {
    $r = $e.Current.BoundingRectangle; $b = New-Object System.Drawing.Bitmap 1, 1; $gr = [System.Drawing.Graphics]::FromImage($b)
    $gr.CopyFromScreen([int]($r.X + $r.Width * $x), [int]($r.Y + $r.Height * $y), 0, 0, (New-Object System.Drawing.Size 1, 1)); $c = $b.GetPixel(0, 0); $gr.Dispose(); $b.Dispose(); return $c
}
function Branca($e) { $n = 0; foreach ($x in 0.1, 0.5, 0.9) { foreach ($y in 0.1, 0.5, 0.9) { $c = CorNaTela $e $x $y; if ($c.R -gt 245 -and $c.G -gt 245 -and $c.B -gt 245) { $n++ } } }; return ($n -ge 7) }
# grava 2 s do que esta no ar e devolve a cor de cada ponto pedido (x,y em %)
function NoAr([string]$pontos) {
    Pede 'StartRecord' $null | Out-Null; Start-Sleep 2; $g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 2
    $l = & python (Join-Path $PSScriptRoot 'pontos-no-ar.py') $g $pontos 2>&1; Remove-Item $g -Force -ErrorAction SilentlyContinue; return "$l"
}
function Perto([string]$lida, [int[]]$quer, [int]$tol = 28) { $p = $lida -split ','; if ($p.Count -ne 3) { return $false }; for ($i = 0; $i -lt 3; $i++) { if ([math]::Abs([int]$p[$i] - $quer[$i]) -gt $tol) { return $false } }; return $true }
function Regua([string]$nome, [int]$v) { $e = Acha $id $nome 'Slider'; $rv = $null; if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$rv)) { $rv.SetValue($v); Start-Sleep -Milliseconds 300; return $true }; Diz "  (nao achei a regua '$nome')"; $script:semControle++; return $false }
# botao da fila: direto, ou dentro do menu do grupo quando a tela e estreita
# mesa nova (28/12): as telas moram no painel Ajustes, em blocos; o painel fecha sozinho depois do toque
function DoPainel([string]$nome) {
    $m = Acha $id 'Ajustes' 'Button'; if (-not $m) { Diz "  (sem o botao Ajustes)"; $script:semControle++; return }
    Clica $m 900 | Out-Null; $b = Acha $id $nome 'Button'
    if ($b -and $b.Current.BoundingRectangle.Width -gt 2) { Clica $b 1500 | Out-Null } else { Diz "  (sem '$nome' no painel Ajustes)"; $script:semControle++; [System.Windows.Forms.SendKeys]::SendWait('{ESC}') }
}
$py = Join-Path $PSScriptRoot 'analisar-mult.py'
$mult = Join-Path $pasta 'mult'; Remove-Item $mult -Recurse -Force -ErrorAction SilentlyContinue; New-Item $mult -ItemType Directory -Force | Out-Null
$rec = Join-Path $pasta 'rec'; New-Item $rec -ItemType Directory -Force | Out-Null
$fator = [Environment]::ProcessorCount; Diz "  maquina com $fator nucleos e sem placa de video: tudo no processador (x264), o pior caso"
Prepara
$ini = Join-Path $appBW 'user.ini'
[System.IO.File]::WriteAllText($ini, ([System.IO.File]::ReadAllText($ini, $utf8) + "MultRecPasta=$($mult -replace '\\','/')`nMultRecQualidade=1`n"), $utf8)
$perf = Join-Path $appBW 'basic\profiles\Rotas\basic.ini'
[System.IO.File]::WriteAllText($perf, ([System.IO.File]::ReadAllText($perf, $utf8) -replace 'FPSCommon=60', 'FPSCommon=30' -replace '\[AdvOut\]', "[AdvOut]`nRecFilePath=$($rec -replace '\\','/')"), $utf8)
$arqCenas = Join-Path $appBW 'basic\scenes\Convencao.json'
& python $py preparar $arqCenas (Join-Path $pasta 'claroes.mp4') (Join-Path $pasta 'voz.wav')
function Alvo([string]$comeco) { foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -like "$comeco*" -and $e.Current.ControlType.ProgrammaticName -match 'Button|CheckBox') { return $e } } catch {} }; return $null }
# rola a lista com a roda do rato ate o botao ficar a vista, e clica: como o operador faz
function Vira([string]$nome) {
    for ($v = 0; $v -lt 25; $v++) {
        $e = Acha $id $nome; $lista = Acha $id 'Inputs do MULT REC'
        if (-not $e -or -not $lista) { break }
        $r = $e.Current.BoundingRectangle; $l = $lista.Current.BoundingRectangle
        if ($r.Top -ge $l.Top - 1 -and $r.Bottom -le $l.Bottom + 1) { Clica $e 800 | Out-Null; return }
        [BW.Mouse]::SetCursorPos([int]($l.X + $l.Width / 2), [int]($l.Y + $l.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 150
        [Rodinha]::Gira($(if ($r.Bottom -gt $l.Bottom) { -120 } else { 120 })); Start-Sleep -Milliseconds 300
    }
    Diz "  (nao alcancei '$nome')"; $script:semControle++
}
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class Rodinha { [DllImport("user32.dll")] static extern void mouse_event(uint f, uint x, uint y, int d, UIntPtr e); public static void Gira(int d) { mouse_event(0x0800, 0, 0, d, UIntPtr.Zero); } }'
function Ligados { return @(Registro | Where-Object { $_ -match 'BW mult rec\] LIGADO' }).Count }
function Arquivos { return @(Get-ChildItem $mult -File | Sort-Object Name) }
function Estat { return (Pede 'GetStats' $null).responseData }

$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'abriu, e o controle remoto respondeu' (Liga)
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Plateia' } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Claroes' } | Out-Null; Start-Sleep 2

Diz '--- 1. a janela'
$b = Alvo 'MULT REC: desligado'; Confere 'botao proprio na linha de cima, entre GRAVAR e TRANSMITIR' ($b -and $b.Current.BoundingRectangle.X -gt (Acha $id 'GRAVAR' 'Button').Current.BoundingRectangle.X -and $b.Current.BoundingRectangle.X -lt (Alvo 'TRANSMITIR').Current.BoundingRectangle.X)
Clica $b 1500 | Out-Null
$j = Janela $id 'MULT REC'; Confere 'sem nada marcado, o botao abre a escolha e nao grava' ([bool]$j -and (Arquivos).Count -eq 0)
foreach ($nome in 'Claroes', 'Plateia', 'Voz do palco') { Vira "${nome}: fora do MULT REC"; Confere "marcado: $nome" (Tem $id "${nome}: entra no MULT REC") }
Foto 'mult-1-janela'
FechaJanela $j | Out-Null

Diz '--- 1b. controle: um REC sozinho, sem MULT REC'
Pede 'StartRecord' $null | Out-Null; Start-Sleep 60; $g0 = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
$c0 = & python $py 'controle' $g0 2>&1; $c0 | ForEach-Object { Diz "$_" }

Diz '--- 2. um REC inteiro, com o MULT REC ligado tres vezes no meio'
$a = Estat
Pede 'StartRecord' $null | Out-Null; Start-Sleep 8
foreach ($vez in 1..3) {
    $b = Alvo 'MULT REC: desligado'; Clica $b 600 | Out-Null
    $on = Alvo 'MULT REC: GRAVANDO'; Confere "vez ${vez}: o botao diz que grava 3 inputs" ($on -and $on.Current.Name -eq 'MULT REC: GRAVANDO 3 input(s)') "($(if ($on) { $on.Current.Name }))"
    Start-Sleep 12; if ($vez -eq 2) { Foto 'mult-2-gravando' }
    Clica (Alvo 'MULT REC: GRAVANDO') 1000 | Out-Null
    Confere "vez ${vez}: desligou, e o REC continua" ([bool](Alvo 'MULT REC: desligado') -and (Pede 'GetRecordStatus' $null).responseData.outputActive)
    Start-Sleep 5
}
$g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4; $d = Estat
Diz "  o programa inteiro: quadros de desenho pulados $($d.renderSkippedFrames - $a.renderSkippedFrames) de $($d.renderTotalFrames - $a.renderTotalFrames); de saida $($d.outputSkippedFrames - $a.outputSkippedFrames) de $($d.outputTotalFrames - $a.outputTotalFrames)"
$arqs = Arquivos; $arqs | ForEach-Object { Diz "  $($_.Name)  $([math]::Round($_.Length / 1MB, 2)) MB" }
Confere 'tres rodadas de tres arquivos, numeradas 001, 002 e 003, nenhum por cima do outro' ($arqs.Count -eq 9 -and @($arqs | Where-Object { $_.Name -match '^MULT 00[123] - ' }).Count -eq 9) "($($arqs.Count))"
function Olha([string[]]$argumentos) { $s = & python $py @argumentos 2>&1; foreach ($l in $s) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }; if (-not (@($s | Where-Object { "$_" -match '^\[(PASSOU|FALHOU)\]' }).Count)) { Confere "a analise ($($argumentos[0])) terminou" $false } }
Olha @('rec', $g)
Olha @('trechos', $mult, (Join-Path (Split-Path $g) 'folga.json'))

Diz '--- 3. com ele ligado: tirar um so para aquele; apagar um input fecha o arquivo dele; fechar o programa fecha os outros'
Get-ChildItem $mult -File | Remove-Item -Force
Clica (Alvo 'MULT REC: desligado') 3000 | Out-Null
$aj = Acha $id 'Ajustes' 'Button'; Clica $aj 900 | Out-Null; Aperta $id 'MULT REC: inputs'; $j = Janela $id 'MULT REC'; Confere 'a escolha abre tambem pelos Ajustes, com ele gravando' ([bool]$j)
Vira 'Voz do palco: entra no MULT REC'; Start-Sleep 2
Confere 'desmarcar a Voz do palco: os outros dois continuam' ([bool](Acha $id 'MULT REC: GRAVANDO 2 input(s)'))
Vira 'Voz do palco: fora do MULT REC'; Start-Sleep 2
Confere 'marcar de novo: volta a gravar, em arquivo novo' ([bool](Acha $id 'MULT REC: GRAVANDO 3 input(s)') -and @(Arquivos | Where-Object { $_.Name -like '*Voz do palco*' }).Count -eq 2)
Foto 'mult-3-janela-gravando'
FechaJanela $j | Out-Null
Pede 'RemoveScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 4
Confere 'input apagado com ele ligado: o arquivo dele fecha e os outros seguem' ([bool](Acha $id 'MULT REC: GRAVANDO 2 input(s)'))
Start-Sleep 5
Get-ChildItem $mult -File | Where-Object { $_.Name -like '*Claroes*' } | ForEach-Object { Diz "  antes de fechar: $($_.Name) $($_.Length)" }
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho com o MULT REC ligado' (Fecha $pb)
Olha @('inteiros', $mult, (Join-Path (Split-Path $g) 'folga.json'))
$reg = Registro; $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro.txt" -Encoding UTF8
$reg | Where-Object { $_ -match 'BW mult rec' } | ForEach-Object { Diz ('  registro: ' + ($_ -replace '^[\d:.]+ ', '')) }
$vaz = "$(@($reg | Where-Object { $_ -match 'Number of memory leaks: (\d+)' }) | Select-Object -Last 1)" -replace '^.*leaks: ', ''; Confere 'sem vazamento de memoria' ($vaz -eq '0') "($vaz)"
Confere 'nenhuma queda registrada' (@(Get-ChildItem (Join-Path $appBW 'crashes') -File -ErrorAction SilentlyContinue).Count -eq 0)

Diz '--- 4. aberto de novo: as marcas voltam com o evento; comecar junto com o REC'
Get-ChildItem $mult -File | Remove-Item -Force
$ini2 = [System.IO.File]::ReadAllText($ini, $utf8) -replace '\[BWEstudio\]', "[BWEstudio]`nMultRecJunto=true"; [System.IO.File]::WriteAllText($ini, $ini2, $utf8)
Remove-Item (Join-Path $appBW '.sentinel') -Recurse -Force -ErrorAction SilentlyContinue
$pb = Abre; Start-Sleep 25; $id = $pb.Id; $null = Liga
Confere 'abriu desligado' ([bool](Alvo 'MULT REC: desligado') -and (Arquivos).Count -eq 0)
Pede 'StartRecord' $null | Out-Null; Start-Sleep 5
Confere 'opcao "comecar junto com o REC": ligou com o GRAVAR, com os inputs marcados antes' ([bool](Alvo 'MULT REC: GRAVANDO 2 input(s)'))
$g2 = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
Confere 'e parou com ele' ([bool](Alvo 'MULT REC: desligado') -and (Arquivos).Count -eq 2)
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho (segunda abertura)' (Fecha $pb)
Registro | Where-Object { $_ -match '\[BW mult rec\]' } | ForEach-Object { Diz ('  registro: ' + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
