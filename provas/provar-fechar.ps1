# Prova da tarefa fechar: Adicionar fonte em blocos. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-fechar.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-blocos'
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
function Toca([string]$nome, [int]$espera = 900) {
    $e = Acha $id $nome
    if (-not $e) { Diz "  (nao achei na tela: $nome)"; $script:semControle++; return $false }
    return (Clica $e $espera)
}
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1200 }
function ArquivoNaJanela([string]$caminho) { Start-Sleep 3; [System.Windows.Forms.Clipboard]::SetText($caminho); Tecla '^a'; Tecla '^v'; Tecla '{ENTER}'; Start-Sleep 2 }
function NaMesa([string]$nome) { return [bool](Acha $id "Tirar $nome") }
function Cenas { return @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { "$($_.sceneName)" }) }
$analisar = Join-Path $PSScriptRoot 'analisar-3.13b.py'
New-Item $pasta -ItemType Directory -Force | Out-Null
$arqs = Join-Path $pasta 'arquivos'; New-Item $arqs -ItemType Directory -Force | Out-Null
& python -W ignore $analisar gerar $arqs
& python -W ignore (Join-Path $PSScriptRoot 'gerar-videos.py') ($arqs -replace '\\', '/') | Out-Null
$video = (Get-ChildItem $arqs -Filter 'video-1*.mp4')[0]
$imagem = Get-Item (Join-Path $arqs 'slides.png')

Diz "=== PROVA B6 (Adicionar fonte em blocos) em $(Get-Date -Format u) ==="
# duas janelas do mesmo programa
$j = @()
foreach ($titulo in 'Janela Um', 'Janela Dois') {
    $cmd = "Add-Type -AssemblyName System.Windows.Forms; `$f = New-Object Windows.Forms.Form; `$f.Text = '$titulo'; `$f.BackColor = 'SeaGreen'; `$f.Width = 420; `$f.Height = 260; [Windows.Forms.Application]::Run(`$f)"
    $j += Start-Process powershell -ArgumentList '-NoProfile', '-WindowStyle', 'Hidden', '-Command', $cmd -PassThru
}
Start-Sleep 6
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
Pede 'CreateScene' @{ sceneName = 'No ar da prova' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'No ar da prova'; inputName = 'Fundo da prova'; inputKind = 'image_source'; inputSettings = @{ file = ((Join-Path $arqs 'palco.png') -replace '\\', '/') } } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'No ar da prova' } | Out-Null; Start-Sleep 2
$ar0 = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName

Diz "--- 1. A tela"
Aperta $id 'Adicionar fonte'; Start-Sleep 6; Foto 'blocos'
foreach ($item in 'Câmeras e placas', 'Telas e programas', 'Áudio', 'Mídia', 'Escolher arquivos do computador', 'Voltar para a mesa') { Confere "aparece: $item" (Tem $id $item) }
$nomesDaTela = @(Nomes $id); $nomesDaTela | Set-Content "$Saida\tela-blocos.txt" -Encoding UTF8
Confere 'nenhum botao do que ainda nao existe (NDI, reuniao, celular, navegador)' (-not ($nomesDaTela -match '^Button\|.*(NDI|Reuni|Celular|Navegador)'))
Diz "  itens: $(@($nomesDaTela | Where-Object { $_ -match '^Button\|(Adicionar|Tirar) ' }) -join ' ; ')"
if (-not ($nomesDaTela -match 'Nenhuma câmera ou placa encontrada')) { Diz '  (esta maquina tem camera ou placa)' } else { Confere 'sem camera, a tela diz o que fazer' $true }

Diz "--- 2. Tela e janelas, com o som do programa"
if (Toca 'Adicionar Tela 1 (principal)' 4000) { Confere 'a tela entrou na mesa e o botao virou Na mesa' (NaMesa 'Tela 1 (principal)') } else { Confere 'a tela 1 aparece na lista' $false }
$cartoes = @(Elementos $id | Where-Object { try { $_.Current.Name -eq 'Adicionar Powershell' } catch { $false } })
Confere 'as duas janelas do mesmo programa aparecem' ($cartoes.Count -ge 2) "($($cartoes.Count))"
if ($cartoes.Count -ge 2) {
    Clica $cartoes[0] 3000 | Out-Null
    Confere 'entrou com o som do programa, e a tela diz' (Frase $id 'entrou com o som do PROGRAMA INTEIRO')
    Confere 'a outra janela do mesmo programa vira Sem som na hora' (Tem $id 'Powershell: sem som')
    Toca 'Powershell: sem som' | Out-Null
    Confere 'ligar o som dela explica o eco e nao liga' ((Frase $id 'Duas vezes daria eco') -and (Tem $id 'Powershell: sem som'))
    Foto 'janelas'
    $outra = @(Elementos $id | Where-Object { try { $_.Current.Name -eq 'Adicionar Powershell' } catch { $false } })[0]
    Clica $outra 3000 | Out-Null
    $e = @((Pede 'GetInputList' @{ inputKind = 'window_capture' }).responseData.inputs | ForEach-Object { [bool](Pede 'GetInputSettings' @{ inputName = $_.inputName }).responseData.inputSettings.capture_audio })
    Confere 'duas janelas na mesa: uma com som e uma sem' ($e.Count -eq 2 -and @($e | Where-Object { $_ }).Count -eq 1) "($($e -join ','))"
}

Diz "--- 3. Midia: escolher varios arquivos de uma vez"
Toca 'Escolher arquivos do computador' | Out-Null
ArquivoNaJanela ("`"$($imagem.FullName)`" `"$($video.FullName)`""); Start-Sleep 5; Foto 'midia'
Confere 'a imagem e o video entraram na mesa' ((NaMesa $imagem.BaseName) -and (NaMesa $video.BaseName)) "($((Cenas) -join ' / '))"
Confere 'a tela conta quantos entraram' (Frase $id '2 arquivos na mesa')

Diz "--- 4. Tirar: sai na hora, com Desfazer"
$antes = @(Cenas).Count
Toca "Tirar $($imagem.BaseName)" 1500 | Out-Null
Confere 'saiu da mesa com um toque' (@(Cenas).Count -eq $antes - 1 -and (Tem $id 'Desfazer'))
Toca 'Desfazer' 2500 | Out-Null
Confere 'Desfazer devolve' (@(Cenas).Count -eq $antes -and (NaMesa $imagem.BaseName))
Toca "Tirar $($imagem.BaseName)" 1500 | Out-Null; Start-Sleep 9
Confere 'depois de 8 segundos o Desfazer some, e a fonte continua fora' ((-not (Tem $id 'Desfazer')) -and @(Cenas).Count -eq $antes - 1)
Confere 'o arquivo do disco nao foi tocado' (Test-Path $imagem.FullName)
Confere 'arquivo usado antes continua na lista para por de novo' (Tem $id "Adicionar $($imagem.BaseName)")
Pede 'SetCurrentProgramScene' @{ sceneName = 'Tela 1 (principal)' } | Out-Null; Start-Sleep 2
Toca 'Tirar Tela 1 (principal)' 1500 | Out-Null
Confere 'o que esta NO AR nao sai, e a tela diz por que' ((Frase $id 'está NO AR') -and (Cenas) -contains 'Tela 1 (principal)')
Pede 'SetCurrentProgramScene' @{ sceneName = 'No ar da prova' } | Out-Null; Start-Sleep 2

Diz "--- 5. Audio: som geral do evento"
$som = @(Nomes $id | Where-Object { $_ -match '^Button\|Adicionar ' } | ForEach-Object { $_ -replace '^Button\|Adicionar ', '' } | Where-Object { $_ -eq 'Entrada padrão do Windows' })
if ($som.Count) {
    Toca 'Adicionar Entrada padrão do Windows' 3000 | Out-Null; Foto 'audio'
    $e = @((Pede 'GetInputList' @{ inputKind = 'wasapi_input_capture' }).responseData.inputs)
    Confere 'a entrada de som entrou como som geral e o botao virou Na mesa' ($e.Count -ge 1 -and (NaMesa 'Entrada padrão do Windows')) "($($e.Count))"
    Toca 'Tirar Entrada padrão do Windows' 2000 | Out-Null
    Confere 'saiu com Desfazer' ((Tem $id 'Adicionar Entrada padrão do Windows') -and (Tem $id 'Desfazer'))
    Toca 'Desfazer' 2000 | Out-Null
    Confere 'Desfazer devolve a entrada de som' (NaMesa 'Entrada padrão do Windows')
} else { Confere 'sem entrada de som, a tela diz o que fazer' (Frase $id 'Nenhuma entrada de som encontrada'); Diz '  (entrada de som NAO provada nesta maquina)' }

Diz "--- 6. O ar nao mudou, a mesa recebeu tudo, abre de novo igual"
Confere 'nada foi para o ar sozinho' ((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName -eq $ar0)
Aperta $id 'Voltar para a mesa'; Start-Sleep 4; Foto 'mesa'
$todas = @(Cenas)
Confere 'as fontes novas aparecem na mesa' ([bool](@(Nomes $id | Where-Object { $_ -match "Fonte \d+: $([regex]::Escape($video.BaseName));" }).Count))
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb)
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
$mem = @(Registro | Where-Object { $_ -match 'Number of memory leaks: (\d+)' } | Select-Object -Last 1)
Diz "  $mem"

Diz "--- 7. Abre e fecha 30 vezes, cada vez por uma tela"
$quedas = Join-Path $appBW 'crashes'
Remove-Item (Join-Path $quedas '*') -Force -ErrorAction SilentlyContinue
$telas = 'Adicionar fonte', 'Montar cena', 'Vídeos', 'Ajustes da gravação', 'Saídas de vídeo', 'GC', 'Rotas', 'Projeto', 'Ajustar imagem', ''
$travou = 0
for ($k = 1; $k -le 30; $k++) {
    $tela = $telas[($k - 1) % $telas.Count]; $sai = ($k -gt 10)
    $pb = Abre; Start-Sleep 14; $id = $pb.Id
    if ($tela) { Aperta $id $tela; Start-Sleep 4; if ($sai) { Aperta $id 'Voltar para a mesa'; Start-Sleep 1 } }
    $foi = Fecha $pb
    $n = @(Get-ChildItem $quedas -File -ErrorAction SilentlyContinue).Count
    Diz "  $k. '$tela' $(if ($sai) { 'e volta para a mesa' } else { 'aberta' }): $(if ($foi) { 'fechou' } else { 'NAO FECHOU' }); relatorios de queda: $n"
    if (-not $foi) { $travou++; Get-Process | Where-Object { $_.ProcessName -match 'bw-estudio' } | Stop-Process -Force -ErrorAction SilentlyContinue; Start-Sleep 2 }
}
New-Item "$Saida\quedas" -ItemType Directory -Force | Out-Null
Get-ChildItem $quedas -File -ErrorAction SilentlyContinue | ForEach-Object { (Get-Content $_.FullName -TotalCount 400) -replace [regex]::Escape($env:USERNAME), 'usuario' | Set-Content "$Saida\quedas\$($_.Name)" -Encoding UTF8 }
Confere 'fechou as 30 vezes' ($travou -eq 0) "($travou travaram)"
foreach ($p in $j) { try { Stop-Process -Id $p.Id -Force } catch {} }
Diz "=== FIM: $($falhas.Count) falha(s) ==="
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
