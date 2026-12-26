# Tarefa 3.13a: fotografa e lista as telas e menus que ainda sao do OBS e que o operador alcanca. Nao e prova: e levantamento.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.13a.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== LEVANTAMENTO 3.13a (telas que ainda sao do OBS) em $(Get-Date -Format u) ==="
$script:num = 0
function Tira([string]$nome, [string]$deOnde) {
    $script:num++; $arq = ('{0:d2}-{1}' -f $script:num, $nome)
    Foto $arq
    Diz "FOTO $arq | $deOnde"
}
function Itens([int]$idp, [string]$tipo) { return @(Nomes $idp | Where-Object { $_ -match "^$tipo\|" } | ForEach-Object { ($_ -replace "^$tipo\|", '') -replace '&', '' } | Select-Object -Unique) }
function Esc([int]$vezes = 1) { for ($i = 0; $i -lt $vezes; $i++) { [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep -Milliseconds 700 } }
function Direito($e) {
    if (-not $e) { return $false }
    $r = $e.Current.BoundingRectangle; if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(8, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(16, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1200; return $true
}
function Janelas([int]$idp) { return @(Nomes $idp | Where-Object { $_ -match '^Window\|' } | ForEach-Object { $_ -replace '^Window\|', '' }) }
function VaiMontar([int]$idp) {
    $b = Acha $idp 'Montar cenas' 'Button'
    if ($b) { Clica $b 3000 | Out-Null; return }
    Aperta $idp 'Mais'; Start-Sleep -Milliseconds 900; Clica (Acha $idp 'Montar cenas' 'MenuItem') 3000 | Out-Null
}

Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Liga | Out-Null
Tira 'mesa' 'ao abrir o programa (tela nossa, para comparar)'

# ----- Configuracoes, aba por aba (abre pelo botao Ajustes da mesa)
Aperta $id 'Ajustes'; Start-Sleep 4
Diz "JANELAS: $((Janelas $id) -join ' ; ')"
$abas = Itens $id 'ListItem' | Where-Object { $_ -notmatch '^\d' } | Select-Object -First 12
Diz "ABAS DAS CONFIGURACOES: $($abas -join ' ; ')"
foreach ($aba in $abas) {
    $e = Acha $id $aba 'ListItem'
    if (Clica $e 1800) { Tira ("config-" + ($aba -replace '[^A-Za-z0-9]', '')) "mesa > Ajustes > $aba" }
}
Esc 2; Start-Sleep 2

# ----- tela de montagem e os menus de cima
VaiMontar $id
Tira 'montagem' 'mesa > Montar cenas'
$docas = Itens $id 'Pane' ; Diz "PAINEIS DA MONTAGEM: $($docas -join ' ; ')"
Diz "BOTOES DA MONTAGEM: $((Itens $id 'Button') -join ' ; ')"
$menus = @()
foreach ($e in (Elementos $id)) { try { if ($e.Current.ControlType.ProgrammaticName -match 'MenuItem' -and $e.Current.BoundingRectangle.Y -lt 80 -and $e.Current.Name) { $menus += ($e.Current.Name -replace '&', '') } } catch {} }
$menus = @($menus | Select-Object -Unique)
Diz "MENUS DE CIMA: $($menus -join ' ; ')"
foreach ($m in $menus) {
    $antes = Itens $id 'MenuItem'
    if (Clica (Acha $id $m 'MenuItem') 1200) {
        $novos = @(Itens $id 'MenuItem' | Where-Object { $antes -notcontains $_ })
        Tira ("menu-" + ($m -replace '[^A-Za-z0-9]', '')) "montagem > menu $m"
        Diz "  ITENS DO MENU ${m}: $($novos -join ' ; ')"
        Esc 2
    }
}

# ----- botao direito na montagem: cena, fonte, tela e mixer
foreach ($alvo in @(@('Palco aberto', 'ListItem', 'cena'), @('Câmera do púlpito', 'ListItem', 'cena-2'))) {
    $antes = Itens $id 'MenuItem'
    if (Direito (Acha $id $alvo[0] $alvo[1])) {
        Tira ("direito-" + $alvo[2]) "montagem > botao direito na cena $($alvo[0])"
        Diz "  ITENS: $((Itens $id 'MenuItem' | Where-Object { $antes -notcontains $_ }) -join ' ; ')"; Esc 2
    }
}
$fontesDaCena = @((Pede 'GetSceneItemList' @{ sceneName = "$((Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName)" }).responseData.sceneItems | ForEach-Object { $_.sourceName })
Diz "FONTES DA CENA DA PREVIA: $($fontesDaCena -join ' ; ')"
if ($fontesDaCena.Count) {
    $antes = Itens $id 'MenuItem'
    $e = Acha $id $fontesDaCena[0] 'Text'; if (-not $e) { $e = Acha $id $fontesDaCena[0] }
    if (Direito $e) { Tira 'direito-fonte' "montagem > botao direito na fonte $($fontesDaCena[0])"; Diz "  ITENS: $((Itens $id 'MenuItem' | Where-Object { $antes -notcontains $_ }) -join ' ; ')"; Esc 2 }
}
$w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
$antes = Itens $id 'MenuItem'
[BW.Mouse]::SetCursorPos([int]($w * 0.30), [int]($h * 0.35)) | Out-Null; Start-Sleep -Milliseconds 200
[BW.Mouse]::mouse_event(8, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(16, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 1200
Tira 'direito-tela' 'montagem > botao direito na imagem da previa'
Diz "  ITENS: $((Itens $id 'MenuItem' | Where-Object { $antes -notcontains $_ }) -join ' ; ')"; Esc 2

# ----- janelas de fonte: Propriedades e Filtros, uma de cada tipo
$entradas = @((Pede 'GetInputList' $null).responseData.inputs)
$vistos = @{}
foreach ($en in $entradas) {
    if ($vistos.ContainsKey("$($en.inputKind)") -or $vistos.Count -ge 8) { continue }
    $vistos["$($en.inputKind)"] = 1
    Pede 'OpenInputPropertiesDialog' @{ inputName = "$($en.inputName)" } | Out-Null; Start-Sleep 3
    Tira ("propriedades-" + ($en.inputKind -replace '[^A-Za-z0-9]', '')) "Propriedades da fonte $($en.inputName) (tipo $($en.inputKind)); na montagem: duplo clique na fonte; na mesa: ainda nao ha caminho"
    Diz "  JANELAS: $((Janelas $id) -join ' ; ')"
    Esc 1; Start-Sleep 1
}
if ($entradas.Count) {
    Pede 'OpenInputFiltersDialog' @{ inputName = "$($entradas[0].inputName)" } | Out-Null; Start-Sleep 3
    Tira 'filtros' "Filtros da fonte $($entradas[0].inputName); na montagem: botao direito > Filtros"
    Diz "  JANELAS: $((Janelas $id) -join ' ; ')"
    [System.Windows.Forms.SendKeys]::SendWait('%{F4}'); Start-Sleep 2
}

# ----- avisos do proprio OBS: fechar com a gravacao rodando
Pede 'StartRecord' $null | Out-Null; Start-Sleep 4
$pb.CloseMainWindow() | Out-Null; Start-Sleep 3
Tira 'aviso-fechar-gravando' 'fechar o programa com a gravacao rodando'
Diz "  JANELAS: $((Janelas $id) -join ' ; ')  BOTOES: $((Itens $id 'Button' | Select-Object -Last 4) -join ' ; ')"
Esc 1; Start-Sleep 1
$nao = Acha $id 'Não' 'Button'; if ($nao) { Clica $nao | Out-Null }
Pede 'StopRecord' $null | Out-Null; Start-Sleep 5
try { $script:ws.Dispose() } catch {}
Fecha $pb | Out-Null
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
Diz "=== FIM: $($script:num) fotos ==="
exit 0
