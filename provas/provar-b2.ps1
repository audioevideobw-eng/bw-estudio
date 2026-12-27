# Prova da tarefa b2: Videos. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-b2.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-videos'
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
function NoArAgora { return "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" }
function Corta([string]$cena) { Pede 'SetCurrentProgramScene' @{ sceneName = $cena } | Out-Null }
function Midia { $r = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData; return @{ estado = "$($r.mediaState)"; t = [int]$r.mediaCursor } }
function ArquivoDaLista { return [IO.Path]::GetFileNameWithoutExtension("$((Pede 'GetInputSettings' @{ inputName = 'Vídeos (entrada)' }).responseData.inputSettings.local_file)") }
# espera acontecer, com teto: a maquina de prova varia muito de velocidade
function Ate([scriptblock]$o, [int]$teto = 45) { for ($q = 0; $q -lt $teto * 2; $q++) { if (& $o) { return }; Start-Sleep -Milliseconds 500 } }
$marcas = New-Object System.Collections.Generic.List[string]
# a hora do ponto vem da propria gravacao: em maquina lenta ela comeca antes de o pedido responder
function Ponto([string]$nome) { $d = (Pede 'GetRecordStatus' $null).responseData.outputDuration; $marcas.Add("$nome=$([math]::Round([double]$d / 1000.0, 3).ToString([Globalization.CultureInfo]::InvariantCulture))") }
New-Item $pasta -ItemType Directory -Force | Out-Null
$arqs = Join-Path $pasta 'videos'; New-Item $arqs -ItemType Directory -Force | Out-Null
$analisa2 = Join-Path $PSScriptRoot 'analisar-b2.py'
& python -W ignore $analisa2 gerar $arqs

Diz "=== PROVA B2 (Videos) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
Pede 'CreateScene' @{ sceneName = 'Câmera da prova' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Câmera da prova'; inputName = 'Fundo da prova'; inputKind = 'image_source'; inputSettings = @{ file = ((Join-Path $arqs 'camera.png') -replace '\\', '/') } } | Out-Null
Corta 'Câmera da prova'; Start-Sleep 2

Diz "--- 1. Lista e conferencia"
Aperta $id 'Vídeos'; Start-Sleep 3
Confere 'abre dentro da mesa, com a conferencia e a escuta' ((Tem $id 'Conferir') -and (Tem $id 'Ouvir a conferência em') -and (Tem $id 'Comportamento'))
Toca 'Adicionar vídeos' | Out-Null
ArquivoNaJanela (@('Um', 'Dois', 'Tres' | ForEach-Object { "`"$(Join-Path $arqs "$_.mp4")`"" }) -join ' '); Start-Sleep 4
Confere 'os 3 videos entraram na lista' (Frase $id '3 vídeos na lista')
Foto '1-lista'
Grava; Ponto 'conferencia'
Toca 'Tocar a conferência' 3500 | Out-Null
Foto '2-conferindo'
Confere 'a conferencia toca' (Tem $id 'Pausar a conferência')
Toca 'Pausar a conferência' | Out-Null
Confere 'conferir nao mudou o ar' ((NoArAgora) -eq 'Câmera da prova')

Diz "--- 2. No ar: sequencia e Proximo"
$tCorte = Seg; Corta 'Vídeos'; Start-Sleep 2; Ponto 'um'; Foto '3-no-ar'
Confere 'a tela diz o que esta no ar e o que vem' ((Tem $id 'NO AR') -and (Frase $id 'Depois: Dois'))
Ate { (ArquivoDaLista) -eq 'Dois' }; Confere 'acabou o 1: entrou o 2 sozinho' ((ArquivoDaLista) -eq 'Dois') "($(ArquivoDaLista))"
Start-Sleep 2; Ponto 'dois'
Toca 'Próximo' 2000 | Out-Null; Ponto 'tres'
Confere 'Proximo ja toca o 3' ((ArquivoDaLista) -eq 'Tres' -and (Midia).estado -match 'PLAYING') "($(ArquivoDaLista) $((Midia).estado))"

Diz "--- 3. Esperar o meu toque"
Corta 'Câmera da prova'; Start-Sleep 1
Toca 'Ao entrar: Esperar meu toque' 1500 | Out-Null
Corta 'Vídeos'; Start-Sleep 2; $m = Midia; Ponto 'esperando'; Start-Sleep 1
Confere 'entra parado, e a tela diz que espera' ($m.estado -match 'PAUSED' -and (Frase $id 'esperando o seu toque')) "($($m.estado) $($m.t))"
Foto '4-esperando'
Toca 'Tocar o vídeo no ar' 1500 | Out-Null; Ponto 'tocou'
Confere 'o toque faz tocar' ((Midia).estado -match 'PLAYING')

Diz "--- 4. Continuar de onde parou"
Corta 'Câmera da prova'; Start-Sleep 1
Toca 'Ao entrar: Continuar de onde parou' 1500 | Out-Null
Corta 'Vídeos'; Start-Sleep 3; Corta 'Câmera da prova'; Start-Sleep 2; $a = Midia; Start-Sleep 2; $b = Midia
Confere 'fora do ar fica parado no ponto' ($a.estado -match 'PAUSED' -and $a.t -eq $b.t -and $a.t -gt 1500) "($($a.estado) $($a.t) e $($b.t))"
Corta 'Vídeos'; Start-Sleep 1; $c = Midia
Confere 'volta tocando do mesmo ponto' ($c.estado -match 'PLAYING' -and $c.t -gt $b.t -and $c.t -lt $b.t + 2500) "($($b.t) -> $($c.t))"

Diz "--- 5. Voltar para a camera, so neste video, e sem som"
$soEste = @(Nomes $id | Where-Object { $_ -match '\|Só este: ' } | Select-Object -First 1) -replace '^[^|]*\|', ''
Toca 'Ao entrar: Tocar do começo' | Out-Null
$atual = ArquivoDaLista
$linha = @(Elementos $id | Where-Object { try { $_.Current.Name -match "^\d\. $atual;" } catch { $false } } | Select-Object -First 1)
Clica $linha[0] 1000 | Out-Null
$so = Acha $id "Só este: $atual"; Clica $so 700 | Out-Null
Toca 'Ao acabar: Voltar para a câmera' | Out-Null; Toca 'Som no ar: Sem som' 1500 | Out-Null; Ponto 'sem-som'
Foto '5-regras'
Confere 'a linha mostra a regra propria' (Frase $id 'Regra própria')
Corta 'Câmera da prova'; Start-Sleep 1; Corta 'Vídeos'; Ate { (NoArAgora) -eq 'Câmera da prova' }; Start-Sleep 1
Confere 'acabou: a camera voltou para o ar' ((NoArAgora) -eq 'Câmera da prova') "($(NoArAgora))"; Ponto 'voltou'
$grav = ParaDeGravar

Diz "--- 6. Guarda com o evento"
Aperta $id 'Voltar para a mesa'; Start-Sleep 3; Foto '6-mesa'
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb)
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle ligou de novo' (Liga)
Aperta $id 'Vídeos'; Start-Sleep 4
Confere 'a lista e a regra propria continuam' ((Frase $id 'Regra própria') -and (Frase $id '1. Um;') -and (Frase $id '3. Tres;'))
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho de novo' (Fecha $pb)
$mem = @(Registro | Where-Object { $_ -match 'Number of memory leaks: (\d+)' } | Select-Object -Last 1); Diz "  $mem"

Diz "--- 7. Lido na gravacao"
$l = @(& python -W ignore $analisa2 ler "$grav" ($marcas -join ',') 2>&1); $l | ForEach-Object { Diz "  $_" }; $lido = $l -join "`n"
Confere 'NA GRAVACAO: a conferencia nao aparece nem faz som' ($lido -match 'conferencia cor=camera som=-120')
Confere 'NA GRAVACAO: Um no ar, com o som dele' ($lido -match 'um cor=um som=-1\d')
Confere 'NA GRAVACAO: Dois no ar, com o som dele' ($lido -match 'dois cor=dois som=-1\d')
Confere 'NA GRAVACAO: Tres no ar, com o som dele' ($lido -match 'tres cor=tres som=-1\d')
Confere 'NA GRAVACAO: esperando, imagem parada e sem som' ($lido -match 'esperando cor=(um|dois|tres) som=-120')
Confere 'NA GRAVACAO: depois do toque tem som' ($lido -match 'tocou cor=(um|dois|tres) som=-1\d')
Confere 'NA GRAVACAO: nenhum quadro preto entre um video e outro' ($lido -match 'PRETOS=0 ')
Diz "=== FIM: $($falhas.Count) falha(s) ==="
Diz "  (controles que a prova nao achou: $($script:semControle))"
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
