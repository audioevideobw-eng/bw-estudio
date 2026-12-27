# Prova da tarefa 3.18: Projeto do evento. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.18.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-projeto'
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
function Toca([string]$nome, [int]$espera = 700) {
    $e = Acha $id $nome
    if (-not $e) { Diz "  (nao achei na tela: $nome)"; $script:semControle++; return $false }
    return (Clica $e $espera)
}
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1200 }
function ArquivoNaJanela([string]$caminho) {
    # janela de arquivo do Windows: o cursor ja esta no nome
    Start-Sleep 3; [System.Windows.Forms.Clipboard]::SetText($caminho); Tecla '^a'; Tecla '^v'; Tecla '{ENTER}'; Start-Sleep 1
}
function QuadroDa([int]$idProcesso, [string]$fonte) {
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match "^Fonte \d+: $([regex]::Escape($fonte));") { return $e } } catch {} }
    return $null
}
function Retrato([string]$cena, [string]$nome) {
    $r = Pede 'GetSourceScreenshot' @{ sourceName = $cena; imageFormat = 'png'; imageWidth = 1920; imageHeight = 1080 }
    if (-not $r.requestStatus.result) { return $null }
    $arq = Join-Path $Saida "$nome.png"
    [IO.File]::WriteAllBytes($arq, [Convert]::FromBase64String(($r.responseData.imageData -replace '^data:image/png;base64,', '')))
    return $arq
}
function EsperaFrase([string]$pedaco, [int]$segundos = 60) {
    $ate = (Get-Date).AddSeconds($segundos)
    while ((Get-Date) -lt $ate) { if (Frase $id $pedaco) { return $true }; Start-Sleep 1 }
    return $false
}
$analisar = Join-Path $PSScriptRoot 'analisar-3.13b.py'
$cenaNova = 'Completa, pessoa à esquerda'

New-Item $pasta -ItemType Directory -Force | Out-Null
$clientes = Join-Path $pasta 'Pasta do Cliente Exemplo'; New-Item $clientes -ItemType Directory -Force | Out-Null
& python -W ignore $analisar gerar $clientes
& python -W ignore (Join-Path $PSScriptRoot 'gerar-videos.py') ($clientes -replace '\\', '/') | Out-Null
$video = (Get-ChildItem $clientes -Filter 'video-1*.mp4')[0].FullName
$contaDoVideo = (Get-FileHash $video -Algorithm SHA256).Hash
$projeto = Join-Path $pasta 'evento.bwprojeto'
function Arq([string]$n) { return ((Join-Path $clientes $n) -replace '\\', '/') }

Diz "=== PROVA 3.18 (Projeto do evento) em $(Get-Date -Format u) ==="
Prepara
# segredos de mentira, plantados onde eles moram de verdade: nenhum pode sair no arquivo
$segredos = [ordered]@{ 'chave de transmissao' = 'CHAVEFALSA0001'; 'endereco de envio' = 'servidor-falso-0002.exemplo'; 'senha do controle' = $senha; 'fonte de rede' = 'SENHAREDE0003'; 'filtro de fora' = 'FILTROFALSO0004' }
$perfil = Join-Path $appBW 'basic\profiles\Rotas'
[System.IO.File]::WriteAllText((Join-Path $perfil 'service.json'), (@{ type = 'rtmp_custom'; settings = @{ server = "rtmp://$($segredos['endereco de envio'])/live"; key = $segredos['chave de transmissao'] } } | ConvertTo-Json), $utf8)
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
foreach ($f in @(@('Câmera principal', 'palco.png'), @('Tela do palestrante', 'slides.png'), @('Libras', 'libras.png'))) {
    Pede 'CreateScene' @{ sceneName = $f[0] } | Out-Null
    Pede 'CreateInput' @{ sceneName = $f[0]; inputName = "$($f[0]) (entrada)"; inputKind = 'image_source'; inputSettings = @{ file = (Arq $f[1]) } } | Out-Null
}
Pede 'CreateScene' @{ sceneName = 'Abertura' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Abertura'; inputName = 'Abertura (entrada)'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = ($video -replace '\\', '/'); is_local_file = $true; looping = $true } } | Out-Null
Pede 'CreateScene' @{ sceneName = 'Camera da rede' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Camera da rede'; inputName = 'Rede (entrada)'; inputKind = 'ffmpeg_source'; inputSettings = @{ input = "rtsp://usuario:$($segredos['fonte de rede'])@10.99.0.7/ao-vivo"; is_local_file = $false } } | Out-Null
Pede 'CreateSourceFilter' @{ sourceName = 'Câmera principal (entrada)'; filterName = 'Cor'; filterKind = 'color_filter_v2'; filterSettings = @{ saturation = 0.2 } } | Out-Null
Pede 'CreateSourceFilter' @{ sourceName = 'Libras (entrada)'; filterName = 'LUT'; filterKind = 'clut_filter'; filterSettings = @{ image_path = "C:/$($segredos['filtro de fora'])/a.cube" } } | Out-Null
# uma camera de verdade nao existe nesta maquina: o papel dela tem de aparecer como falta
Pede 'CreateScene' @{ sceneName = 'Câmera PTZ' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Câmera PTZ'; inputName = 'PTZ (entrada)'; inputKind = 'dshow_input'; inputSettings = @{ video_device_id = 'APARELHO-DESTE-PC:\\?\usb#0005' } } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 3

# uma cena montada, com imagem do logo
Toca 'Montar cena' 3000 | Out-Null
Toca 'Camada Câmera principal' | Out-Null; Toca 'Camada Fundo' | Out-Null; Toca 'Fundo Aurora' | Out-Null; Toca 'Cor Azul' | Out-Null
Toca 'Pôr na mesa' 3000 | Out-Null
Confere 'a cena montada esta na mesa' ([bool](QuadroDa $id $cenaNova))
$r1 = Retrato $cenaNova 'cena-pc-1'; $c1 = Retrato 'Câmera principal' 'camera-pc-1'
$listaAntes = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName } | Sort-Object)

# ---------- exportar
Confere 'a mesa tem o botao Projeto' ([bool](Acha $id 'Projeto'))
Toca 'Projeto' 3000 | Out-Null
Foto '1-projeto'
Confere 'a tela Projeto mostra o que vai no arquivo' ((Tem $id 'Cenas e fontes') -and (Tem $id 'Vídeos e imagens do evento') -and (Tem $id 'Ajustes de gravação'))
Toca 'Exportar projeto' 1500 | Out-Null
ArquivoNaJanela $projeto
$gravou = EsperaFrase 'Projeto gravado' 60
Foto '2-exportado'
Confere 'exportou, e a tela diz que gravou' ($gravou -and (Test-Path $projeto))
Confere 'avisa o que ficou de fora (fonte da rede e filtro)' ((Frase $id 'vem da rede') -and (Frase $id 'LUT'))
Toca 'Voltar para a mesa' 1500 | Out-Null
$ar = "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)"
Confere 'exportar nao mexeu no ar' ($ar -eq 'Plateia') "($ar)"
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb)
$reg = Registro; $reg | Set-Content (Join-Path $Saida 'registro-1.txt') -Encoding UTF8

# ---------- o arquivo por dentro
$bytes = [IO.File]::ReadAllBytes($projeto); $latin = [Text.Encoding]::GetEncoding(28591).GetString($bytes); $texto = [Text.Encoding]::UTF8.GetString($bytes, 0, [Math]::Min($bytes.Length, 4000000))
Diz "  arquivo: $($bytes.Length) bytes; video: $((Get-Item $video).Length) bytes"
foreach ($k in $segredos.Keys) { Confere "NO ARQUIVO nao ha: $k" (-not $latin.Contains($segredos[$k])) }
Confere 'NO ARQUIVO nao ha aparelho deste computador' (-not $latin.Contains('APARELHO-DESTE-PC'))
Confere 'NO ARQUIVO nao ha pasta deste computador' (-not ($texto -match 'Pasta do Cliente Exemplo') -and -not ($texto -match [regex]::Escape($env:USERNAME + '/')) -and -not ($texto -match '[A-Za-z]:(/|\\\\)[A-Za-z]'))
Confere 'NO ARQUIVO o papel vai' ($texto.Contains('Câmera PTZ'))

# ---------- "outro computador": configuracao zerada e os arquivos de antes fora do lugar
Rename-Item $clientes 'guardado'
$clientes = Join-Path $pasta 'guardado'
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'computador 2: ligou' (Liga)
Toca 'Projeto' 3000 | Out-Null
Toca 'Abrir projeto' 1500 | Out-Null
ArquivoNaJanela $projeto
$leu = EsperaFrase 'Confira os papéis' 40
Foto '3-papeis'
Confere 'leu o projeto e mostra os papeis' $leu
Confere 'a camera que nao existe aqui aparece como falta' ((Frase $id 'Falta escolher') -and (Tem $id 'Escolher o aparelho de Câmera PTZ'))
Toca 'Abrir na mesa' 4000 | Out-Null
$abriu = EsperaFrase 'Nada foi para o ar' 60
Start-Sleep 6
Foto '4-aberto'
$lista = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName } | Sort-Object)
Confere 'as fontes e cenas do computador 1 estao todas aqui' (($listaAntes -join '|') -eq ($lista -join '|')) "($($lista.Count) de $($listaAntes.Count))"
$r2 = Retrato $cenaNova 'cena-pc-2'; $c2 = Retrato 'Câmera principal' 'camera-pc-2'
$local = "$((Pede 'GetInputSettings' @{ inputName = 'Abertura (entrada)' }).responseData.inputSettings.local_file)"
Confere 'o video veio junto e e o mesmo arquivo (conta SHA-256)' ($local -and (Test-Path $local) -and (Get-FileHash $local -Algorithm SHA256).Hash -eq $contaDoVideo) $(if ($local) { Split-Path $local -Leaf } else { 'sem arquivo' })
Pede 'SetCurrentProgramScene' @{ sceneName = 'Abertura' } | Out-Null; Start-Sleep 4
$toca = "$((Pede 'GetMediaInputStatus' @{ inputName = 'Abertura (entrada)' }).responseData.mediaState)"
Confere 'o video toca no computador 2' ($toca -match 'PLAYING') "($toca)"
# o evento que estava aberto no computador 2 continua guardado
$colecoes = @((Pede 'GetSceneCollectionList' $null).responseData.sceneCollections)
Confere 'o evento que ja estava neste computador continua guardado' ($colecoes.Count -ge 2) "($($colecoes.Count) eventos)"
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho de novo' (Fecha $pb)
$reg = Registro; $reg | Set-Content (Join-Path $Saida 'registro-2.txt') -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW (projeto|cena)\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
# abre de novo: o evento ficou
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'reabriu e ligou' (Liga)
$r3 = Retrato $cenaNova 'cena-pc-2-reaberta'

# ---------- arquivo estragado
$ruim = Join-Path $pasta 'metade.bwprojeto'; [IO.File]::WriteAllBytes($ruim, $bytes[0..([int]($bytes.Length * 0.7))])
Toca 'Projeto' 3000 | Out-Null; Toca 'Abrir projeto' 1500 | Out-Null
ArquivoNaJanela $ruim
$avisou = (EsperaFrase 'veio pela metade' 30) -or (Frase $id 'a cópia parou no meio')
Foto '5-metade'
Confere 'projeto copiado pela metade: avisa e nao abre' $avisou
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho pela terceira vez' (Fecha $pb)

function Mede { $l = @(& python -W ignore $analisar @args 2>&1); $l | ForEach-Object { Diz "  $_" }; $script:lido = ($l -join "`n") }
Mede igual "$r1" "$r2"; Confere 'NA IMAGEM: a cena montada e igual nos dois computadores' ($script:lido -match '^IGUAL')
Mede igual "$c1" "$c2"; Confere 'NA IMAGEM: a camera com o ajuste de cor e igual nos dois' ($script:lido -match '^IGUAL')
Mede igual "$r2" "$r3"; Confere 'NA IMAGEM: depois de fechar e abrir, continua igual' ($script:lido -match '^IGUAL')
Remove-Item (Join-Path $Saida '*.bwprojeto') -ErrorAction SilentlyContinue
Diz "=== FIM: $($falhas.Count) falha(s) ==="
Diz "  (controles que a prova nao achou: $($script:semControle))"
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
