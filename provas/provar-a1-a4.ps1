# Prova de A1 e A4 (segundo teste do dono): janela de programa entra com o som do programa; saida de video de fabrica no tamanho inteiro. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-a1-a4.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-a1a4'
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
$script:tudo = New-Object System.Text.StringBuilder   # tudo o que o controle remoto respondeu, para procurar a chave de mentira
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

Diz "=== PROVA A1 e A4 (som da janela de programa; 1080p de fabrica) em $(Get-Date -Format u) ==="
function Video { return (Pede 'GetVideoSettings' $null).responseData }
$perfil = Join-Path $appBW 'basic\profiles\Rotas\basic.ini'
function TamanhoDoArquivo([string]$arq) { return "$(& python -W ignore -c "import av,sys; c=av.open(sys.argv[1]); v=c.streams.video[0]; print(str(v.codec_context.width)+'x'+str(v.codec_context.height))" $arq)".Trim() }

# ---------- A4.1 perfil novo, sem nada escolhido
Diz "--- A4.1 perfil novo: a saida nasce do tamanho da tela de trabalho, sem reduzir"
Prepara
[System.IO.File]::WriteAllText($perfil, "[General]`nName=Rotas`n", $utf8)
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
$v = Video
Diz "  tela de trabalho $($v.baseWidth) x $($v.baseHeight); saida $($v.outputWidth) x $($v.outputHeight)"
Confere 'perfil novo: a saida tem o MESMO tamanho da tela de trabalho (o programa original reduziria)' ($v.baseWidth -eq $v.outputWidth -and $v.baseHeight -eq $v.outputHeight -and $v.baseWidth -ge 1024)
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok

# ---------- A4.2 perfil antigo, que nasceu reduzido (o caso do dono)
Diz "--- A4.2 perfil como o do dono: tela 1920 x 1080 e saida 1280 x 720 que ninguem escolheu"
Prepara
[System.IO.File]::WriteAllText($perfil, "[General]`nName=Rotas`n`n[Output]`nMode=Simple`n`n[SimpleOutput]`nRecFormat2=mkv`nStreamEncoder=x264`nRecQuality=Stream`n`n[Video]`nBaseCX=1920`nBaseCY=1080`nOutputCX=1280`nOutputCY=720`nFPSType=0`nFPSCommon=30`n", $utf8)
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Liga | Out-Null
$v = Video
Confere 'a saida passou a 1920 x 1080 sozinha, uma vez' ($v.outputWidth -eq 1920 -and $v.outputHeight -eq 1080 -and $v.baseWidth -eq 1920) "(saida $($v.outputWidth) x $($v.outputHeight))"
Confere 'o registro diz o que mudou' ([bool](@(Registro | Where-Object { $_ -match '\[BW\] saida de video estava reduzida.*1280 x 720.*1920 x 1080' }).Count))
Pede 'StartRecord' $null | Out-Null; Start-Sleep 6
$parou = Pede 'StopRecord' $null; Start-Sleep 6
$arq = "$($parou.responseData.outputPath)"
$tam = if ($arq -and (Test-Path $arq)) { TamanhoDoArquivo $arq } else { 'sem arquivo' }
Confere 'a gravacao sai em 1920 x 1080 (medido no arquivo)' ($tam -eq '1920x1080') "($tam)"
if ($arq -and (Test-Path $arq)) { Remove-Item $arq -Force -ErrorAction SilentlyContinue }
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (perfil antigo)' $ok
$ini = Get-Content $perfil -Raw
Confere 'o perfil guardou a saida inteira e a marca de ja conferido' ($ini -match 'OutputCX=1920' -and $ini -match 'SaidaInteiraConferida=true')

# ---------- A4.3 o operador escolheu reduzir: fica como ele pos
Diz "--- A4.3 depois disso, quem escolher 1280 x 720 fica com 1280 x 720"
$ini = $ini -replace 'OutputCX=1920', 'OutputCX=1280' -replace 'OutputCY=1080', 'OutputCY=720'
[System.IO.File]::WriteAllText($perfil, $ini, $utf8)
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
Liga | Out-Null
$v = Video
Confere 'a escolha do operador e respeitada (1280 x 720 continua)' ($v.outputWidth -eq 1280 -and $v.outputHeight -eq 720) "(saida $($v.outputWidth) x $($v.outputHeight))"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (escolha do operador)' $ok

# ---------- A1 janela de programa com o som do programa
Diz "--- A1. duas janelas do MESMO programa: a primeira entra com o som do programa, a segunda sem (nao soma duas vezes)"
$j = @()
foreach ($titulo in 'Janela Um BW', 'Janela Dois BW') {
    $cmd = "Add-Type -AssemblyName System.Windows.Forms; `$f = New-Object Windows.Forms.Form; `$f.Text = '$titulo'; `$f.Width = 420; `$f.Height = 260; [Windows.Forms.Application]::Run(`$f)"
    $j += Start-Process powershell -ArgumentList '-NoProfile', '-WindowStyle', 'Hidden', '-Command', $cmd -PassThru
}
Start-Sleep 6
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou (A1)' (Liga)
Aperta $id 'Adicionar fonte'; Start-Sleep 3
if (Acha $id 'Tela e janelas' 'Button') { Aperta $id 'Tela e janelas'; Start-Sleep 5 }   # ate o B6 era uma aba; agora e um bloco
$cartoes = @(); foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -eq 'Adicionar Powershell') { $cartoes += $e } } catch {} }
Diz "  janelas do programa de prova na lista: $($cartoes.Count)"
Confere 'as duas janelas do mesmo programa aparecem na lista' ($cartoes.Count -ge 2) "($(@(Nomes $id | Where-Object { $_ -match 'Adicionar ' }) -join ' ; '))"
Clica $cartoes[0] 2500 | Out-Null
Confere 'a tela diz: entrou com o som do PROGRAMA INTEIRO' (Frase $id 'entrou com o som do PROGRAMA INTEIRO (todas as janelas e abas dele)')
Foto 'janela-com-som'
$cartoes = @(); foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -eq 'Adicionar Powershell') { $cartoes += $e } } catch {} }
Clica $cartoes[0] 2500 | Out-Null
Confere 'segunda janela do mesmo programa: a tela diz que entrou SEM som e por que' (Frase $id 'entrou SEM som: o som desse programa já entra por')
$entradas = @((Pede 'GetInputList' @{ inputKind = 'window_capture' }).responseData.inputs | ForEach-Object { "$($_.inputName)" })
Diz "  fontes de janela: $($entradas -join ' ; ')"
$somDe = @{}; foreach ($en in $entradas) { $somDe[$en] = [bool](Pede 'GetInputSettings' @{ inputName = $en }).responseData.inputSettings.capture_audio }
$com = @($entradas | Where-Object { $somDe[$_] }); $sem = @($entradas | Where-Object { -not $somDe[$_] })
Confere 'nos ajustes das fontes: exatamente uma com o som do programa ligado e uma sem' ($entradas.Count -eq 2 -and $com.Count -eq 1 -and $sem.Count -eq 1) "(com: $($com -join ','); sem: $($sem -join ','))"
Confere 'o registro diz o som de cada janela' ([bool](@(Registro | Where-Object { $_ -match 'som do programa LIGADO' }).Count) -and [bool](@(Registro | Where-Object { $_ -match 'som do programa desligado \(ja entra por outra fonte\)' }).Count))
Aperta $id 'Voltar para a mesa'; Start-Sleep 4
Diz "--- A1. painel Som: a janela com som aparece; a sem som aparece apagada, com o motivo, e nunca some"
$painel = @(Nomes $id | Where-Object { $_ -match 'PROGRAMA INTEIRO|Sem som' })
Diz "  $($painel -join ' ; ')"
Confere 'painel Som: a janela com som diz que e o som do PROGRAMA INTEIRO' (Frase $id "$($com[0]): Som do PROGRAMA INTEIRO (todas as janelas e abas dele)")
Confere 'painel Som: a janela sem som continua na lista, com o motivo' (Frase $id "$($sem[0]): Sem som: o som desse programa já entra por $($com[0])")
Confere 'a janela com som tem a chave Aberto/Mudo' ([bool](Acha $id "$($com[0]): Aberto"))
Foto 'painel-som-janelas'
Aperta $id "$($sem[0]): ligar o som do programa"; Start-Sleep 3
Confere 'ligar o som na segunda janela NAO liga (o som do programa ja entra pela primeira)' (-not [bool](Pede 'GetInputSettings' @{ inputName = $sem[0] }).responseData.inputSettings.capture_audio)
Aperta $id "$($com[0]): Aberto"; Start-Sleep 2
Confere 'a chave deixa o som do programa mudo' ([bool](Pede 'GetInputMute' @{ inputName = $com[0] }).responseData.inputMuted)
Aperta $id "$($com[0]): Mudo"; Start-Sleep 2
# desligado na primeira (como as janelas que o dono ja tinha na mesa): aparece apagada e liga pelo painel
Pede 'SetInputSettings' @{ inputName = $com[0]; inputSettings = @{ capture_audio = $false } } | Out-Null; Start-Sleep 4
Confere 'janela antiga, criada sem som: aparece apagada, com o motivo' (Frase $id "$($com[0]): Sem som: o som do programa está desligado nesta janela")
Aperta $id "$($com[0]): ligar o som do programa"; Start-Sleep 4
Confere 'Ligar som pelo painel liga o som do programa dessa janela' ([bool](Pede 'GetInputSettings' @{ inputName = $com[0] }).responseData.inputSettings.capture_audio)
Confere 'e ela volta a dizer PROGRAMA INTEIRO' (Frase $id "$($com[0]): Som do PROGRAMA INTEIRO")
Confere 'nenhum pedido recusado' ($script:recusados -eq 0) "($($script:recusados))"
Confere 'nenhum botao procurado ficou sem achar' ($script:semControle -eq 0) "($($script:semControle))"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (A1)' $ok
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
foreach ($p in $j) { try { Stop-Process -Id $p.Id -Force } catch {} }

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
