# Prova da tarefa 3.2: nome e cargo, logo e cronometro por cima do programa. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.2.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-camadas'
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

Diz "=== PROVA 3.2 (nome e cargo, logo e cronometro) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video: fundo de cor lisa; o que foi para o ar e lido na gravacao, quadro a quadro"
New-Item $pasta -ItemType Directory -Force | Out-Null
$logo = Join-Path $pasta 'logo-de-prova.png'
& python (Join-Path $PSScriptRoot 'analisar-camadas.py') 'logo' $logo
Confere 'logo de prova criado (retangulo magenta de 400 por 200)' (Test-Path $logo)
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

Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
$botao = Acha $id 'Nome e logo' 'Button'
Confere 'a mesa tem o botao Nome e logo' ([bool]$botao)
Clica $botao | Out-Null; Start-Sleep 2
$janela = Acha $id 'Nome, logo e cronômetro' 'Window'
Confere 'o botao abre a janela Nome, logo e cronometro' ([bool]$janela)
$script:raizCurta = $janela
Confere 'de saida: nada no ar, e sem nome o botao de por o nome no ar esta desligado' ((Frase $id 'Nada no ar. A telinha mostra como vai ficar.') -and ((Ligado $id 'Pôr o nome no ar') -eq $false) -and [bool](Acha $id 'Como vai ficar'))

# ---------- A. nome e cargo
Diz "--- A. nome e cargo"
Escreve $id 'Nome' 'Ana Souza'; Escreve $id 'Cargo' 'Diretora de Marketing'; Aperta $id 'Pôr na lista'
Escreve $id 'Nome' 'João Pereira'; Aperta $id 'Pôr na lista'
Start-Sleep 1
$it = Itens $id
Confere 'a lista tem as duas pessoas (a segunda sem cargo)' ($it.Count -eq 2 -and $it[0] -eq 'Ana Souza · Diretora de Marketing' -and $it[1] -eq 'João Pereira') "($($it -join ' | '))"
Foto 'camadas-nomes'
Grava
$a1 = Seg; Aperta $id 'Pôr o nome no ar'; $m1 = Seg
Start-Sleep 1
Confere 'a janela diz NO AR: nome (Ana Souza)' (Frase $id 'NO AR: nome (Ana Souza)')
Foto 'camadas-nome-no-ar'
Start-Sleep 2
$a2 = Seg; Escolhe $id 'João'; $m2 = Seg
Start-Sleep 1
Confere 'trocar de pessoa com o nome no ar: a janela diz NO AR: nome (João Pereira)' (Frase $id 'NO AR: nome (João Pereira)')
Start-Sleep 2
$a3 = Seg; Aperta $id 'Tirar o nome do ar'; $m3 = Seg
Start-Sleep 3
$m4 = Seg
Analisa (ParaDeGravar) 'nome' @{ a1 = $a1; m1 = $m1; a2 = $a2; m2 = $m2; a3 = $a3; m3 = $m3; m4 = $m4 }

# ---------- B. logo
Diz "--- B. logo"
Confere 'sem logo escolhido, o botao de por o logo no ar esta desligado' ((Ligado $id 'Pôr o logo no ar') -eq $false)
Aperta $id 'Escolher logo'; Start-Sleep 2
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
    $vp.SetValue($logo); Start-Sleep 1
    if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke(); $pos = $true }
}
Start-Sleep 3
$script:raizCurta = $janela
Confere 'logo escolhido na janela de arquivos do Windows; a janela mostra o nome do arquivo' ($pos -and (Frase $id 'logo-de-prova.png'))
Grava
$b1a = Seg; Aperta $id 'Pôr o logo no ar'; $b1 = Seg
Start-Sleep 1
Confere 'a janela diz NO AR: logo (em cima, à direita)' (Frase $id 'NO AR: logo (em cima, à direita)')
Start-Sleep 2
$b2a = Seg
Clica (Acha $id 'Canto do logo') 600 | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('Emb'); Start-Sleep -Milliseconds 400
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}'); Start-Sleep -Milliseconds 600
$b2 = Seg
Confere 'trocar de canto com o logo no ar: embaixo, a esquerda' (Frase $id 'NO AR: logo (embaixo, à esquerda)') ((@(Nomes $id | Where-Object { $_ -match 'NO AR|Nada no ar' }) -join ' ; '))
Start-Sleep 3
$b3a = Seg; Aperta $id 'Tirar o logo do ar'; $b3 = Seg
Start-Sleep 3
$b4 = Seg
Analisa (ParaDeGravar) 'logo' @{ b1a = $b1a; b1 = $b1; b2a = $b2a; b2 = $b2; b3a = $b3a; b3 = $b3; b4 = $b4 }

# ---------- C. cronometro
Diz "--- C. cronometro"
$giro = $null
foreach ($e in (Elementos $id)) { try { $rv = $null; if ($e.Current.ControlType.ProgrammaticName -match 'Spinner|Edit' -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$rv)) { $giro = $rv } } catch {} }
if ($giro) { $giro.SetValue(1) } else { $script:semControle++ }
Start-Sleep 1
Confere 'cronometro em 1 minuto: a janela mostra 01:00' (Frase $id 'Cronômetro 01:00')
Grava
$c1a = Seg; Aperta $id 'Pôr o cronômetro no ar'; $c1 = Seg
Start-Sleep 3
$c2a = Seg; Aperta $id 'Começar a contar'; $c2 = Seg
Start-Sleep 6
$c3a = Seg; Aperta $id 'Parar a contagem'; $c3 = Seg
Start-Sleep 1
$parou = (@(Nomes $id | Where-Object { $_ -match 'Cronômetro \d\d:\d\d' }) -join ' ; ')
Confere 'depois de uns 7 s contando, parado entre 00:51 e 00:54' ($parou -match 'Cronômetro 00:5[1-4]') "($parou)"
Start-Sleep 3
$c4a = Seg; Aperta $id 'Tirar o cronômetro do ar'; $c4 = Seg
Start-Sleep 3
$c5 = Seg
Analisa (ParaDeGravar) 'crono' @{ c1a = $c1a; c1 = $c1; c2a = $c2a; c2 = $c2; c3a = $c3a; c3 = $c3; c4a = $c4a; c4 = $c4; c5 = $c5 }
Aperta $id 'Voltar ao começo'; Start-Sleep 1
Confere 'Voltar ao comeco: 01:00 de novo' (Frase $id 'Cronômetro 01:00')
# fecha com o nome e o logo NO AR: ao abrir de novo nada pode voltar sozinho
Aperta $id 'Pôr o nome no ar'; Aperta $id 'Pôr o logo no ar'; Start-Sleep 1
Confere 'antes de fechar, nome e logo no ar' (Frase $id 'NO AR: nome (João Pereira), logo')
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-camadas.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW camadas\]' } | Select-Object -First 24 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

# ---------- D. salvo com o evento; nada volta no ar sozinho
Diz "--- D. abre de novo: tudo salvo com o evento e NADA no ar"
Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (segunda abertura)' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1
Grava
Start-Sleep 1
$d1 = Seg
Analisa (ParaDeGravar) 'reaberto' @{ d1 = $d1 }
Clica (Acha $id 'Nome e logo' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Nome, logo e cronômetro' 'Window'
$it = Itens $id
Confere 'ao abrir de novo: as duas pessoas, o logo e 1 minuto continuam la, e a janela diz Nada no ar' ($it.Count -eq 2 -and $it[1] -eq 'João Pereira' -and (Frase $id 'logo-de-prova.png') -and (Frase $id 'Cronômetro 01:00') -and (Frase $id 'Nada no ar.')) "($($it -join ' | '))"
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
