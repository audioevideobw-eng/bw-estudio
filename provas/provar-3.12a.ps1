# Prova da tarefa 3.12a: voltar para a mesa, abrir sempre na mesa, Montar cenas no menu Mais e os avisos fixos. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.12a.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-voltar'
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

Diz "=== PROVA 3.12a (voltar para a mesa, abrir na mesa, avisos) em $(Get-Date -Format u) ==="
function NaMesa([int]$idp) { return ((Tem $idp 'CORTAR') -and -not (Tem $idp 'Voltar para a mesa')) }
function NaMontagem([int]$idp) { return ((Tem $idp 'Voltar para a mesa') -and -not (Tem $idp 'CORTAR')) }
function VaiMontar([int]$idp) {
    Aperta $idp 'Mais'; Start-Sleep -Milliseconds 800
    $i = Acha $idp 'Montar cenas' 'MenuItem'
    if (-not $i) { Diz '  (o menu Mais nao mostrou Montar cenas)'; return $false }
    Clica $i 3000 | Out-Null; return $true
}
function NoAr { return "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" }
function NaPrevia { return "$((Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName)" }

# ---------- A. abre SEMPRE na mesa, mesmo com o ajuste antigo dizendo que nao
Diz "--- A. ajuste antigo Mesa=false guardado: o programa abre na mesa"
Prepara
Add-Content (Join-Path $appBW 'user.ini') "Mesa=false`n" -Encoding UTF8
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
Confere 'abriu na mesa (CORTAR na tela, sem o botao de voltar)' (NaMesa $id)
$topo = Nomes $id
Confere 'Montar cenas NAO esta mais na linha principal' (-not [bool](@($topo | Where-Object { $_ -match '^Button\|Montar cenas$' }).Count))
Confere 'a mesa tem o botao Mais' (Tem $id 'Mais')
$ar0 = NoAr; $pv0 = NaPrevia
Diz "  no ar: $ar0; na previa: $pv0"
FotoPng 'mesa-ao-abrir'

# ---------- B. aviso de saida de som sem aparelho
Diz "--- B. nenhuma saida de som tem aparelho: aviso fixo na mesa, com o botao das Rotas"
Confere 'aviso na mesa: nenhuma saida de som tem aparelho' (Frase $id 'Nenhuma saída de som tem aparelho')
Aperta $id 'Abrir as Rotas'; Start-Sleep 2
# desde a 3.14 no desenho, Som e rotas e uma TELA dentro da mesa; nas versoes de antes era a janela Rotas de som
$rotas = @(Nomes $id | Where-Object { $_ -match '^Window\|Rotas' -or $_ -eq 'Text|Som e rotas' })
Confere 'o botao do aviso abre Som e rotas (tela dentro da mesa; antes, a janela das Rotas)' ($rotas.Count -ge 1) "($($rotas -join '; '))"
Foto 'aviso-saida-e-rotas'
if (@($rotas | Where-Object { $_ -match '^Window' }).Count) { [System.Windows.Forms.SendKeys]::SendWait('%{F4}') } else { Aperta $id 'Voltar para a mesa' }
Start-Sleep 2
Confere 'fechar as Rotas nao fechou o programa nem saiu da mesa' ((-not $pb.HasExited) -and (NaMesa $id))
Confere 'o aviso continua na tela depois de abrir e fechar as Rotas' (Frase $id 'Nenhuma saída de som tem aparelho')
Aperta $id 'Entendi o aviso das saídas'; Start-Sleep 2
Confere 'Entendi tira o aviso da tela' (-not (Frase $id 'Nenhuma saída de som tem aparelho'))

# ---------- C. aviso de microfone aberto
Diz "--- C. microfone do programa aberto: aviso fixo, que some ao silenciar e volta ao abrir"
Confere 'aviso na mesa: microfone aberto, com o nome dele' (Frase $id 'Microfone aberto: Mesa de som')
Foto 'aviso-microfone'
Pede 'SetInputMute' @{ inputName = 'Mesa de som'; inputMuted = $true } | Out-Null; Start-Sleep 3
Confere 'microfone silenciado: o aviso sai sozinho' (-not (Frase $id 'Microfone aberto'))
Pede 'SetInputMute' @{ inputName = 'Mesa de som'; inputMuted = $false } | Out-Null; Start-Sleep 3
Confere 'microfone aberto de novo: o aviso volta' (Frase $id 'Microfone aberto: Mesa de som')
Aperta $id 'Entendi o aviso do microfone'; Start-Sleep 2
Confere 'Entendi tira o aviso do microfone' (-not (Frase $id 'Microfone aberto'))
Confere 'o aviso nao mexeu no microfone (continua aberto)' (-not [bool](Pede 'GetInputMute' @{ inputName = 'Mesa de som' }).responseData.inputMuted)
Pede 'SetInputMute' @{ inputName = 'Mesa de som'; inputMuted = $true } | Out-Null; Start-Sleep 3
Pede 'SetInputMute' @{ inputName = 'Mesa de som'; inputMuted = $false } | Out-Null; Start-Sleep 3
Confere 'fechado e aberto de novo depois do Entendi: avisa outra vez' (Frase $id 'Microfone aberto: Mesa de som')

# ---------- D. ida e volta
Diz "--- D. Mais > Montar cenas > Voltar para a mesa, 3 vezes; o que esta no ar nao muda"
$idas = 0; $voltas = 0; $arIgual = 0
for ($v = 1; $v -le 3; $v++) {
    if ((VaiMontar $id) -and (NaMontagem $id)) { $idas++ }
    if ($v -eq 1) {
        Confere 'na montagem o menu de cima volta (Arquivo)' ([bool](@(Nomes $id | Where-Object { $_ -match '^MenuItem\|Arquivo' }).Count))
        $b = Acha $id 'Voltar para a mesa' 'Button'; $r = $b.Current.BoundingRectangle
        Confere 'o botao Voltar para a mesa e grande (44 de altura ou mais, 180 de largura ou mais)' ($r.Height -ge 44 -and $r.Width -ge 180) "($([int]$r.Width) x $([int]$r.Height))"
        Confere 'e fica no alto da janela (nos primeiros 140 pontos)' ($r.Y -lt 140) "(altura na tela: $([int]$r.Y))"
        FotoPng 'montagem-com-voltar'
    }
    if ((NoAr) -eq $ar0) { $arIgual++ }
    Aperta $id 'Voltar para a mesa'; Start-Sleep 3
    if (NaMesa $id) { $voltas++ }
    if ((NoAr) -eq $ar0) { $arIgual++ }
}
Confere '3 idas para a montagem' ($idas -eq 3) "($idas)"
Confere '3 voltas para a mesa pelo botao' ($voltas -eq 3) "($voltas)"
Confere 'o que estava no ar nao mudou em nenhuma das 6 passagens' ($arIgual -eq 6) "($arIgual de 6; no ar: $(NoAr))"
VaiMontar $id | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('{F9}'); Start-Sleep 3
Confere 'F9 tambem volta para a mesa' (NaMesa $id)

# ---------- E. fechou na montagem, abre na mesa
Diz "--- E. fechar na tela de montagem e abrir de novo (2 vezes): abre na mesa"
VaiMontar $id | Out-Null
Confere 'esta na montagem antes de fechar' (NaMontagem $id)
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho na montagem' $ok
$abriuNaMesa = 0
for ($v = 1; $v -le 2; $v++) {
    $pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
    if (NaMesa $id) { $abriuNaMesa++ }
    if ($v -eq 1) {
        Confere 'ao abrir de novo, os dois avisos estao la outra vez (Entendi vale so ate fechar)' ((Frase $id 'Nenhuma saída de som tem aparelho') -and (Frase $id 'Microfone aberto: Mesa de som'))
        Liga | Out-Null
        Confere 'e o que estava no ar e na previa voltou igual' ((NoAr) -eq $ar0 -and (NaPrevia) -eq $pv0) "(no ar: $(NoAr); previa: $(NaPrevia))"
        try { $script:ws.Dispose() } catch {}
        VaiMontar $id | Out-Null
    }
    $ok = Fecha $pb; Confere "fechou sozinho (abertura $v)" $ok
}
Confere 'abriu na mesa nas 2 vezes' ($abriuNaMesa -eq 2) "($abriuNaMesa)"

# ---------- F. disco: gravando, cabe menos de 1 hora
Diz "--- F. disco quase cheio (fingido: 0,02 GB livres) com a gravacao rodando: aviso de quanto cabe"
# o programa reescreve o user.ini e muda a ordem das secoes: a chave entra logo abaixo de [BWEstudio], onde quer que ela esteja
$uini = Get-Content (Join-Path $appBW 'user.ini') -Raw -Encoding UTF8
if ($uini -match '\[BWEstudio\]') { $uini = $uini -replace '\[BWEstudio\]', "[BWEstudio]`nDiscoLivreDeBancadaGB=0.02" } else { $uini += "`n[BWEstudio]`nDiscoLivreDeBancadaGB=0.02`n" }
[System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), $uini, $utf8)
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
Liga | Out-Null
Confere 'sem gravar, nao ha aviso de disco' (-not (Frase $id 'cabem só'))
Pede 'StartRecord' $null | Out-Null; Start-Sleep 16
$frases = @(Nomes $id | Where-Object { $_ -match 'cabem s. (\d+) min de grava' })
$minutos = if ($frases.Count -and $frases[0] -match 'cabem s. (\d+) min') { [int]$Matches[1] } else { -1 }
Confere 'gravando: aviso fixo diz quantos minutos cabem (entre 0 e 59)' ($minutos -ge 0 -and $minutos -lt 60) "($minutos min)"
Confere 'o estado do disco, no alto, mostra tambem quanto cabe' ([bool](@(Nomes $id | Where-Object { $_ -match 'cabem \d+ min' -and $_ -match 'Disco' }).Count))
Foto 'aviso-disco'
Aperta $id 'Entendi o aviso do disco'; Start-Sleep 3
Confere 'Entendi tira o aviso do disco e ele nao volta sozinho na mesma gravacao' (-not (Frase $id 'cabem só'))
Pede 'StopRecord' $null | Out-Null; Start-Sleep 6
Confere 'a gravacao nao foi interrompida pelo aviso (parou so quando pedido)' ([bool](@(Registro | Where-Object { $_ -match 'aviso de disco .*na tela' }).Count))
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (disco)' $ok
Get-ChildItem ([Environment]::GetFolderPath('MyVideos')) -File -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
$reg = Registro
$reg | Set-Content "$Saida\registro.txt" -Encoding UTF8
Confere 'nenhum pedido recusado' ($script:recusados -eq 0) "($($script:recusados))"
Confere 'nenhum botao procurado ficou sem achar' ($script:semControle -eq 0) "($($script:semControle))"

# D3 (lider, 27/12 01h20): fora da bancada de provas, a tela de montagem do OBS fica fora do alcance do dono
Diz "--- F. sem a chave da bancada: nem Mais > Montar cenas, nem F9 levam a montagem do OBS"
$ini = Join-Path $appBW 'user.ini'
$textoIni = [System.IO.File]::ReadAllText($ini)
[System.IO.File]::WriteAllText($ini, ($textoIni -replace 'ControleDeBancada=true', 'ControleDeBancada=false'), $utf8)
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'abriu na mesa' (NaMesa $id)
Confere 'o botao Mais (que so tinha Montar cenas) nao aparece' (-not (Tem $id 'Mais'))
[System.Windows.Forms.SendKeys]::SendWait('{F9}'); Start-Sleep 3
Confere 'F9 nao leva a tela de montagem: continua na mesa' (NaMesa $id)
Confere 'o registro diz que a montagem esta fora do alcance' ([bool](@(Registro | Where-Object { $_ -match 'tela de montagem do OBS: fora do alcance' }).Count))
Foto 'sem-montagem-do-obs'
$ok = Fecha $pb; Confere 'fechou sozinho (sem a chave da bancada)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
