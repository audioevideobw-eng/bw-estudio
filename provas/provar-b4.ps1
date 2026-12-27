# Prova da tarefa b4: REC. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-b4.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-rec'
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
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Simple`n`n[SimpleOutput]`nStreamEncoder=x264`nVBitrate=4500`nABitrate=192`n`n[Video]`nBaseCX=1920`nBaseCY=1080`nOutputCX=1280`nOutputCY=720`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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
$disco1 = Join-Path $pasta 'disco1'; $disco2 = Join-Path $pasta 'disco2'
New-Item $disco1, $disco2 -ItemType Directory -Force | Out-Null
$analisa4 = Join-Path $PSScriptRoot 'analisar-b4.py'
function Ultimo([string]$onde) { return (Get-ChildItem $onde -File | Where-Object { $_.Extension -match 'mp4|mov|mkv' } | Sort-Object LastWriteTime | Select-Object -Last 1) }
function Ve([string]$onde) { $u = Ultimo $onde; if (-not $u) { return 'sem arquivo' }; $t = @(& python -W ignore $analisa4 "$($u.FullName)" 2>&1) -join ' '; Diz "  $($u.Name): $t"; return $t }
# escolher pasta: a janela do Windows aceita o caminho escrito
function PastaNaJanela([string]$caminho) { Start-Sleep 3; [System.Windows.Forms.Clipboard]::SetText($caminho); Tecla '^a'; Tecla '^v'; Tecla '{ENTER}'; Start-Sleep 1; Tecla '{ENTER}'; Start-Sleep 2 }
function GravaDaTela([int]$seg) { Toca 'GRAVAR' 1000 | Out-Null; Start-Sleep $seg; $script:foiGravando = "$((Pede 'GetRecordStatus' $null).responseData.outputActive)" -eq 'True' }
function Para { Pede 'StopRecord' $null | Out-Null; Start-Sleep 5 }

Diz "=== PROVA B4 (REC) em $(Get-Date -Format u) ==="
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
Pede 'CreateScene' @{ sceneName = 'Camera da prova' } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Camera da prova'; inputName = 'Fundo da prova'; inputKind = 'color_source_v3'; inputSettings = @{ color = 4280391411 } } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Camera da prova' } | Out-Null; Start-Sleep 2

Diz "--- 1. Abrir e escolher"
Aperta $id 'Ajustes da gravação'; Start-Sleep 3
Confere 'abre dentro da mesa' ((Tem $id 'Voltar para a mesa') -and (Frase $id 'Cabe neste disco'))
Foto '1-aberta'
Diz ('  codificadores: ' + ((Nomes $id | Where-Object { $_ -match '\|Vídeo: ' }) -join ' ; '))
Toca 'Média. Evento do dia a dia. Abre em tudo, qualidade alta.' 2500 | Out-Null
Confere 'Media fica valendo' (Frase $id 'Média: Evento do dia a dia')
Toca 'Mudar a pasta da gravação' 500 | Out-Null; PastaNaJanela $disco1
Foto '2-media'
Confere 'pasta trocada' (Frase $id 'Pasta da gravação trocada')

Diz "--- 2. Gravar pela tela"
GravaDaTela 9; Foto '3-gravando'
Confere 'GRAVAR da tela grava' $script:foiGravando
Confere 'gravando, a tela trava as escolhas e mostra o tempo' ((Tem $id 'PARAR DE GRAVAR') -and (Frase $id 'Gravando há'))
Para; $t = Ve $disco1
Confere 'Media: MP4, H.264 no tamanho do programa, AAC' ($t -match 'h264 1280x720' -and $t -match 'aac 48000' -and $t -match 'trilhas=1')
Confere 'o arquivo abre inteiro' ($t -match 'erros=0' -and $t -match 'segundos=([5-9]|1\d)\.')

Diz "--- 3. Do meu jeito: H.264 no processador, MOV, PCM 24, 29,97, duas trilhas, copia"
Toca 'Vídeo: H.264, processador' 1500 | Out-Null
Toca 'Arquivo: MOV' 1500 | Out-Null
Toca 'Som: PCM 24 bits' 1500 | Out-Null
Toca 'Quadros por segundo: 29,97' 2500 | Out-Null
Toca 'Trilhas de som: REC e Transmissão, em duas trilhas' 1500 | Out-Null
Toca 'Escolher o disco da cópia' 500 | Out-Null; PastaNaJanela $disco2
Confere 'a tela avisa que a copia esta no mesmo disco' (Frase $id 'a cópia está no mesmo disco')
Foto '4-meu-jeito'
Toca 'Cor: 10 bits' 1200 | Out-Null
Confere '10 bits com H.264 diz por que nao' (Frase $id '10 bits só com HEVC ou AV1')
GravaDaTela 10; Confere 'a copia grava junto' (Frase $id 'Cópia gravando junto'); Foto '5-copia'
Para; $a = Ve $disco1; $b = Ve $disco2
Confere 'MOV, H.264, 29,97, PCM 24 em duas trilhas' ($a -match 'h264' -and $a -match 'fps=29\.97' -and $a -match 'pcm_s24le' -and $a -match 'trilhas=2' -and $a -match 'erros=0')
Confere 'a copia tem o mesmo formato e abre inteira' ($b -match 'fps=29\.97' -and $b -match 'pcm_s24le' -and $b -match 'trilhas=2' -and $b -match 'erros=0')
$sa = 0.0; if ($a -match 'segundos=([\d.]+)') { $sa = [double]$Matches[1] }
$sb = 0.0; if ($b -match 'segundos=([\d.]+)') { $sb = [double]$Matches[1] }
Confere 'as duas tem a mesma duracao (ate 2 s, um quadro-chave)' ($sa -gt 5 -and [Math]::Abs($sa - $sb) -lt 2.1) "($sa e $sb)"
Toca 'Sem cópia' 1200 | Out-Null

Diz "--- 4. Leve, e a transmissao nao mudou"
Toca 'Leve. Muitas horas ou enviar rápido. Arquivo pequeno.' 2500 | Out-Null
GravaDaTela 8; Para; $c = Ve $disco1
Confere 'Leve grava MP4 com AAC e abre inteiro' ($c -match '(h264|hevc) 1280x720' -and $c -match 'aac' -and $c -match 'erros=0')
$perfil = Get-ChildItem $Bw -Recurse -Filter 'streamEncoder.json' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $perfil) { $perfil = Get-ChildItem $env:APPDATA -Recurse -Filter 'streamEncoder.json' -ErrorAction SilentlyContinue | Select-Object -First 1 }
$tx = if ($perfil) { Get-Content $perfil.FullName -Raw } else { '' }; Diz "  transmissao: $tx"
Confere 'a transmissao ficou com taxa constante' ($tx -match 'CBR' -and $tx -match '"bitrate":\s*4500')

Diz "--- 5. Guardado"
Aperta $id 'Voltar para a mesa'; Start-Sleep 3; Foto '6-mesa'
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho' (Fecha $pb)
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle ligou de novo' (Liga)
Aperta $id 'Ajustes da gravação'; Start-Sleep 3
Foto '7-reaberta'
Confere 'a escolha continua depois de reabrir' (Frase $id 'Cada toque já vale para a próxima gravação')
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho de novo' (Fecha $pb)
$mem = @(Registro | Where-Object { $_ -match 'Number of memory leaks: (\d+)' } | Select-Object -Last 1); Diz "  $mem"
Diz "=== FIM: $($falhas.Count) falha(s) ==="
Diz "  (controles que a prova nao achou: $($script:semControle))"
if ($falhas.Count) { $falhas | ForEach-Object { Diz "  - $_" }; exit 1 }
