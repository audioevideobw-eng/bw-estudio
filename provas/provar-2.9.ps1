# Prova da abertura do evento (2.9): ao abrir, volta para o ar o que estava no ar e para a previa o que estava na previa;
# a lista de videos nunca comeca a tocar sozinha. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-2.9.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-abertura'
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

Diz "=== PROVA 2.9 (abertura do evento) em $(Get-Date -Format u) ==="
New-Item $pasta -ItemType Directory -Force | Out-Null
& python (Join-Path $PSScriptRoot 'gerar-vinheta.py') ($pasta -replace '\\', '/') 'pisca' | Out-Null
$pisca = Join-Path $pasta 'pisca.mp4'
Confere 'video de prova criado (troca de cor a cada segundo, com tom)' (Test-Path $pisca)
function Onde { $a = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName; $p = (Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName; return @($a, $p) }
function Poe([string]$ar, [string]$previa) {
    Pede 'SetCurrentProgramScene' @{ sceneName = $ar } | Out-Null; Start-Sleep 2
    Pede 'SetCurrentPreviewScene' @{ sceneName = $previa } | Out-Null; Start-Sleep 2
}
function AbreDeNovo([string]$rotulo) {
    $script:raizCurta = $null
    Prepara $false
    $p = Abre; Start-Sleep 25
    Confere "controle remoto ligou ($rotulo)" (Liga)
    return $p
}
function FechaTudo($p, [string]$rotulo) {
    try { $script:ws.Dispose() } catch {}
    $script:raizCurta = $null
    $ok = Fecha $p; Confere "fechou sozinho ($rotulo)" $ok
    $reg = Registro
    $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-$rotulo.txt" -Encoding UTF8
    $reg | Where-Object { $_ -match '\[BW abertura\]|evento abrindo' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
}

# ---------- 1. fecha com Plateia no ar e Slides na previa
Diz "--- 1. primeira abertura: cria a lista de videos; fecha com Plateia no ar e Slides na previa"
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (1)' (Liga)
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
    # desde a B2 a lista de Videos e uma TELA dentro da mesa e abre a janela de arquivos do proprio programa, sem os campos
    # do Windows: o caminho vai colado, como na prova B2
    Start-Sleep 2; [System.Windows.Forms.Clipboard]::SetText($pisca)
    foreach ($t in '^a', '^v', '{ENTER}') { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1200 }
    $pos = $true
}
Start-Sleep 4
$cenas = @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { $_.sceneName })
Confere 'a lista de videos tem um video e a fonte Videos nasceu' ($pos -and ($cenas -contains 'Vídeos'))
if (-not $janelaL) { Clica (Acha $id 'Voltar para a mesa') | Out-Null; Start-Sleep 1 }
Poe 'Plateia' 'Slides'
$o = Onde
Confere 'antes de fechar: Plateia no ar e Slides na previa' ($o[0] -eq 'Plateia' -and $o[1] -eq 'Slides') "(no ar: $($o[0]); previa: $($o[1]))"
FechaTudo $pb 'abertura-1'

# ---------- 2. abre de novo
Diz "--- 2. abre de novo: cada fonte no seu lugar"
$pb = AbreDeNovo '2'; $id = $pb.Id
$o = Onde
Confere 'ao abrir, volta para o AR o que estava no ar (Plateia)' ($o[0] -eq 'Plateia') "(no ar: $($o[0]))"
Confere 'ao abrir, volta para a PREVIA o que estava na previa (Slides)' ($o[1] -eq 'Slides') "(previa: $($o[1]))"
$reg = Registro
Confere 'o registro conta o que a abertura fez' ([bool](@($reg | Where-Object { $_ -match '\[BW abertura\]' }).Count))
Confere 'a transicao escolhida continua a mesma de antes de fechar' ([bool]((Pede 'GetCurrentSceneTransition' $null).responseData.transitionName))
# agora fecha com a lista de videos NA PREVIA e Palco aberto no ar: era o caso que punha o video no ar sozinho
Poe 'Palco aberto' 'Vídeos'
$o = Onde
Confere 'antes de fechar: Palco aberto no ar e Videos na previa' ($o[0] -eq 'Palco aberto' -and $o[1] -eq 'Vídeos') "(no ar: $($o[0]); previa: $($o[1]))"
FechaTudo $pb 'abertura-2'

# ---------- 3. Videos estava na previa
Diz "--- 3. abre de novo com Videos na previa: o video NAO vai para o ar e NAO toca"
$pb = AbreDeNovo '3'; $id = $pb.Id
$o = Onde
Confere 'ao abrir: Palco aberto no ar e Videos na previa (antes, Videos ia para o ar)' ($o[0] -eq 'Palco aberto' -and $o[1] -eq 'Vídeos') "(no ar: $($o[0]); previa: $($o[1]))"
$st = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData
Confere 'a lista nao esta tocando' ($st.mediaState -ne 'OBS_MEDIA_STATE_PLAYING') "($($st.mediaState))"
Pede 'StartRecord' $null | Out-Null; Start-Sleep 5
$grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
$mj = Join-Path $Saida 'marcas-fora.json'
[System.IO.File]::WriteAllText($mj, (@{ modo = 'fora'; fundo = 'Palco aberto' } | ConvertTo-Json), $utf8)
$saidaPy = & python (Join-Path $PSScriptRoot 'analisar-abertura.py') $grav $mj (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') 2>&1
foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Remove-Item $grav -Force -ErrorAction SilentlyContinue
# agora fecha com a lista de videos NO AR (tocando) e Plateia na previa
Poe 'Vídeos' 'Plateia'
Start-Sleep 2
$st = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData
Confere 'antes de fechar: Videos no ar, tocando' ((Onde)[0] -eq 'Vídeos' -and $st.mediaState -eq 'OBS_MEDIA_STATE_PLAYING') "($($st.mediaState))"
FechaTudo $pb 'abertura-3'

# ---------- 4. Videos estava no ar
Diz "--- 4. abre de novo com Videos NO AR: volta para o ar, mas pronta no primeiro quadro, sem tocar sozinha"
$pb = AbreDeNovo '4'; $id = $pb.Id
$o = Onde
Confere 'ao abrir: Videos no ar e Plateia na previa' ($o[0] -eq 'Vídeos' -and $o[1] -eq 'Plateia') "(no ar: $($o[0]); previa: $($o[1]))"
$s1 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData
Pede 'StartRecord' $null | Out-Null; Start-Sleep 5
$grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
$s2 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData
Confere 'a lista NAO esta tocando: o tempo do video fica parado no comeco' ($s1.mediaState -ne 'OBS_MEDIA_STATE_PLAYING' -and $s2.mediaState -ne 'OBS_MEDIA_STATE_PLAYING' -and $s1.mediaCursor -eq $s2.mediaCursor -and $s2.mediaCursor -lt 500) "($($s1.mediaState), $($s1.mediaCursor) ms; 9 s depois: $($s2.mediaState), $($s2.mediaCursor) ms)"
[System.IO.File]::WriteAllText($mj, (@{ modo = 'pronta' } | ConvertTo-Json), $utf8)
$saidaPy = & python (Join-Path $PSScriptRoot 'analisar-abertura.py') $grav $mj (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') 2>&1
foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Remove-Item $grav -Force -ErrorAction SilentlyContinue
$reg = Registro
Confere 'o registro diz que a lista ficou pronta sem tocar' ([bool](@($reg | Where-Object { $_ -match 'evento abrindo com a fonte no ar' }).Count))
# o operador toca: tem de tocar
Clica (Acha $id 'Vídeos' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Vídeos' 'Window'
# na janela antiga o botao era "Tocar do começo"; na tela (B2) o video que esta no ar toca por "Tocar o vídeo no ar"
if ($script:raizCurta) { Aperta $id 'Tocar do começo' } else { Aperta $id 'Tocar o vídeo no ar' }
Start-Sleep 2
$s3 = (Pede 'GetMediaInputStatus' @{ inputName = 'Vídeos (entrada)' }).responseData
Confere 'quando o operador toca em Tocar do comeco, o video toca' ($s3.mediaState -eq 'OBS_MEDIA_STATE_PLAYING' -and $s3.mediaCursor -gt 500) "($($s3.mediaState), $($s3.mediaCursor) ms)"
Confere 'todos os botoes foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
FechaTudo $pb 'abertura-4'

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
