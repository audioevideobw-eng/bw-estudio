# Prova da tarefa 3.6: videos e playlist, e medida da sincronia som e imagem da fonte de midia. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.6.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== PROVA 3.6 (videos e playlist) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video: videos de cor lisa feitos na hora; o que foi para o ar e lido na gravacao"
New-Item $pasta -ItemType Directory -Force | Out-Null
& python (Join-Path $PSScriptRoot 'gerar-videos.py') ($pasta -replace '\\', '/')
$v1 = Join-Path $pasta 'video-1-vermelho.mp4'; $v2 = Join-Path $pasta 'video-2-azul.mp4'; $v3 = Join-Path $pasta 'video-3-branco.mp4'
Confere 'videos de prova criados (3 de cor lisa e 2 de sincronia)' ((Test-Path $v1) -and (Test-Path $v3) -and (Test-Path (Join-Path $pasta 'sincronia-60.mkv')))

# ---------- A. a lista, do zero: o evento de exemplo nao tem a fonte Videos
Diz "--- A. a lista, do zero"
Prepara
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$cenasAntes = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName })
Confere 'o evento de exemplo ainda nao tem a fonte Videos' (-not ($cenasAntes -contains 'Vídeos'))
$botao = Acha $id 'Vídeos' 'Button'
Confere 'a mesa tem o botao Videos' ([bool]$botao)
Clica $botao | Out-Null; Start-Sleep 2
$janela = Acha $id 'Vídeos' 'Window'
Confere 'o botao abre a janela Videos' ([bool]$janela)
Confere 'lista vazia avisa o que fazer' (Frase $id 'Lista vazia. Toque em Adicionar vídeos.')
Foto 'videos-vazia'

# adicionar tres videos pela janela de escolher arquivo do Windows (campo do nome e botao Abrir, pela acessibilidade)
Aperta $id 'Adicionar vídeos'; Start-Sleep 2
$campo = $null; $abrir = $null
foreach ($e in (Elementos $id)) {
    try {
        if ($e.Current.AutomationId -eq '1148' -and $e.Current.ControlType.ProgrammaticName -match 'Edit') { $campo = $e }
        if ($e.Current.AutomationId -eq '1' -and $e.Current.ControlType.ProgrammaticName -match 'Button') { $abrir = $e }
    } catch {}
}
$escolheu = $false
if ($campo -and $abrir) {
    $vp = $null; $ip = $null
    if ($campo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) {
        $vp.SetValue("`"$v1`" `"$v2`" `"$v3`""); Start-Sleep 1
        if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke(); $escolheu = $true }
    }
}
Start-Sleep 4
Confere 'tres videos escolhidos na janela de arquivos do Windows' $escolheu "(campo: $([bool]$campo); botao Abrir: $([bool]$abrir))"
$linhas = @(Linhas $id)
Confere 'a lista mostra os tres, na ordem, com o primeiro pronto' ($linhas.Count -eq 3 -and $linhas[0] -match '^1  video-1-vermelho\.mp4.*pronto' -and $linhas[1] -match '^2  video-2-azul\.mp4' -and $linhas[2] -match '^3  video-3-branco\.mp4') "($($linhas -join ' | '))"
$cenas = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName })
Confere 'a fonte Videos nasceu na mesa (uma so, para a lista inteira)' ($cenas -contains 'Vídeos' -and $cenas.Count -eq $cenasAntes.Count + 1)
Confere 'antes do corte: pronto e fora do ar' (Frase $id 'Pronto: video-1-vermelho.mp4 (1 de 3) · fora do ar')
$trilhas = Trilhas 'Vídeos (entrada)'
Confere 'o som dos videos entra como fonte nova: so Gravacao e Transmissao' ($trilhas -eq '1,2') "($trilhas)"
Foto 'videos-lista'
$script:raizCurta = Acha $id 'Vídeos' 'Window'
Confere 'a janela Videos e lida sozinha (leitura rapida para agir no meio do video)' ([bool]$script:raizCurta -and @(Linhas $id).Count -eq 3)

# ---------- B. cortar para Videos: toca do comeco; marcar outro no meio NAO muda o ar; sem preto entre os videos
Diz "--- B. no ar: Deixar pronto so marca, troca sem preto, fim segurando o ultimo quadro ou em preto"
function EsperaFrase([int]$idProcesso, [string]$pedaco, [int]$segundos) {
    $ate = (Get-Date).AddSeconds($segundos)
    while ((Get-Date) -lt $ate) { if (Frase $idProcesso $pedaco) { return $true }; Start-Sleep -Milliseconds 150 }
    return $false
}
function Tempo([int]$idProcesso) { return (@(Nomes $idProcesso | Where-Object { $_ -match '\|(Faltam|Dura)' }) -join ' ; ') }
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
$script:recusados = 0
Pede 'SetCurrentProgramScene' @{ sceneName = 'Vídeos' } | Out-Null
$corte = Seg
Start-Sleep 1
# no meio do vermelho, marcar o branco: o ar nao pode mudar em nenhum quadro
Marca $id 3 | Out-Null; Aperta $id 'Deixar pronto'; $marcou = Seg
$nj = Nomes $id
$nj | Where-Object { $_ -match 'Tocando|Pronto|Faltam|Dura' } | ForEach-Object { Diz "    na janela: $_" }
Confere 'no ar: a janela diz Tocando, NO AR e quanto falta' ([bool](@($nj | Where-Object { $_ -like '*Tocando: video-1-vermelho.mp4 (1 de 3) · NO AR*' }).Count) -and [bool](@($nj | Where-Object { $_ -like '*Faltam 00:0*' }).Count))
Diz ("  marcou o branco {0:N1} s depois do corte (o vermelho tem 6 s)" -f ($marcou - $corte))
$linhas = @(Linhas $id)
Confere 'Deixar pronto com a fonte NO AR so marca: a lista mostra o branco como proximo e o vermelho segue pronto' ($linhas.Count -eq 3 -and $linhas[2] -match 'próximo' -and $linhas[0] -match 'pronto') "($($linhas -join ' | '))"
Confere 'depois de marcar, a janela continua dizendo que o vermelho esta tocando no ar' (Frase $id 'Tocando: video-1-vermelho.mp4 (1 de 3) · NO AR')
Foto 'videos-proximo-marcado'
# o marcado entra quando o atual acaba; o branco tem 12 s: o aviso dos 10 s so aparece depois
$entrou = EsperaFrase $id 'Tocando: video-3-branco.mp4 (3 de 3) · NO AR' 10
$tempoCedo = Tempo $id
FotoPng 'videos-faltam-normal'
Confere 'quando o vermelho acaba, entra o video marcado (o branco), e nao o seguinte da lista' $entrou
Confere 'com mais de 10 s para acabar, o Faltam esta normal' ($tempoCedo -match 'Faltam 00:1' -and $tempoCedo -notmatch 'menos de 10') "($tempoCedo)"
Start-Sleep 5
$tempoTarde = Tempo $id
FotoPng 'videos-faltam-ambar'
Confere 'faltando menos de 10 s do video no ar, o Faltam avisa' ($tempoTarde -match 'Faltam 00:0\d \(menos de 10 segundos\)') "($tempoTarde)"
$ambar = & python (Join-Path $PSScriptRoot 'contar-cor.py') (Join-Path $Saida 'videos-faltam-normal.png') (Join-Path $Saida 'videos-faltam-ambar.png') 2>&1
foreach ($l in $ambar) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Start-Sleep 10
$fim1 = Seg
Confere 'depois do branco, sem repetir, a lista para nele' (Frase $id 'video-3-branco.mp4 (3 de 3)')
# parado no fim, ainda no ar: marcar o vermelho e tocar; depois a sequencia normal vermelho, azul, branco
Marca $id 1 | Out-Null; Aperta $id 'Deixar pronto'; Start-Sleep 1
$linhas = @(Linhas $id)
Confere 'com o video acabado mas a fonte no ar, Deixar pronto tambem so marca' ($linhas[0] -match 'próximo' -and (Frase $id 'video-3-branco.mp4 (3 de 3)')) "($($linhas -join ' | '))"
Aperta $id 'Tocar do começo'; $tocou2 = Seg
Start-Sleep 1
Confere 'Tocar do comeco toca o video marcado (o vermelho)' (Frase $id 'Tocando: video-1-vermelho.mp4 (1 de 3) · NO AR')
$azul = EsperaFrase $id 'Tocando: video-2-azul.mp4 (2 de 3) · NO AR' 10
Confere 'em sequencia, depois do vermelho entra o azul' $azul
Start-Sleep 2
Aperta $id 'Tela preta no fim'
Start-Sleep 4
$branco = EsperaFrase $id 'Tocando: video-3-branco.mp4 (3 de 3) · NO AR' 6
Confere 'depois do azul entra o branco' $branco
Start-Sleep 15
$fim2 = Seg
Aperta $id 'Tela preta no fim'

# ---------- C. comandos
Diz "--- C. comandos da janela"
Aperta $id 'Tocar do começo'; Start-Sleep 1
Confere 'Tocar do comeco toca o video que esta pronto (o terceiro)' (Frase $id 'Tocando: video-3-branco.mp4 (3 de 3) · NO AR')
Aperta $id 'Parar'; Start-Sleep 2
Confere 'Parar para, e parar NAO faz a lista andar sozinha' (Frase $id 'Pronto: video-3-branco.mp4 (3 de 3)')
Marca $id 3 | Out-Null; Aperta $id 'Tirar da lista'; Start-Sleep 1
Confere 'o video da fonte que esta no ar, mesmo parado, nao sai da lista' (@(Linhas $id).Count -eq 3)
Marca $id 1 | Out-Null; Aperta $id 'Deixar pronto'; Start-Sleep 2
Confere 'parado no ar, Deixar pronto marca, e marcar NAO faz a lista andar sozinha' ((Frase $id 'Pronto: video-3-branco.mp4 (3 de 3)') -and @(Linhas $id)[0] -match 'próximo')
Aperta $id 'Tocar do começo'; Start-Sleep 1
Aperta $id 'Pausar'
$c1 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData.mediaCursor; Start-Sleep 2
$c2 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData.mediaCursor
Confere 'Pausar para o video de verdade (o tempo nao anda) e a janela diz Pausado' ((Frase $id 'Pausado: video-1-vermelho.mp4') -and $c1 -eq $c2 -and $c1 -gt 0 -and $c1 -lt 4500) "($c1 ms e $c2 ms)"
Marca $id 1 | Out-Null; Aperta $id 'Tirar da lista'; Start-Sleep 1
Confere 'o video pausado no ar nao sai da lista' (@(Linhas $id).Count -eq 3 -and (Frase $id 'Pausado: video-1-vermelho.mp4'))
Aperta $id 'Continuar'; Start-Sleep -Milliseconds 300
$c3 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData.mediaCursor
Confere 'Continuar segue de onde parou' ((Frase $id 'Tocando: video-1-vermelho.mp4') -and $c3 -gt $c2) "($c2 ms -> $c3 ms)"
Aperta $id 'Próximo'; Start-Sleep 1
Confere 'Proximo, com um video tocando, passa para o seguinte e continua tocando' (Frase $id 'Tocando: video-2-azul.mp4 (2 de 3) · NO AR')
Marca $id 2 | Out-Null; Aperta $id 'Tirar da lista'
Confere 'o video que esta tocando no ar nao sai da lista' (@(Linhas $id).Count -eq 3)
Aperta $id 'Repetir a lista'
Marca $id 3 | Out-Null; Aperta $id 'Deixar pronto'; Aperta $id 'Tocar do começo'
Start-Sleep 1
Confere 'tocando o azul, marcar o branco e Tocar do comeco: toca o branco' (Frase $id 'Tocando: video-3-branco.mp4 (3 de 3) · NO AR')
$voltou = EsperaFrase $id 'Tocando: video-1-vermelho.mp4 (1 de 3) · NO AR' 16
Confere 'com Repetir, depois do ultimo video volta ao primeiro sozinho' $voltou
Aperta $id 'Parar'; Start-Sleep 1
# sair do ar: a lista nao pode andar sozinha
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
# a previa tambem sai de Videos: ao reabrir, o programa poe no ar a fonte que estava na previa
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Plateia' } | Out-Null; $script:recusados = 0; Start-Sleep 3
Confere 'cortar para outra fonte nao faz a lista andar: o vermelho segue pronto, fora do ar' (Frase $id 'video-1-vermelho.mp4 (1 de 3) · fora do ar')
Marca $id 3 | Out-Null; Aperta $id 'Subir'
$linhas = @(Linhas $id)
Confere 'Subir troca a ordem: o branco passa a ser o segundo' ($linhas.Count -eq 3 -and $linhas[1] -match 'video-3-branco' -and $linhas[2] -match 'video-2-azul') "($($linhas -join ' | '))"
Marca $id 2 | Out-Null; Aperta $id 'Tirar da lista'
$linhas = @(Linhas $id)
Confere 'Tirar da lista tira so aquele' ($linhas.Count -eq 2 -and $linhas[0] -match 'video-1-vermelho' -and $linhas[1] -match 'video-2-azul') "($($linhas -join ' | '))"
Confere 'o arquivo tirado da lista continua no computador' (Test-Path $v3)
Confere 'todos os botoes e linhas foram achados' ($script:semControle -eq 0 -and $script:recusados -eq 0) "($($script:semControle) nao achados; $($script:recusados) pedidos recusados)"
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-videos.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW videos\]' } | Select-Object -First 30 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
$mj = Join-Path $Saida 'marcas.json'
[System.IO.File]::WriteAllText($mj, (@{ modo = 'lista'; corte = $corte; marcou = $marcou; fim1 = $fim1; tocou2 = $tocou2; fim2 = $fim2 } | ConvertTo-Json), $utf8)
if ($grav -and (Test-Path $grav)) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-videos.py') $grav $mj 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    Remove-Item $grav -Force -ErrorAction SilentlyContinue
} else { Confere 'gravacao existe' $false }

# ---------- D. salvo com o evento; arquivo apagado no meio
Diz "--- D. abre de novo: a lista ficou salva com o evento; um arquivo e apagado com a lista no ar"
$script:raizCurta = $null
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (segunda abertura)' (Liga)
$noArAoAbrir = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
$previaAoAbrir = (Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName
Diz "  ao abrir de novo, antes de tocar em qualquer coisa: no ar '$noArAoAbrir', previa '$previaAoAbrir' (fechou com Plateia no ar)"
$script:recusados = 0
Clica (Acha $id 'Vídeos' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Vídeos' 'Window'
$noArDepoisDoBotao = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'abrir a janela Videos pelo botao da mesa nao muda o que esta no ar' ($noArDepoisDoBotao -eq $noArAoAbrir) "(antes: $noArAoAbrir; depois: $noArDepoisDoBotao)"
if ($noArDepoisDoBotao -eq 'Vídeos') { Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2 }
# a lista pode ter andado sozinha desde a abertura (a fonte abriu no ar): com ela fora do ar, o vermelho volta a ser o pronto,
# senao o Windows nao deixa apagar o azul (o programa segura o arquivo do video que esta pronto)
Marca $id 1 | Out-Null; Aperta $id 'Deixar pronto'; Start-Sleep 2
Confere 'fora do ar, Deixar pronto escolhe na hora: o vermelho e o pronto' (Frase $id 'video-1-vermelho.mp4 (1 de 2) · fora do ar')
$linhas = @(Linhas $id)
Confere 'ao abrir de novo, a lista esta como ficou (2 videos)' ($linhas.Count -eq 2 -and $linhas[0] -match 'video-1-vermelho' -and $linhas[1] -match 'video-2-azul') "($($linhas -join ' | '))"
$noArNaMedida = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'a medida do arquivo apagado comeca com a fonte Videos fora do ar' ($noArNaMedida -ne 'Vídeos') "($noArNaMedida)"
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Start-Sleep 3
$antesDoCorteD = Seg
Pede 'SetCurrentProgramScene' @{ sceneName = 'Vídeos' } | Out-Null
$corteD = Seg
Diz ("  o pedido de corte para Videos levou {0:N0} ms para responder" -f (($corteD - $antesDoCorteD) * 1000))
Start-Sleep 2
Remove-Item $v2 -Force
$apagou = Seg
Confere 'o arquivo do segundo video foi apagado do computador com o primeiro tocando no ar' (-not (Test-Path $v2))
# os arquivos sao conferidos a cada 5 s, fora da linha da tela
$viu = EsperaFrase $id 'ATENÇÃO: 1 não encontrado' 8
$demorou = [math]::Round((Seg) - $apagou, 1)
Diz "  a janela percebeu o arquivo apagado em $demorou s (a conferencia roda a cada 5 s)"
$linhas = @(Linhas $id)
Confere 'em ate 8 s a lista mostra que o arquivo nao foi encontrado' ($linhas.Count -eq 2 -and $linhas[1] -match 'não encontrado') "($($linhas -join ' | '))"
Confere 'a janela avisa, antes do corte: ATENCAO, 1 nao encontrado' (Frase $id 'ATENÇÃO: 1 não encontrado')
Foto 'videos-nao-encontrado'
Marca $id 2 | Out-Null; Aperta $id 'Deixar pronto'; Start-Sleep 1
$linhas = @(Linhas $id)
Confere 'arquivo que sumiu nao pode ser marcado como proximo' ($linhas.Count -eq 2 -and $linhas[1] -notmatch 'próximo' -and $linhas[1] -match 'não encontrado') "($($linhas -join ' | '))"
Confere 'e o video que esta no ar continua tocando (espera ate 3 s, por causa do instante da virada)' (EsperaFrase $id 'Tocando: video-1-vermelho.mp4 (1 de 2) · NO AR' 3)
while ((Seg) - $corteD -lt 15) { Start-Sleep -Milliseconds 200 }
$fimD = Seg
Confere 'a sequencia pulou o arquivo que sumiu e nao travou: com Repetir, o vermelho esta tocando de novo (espera ate 3 s, por causa do instante da virada)' (EsperaFrase $id 'Tocando: video-1-vermelho.mp4 (1 de 2) · NO AR' 3)
$gravD = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-videos-2.txt" -Encoding UTF8
Confere 'o registro diz que pulou o arquivo nao encontrado' ([bool](@($reg | Where-Object { $_ -match 'arquivo nao encontrado na sequencia' }).Count))
[System.IO.File]::WriteAllText($mj, (@{ modo = 'sumiu'; corte = $corteD; apagou = $apagou; fim = $fimD } | ConvertTo-Json), $utf8)
if ($gravD -and (Test-Path $gravD)) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-videos.py') $gravD $mj 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    Remove-Item $gravD -Force -ErrorAction SilentlyContinue
} else { Confere 'gravacao da segunda abertura existe' $false }
# terceira abertura: o arquivo ja nao existe quando o evento abre
$script:raizCurta = $null
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
$avisoNaMesa = Frase $id 'arquivo da lista não foi encontrado'
Clica (Acha $id 'Vídeos' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Vídeos' 'Window'
$linhas = @(Linhas $id)
Confere 'ao abrir o evento com um arquivo sumido, a lista marca: nao encontrado' ($linhas.Count -eq 2 -and $linhas[1] -match 'não encontrado' -and $linhas[0] -notmatch 'não encontrado') "($($linhas -join ' | '))"
$reg = Registro
Confere 'ao abrir o evento, o registro aponta qual arquivo nao foi encontrado' ([bool](@($reg | Where-Object { $_ -match 'video 2 de 2 nao encontrado' }).Count))
Diz "  (aviso na mesa ainda visivel 25 s depois de abrir: $avisoNaMesa; nao conta como prova, o aviso some sozinho)"
$ok = Fecha $pb; Confere 'fechou sozinho (terceira abertura)' $ok
$script:raizCurta = $null
# os videos de cor voltam para as proximas partes nao dependerem do que foi apagado
& python (Join-Path $PSScriptRoot 'gerar-videos.py') ($pasta -replace '\\', '/') | Out-Null

# ---------- S. sincronia PELA LISTA de videos (com o atraso fixo de 35 ms no som): clarao e bip no mesmo instante do arquivo
$todasAsVezes = New-Object System.Collections.Generic.List[string]
foreach ($clipe in @('sincronia-60.mkv', 'sincronia-30.mkv')) {
    Diz "--- S. sincronia som e imagem tocando pela lista de videos: $clipe, gravando a 60 quadros, 2 aberturas do programa x 5 vezes"
    foreach ($abertura in 1..2) {
        $script:raizCurta = $null
        Prepara
        $pb = Abre; Start-Sleep 25; $id = $pb.Id
        if (-not (Liga)) { Confere "[$clipe] controle remoto ligou" $false; try { Stop-Process -Id $pb.Id -Force } catch {}; continue }
        Clica (Acha $id 'Vídeos' 'Button') | Out-Null; Start-Sleep 2
        $janelaS = Acha $id 'Vídeos' 'Window'
        $script:raizCurta = $janelaS
        Aperta $id 'Adicionar vídeos'; Start-Sleep 2
        $script:raizCurta = $null
        $campo = $null; $abrir = $null
        foreach ($e in (Elementos $id)) {
            try {
                if ($e.Current.AutomationId -eq '1148' -and $e.Current.ControlType.ProgrammaticName -match 'Edit') { $campo = $e }
                if ($e.Current.AutomationId -eq '1' -and $e.Current.ControlType.ProgrammaticName -match 'Button') { $abrir = $e }
            } catch {}
        }
        $vp = $null; $ip = $null
        if ($campo -and $abrir -and $campo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) {
            $vp.SetValue((Join-Path $pasta $clipe)); Start-Sleep 1
            if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke() }
        }
        Start-Sleep 4
        $script:raizCurta = $janelaS
        $atraso = (Pede 'GetInputAudioSyncOffset' @{ inputName = 'Vídeos (entrada)' }).responseData.inputAudioSyncOffset
        if ($abertura -eq 1) { Confere "[$clipe] o som da fonte da lista esta atrasado em 35 ms (ajuste de sincronia da fonte)" ($atraso -eq 35) "($atraso ms)" }
        $e0 = (Pede 'GetStats' $null).responseData
        Pede 'StartRecord' $null | Out-Null; Start-Sleep 2
        Pede 'SetCurrentProgramScene' @{ sceneName = 'Vídeos' } | Out-Null
        Start-Sleep 15
        foreach ($vez in 2..5) { Aperta $id 'Tocar do começo'; Start-Sleep 15 }
        $e1 = (Pede 'GetStats' $null).responseData
        # quadros que a MAQUINA nao desenhou a tempo (repete o anterior): um clarao de 1 quadro some quando cai num deles
        Diz ("  [$clipe, pela lista, abertura $abertura] durante a medida a maquina desenhou {0} quadros e atrasou {1} (o quadro anterior e repetido); o codificador pulou {2}" -f ($e1.renderTotalFrames - $e0.renderTotalFrames), ($e1.renderSkippedFrames - $e0.renderSkippedFrames), ($e1.outputSkippedFrames - $e0.outputSkippedFrames))
        $g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 5
        try { $script:ws.Dispose() } catch {}
        $script:raizCurta = $null
        $ok = Fecha $pb
        if ($g -and (Test-Path $g)) {
            $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-sincronia.py') $g "$clipe, pela lista, abertura $abertura" 2>&1
            foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
            Remove-Item $g -Force -ErrorAction SilentlyContinue
        } else { Confere "[$clipe] gravacao da abertura $abertura existe" $false }
    }
}

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
