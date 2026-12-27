# Prova da tarefa 3.7: PIP (imagem pequena por cima do programa) e vinheta animada na troca. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.7.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-pip'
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

Diz "=== PROVA 3.7 (PIP e vinheta) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video: fontes de cor lisa do evento de exemplo; o que foi para o ar e lido na gravacao, quadro a quadro"
New-Item $pasta -ItemType Directory -Force | Out-Null
& python (Join-Path $PSScriptRoot 'gerar-vinheta.py') ($pasta -replace '\\', '/')
$vinheta = Join-Path $pasta 'vinheta.mov'; $tom = Join-Path $pasta 'tom-1000.wav'
Confere 'arquivos de prova criados (vinheta com transparencia e tom de 1 kHz)' ((Test-Path $vinheta) -and (Test-Path $tom))
Add-Type -AssemblyName System.Windows.Forms
function Ligado([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome; if (-not $e) { return $null }; try { return [bool]$e.Current.IsEnabled } catch { return $null } }
function EsperaFrase([int]$idProcesso, [string]$pedaco, [int]$segundos) {
    $ate = (Get-Date).AddSeconds($segundos)
    while ((Get-Date) -lt $ate) { if (Frase $idProcesso $pedaco) { return $true }; Start-Sleep -Milliseconds 150 }
    return $false
}
function Analisa([string]$grav, [string]$modo, $marcas) {
    $mj = Join-Path $Saida "marcas-$modo.json"
    $marcas['modo'] = $modo
    [System.IO.File]::WriteAllText($mj, ($marcas | ConvertTo-Json), $utf8)
    if ($grav -and (Test-Path $grav)) {
        # o erro do analisador tem de aparecer no resumo e contar como falha, sem derrubar o resto da prova
        $antesEAP = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        $saidaPy = & python -W ignore (Join-Path $PSScriptRoot 'analisar-pip.py') $grav $mj (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') 2>&1
        $ErrorActionPreference = $antesEAP
        $quebrou = $false
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) }; if ($l -match 'Traceback|Error') { $quebrou = $true } }
        if ($quebrou) { Confere "o analisador da gravacao ($modo) rodou ate o fim" $false }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere "gravacao ($modo) existe" $false }
}

# ---------- A. PIP
Diz "--- A. PIP: liga, muda de canto e de tamanho, desliga; o som da fonte pequena nao entra"
Prepara
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
# a fonte Slides ganha um tom: se o PIP levasse o som da fonte pequena, ele apareceria na gravacao
$r = Pede 'CreateInput' @{ sceneName = 'Slides'; inputName = 'Tom dos slides'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $tom; is_local_file = $true; looping = $true; restart_on_activate = $false }; sceneItemEnabled = $true }
Confere 'a fonte Slides ganhou um tom de 1 kHz' ([bool]$r.requestStatus.result)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
$botao = Acha $id 'PIP' 'Button'
Confere 'a mesa tem o botao PIP' ([bool]$botao)
Clica $botao | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'PIP' 'Window'
Confere 'o botao abre a janela PIP' ([bool]$script:raizCurta)
Confere 'sem fonte escolhida: a janela pede a fonte' (Frase $id 'PIP fora do ar. Escolha a fonte que aparece pequena.')
Confere 'sem fonte escolhida, o botao de por no ar esta desligado' ((Ligado $id 'Pôr o PIP no ar') -eq $false)
# escolher Slides na caixa: clicar nela, digitar a letra e Enter (como o operador)
$caixa = $null
foreach ($e in (Elementos $id)) { try { if ($e.Current.ControlType.ProgrammaticName -match 'ComboBox') { $caixa = $e } } catch {} }
Clica $caixa 600 | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('S'); Start-Sleep -Milliseconds 400
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}'); Start-Sleep 1
Confere 'escolhida a fonte Slides: pronto, embaixo a direita, ainda fora do ar' (Frase $id 'PIP fora do ar. Pronto: Slides, embaixo, à direita') ((@(Nomes $id | Where-Object { $_ -match 'PIP' }) -join ' ; '))
Foto 'pip-pronto'
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
$a1 = Seg; Aperta $id 'Pôr o PIP no ar'; $m1 = Seg
Start-Sleep 1
Confere 'a janela diz PIP NO AR: Slides, embaixo, a direita' (Frase $id 'PIP NO AR: Slides, embaixo, à direita')
Foto 'pip-no-ar'
Start-Sleep 2
$a2 = Seg; Aperta $id 'Em cima, à esquerda'; $m2 = Seg
Start-Sleep 3
$a3 = Seg; Aperta $id 'Grande'; $m3 = Seg
Start-Sleep 3
$a4 = Seg; Aperta $id 'Tirar o PIP do ar'; $m4 = Seg
Start-Sleep 1
Confere 'a janela diz PIP fora do ar, com a escolha guardada' (Frase $id 'PIP fora do ar. Pronto: Slides, em cima, à esquerda')
Start-Sleep 2
$a5 = Seg; Pede 'SetCurrentProgramScene' @{ sceneName = 'Slides' } | Out-Null; $m5 = Seg
Start-Sleep 3
$m6 = Seg
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
Confere 'todos os botoes foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-pip.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW pip\]' } | Select-Object -First 12 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Analisa $grav 'pip' @{ a1 = $a1; m1 = $m1; a2 = $a2; m2 = $m2; a3 = $a3; m3 = $m3; a4 = $a4; m4 = $m4; a5 = $a5; m5 = $m5; m6 = $m6 }

# ---------- B. salvo com o evento; nao volta no ar sozinho
Diz "--- B. abre de novo: a escolha do PIP ficou salva e ele NAO volta no ar sozinho"
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (segunda abertura)' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
Clica (Acha $id 'PIP' 'Button') | Out-Null; Start-Sleep 2
$janelaP = Acha $id 'PIP' 'Window'
$script:raizCurta = $janelaP
Confere 'ao abrir de novo: fora do ar, com Slides, em cima a esquerda, guardados' (Frase $id 'PIP fora do ar. Pronto: Slides, em cima, à esquerda') ((@(Nomes $id | Where-Object { $_ -match 'PIP' }) -join ' ; '))
Confere 'a janela do PIP tem a telinha Como vai ficar e o aviso de que o som nao entra' ([bool](Acha $id 'Como vai ficar') -and (Frase $id 'O PIP leva só a imagem'))
$retTela = '0,0,0,0'
try { $et = Acha $id 'Como vai ficar'; $rt = $et.Current.BoundingRectangle; $retTela = ('{0},{1},{2},{3}' -f [int]$rt.X, [int]$rt.Y, [int]$rt.Width, [int]$rt.Height) } catch {}
FotoPng 'pip-como-vai-ficar'
$b1 = Seg
$ab2 = Seg; Aperta $id 'Pôr o PIP no ar'; $b2 = Seg
Start-Sleep 3
$b3 = Seg
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 4
Analisa $grav 'reaberto' @{ b1 = $b1; ab2 = $ab2; b2 = $b2; b3 = $b3 }
$telinha = & python (Join-Path $PSScriptRoot 'conferir-telinha.py') (Join-Path $Saida 'pip-como-vai-ficar.png') (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') $retTela 2>&1
foreach ($l in $telinha) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
# mesma fonte grande e pequena
Pede 'SetCurrentProgramScene' @{ sceneName = 'Slides' } | Out-Null; Start-Sleep 2
Confere 'com Slides no ar em tela cheia e tambem no PIP, a janela avisa' (Frase $id 'ATENÇÃO: essa também é a fonte que está no ar em tela cheia.')
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 2
Confere 'voltando outra fonte para o ar, o aviso some' (-not (Frase $id 'essa também é a fonte'))

# ---------- V. PIP com a lista de videos: tem de TOCAR no quadrinho (a lista so comeca quando a fonte fica ativa)
Diz "--- V. PIP com a fonte Videos: o video anda dentro do quadrinho e o som dele nao entra"
& python (Join-Path $PSScriptRoot 'gerar-vinheta.py') ($pasta -replace '\\', '/') 'pisca' | Out-Null
$pisca = Join-Path $pasta 'pisca.mp4'
$script:raizCurta = $null
Clica (Acha $id 'Vídeos' 'Button') | Out-Null; Start-Sleep 2
$janelaL = Acha $id 'Vídeos' 'Window'
$script:raizCurta = $janelaL
Aperta $id 'Adicionar vídeos'; Start-Sleep 2
$script:raizCurta = $null
$campo = $null; $abrir = $null
foreach ($e in (Elementos $id)) {
    try {
        if ($e.Current.AutomationId -eq '1148' -and $e.Current.ControlType.ProgrammaticName -match 'Edit') { $campo = $e }
        if ($e.Current.AutomationId -eq '1' -and $e.Current.ControlType.ProgrammaticName -match 'Button') { $abrir = $e }
    } catch {}
}
$vp = $null; $ip = $null; $pos = $false
if ($campo -and $abrir -and $campo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) {
    $vp.SetValue($pisca); Start-Sleep 1
    if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke(); $pos = $true }
}
if (-not $pos) {
    # a tela Videos (B2) abre a janela de arquivos do proprio programa, sem os campos do Windows: o caminho vai colado, como na prova B2
    Start-Sleep 2; [System.Windows.Forms.Clipboard]::SetText($pisca)
    foreach ($t in '^a', '^v', '{ENTER}') { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1200 }
    $pos = $true
}
Start-Sleep 4
$cenasV = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName })
Confere 'a lista de videos recebeu um video que troca de cor a cada segundo, e a fonte Videos nasceu' ($pos -and ($cenasV -contains 'Vídeos'))
# fecha a lista (janela nas versoes de antes; desde a B2, tela dentro da mesa) e escolhe Videos no PIP (tirando do ar antes)
if ($janelaL) { try { $wp = $null; if ($janelaL.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.Close() } } catch {} }
else { Clica (Acha $id 'Voltar para a mesa') | Out-Null }
Start-Sleep 1
$script:raizCurta = $janelaP
Aperta $id 'Tirar o PIP do ar'; Start-Sleep 1
$caixa = $null
foreach ($e in (Elementos $id)) { try { if ($e.Current.ControlType.ProgrammaticName -match 'ComboBox') { $caixa = $e } } catch {} }
Clica $caixa 600 | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('Vídeos'); Start-Sleep -Milliseconds 400
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}'); Start-Sleep 1
Confere 'escolhida a fonte Videos para o PIP' (Frase $id 'PIP fora do ar. Pronto: Vídeos') ((@(Nomes $id | Where-Object { $_ -match 'PIP' }) -join ' ; '))
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 2
$aw1 = Seg; Aperta $id 'Pôr o PIP no ar'; $w1 = Seg
Start-Sleep 6
$w2 = Seg
$aw3 = Seg; Aperta $id 'Tirar o PIP do ar'; $w3 = Seg
Start-Sleep 2
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 4
Analisa $grav 'pipvideo' @{ aw1 = $aw1; w1 = $w1; w2 = $w2; aw3 = $aw3; w3 = $w3 }
# volta Slides para o PIP, em cima a esquerda e Grande (como estava), para a vinheta passar por cima dele
Clica $caixa 600 | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('S'); Start-Sleep -Milliseconds 400
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}'); Start-Sleep 1
Aperta $id 'Em cima, à esquerda'; Aperta $id 'Grande'
Aperta $id 'Pôr o PIP no ar'; Start-Sleep 1
Confere 'PIP de volta no ar com Slides, em cima a esquerda (para a prova da vinheta)' (Frase $id 'PIP NO AR: Slides, em cima, à esquerda')

# ---------- C. vinheta, com o PIP no ar
Diz "--- C. vinheta: cobre tudo (inclusive o PIP), a previa entra no ar por baixo no ponto escolhido, o som nao corta"
$script:raizCurta = $null
$r = Pede 'SetStudioModeEnabled' @{ studioModeEnabled = $true }; Start-Sleep 2
# um tom que esta nas duas cenas da troca: se o som cortasse na troca, apareceria um buraco
$r1 = Pede 'CreateInput' @{ sceneName = 'Palco aberto'; inputName = 'Tom do programa'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $tom; is_local_file = $true; looping = $true; restart_on_activate = $false }; sceneItemEnabled = $true }
$r2 = Pede 'CreateSceneItem' @{ sceneName = 'Plateia'; sourceName = 'Tom do programa'; sceneItemEnabled = $true }
Confere 'as duas cenas da troca ganharam o mesmo tom de 1 kHz' ([bool]$r1.requestStatus.result -and [bool]$r2.requestStatus.result)
$antes = (Pede 'GetCurrentSceneTransition' $null).responseData.transitionName
$transAntes = @((Pede 'GetSceneTransitionList' $null).responseData.transitions | ForEach-Object { $_.transitionName })
Clica (Acha $id 'Vinheta' 'Button') | Out-Null; Start-Sleep 2
$janelaV = Acha $id 'Vinheta' 'Window'
Confere 'a mesa tem o botao Vinheta e ele abre a janela' ([bool]$janelaV)
$script:raizCurta = $janelaV
Confere 'sem arquivo: a janela pede o arquivo e o botao de trocar esta desligado' ((Frase $id 'Escolha o arquivo da vinheta.') -and ((Ligado $id 'TROCAR COM VINHETA') -eq $false))
function EscolheVinheta([string]$caminho) {
    $script:raizCurta = $janelaV
    Aperta $id 'Escolher arquivo'; Start-Sleep 2
    $script:raizCurta = $null
    $campo = $null; $abrir = $null
    foreach ($e in (Elementos $id)) {
        try {
            if ($e.Current.AutomationId -eq '1148' -and $e.Current.ControlType.ProgrammaticName -match 'Edit') { $campo = $e }
            if ($e.Current.AutomationId -eq '1' -and $e.Current.ControlType.ProgrammaticName -match 'Button') { $abrir = $e }
        } catch {}
    }
    $feito = $false
    if ($campo -and $abrir) {
        $vp = $null; $ip = $null
        if ($campo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) {
            $vp.SetValue($caminho); Start-Sleep 1
            if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke(); $feito = $true }
        }
    }
    Start-Sleep 3
    $script:raizCurta = $janelaV
    return $feito
}
Confere 'arquivo da vinheta escolhido na janela de arquivos do Windows' (EscolheVinheta $vinheta)
Confere 'com arquivo: vinheta pronta, troca aos 1.0 s, botao de trocar ligado' ((Frase $id 'Vinheta pronta: a prévia entra no ar aos 1.0 s.') -and ((Ligado $id 'TROCAR COM VINHETA') -eq $true)) ((@(Nomes $id | Where-Object { $_ -match 'inheta' }) -join ' ; '))
Foto 'vinheta-pronta'
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 1
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
$av1 = Seg; Aperta $id 'TROCAR COM VINHETA'; $v1 = Seg
Start-Sleep 5
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
$depois = (Pede 'GetCurrentSceneTransition' $null).responseData.transitionName
Confere 'depois da vinheta, a previa (Plateia) esta no ar' ($noAr -eq 'Plateia') "($noAr)"
Confere 'depois da vinheta, a transicao escolhida volta a ser a de antes' ($depois -eq $antes -and [bool]$antes) "(antes: $antes; depois: $depois)"
Confere 'a janela volta a dizer Vinheta pronta' (Frase $id 'Vinheta pronta')
# ponto da troca aos 0,5 s
$giro = $null
foreach ($e in (Elementos $id)) { try { if ($e.Current.ControlType.ProgrammaticName -match 'Spinner|Edit') { $rv = $null; if ($e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$rv)) { $giro = $rv } } } catch {} }
if ($giro) { $giro.SetValue(0.5) } else { $script:semControle++ }
Start-Sleep 1
Confere 'ponto da troca mudado para 0.5 s' (Frase $id 'Vinheta pronta: a prévia entra no ar aos 0.5 s.') ((@(Nomes $id | Where-Object { $_ -match 'inheta' }) -join ' ; '))
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1
$av2 = Seg; Aperta $id 'TROCAR COM VINHETA'; $v2 = Seg
Start-Sleep 5
$v3 = Seg
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'segunda troca com vinheta: Palco aberto no ar' ($noAr -eq 'Palco aberto') "($noAr)"
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 4
Analisa $grav 'vinheta' @{ av1 = $av1; v1 = $v1; av2 = $av2; v2 = $v2; v3 = $v3 }
$transDepois = @((Pede 'GetSceneTransitionList' $null).responseData.transitions | ForEach-Object { $_.transitionName })
Confere 'a vinheta nao cria transicao nova no evento' (($transDepois -join ',') -eq ($transAntes -join ',')) "($($transDepois -join ', '))"

# arquivo ruim: nada troca e nada fica preso
Diz "--- C2. arquivo ruim na vinheta: nada troca, nada fica preso, e a vinheta boa funciona logo depois"
$ruim = Join-Path $pasta 'ruim.mov'
[System.IO.File]::WriteAllText($ruim, ('isto nao e um video ' * 200), $utf8)
Confere 'arquivo ruim escolhido (um texto com nome de video)' (EscolheVinheta $ruim)
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 1
Aperta $id 'TROCAR COM VINHETA'
Start-Sleep 4
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
$naPrevia = (Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName
Confere 'com arquivo ruim nada foi para o ar: o programa e a previa continuam como estavam' ($noAr -eq 'Palco aberto' -and $naPrevia -eq 'Plateia') "(no ar: $noAr; previa: $naPrevia)"
Confere 'nada ficou preso: a janela nao diz mais NO AR e o botao de trocar voltou' ((-not (Frase $id 'Vinheta NO AR')) -and ((Ligado $id 'TROCAR COM VINHETA') -eq $true)) ((@(Nomes $id | Where-Object { $_ -match 'inheta|ATEN' }) -join ' ; '))
$reg = Registro
Confere 'o registro diz que a vinheta nao comecou e foi cancelada' ([bool](@($reg | Where-Object { $_ -match 'a vinheta nao comecou a tocar' }).Count))
Confere 'vinheta boa escolhida de novo' (EscolheVinheta $vinheta)
Start-Sleep 1
Aperta $id 'TROCAR COM VINHETA'
Start-Sleep 5
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'logo depois do arquivo ruim, a vinheta boa troca normalmente (Plateia no ar)' ($noAr -eq 'Plateia') "($noAr)"

# fonte do PIP apagada com o PIP no ar
Diz "--- B2. apagar a fonte que esta no PIP tira o PIP do ar"
$script:raizCurta = $janelaP
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
$d1 = Seg
$r = Pede 'RemoveScene' @{ sceneName = 'Slides' }
$d2 = Seg
Start-Sleep 2
Confere 'apagar a fonte que esta no PIP tira o PIP do ar e a janela volta a pedir a fonte' ((Frase $id 'PIP fora do ar. Escolha a fonte que aparece pequena.') -and [bool]$r.requestStatus.result)
Confere 'o programa continua de pe depois de apagar a fonte do PIP' (-not $pb.HasExited)
Start-Sleep 2
$d3 = Seg
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 4
$reg = Registro
Confere 'o registro diz que a fonte do PIP nao existe mais' ([bool](@($reg | Where-Object { $_ -match 'a fonte do PIP nao existe mais' }).Count))
Analisa $grav 'apagada' @{ d1 = $d1; d2 = $d2; d3 = $d3 }
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-vinheta.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW vinheta\]|\[BW pip\]' } | Select-Object -First 30 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

# ---------- D. a vinheta ficou salva com o evento
Diz "--- D. abre de novo: arquivo e ponto da vinheta ficaram salvos com o evento"
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (terceira abertura)' (Liga)
Pede 'SetStudioModeEnabled' @{ studioModeEnabled = $true } | Out-Null; Start-Sleep 2
Clica (Acha $id 'Vinheta' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Vinheta' 'Window'
Confere 'ao abrir de novo: vinheta pronta, com a troca aos 0.5 s' (Frase $id 'Vinheta pronta: a prévia entra no ar aos 0.5 s.') ((@(Nomes $id | Where-Object { $_ -match 'inheta' }) -join ' ; '))
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho (terceira abertura)' $ok

# ---------- E. arquivo da vinheta que sumiu (com o programa aberto o Windows nao deixa apagar: ele segura o arquivo)
Diz "--- E. arquivo da vinheta que sumiu: avisa e desliga o botao; quando o arquivo volta, a janela percebe sozinha"
Remove-Item $vinheta -Force
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (quarta abertura)' (Liga)
Pede 'SetStudioModeEnabled' @{ studioModeEnabled = $true } | Out-Null; Start-Sleep 2
Clica (Acha $id 'Vinheta' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Vinheta' 'Window'
Confere 'arquivo da vinheta sumido: a janela avisa e o botao de trocar fica desligado' ((Frase $id 'ATENÇÃO: o arquivo da vinheta não foi encontrado.') -and ((Ligado $id 'TROCAR COM VINHETA') -eq $false)) ((@(Nomes $id | Where-Object { $_ -match 'inheta|ATEN' }) -join ' ; '))
Foto 'vinheta-nao-encontrada'
& python (Join-Path $PSScriptRoot 'gerar-vinheta.py') ($pasta -replace '\\', '/') | Out-Null
$voltou = EsperaFrase $id 'Vinheta pronta: a prévia entra no ar aos 0.5 s.' 9
Confere 'o arquivo voltou com a janela aberta: em ate 9 s ela diz pronta e religa o botao, sem ninguem tocar' ($voltou -and ((Ligado $id 'TROCAR COM VINHETA') -eq $true))
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho (quarta abertura)' $ok

# lider, 26/12 22h40: a vinheta nao pode criar reserva nova de som (ela nao volta a descer ate fechar o programa)
$regFim = Registro
$reservas = @($regFim | Where-Object { $_ -match 'adding \d+ milliseconds of audio buffering' })
$daVinheta = @($reservas | Where-Object { $_ -match 'Vinheta BW' })
foreach ($l in $reservas) { Diz "  reserva de som: $(("$l" -replace '^.*adding', 'adding'))" }
Confere 'a vinheta nao cria reserva nova de som (nenhuma linha adding ... audio buffering com a fonte dela)' ($daVinheta.Count -eq 0) "($($daVinheta.Count) da vinheta; $($reservas.Count) no total)"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
