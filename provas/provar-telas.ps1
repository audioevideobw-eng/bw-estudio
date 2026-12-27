# GC e Som e rotas em 1366 x 768 e a 125% (lider, 27/12 08h43): tudo cabe na tela e nada fica cortado. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-telas.ps1 -Bw C:\p\bw -Saida C:\p\saida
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


Diz "=== GC e SOM E ROTAS em 1366 x 768 e a 125% em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video. 125% = escala do Qt (QT_SCALE_FACTOR=1.25) em 1600 x 900, que deixa 1280 x 720 de espaco: NAO e a escala do Windows do PC do dono."
New-Item $pasta -ItemType Directory -Force | Out-Null
Add-Type -AssemblyName System.Windows.Forms
function Area { return [System.Windows.Forms.SystemInformation]::WorkingArea }   # lida do Windows a cada vez (a outra forma guarda a medida antiga)
function Cabe($e, [string]$nome, [int]$minL = 30, [int]$minA = 16) {
    # o controle existe, tem tamanho de verdade e esta inteiro dentro da area util da tela (fora a barra do Windows)
    if (-not $e) { return "$nome`: nao achei" }
    try { $r = $e.Current.BoundingRectangle } catch { return "$nome`: sem medida" }
    if ($r.IsEmpty -or $r.Width -lt $minL -or $r.Height -lt $minA) { return "$nome`: pequeno demais ($([int]$r.Width) x $([int]$r.Height))" }
    $a = Area
    if ($r.Left -lt $a.Left -or $r.Top -lt $a.Top -or $r.Right -gt $a.Right + 1 -or $r.Bottom -gt $a.Bottom + 1) { return "$nome`: fora da tela (de $([int]$r.Left),$([int]$r.Top) a $([int]$r.Right),$([int]$r.Bottom); area util ate $($a.Right),$($a.Bottom))" }
    return $null
}
function TextoDe([int]$idp, [string]$comeco) { foreach ($e in (Elementos $idp)) { try { if ($e.Current.Name -like "$comeco*" -and $e.Current.ControlType.ProgrammaticName -match 'Text') { return $e } } catch {} }; return $null }
function Confira([int]$idp, [string]$tela, [string]$caso) {
    $ruins = New-Object System.Collections.Generic.List[string]
    $jan = $null; try { $jan = [System.Windows.Automation.AutomationElement]::FromHandle((Get-Process -Id $idp).MainWindowHandle) } catch {}
    $a = Area
    if ($jan) { $r = $jan.Current.BoundingRectangle; Diz "  janela: de $([int]$r.Left),$([int]$r.Top) a $([int]$r.Right),$([int]$r.Bottom); area util da tela: $($a.Width) x $($a.Height)"
        Confere "$caso, $tela`: a janela inteira cabe na area util da tela (nao passa para baixo da barra do Windows nem para o lado)" ($r.Right -le $a.Right + 16 -and $r.Bottom -le $a.Bottom + 16) "(janela ate $([int]$r.Right),$([int]$r.Bottom); area ate $($a.Right),$($a.Bottom))" }
    else { Confere "$caso, $tela`: achei a janela" $false }
    if ($tela -eq 'GC') {
        $az = Azulejos $idp
        foreach ($k in 1..8) { $m = Cabe $az[$k] "numero $k" 60 40; if ($m) { $ruins.Add($m) } }
        foreach ($b in 'Trazer lista de nomes', 'Tirar tudo do ar', 'Voltar para a mesa', 'Adicionar pessoa', 'Tirar da lista', 'Modelo: Barra', 'Modelo: Faixa inteira', 'Entrada e saída: Deslizar', 'Entrada e saída: Fusão', 'Entrada e saída: Seco', 'Tempo no ar: Até eu tirar', 'Tempo no ar: 8 segundos', 'Tempo no ar: 15 segundos', 'Tempo no ar: 30 segundos', 'Usar minha arte (PNG ou vídeo)', 'Pôr no ar o número 1') { $m = Cabe (Acha $idp $b) $b 40 20; if ($m) { $ruins.Add($m) } }
        foreach ($c in 'Nome da pessoa', 'Cargo da pessoa') { $m = Cabe (Acha $idp $c 'Edit') $c 80 20; if ($m) { $ruins.Add($m) } }
        foreach ($p in 'Pessoa 1: ', 'Pessoa 2: ') { $m = Cabe (AchaComeco $idp $p) $p 80 30; if ($m) { $ruins.Add($m) } }
        $m = Cabe (TextoDe $idp 'O GC entra por cima de tudo') 'frase de baixo' 200 16; if ($m) { $ruins.Add($m) }
        $m = Cabe (TextoDe $idp 'COMO VAI FICAR') 'COMO VAI FICAR' 60 12; if ($m) { $ruins.Add($m) }
    } else {
        foreach ($s in 'Gravação', 'Transmissão', 'Reunião', 'Sala', 'Telão', 'Fone') { $m = Cabe (Acha $idp "Volume da saída $s" 'Slider') "volume da saida $s" 50 8; if ($m) { $ruins.Add($m) } }
        foreach ($s in 'Sala', 'Telão', 'Fone') { $m = Cabe (Acha $idp "Aparelho de $s" 'ComboBox') "aparelho de $s" 60 16; if ($m) { $ruins.Add($m) } }
        foreach ($s in 'Transmissão', 'Sala', 'Telão', 'Fone') { $m = Cabe (AchaComeco $idp "$s segue o Master: ") "$s segue o Master" 50 14; if ($m) { $ruins.Add($m) } }
        foreach ($b in 'Voltar para a mesa', 'Modelo: Todos ouvem', 'Modelo: Só no fone', 'Modelo: Só gravação e ao vivo') { $m = Cabe (Acha $idp $b) $b 40 20; if ($m) { $ruins.Add($m) } }
        # a primeira fonte da lista inteira: nome, volume, Aberto/Mudo e as seis chaves
        foreach ($s in 'Gravação', 'Transmissão', 'Reunião', 'Sala', 'Telão', 'Fone') { $m = Cabe (AchaComeco $idp "Mesa de som em $s`: ") "chave Mesa de som em $s" 60 30; if ($m) { $ruins.Add($m) } }
        $m = Cabe (Acha $idp 'Volume de Mesa de som' 'Slider') 'volume de Mesa de som' 50 8; if ($m) { $ruins.Add($m) }
        $m = Cabe (AchaComeco $idp 'Mesa de som: ') 'Aberto/Mudo de Mesa de som' 40 20; if ($m) { $ruins.Add($m) }
        $m = Cabe (AchaComeco $idp 'Fonte de som: Mesa de som') 'nome da fonte Mesa de som' 60 14; if ($m) { $ruins.Add($m) }
        $pe = @(Elementos $idp | Where-Object { try { $_.Current.Name -match ' em (Sala|Telão|Fone)$' -and $_.Current.ControlType.ProgrammaticName -match 'Slider' } catch { $false } })
        if ($pe.Count -ne 3) { $ruins.Add("volume da fonte por saida: achei $($pe.Count) de 3") } else { foreach ($e in $pe) { $m = Cabe $e $e.Current.Name 50 8; if ($m) { $ruins.Add($m) } } }
        $fr = @(Elementos $idp | Where-Object { try { $_.Current.Name -match '(vai para|toca só em|não vai para nenhuma|Toque no nome de uma fonte para ver)' -and $_.Current.ControlType.ProgrammaticName -match 'Text' } catch { $false } })
        if ($fr.Count -lt 1) { $ruins.Add('frase de baixo: nao achei') } else { $m = Cabe $fr[0] 'frase de baixo' 200 16; if ($m) { $ruins.Add($m) } }
    }
    $ruins = @($ruins | Where-Object { $_ -and $_ -notmatch '^x:' })
    Confere "$caso, $tela`: todos os controles da tela existem, tem tamanho e estao inteiros dentro da tela" ($ruins.Count -eq 0) "($($ruins.Count) com problema$(if ($ruins.Count) { ': ' + ($ruins -join ' ; ') }))"
}
function Maximiza([int]$idp) {
    try { $jan = [System.Windows.Automation.AutomationElement]::FromHandle((Get-Process -Id $idp).MainWindowHandle); $wp = $null
        if ($jan.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.SetWindowVisualState([System.Windows.Automation.WindowVisualState]::Maximized); Start-Sleep 2; return $true } } catch {}
    return $false
}
# Cada tela e conferida numa abertura SO DELA: a janela cresce para caber a maior tela ja aberta e nao encolhe de volta,
# entao uma tela larga esconderia o tamanho da outra (rodada 52107354828: depois do GC a janela ficou com 1715 pontos).
$primeira = $true
foreach ($caso in @(@('1366 x 768', 1366, 768, $null), @('125 por cento', 1600, 900, '1.25'))) {
    Diz "--- $($caso[0])"
    try { Set-DisplayResolution -Width $caso[1] -Height $caso[2] -Force; Start-Sleep 4 } catch { Diz "  resolucao nao aceita: $($_.Exception.Message)" }
    $a = Area
    Confere "$($caso[0]): a tela ficou com $($caso[1]) x $($caso[2])" ([System.Windows.Forms.SystemInformation]::PrimaryMonitorSize.Width -eq $caso[1] -and [System.Windows.Forms.SystemInformation]::PrimaryMonitorSize.Height -eq $caso[2]) "(area util $($a.Width) x $($a.Height))"
    $etiqueta = ($caso[0] -replace ' ', '-')
    foreach ($tela in 'Mesa', 'Som e rotas', 'GC') {
        if ($primeira) { Prepara } else { Prepara $false }
        $env:QT_SCALE_FACTOR = $caso[3]
        $pb = Abre; Start-Sleep 25; $id = $pb.Id
        $env:QT_SCALE_FACTOR = $null
        if (-not (Liga)) { Confere "$($caso[0]), $tela`: controle remoto ligou" $false; try { Fecha $pb | Out-Null } catch {}; continue }
        Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null
        $mx = Maximiza $id
        if ($tela -eq 'Mesa') {
            # so a medida da janela com a mesa, para comparar: a mesa nao e desta prova
            $jan = [System.Windows.Automation.AutomationElement]::FromHandle((Get-Process -Id $id).MainWindowHandle); $r = $jan.Current.BoundingRectangle
            Diz "  MEDIDO, NAO E CRITERIO: so com a mesa, a janela vai ate $([int]$r.Right),$([int]$r.Bottom) (area util ate $($a.Right),$($a.Bottom); maximizada: $mx)"
            Foto "mesa-$etiqueta"
        } elseif ($tela -eq 'GC') {
            Clica (Acha $id 'GC' 'Button') | Out-Null; Start-Sleep 2
            if ($primeira) {
                Escreve $id 'Nome da pessoa' 'Ana Souza'; Escreve $id 'Cargo da pessoa' 'Diretora de Marketing'; Aperta $id 'Adicionar pessoa'
                Escreve $id 'Nome da pessoa' 'Bartolomeu Albuquerque Figueiredo'; Escreve $id 'Cargo da pessoa' 'CEO'; Aperta $id 'Adicionar pessoa'; Start-Sleep 1
                $primeira = $false
            }
            Foto "gc-$etiqueta"
            Confira $id 'GC' $caso[0]
        } else {
            Clica (Acha $id 'Rotas' 'Button') | Out-Null; Start-Sleep 2
            Foto "som-e-rotas-$etiqueta"
            Confira $id 'Som e rotas' $caso[0]
        }
        try { $script:ws.Dispose() } catch {}
        $ok = Fecha $pb; Confere "$($caso[0]), $tela`: fechou sozinho" $ok
    }
}
try { Set-DisplayResolution -Width 1600 -Height 900 -Force } catch {}
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
