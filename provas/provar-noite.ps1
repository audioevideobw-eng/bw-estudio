# Prova da noite de 28/12: fila de botoes, GC, cronometro, PIP, overlay, Ajustar imagem e as telas novas do som. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-noite.ps1 -Bw C:\p\bw -Saida C:\p\saida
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


Diz "=== PROVA DA NOITE 28/12 em $(Get-Date -Format u) ==="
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

Prepara
# duas fontes do exemplo passam a contar como fonte adicionada pela mesa (e o que o Ajustar imagem aceita)
$arqCenas = Join-Path $appBW 'basic\scenes\Convencao.json'
& python (Join-Path $PSScriptRoot 'pontos-no-ar.py') 'marcar' $arqCenas (Join-Path $pasta 'filme.mp4')
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'abriu, e o controle remoto respondeu' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1
Foto '01-mesa'
$zero = NoAr '50,50 50,92 5.3,85 88,85 50,8'; $z = $zero -split ' '
Diz "  no ar, sem nada por cima: $zero"

Diz '--- mesa nova'
foreach ($peca in 'Adicionar input', 'Som', 'Ajustes', 'GRAVAR', 'TRANSMITIR', 'CORTAR', 'Volume do MASTER', 'Volume da gravação') { $e = Acha $id $peca; Confere "na mesa, a vista: $peca" ($e -and $e.Current.BoundingRectangle.Width -gt 8 -and $e.Current.BoundingRectangle.Height -gt 8) }
$g = Acha $id 'GRAVAR' 'Button'; $aj = Acha $id 'Ajustes' 'Button'
if ($g -and $aj) { Confere 'GRAVAR na mesma linha de Ajustes, a direita' (([math]::Abs($g.Current.BoundingRectangle.Y - $aj.Current.BoundingRectangle.Y) -lt 6) -and $g.Current.BoundingRectangle.X -gt $aj.Current.BoundingRectangle.X + 300) }
$velhos = @(Nomes $id | Where-Object { $_ -cmatch 'PRÉVIA|[Pp]révia|\bfonte|\bFonte' }); Confere 'nenhum nome antigo (previa, fonte) na mesa' ($velhos.Count -eq 0) "($(($velhos | Select-Object -First 4) -join ' ; '))"
Clica $aj 900 | Out-Null; Foto '01b-painel-ajustes'; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1

Diz '--- H. pergunta e fila'
Clica (AchaComeco2 'TRANSMITIR') 900 | Out-Null
$sim = Acha $id 'Entrar ao vivo' 'Button'; $nao = Acha $id 'Agora não' 'Button'
Confere 'pergunta Entrar AO VIVO: os dois botoes inteiros' ($sim -and $nao -and $sim.Current.BoundingRectangle.Width -gt 100 -and $nao.Current.BoundingRectangle.Width -gt 80) "($([int]$sim.Current.BoundingRectangle.Width) e $([int]$nao.Current.BoundingRectangle.Width))"
Foto '02-pergunta'
Clica $nao 900 | Out-Null
Confere 'Agora nao fecha a pergunta e nada foi transmitido' (-not (Pede 'GetStreamStatus' $null).responseData.outputActive)

Diz '--- D. GC'
DoPainel 'GC'
$j = Janela $id 'GC: nomes e logo'; Confere 'a janela GC abriu' ([bool]$j)
Escreve $id 'Nome da pessoa' 'Ana Souza'; Escreve $id 'Cargo da pessoa' 'Diretora'; Aperta $id 'Adicionar pessoa'; Start-Sleep 2
$t = Acha $id 'Como vai ficar'
Confere 'a telinha do GC mostra imagem (nao esta branca)' ($t -and -not (Branca $t))
Foto '03-gc'
$b = AchaComeco2 'Pôr o nome no ar'; Clica $b 1500 | Out-Null
$l = (NoAr '50,92 5.3,85 50,8') -split ' '
Confere 'nome no ar: barra escura e faixa ambar' ((Perto $l[0] @(16, 20, 28)) -and (Perto $l[1] @(255, 181, 71) 45)) "($l)"
Foto '04-gc-no-ar'
Clica (AchaComeco2 'Tirar o nome do ar') 1500 | Out-Null
$l = (NoAr '50,92 50,8') -split ' '; Confere 'nome fora do ar: a imagem volta como era' ((Perto $l[0] @($z[1] -split ',' | ForEach-Object { [int]$_ }))) "($l)"
Confere 'fechou a janela GC' (FechaJanela $j)

Diz '--- D. cronometro'
DoPainel 'Cronômetro'
$j = Janela $id 'Cronômetro'; Confere 'a janela Cronometro abriu' ([bool]$j)
Aperta $id 'Começar a contar'; Start-Sleep 1; Clica (AchaComeco2 'Pôr o cronômetro no ar') 1500 | Out-Null
Foto '05-cronometro'
$l = (NoAr '43,5') -split ' '; Confere 'cronometro no ar' (Perto $l[0] @(16, 20, 28)) "($l)"
Clica (AchaComeco2 'Tirar o cronômetro do ar') 1000 | Out-Null; FechaJanela $j | Out-Null

Diz '--- E. PIP'
DoPainel 'PIP'
$j = Janela $id 'PIP'; Confere 'a janela PIP abriu' ([bool]$j)
$cx = Acha $id 'Input que aparece pequeno' 'ComboBox'; if ($cx) { $cx.SetFocus(); Start-Sleep -Milliseconds 300; [System.Windows.Forms.SendKeys]::SendWait('{DOWN}{DOWN}'); Start-Sleep 1 }
Clica (AchaComeco2 'Pôr o PIP no ar') 1500 | Out-Null
$l = (NoAr '84.5,82 50,50') -split ' '
Confere 'PIP no ar embaixo a direita, e o resto da imagem igual' ($l[0] -ne $z[3] -and (Perto $l[1] @($z[0] -split ',' | ForEach-Object { [int]$_ }))) "($l; antes $($z[3]))"
Foto '06-pip'
Clica (AchaComeco2 'Tirar o PIP do ar') 1000 | Out-Null; FechaJanela $j | Out-Null

Diz '--- F. overlay'
$v = 0; foreach ($num in 1..8) { if (AchaComeco2 "Overlay $num`: Livre") { $v++ } }
Confere 'evento sem overlay: os oito numeros comecam livres' ($v -eq 8) "($v)"
Aperta $id 'Configurar overlay'; Start-Sleep 1
$j = Janela $id 'Configurar overlay'; Confere 'a janela Configurar overlay abriu' ([bool]$j)
$cx = Acha $id 'O que entra neste número' 'ComboBox'; if ($cx) { $cx.SetFocus(); [System.Windows.Forms.SendKeys]::SendWait('{DOWN}'); Start-Sleep 1 }
Confere 'o numero 1 ficou com o Nome' ([bool](AchaComeco2 'Overlay 1: Nome'))
Foto '07-overlay'
FechaJanela $j | Out-Null

Diz '--- G. Ajustar imagem'
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
DoPainel 'Ajustar imagem'
$j = Janela $id 'Ajustar imagem'; Confere 'a janela Ajustar imagem abriu' ([bool]$j); Start-Sleep 2
$t = Acha $id 'Preview do ajuste'; Confere 'a previa do ajuste mostra imagem (nao esta branca)' ($t -and -not (Branca $t))
Aperta $id 'Aba: Cor'; Aperta $id 'Medidores'; Start-Sleep 1
Regua 'Exposição (100 = 1 ponto)' 150 | Out-Null
Start-Sleep 1; Foto '08-ajustar-cor'
Aperta $id 'Aba: Enquadrar'; Regua 'Zoom' 50 | Out-Null; Start-Sleep 1; Foto '09-ajustar-enquadrar'
Aperta $id 'Aplicar no ar'; Start-Sleep 1
$l = (NoAr '50,50 5,5') -split ' '; $c = $z[0] -split ','; $d = $l[0] -split ','
Confere 'no ar: a imagem encolheu (canto vazio) e clareou' ((Perto $l[1] @(0, 0, 0) 12) -and ([int]$d[0] + [int]$d[1] + [int]$d[2]) -gt ([int]$c[0] + [int]$c[1] + [int]$c[2] + 20)) "($l; antes $($z[0]))"
Aperta $id 'Voltar ao original'; Aperta $id 'Aplicar no ar'; Start-Sleep 1
$l = NoAr '50,50 50,92 5.3,85 88,85 50,8'; Confere 'Voltar ao original devolve a imagem de antes' ($l -eq $zero) "($l)"
FechaJanela $j | Out-Null

Diz '--- defeito 2: zoom num video PARADO'
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Filme' } | Out-Null; Start-Sleep 3; Foto '09b-filme-parado'
DoPainel 'Ajustar imagem'; $j = Janela $id 'Ajustar imagem'; Start-Sleep 3
Aperta $id 'Aba: Enquadrar'; Regua 'Zoom' 50 | Out-Null; Start-Sleep 2; Confere 'fora do ar o ajuste salva sozinho (botao diz Salvo)' ([bool](Acha $id 'Salvo')); FechaJanela $j | Out-Null; Start-Sleep 2
Foto '09c-filme-capa-ajustada'
$t = Acha $id 'Quadro do PREVIEW'
if ($t) { $c1 = CorNaTela $t 0.5 0.45; $c2 = CorNaTela $t 0.24 0.2; Confere 'a capa no PREVIEW ja mostra o zoom (meio com imagem, canto vazio)' ($c1.R -gt 180 -and $c1.G -lt 100 -and $c2.R -lt 60) "($($c1.R),$($c1.G),$($c1.B) e $($c2.R),$($c2.G),$($c2.B))" } else { $script:semControle++ }
Pede 'SetCurrentProgramScene' @{ sceneName = 'Filme' } | Out-Null; Start-Sleep 1
$l = (NoAr '50,50 8,8') -split ' '; Confere 'no ar: o video parado entrou com o zoom de 50%' ((Perto $l[0] @(230, 40, 200) 45) -and (Perto $l[1] @(0, 0, 0) 14)) "($l)"

Diz '--- defeito 1: tela preta'
Aperta $id 'TELA PRETA: desligada'; Start-Sleep 1
Confere 'o botao e o NO AR dizem que a tela preta esta ligada' ([bool](AchaComeco2 'TELA PRETA: LIGADA')); Foto '09d-tela-preta'
$l = NoAr '50,50'; Confere 'tela preta no ar' (Perto $l @(0, 0, 0) 10) "($l)"
Clica (AchaComeco2 'TELA PRETA: LIGADA') 900 | Out-Null; $l = NoAr '50,50'; Confere 'a imagem voltou' (Perto $l @(230, 40, 200) 45) "($l)"

Diz '--- defeito 4: tocar de novo no numero nao esvazia'
$e = AchaComeco2 'Overlay 2: Livre'
$n2 = @(Elementos $id | Where-Object { try { $_.Current.Name -eq 'Overlay 2' } catch { $false } } | Select-Object -First 1)
if ($n2) { Clica $n2[0] 1200 | Out-Null; $d = AchaComeco2 'Overlay 2: escolhido'; Confere 'numero 2 escolhido embaixo do quadro' ([bool]$d); if ($d) { Clica $d 1200 | Out-Null; Confere 'tocado de novo, continua escolhido' ([bool](AchaComeco2 'Overlay 2: escolhido')) } } else { $script:semControle++ }
Foto '09e-overlay-2'
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1

Diz '--- telas do som e do video'
foreach ($par in @(@('Som da gravação', '', 'Som da gravação', '10-som-da-gravacao'), @('Reunião', 'Som', 'Reunião', '11-reuniao'), @('Rotas de áudio', 'Som', 'Rotas de áudio', '12-rotas-audio'), @('Rotas de vídeo', 'Saídas', 'Rotas de vídeo', '13-rotas-video'))) {
    DoPainel $par[0]; $j = Janela $id $par[2]; Confere "a janela $($par[2]) abriu" ([bool]$j); Foto $par[3]; if ($j) { FechaJanela $j | Out-Null; Confere "a janela $($par[2]) fecha no X" (-not (Janela $id $par[2] 2)) }
}
DoPainel 'Ajustes do programa'; $j = Janela $id 'Ajustes'; Confere 'a janela Ajustes abriu' ([bool]$j); Foto '14-ajustes'; if ($j) { FechaJanela $j | Out-Null }
Foto '15-mesa-no-fim'
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb)
$reg = Registro; $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro.txt" -Encoding UTF8
$ruins = @($reg | Where-Object { $_ -match 'nao pode ser montado|nao abriu:|error X\d|LUT nao aberta|sem a imagem|refazendo' })
Confere 'a placa de video do Windows nao recusou nenhum desenho' (@($reg | Where-Object { $_ -match 'device_draw' }).Count -eq 0) "($(@($reg | Where-Object { $_ -match 'device_draw' }).Count) linhas)"
Confere 'nenhum desenho da placa de video falhou' (@($ruins | Where-Object { $_ -match 'nao pode ser montado|nao abriu:|error X' }).Count -eq 0) "($($ruins -join ' ; '))"
Confere 'o nome da pessoa nao aparece no registro' (@($reg | Where-Object { $_ -match 'Ana Souza|Diretora' }).Count -eq 0)

Prepara $false
$pb = Abre; Start-Sleep 22; $id = $pb.Id; $null = Liga
Confere 'aberto de novo: o numero 1 continua com o Nome' ([bool](AchaComeco2 'Overlay 1: Nome'))
Confere 'aberto de novo: nada entrou no ar sozinho' ((NoAr '50,50 50,92 5.3,85 88,85 50,8') -eq $zero)
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho (segunda abertura)' (Fecha $pb)
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
