# Prova da tarefa 3.16: GC (nomes e artes por cima). Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.16.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== PROVA 3.16 (GC: nomes e artes por cima) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video: fundo de cor lisa; o que foi para o ar e lido na gravacao, quadro a quadro; os tempos saem da gravacao"
New-Item $pasta -ItemType Directory -Force | Out-Null
& python (Join-Path $PSScriptRoot 'analisar-gc.py') 'arte' $pasta
$logo = Join-Path $pasta 'logo-de-prova.png'
Confere 'artes de prova criadas (6 imagens com fundo transparente e um retangulo magenta cada, e o logo)' ((Test-Path $logo) -and (Test-Path (Join-Path $pasta 'arte-8.png')))
function Escreve([int]$idProcesso, [string]$campo, [string]$texto) {
    $e = Acha $idProcesso $campo 'Edit'; $vp = $null
    if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) { $vp.SetValue($texto); Start-Sleep -Milliseconds 200; return }
    $script:semControle++
}
function Analisa([string]$grav, [string]$modo) {
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-gc.py') $grav $modo (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
        if (-not (@($saidaPy | Where-Object { "$_" -match '^\[(PASSOU|FALHOU)\]' }).Count)) { Confere "a analise da gravacao ($modo) terminou" $false }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere "gravacao ($modo) existe" $false }
}
function Grava { Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date; Start-Sleep 3 }
function ParaDeGravar { $g = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4; return $g }
function AchaComeco([int]$idProcesso, [string]$comeco) {
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -like "$comeco*") { return $e } } catch {} }
    return $null
}
function Botao([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome 'Button'; if (-not $e) { $e = Acha $idProcesso $nome }; if (-not $e) { Diz "  (nao achei '$nome')"; $script:semControle++ }; return $e }
function Marcado($e) { $p = $null; try { if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$p)) { return ($p.Current.ToggleState -eq [System.Windows.Automation.ToggleState]::On) } } catch {}; return $false }
function EscolheArquivo([int]$idProcesso, [string]$caminho) {
    # a janela de arquivos do Windows: escreve o caminho e aperta Abrir
    Start-Sleep 2
    $campo = $null; $abrir = $null
    foreach ($e in (Elementos $idProcesso)) {
        try {
            if ($e.Current.AutomationId -eq '1148' -and $e.Current.ControlType.ProgrammaticName -match 'Edit') { $campo = $e }
            if ($e.Current.AutomationId -eq '1' -and $e.Current.ControlType.ProgrammaticName -match 'Button') { $abrir = $e }
        } catch {}
    }
    $vp = $null; $ip = $null; $pos = $false
    if ($campo -and $abrir -and $campo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) {
        $vp.SetValue($caminho); Start-Sleep 1
        if ($abrir.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$ip)) { $ip.Invoke(); $pos = $true }
    }
    Start-Sleep 3
    return $pos
}
function Azulejos([int]$idProcesso) {
    # os oito botoes de numero do GC, achados uma vez so (o botao continua o mesmo quando o texto muda)
    $l = @{}
    foreach ($e in (Elementos $idProcesso)) { try { if ($e.Current.Name -match '^GC (\d): ') { $l[[int]$Matches[1]] = $e } } catch {} }
    return $l
}
function EstadoDo([int]$idProcesso, [int]$numero) { return (@(Nomes $idProcesso | Where-Object { $_ -match "\|GC $numero`: " }) -join ' ; ') -replace '^[A-Za-z]+\|', '' }

Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null

# ---------- 0. o logo entra pela janela Nome e logo (o GC e o painel do mesmo motor)
Clica (Acha $id 'Nome e logo' 'Button') | Out-Null; Start-Sleep 2
$janela = Acha $id 'Nome, logo e cronômetro' 'Window'
$script:raizCurta = $janela
Aperta $id 'Escolher logo'
$script:raizCurta = $null
$pos = EscolheArquivo $id $logo
$wp = $null
try { if ($janela.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.Close() } } catch {}
Start-Sleep 2
Confere 'logo escolhido na janela Nome e logo, e a janela fechada' ($pos -and -not (Acha $id 'Nome, logo e cronômetro' 'Window'))

# ---------- A. a tela
Diz "--- A. a tela do GC"
$botaoGC = Acha $id 'GC' 'Button'
Confere 'a mesa tem o botao GC' ([bool]$botaoGC)
Clica $botaoGC | Out-Null; Start-Sleep 2
$tudo = Nomes $id
Confere 'o botao abre a tela GC: nomes e artes por cima, dentro da janela da mesa' ([bool](@($tudo | Where-Object { $_ -like '*GC: nomes e artes por cima' }).Count))
Confere 'a tela tem a telinha Como vai ficar' ([bool](@($tudo | Where-Object { $_ -like '*COMO VAI FICAR' }).Count))
$az = Azulejos $id
Confere 'a tela tem os oito numeros' ($az.Count -eq 8) "($($az.Count))"
Confere 'de saida: 1 sem ninguem, 2 com o logo pronto, 3 a 8 vazios' ((EstadoDo $id 1) -eq 'GC 1: Nome: ninguém escolhido; pronto' -and (EstadoDo $id 2) -eq 'GC 2: Logo; pronto' -and (EstadoDo $id 3) -eq 'GC 3: Vazio; vazio' -and (EstadoDo $id 8) -eq 'GC 8: Vazio; vazio') "($(EstadoDo $id 1) | $(EstadoDo $id 2) | $(EstadoDo $id 3))"
$semMotor = @($tudo | Where-Object { $_ -match 'Aparece em|Lateral com foto|Tela cheia' })
Confere 'botao sem motor nao aparece: nada de Aparece em, Lateral com foto ou Tela cheia (BG)' ($semMotor.Count -eq 0) "($($semMotor -join ' ; '))"
Foto 'gc-vazio'

# ---------- B. pessoas
Diz "--- B. pessoas do evento e lista colada"
Escreve $id 'Nome da pessoa' 'Ana Souza'; Escreve $id 'Cargo da pessoa' 'Diretora de Marketing'; Aperta $id 'Adicionar pessoa'
Escreve $id 'Nome da pessoa' 'Bartolomeu Albuquerque Figueiredo'; Escreve $id 'Cargo da pessoa' 'CEO'; Aperta $id 'Adicionar pessoa'
Start-Sleep 1
Confere 'as duas pessoas estao na lista e a ultima adicionada fica escolhida' ([bool](Acha $id 'Pessoa 1: Ana Souza') -and [bool](Acha $id 'Pessoa 2: Bartolomeu Albuquerque Figueiredo (escolhida)'))
Set-Clipboard -Value "Carla Dias`tGerente`r`nDavi Lima;Diretor`r`n`r`nEva Reis"
Aperta $id 'Trazer lista de nomes'; Start-Sleep 1
Confere 'lista colada de planilha (TAB, ponto e virgula, linha vazia, sem cargo): 3 pessoas a mais' ((Frase $id '3 pessoas trazidas da lista copiada.') -and [bool](Acha $id 'Pessoa 3: Carla Dias') -and [bool](Acha $id 'Pessoa 4: Davi Lima') -and [bool](Acha $id 'Pessoa 5: Eva Reis'))
Set-Clipboard -Value ' '
$p1 = AchaComeco $id 'Pessoa 1: '; $p2 = AchaComeco $id 'Pessoa 2: '
Clica $p1 600 | Out-Null
Confere 'tocar na pessoa escolhe: Pessoa 1 escolhida, e o numero 1 mostra o nome dela' ([bool](Acha $id 'Pessoa 1: Ana Souza (escolhida)') -and (EstadoDo $id 1) -eq 'GC 1: Nome: Ana Souza; pronto') "($(EstadoDo $id 1))"

# ---------- C. artes do operador em numeros livres
Diz "--- C. Usar minha arte: cada arquivo entra na mesa e ganha um numero livre"
$artesOk = 0
foreach ($k in 3..8) {
    Aperta $id 'Usar minha arte (PNG ou vídeo)'
    $pos = EscolheArquivo $id (Join-Path $pasta "arte-$k.png")
    if ($pos -and (Frase $id "A arte entrou na mesa com o número $k. Nada foi para o ar.") -and (EstadoDo $id $k) -eq "GC $k`: arte-$k; pronto") { $artesOk++ } else { Diz "  (arte $k`: $(EstadoDo $id $k))" }
}
Confere 'as 6 artes ganharam os numeros de 3 a 8, na ordem, e nada foi para o ar' ($artesOk -eq 6) "($artesOk de 6)"
Aperta $id 'Usar minha arte (PNG ou vídeo)'
$pos = EscolheArquivo $id (Join-Path $pasta 'arte-3.png')
Confere 'com os numeros de 3 a 8 ocupados, a setima arte e recusada com o motivo' (Frase $id 'Os números de 3 a 8 já têm dono.')
Foto 'gc-cheio'
$az = Azulejos $id

# ---------- D. os oito numeros entram e saem; dois ao mesmo tempo
Diz "--- D. os oito numeros pela tela do GC, e dois ao mesmo tempo"
Grava
foreach ($k in 1..8) { Clica $az[$k] 300 | Out-Null; Start-Sleep -Milliseconds 2000; Clica $az[$k] 300 | Out-Null; Start-Sleep -Milliseconds 1500 }
Clica $az[1] 300 | Out-Null; Clica $az[5] 300 | Out-Null; Start-Sleep -Milliseconds 2500
Clica $az[1] 300 | Out-Null; Clica $az[5] 300 | Out-Null; Start-Sleep 2
Analisa (ParaDeGravar) 'numeros'
# fora da gravacao (ler a tela leva alguns segundos): os dois no ar de novo, e o que a tela diz
Clica $az[1] 300 | Out-Null; Clica $az[5] 300 | Out-Null; Start-Sleep 1
$e1 = EstadoDo $id 1; $e5 = EstadoDo $id 5
Foto 'gc-dois-no-ar'
Clica $az[1] 300 | Out-Null; Clica $az[5] 300 | Out-Null; Start-Sleep 1
Confere 'com os dois no ar, a tela mostra NO AR no 1 e no 5' ($e1 -eq 'GC 1: Nome: Ana Souza; NO AR' -and $e5 -eq 'GC 5: arte-5; NO AR') "($e1 | $e5)"

# ---------- E. entrada e saida
Diz "--- E. entrada e saida: Deslizar, Fusão, Seco"
$bDes = Botao $id 'Entrada e saída: Deslizar'; $bFus = Botao $id 'Entrada e saída: Fusão'; $bSec = Botao $id 'Entrada e saída: Seco'
Confere 'de saida a entrada e Deslizar, o modelo e Barra e o tempo e Até eu tirar' ((Marcado $bDes) -and (Marcado (Botao $id 'Modelo: Barra')) -and (Marcado (Botao $id 'Tempo no ar: Até eu tirar')))
Grava
Clica $az[1] 300 | Out-Null; Start-Sleep -Milliseconds 2500; Clica $az[1] 300 | Out-Null; Start-Sleep 2
Clica $bFus 400 | Out-Null
Clica $az[1] 300 | Out-Null; Start-Sleep -Milliseconds 2500; Clica $az[1] 300 | Out-Null; Start-Sleep 2
Clica $bSec 400 | Out-Null
Clica $az[1] 300 | Out-Null; Start-Sleep -Milliseconds 2500; Clica $az[1] 300 | Out-Null; Start-Sleep 2
Analisa (ParaDeGravar) 'entradas'
Clica $bDes 400 | Out-Null

# ---------- F. tempo no ar
Diz "--- F. tempo no ar de 8 segundos"
Clica (Botao $id 'Tempo no ar: 8 segundos') 400 | Out-Null
Grava
Clica $az[1] 300 | Out-Null; Start-Sleep 11
$e1 = EstadoDo $id 1
Confere 'passados os 8 s, o numero 1 voltou a pronto sem ninguem tocar' ($e1 -eq 'GC 1: Nome: Ana Souza; pronto') "($e1)"
Start-Sleep 1
Analisa (ParaDeGravar) 'tempo'
Clica (Botao $id 'Tempo no ar: Até eu tirar') 400 | Out-Null

# ---------- G. trocar a pessoa com o GC no ar
Diz "--- G. trocar a pessoa com o GC no ar"
Grava
Clica $az[1] 300 | Out-Null; Start-Sleep 2
foreach ($vez in 1..2) { Clica $p2 300 | Out-Null; Start-Sleep -Milliseconds 1500; Clica $p1 300 | Out-Null; Start-Sleep -Milliseconds 1500 }
Clica $p2 300 | Out-Null; Start-Sleep -Milliseconds 1500
$e1 = EstadoDo $id 1
Clica $az[1] 300 | Out-Null; Start-Sleep 2
Confere 'depois das trocas, o numero 1 mostra a pessoa 2 e continua NO AR' ($e1 -eq 'GC 1: Nome: Bartolomeu Albuquerque Figueiredo; NO AR') "($e1)"
Analisa (ParaDeGravar) 'troca'

# ---------- H. nome comprido, nos dois modelos
Diz "--- H. nome comprido (80 letras) na Barra e na Faixa inteira"
$comprido = 'Maria Aparecida dos Santos Albuquerque de Oliveira Figueiredo Cavalcanti e Souza'
Escreve $id 'Nome da pessoa' $comprido; Escreve $id 'Cargo da pessoa' ''; Aperta $id 'Adicionar pessoa'; Start-Sleep 1
Confere "o nome de $($comprido.Length) letras entrou na lista e ficou escolhido" ([bool](Acha $id "Pessoa 6: $comprido (escolhida)"))
Grava
Clica $az[1] 300 | Out-Null; Start-Sleep 1; Foto 'gc-nome-comprido-barra'; Start-Sleep 1; Clica $az[1] 300 | Out-Null; Start-Sleep 2
Clica (Botao $id 'Modelo: Faixa inteira') 400 | Out-Null
Clica $az[1] 300 | Out-Null; Start-Sleep 1; Foto 'gc-nome-comprido-faixa'; Start-Sleep 1; Clica $az[1] 300 | Out-Null; Start-Sleep 2
Analisa (ParaDeGravar) 'comprido'
Clica (Botao $id 'Modelo: Barra') 400 | Out-Null
$p1 = AchaComeco $id 'Pessoa 1: '
Clica $p1 600 | Out-Null

# ---------- I. Tirar tudo do ar
Diz "--- I. Tirar tudo do ar"
Clica $az[1] 300 | Out-Null; Clica $az[2] 300 | Out-Null; Clica $az[7] 300 | Out-Null; Start-Sleep 1
$antes = "$(EstadoDo $id 1) | $(EstadoDo $id 2) | $(EstadoDo $id 7)"
Aperta $id 'Tirar tudo do ar'; Start-Sleep 1
$depois = "$(EstadoDo $id 1) | $(EstadoDo $id 2) | $(EstadoDo $id 7)"
Confere 'tres no ar (1, 2 e 7); Tirar tudo do ar: os tres voltam a pronto' ($antes -eq 'GC 1: Nome: Ana Souza; NO AR | GC 2: Logo; NO AR | GC 7: arte-7; NO AR' -and $depois -eq 'GC 1: Nome: Ana Souza; pronto | GC 2: Logo; pronto | GC 7: arte-7; pronto') "(antes: $antes; depois: $depois)"

# ---------- J. Shift + numero; enquanto se escreve, nao dispara
Diz "--- J. teclado: Shift + numero"
$campoNome = Acha $id 'Nome da pessoa' 'Edit'
Clica $campoNome 400 | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('+1'); Start-Sleep -Milliseconds 800
$vp = $null; $escrito = ''
if ($campoNome.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) { $escrito = $vp.Current.Value; $vp.SetValue('') }
Confere 'escrevendo um nome, Shift + 1 escreve ! na caixa e NAO poe o GC no ar' ($escrito -eq '!' -and (EstadoDo $id 1) -eq 'GC 1: Nome: Ana Souza; pronto') "(caixa: '$escrito'; $(EstadoDo $id 1))"
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
Confere 'Voltar para a mesa: a mesa de volta, com a barra OVERLAY' ([bool](@(Nomes $id | Where-Object { $_ -match '\|Overlay 4: arte-4; fora do ar$' }).Count))
[System.Windows.Forms.SendKeys]::SendWait('+4'); Start-Sleep -Milliseconds 1200
$noAr4 = [bool](@(Nomes $id | Where-Object { $_ -match '\|Overlay 4: arte-4; NO AR$' }).Count)
[System.Windows.Forms.SendKeys]::SendWait('+4'); Start-Sleep -Milliseconds 1200
$fora4 = [bool](@(Nomes $id | Where-Object { $_ -match '\|Overlay 4: arte-4; fora do ar$' }).Count)
Confere 'na mesa, Shift + 4 poe o overlay 4 no ar e Shift + 4 de novo tira (a barra OVERLAY mostra o mesmo estado)' ($noAr4 -and $fora4)
Grava
foreach ($k in 1..8) { [System.Windows.Forms.SendKeys]::SendWait("+$k"); Start-Sleep -Milliseconds 2200; [System.Windows.Forms.SendKeys]::SendWait("+$k"); Start-Sleep -Milliseconds 1500 }
[System.Windows.Forms.SendKeys]::SendWait('3'); Start-Sleep 2
Analisa (ParaDeGravar) 'shift'
Foto 'mesa-depois-do-gc'

# ---------- K. fecha com escolhas diferentes e com o nome NO AR
Diz "--- K. guardado com o evento; nada volta no ar sozinho"
Clica (Acha $id 'GC' 'Button') | Out-Null; Start-Sleep 2
Clica (Botao $id 'Modelo: Faixa inteira') 400 | Out-Null; Clica (Botao $id 'Entrada e saída: Fusão') 400 | Out-Null; Clica (Botao $id 'Tempo no ar: 15 segundos') 400 | Out-Null
$az = Azulejos $id
Clica $az[1] 300 | Out-Null; Clica $az[6] 300 | Out-Null; Start-Sleep 1
Confere 'antes de fechar: nome e arte 6 no ar' ((EstadoDo $id 1) -eq 'GC 1: Nome: Ana Souza; NO AR' -and (EstadoDo $id 6) -eq 'GC 6: arte-6; NO AR')
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-gc.txt" -Encoding UTF8
$vazou = @($reg | Where-Object { $_ -match 'Ana Souza|Bartolomeu|Carla Dias|Davi Lima|Eva Reis|Maria Aparecida|Diretora de Marketing' })
Confere 'os nomes das pessoas (dado de cliente) NAO aparecem no registro do programa' ($vazou.Count -eq 0) "($($vazou.Count) linhas)"
$reg | Where-Object { $_ -match '\[BW (camadas|gc)\]|Shift \+' } | Select-Object -First 40 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

Prepara $false
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou (segunda abertura)' (Liga)
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 1
Grava; Start-Sleep 2
Analisa (ParaDeGravar) 'nada'
Clica (Acha $id 'GC' 'Button') | Out-Null; Start-Sleep 2
Confere 'ao abrir de novo: Faixa inteira, Fusão e 15 segundos continuam escolhidos' ((Marcado (Botao $id 'Modelo: Faixa inteira')) -and (Marcado (Botao $id 'Entrada e saída: Fusão')) -and (Marcado (Botao $id 'Tempo no ar: 15 segundos')))
Confere 'ao abrir de novo: as 6 pessoas e as artes com os seus numeros continuam la, tudo fora do ar' ([bool](Acha $id 'Pessoa 1: Ana Souza (escolhida)') -and [bool](AchaComeco $id 'Pessoa 6: Maria Aparecida') -and (EstadoDo $id 1) -eq 'GC 1: Nome: Ana Souza; pronto' -and (EstadoDo $id 6) -eq 'GC 6: arte-6; pronto' -and (EstadoDo $id 3) -eq 'GC 3: arte-3; pronto') "($(EstadoDo $id 1) | $(EstadoDo $id 3) | $(EstadoDo $id 6))"
Foto 'gc-reaberto'
Confere 'todos os controles foram achados (segunda abertura)' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
