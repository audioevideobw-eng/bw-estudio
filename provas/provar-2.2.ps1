# Prova da tarefa 2.2 (BW Estúdio ao lado do OBS oficial). Roda em máquina do GitHub, sem placa de vídeo.
# Uso: powershell -File provar-2.2.ps1 -Bw C:\p\bw -Oficial C:\p\oficial -Saida C:\p\saida
param([string]$Bw, [string]$Oficial, [string]$Saida, [string]$Antigo = '')
$ErrorActionPreference = 'Stop'
New-Item $Saida -ItemType Directory -Force | Out-Null
$resumo = Join-Path $Saida 'resumo.txt'
$falhas = New-Object System.Collections.Generic.List[string]
function Diz([string]$t) { Write-Host $t; Add-Content -Path $resumo -Value $t -Encoding UTF8 }
function Confere([string]$nome, [bool]$ok, [string]$detalhe = '') {
    $s = if ($ok) { 'PASSOU' } else { 'FALHOU' }
    Diz ("[{0}] {1} {2}" -f $s, $nome, $detalhe)
    if (-not $ok) { $falhas.Add($nome) }
}
Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
function Foto([string]$nome) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size); $bmp.Save((Join-Path $Saida "$nome.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
    catch { Diz "  (foto $nome falhou: $($_.Exception.Message))" }
    finally { $g.Dispose(); $bmp.Dispose() }
}
function Arvore([string]$pasta) {
    if (-not (Test-Path $pasta)) { return @() }
    Get-ChildItem $pasta -Recurse -File -Force | Sort-Object FullName | ForEach-Object {
        "{0}|{1}|{2}|{3}" -f $_.FullName, $_.Length, $_.LastWriteTimeUtc.Ticks, (Get-FileHash $_.FullName -Algorithm SHA256).Hash
    }
}
function Abre([string]$raiz, [string]$exe, [string[]]$argumentos = @()) {
    $d = Join-Path $raiz 'bin\64bit'
    if ($argumentos.Count) { Start-Process (Join-Path $d $exe) -WorkingDirectory $d -ArgumentList $argumentos -PassThru }
    else { Start-Process (Join-Path $d $exe) -WorkingDirectory $d -PassThru }
}
function Mata($p) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Start-Sleep 2 }
    Get-Process obs-browser-page, obs-ffmpeg-mux -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue }
function TextosDaTela([int]$idProcesso) {
    # tudo que o programa mostra, em qualquer janela dele (inclusive menus abertos), lido pela acessibilidade do Windows
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)
    $linhas = New-Object System.Collections.Generic.List[string]
    foreach ($e in $raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)) {
        try {
            $tipo = ($e.Current.ControlType.ProgrammaticName -replace 'ControlType\.', '')
            $n = $e.Current.Name
            if ($n) { $linhas.Add($tipo + '|' + $n + '|' + $e.Current.AutomationId) }
            if ($tipo -eq 'Document' -or $tipo -eq 'Edit') {
                $p = $null
                if ($e.TryGetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern, [ref]$p)) {
                    $t = ($p.DocumentRange.GetText(4000) -replace '\s+', ' ').Trim()
                    if ($t) { $linhas.Add('Texto|' + $t + '|' + $e.Current.AutomationId) }
                }
            }
        } catch {}
    }
    return $linhas
}
function AchaPorNome([int]$idProcesso, [string]$padrao, [string]$tipo = '') {
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)
    foreach ($e in $raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)) {
        try {
            $n = ($e.Current.Name -replace '&', '')
            if ($n -match $padrao -and (-not $tipo -or $e.Current.ControlType.ProgrammaticName -match $tipo)) { return $e }
        } catch {}
    }
    return $null
}
Add-Type -Namespace BW -Name Mouse -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, System.UIntPtr e);
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(System.IntPtr h, System.Text.StringBuilder s, int n);
"@
function NaFrente { $sb = New-Object System.Text.StringBuilder 300; [BW.Mouse]::GetWindowText([BW.Mouse]::GetForegroundWindow(), $sb, 300) | Out-Null; return $sb.ToString() }
# le o texto de um elemento pela acessibilidade, sem teclado
function TextoDe($e) {
    if (-not $e) { return '' }
    foreach ($pad in [System.Windows.Automation.TextPattern]::Pattern, [System.Windows.Automation.ValuePattern]::Pattern) {
        try { $p = $null; if ($e.TryGetCurrentPattern($pad, [ref]$p)) { $t = if ($pad -eq [System.Windows.Automation.TextPattern]::Pattern) { $p.DocumentRange.GetText(8000) } else { $p.Current.Value }; $t = ($t -replace '\s+', ' ').Trim(); if ($t) { return $t } } } catch {}
    }
    return ''
}
function FechaJanela([int]$id, [string]$padrao) {
    $j = AchaPorNome $id $padrao 'Window'
    if (-not $j) { return $true }
    try { $wp = $null; if ($j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.Close(); Start-Sleep 2 } } catch {}
    if (AchaPorNome $id $padrao 'Window') { Tecla '{ESC}'; Start-Sleep 1 }
    return -not [bool](AchaPorNome $id $padrao 'Window')
}
function Clica($e) {
    $r = $e.Current.BoundingRectangle
    if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null
    Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1200
    return $true
}
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 700 }
# com a mesa (tarefa 2.4) o programa abre sem o menu: sai para a tela de montagem antes de ler menus e janelas
# do pacote 3.12a em diante Montar cenas fica no menu Mais; antes era um botao da linha principal
function BotaoMontar([int]$idp) { $b = AchaPorNome $idp '^Montar cenas$' 'Button'; if ($b) { return $b }; $m = AchaPorNome $idp '^Mais$' 'Button'; if ($m) { Clica $m | Out-Null; Start-Sleep -Milliseconds 900; return (AchaPorNome $idp '^Montar cenas$' 'MenuItem') }; return $null }
function SaiDaMesa($p) { try { $b = BotaoMontar $p.Id; if ($b) { Clica $b | Out-Null; Start-Sleep 3; Diz '  (saiu da mesa para a tela de montagem)' } } catch {} }
$soOBS = '(?<![A-Za-z0-9])OBS(?![A-Za-z0-9])'
$appOBS = Join-Path $env:APPDATA 'obs-studio'; $pdOBS = Join-Path $env:ProgramData 'obs-studio'
$appBW = Join-Path $env:APPDATA 'bw-estudio'; $pdBW = Join-Path $env:ProgramData 'bw-estudio'

Diz "=== PROVA 2.2 em $(Get-Date -Format u) ==="
Diz "tela: $([System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Width)x$([System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Height)"

# ---------- 1. o que tem no pacote
Diz "--- 1. pacote"
$exe = Join-Path $Bw 'bin\64bit\bw-estudio.exe'
Confere 'executavel bw-estudio.exe existe' (Test-Path $exe)
Confere 'nao existe obs64.exe no pacote' (-not (Get-ChildItem $Bw -Recurse -Filter obs64.exe))
Confere 'nao existe updater.exe no pacote' (-not (Get-ChildItem $Bw -Recurse -Filter updater.exe))
$vi = (Get-Item $exe).VersionInfo
Diz "  dados do executavel: produto='$($vi.ProductName)' descricao='$($vi.FileDescription)' empresa='$($vi.CompanyName)' versao='$($vi.ProductVersion)'"
Confere 'dados do executavel sem OBS' (-not ("$($vi.ProductName) $($vi.FileDescription) $($vi.CompanyName)" -cmatch 'OBS'))
$bytes = [System.IO.File]::ReadAllBytes($exe); $txt = [System.Text.Encoding]::ASCII.GetString($bytes)
$urls = [regex]::Matches($txt, 'https?://[A-Za-z0-9./_\-]*obsproject\.com[A-Za-z0-9./_\-]*') | ForEach-Object { $_.Value } | Sort-Object -Unique
Diz "  enderecos obsproject.com que ainda existem DENTRO do executavel (codigo sem uso): $($urls.Count)"
$urls | ForEach-Object { Diz "    $_" }
foreach ($f in (Get-ChildItem $Bw -Recurse -Include *.dll, *.exe | Where-Object { $_.FullName -ne $exe })) {
    $t = [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($f.FullName))
    $u = [regex]::Matches($t, 'https?://[A-Za-z0-9./_\-]*obsproject\.com[A-Za-z0-9./_\-]*') | ForEach-Object { $_.Value } | Sort-Object -Unique
    if ($u) { Diz "  $($f.Name): $($u -join ' ')" }
}
$sobraTxt = 0
foreach ($f in (Get-ChildItem (Join-Path $Bw 'data') -Recurse -Include en-US.ini, pt-BR.ini | Where-Object { $_.Directory.Name -eq 'locale' })) {
    foreach ($l in [System.IO.File]::ReadAllLines($f.FullName, [System.Text.Encoding]::UTF8)) {
        $i = $l.IndexOf('='); if ($i -lt 1 -or $l.StartsWith('#') -or $l.StartsWith('BW.')) { continue }
        if ($l.Substring($i) -cmatch $soOBS) { $sobraTxt++; Diz ("    texto: " + $f.Directory.Parent.Name + '/' + $f.Name + ' ' + $l.Substring(0, [Math]::Min(120, $l.Length))) }
    }
}
Confere 'textos en-US e pt-BR: OBS so em nome de outro produto' ($sobraTxt -le 2) "($sobraTxt linhas)"

# ---------- 2. OBS oficial sozinho, para criar a pasta dele (como no PC do dono)
Diz "--- 2. OBS oficial sozinho (controle)"
Clear-DnsClientCache
$po = Abre $Oficial 'obs64.exe'
Start-Sleep 30
Foto '1-oficial-sozinho'
$dnsO = @(Get-DnsClientCache -ErrorAction SilentlyContinue | Where-Object { $_.Entry -match 'obsproject' } | Select-Object -ExpandProperty Entry -Unique)
Diz "  controle: o OBS oficial procurou na rede: $($dnsO -join ', ')"
Mata $po
Confere 'OBS oficial criou a pasta dele' (Test-Path (Join-Path $appOBS 'global.ini'))
# dados de mentira no lugar das cenas, perfis e chave do dono
New-Item (Join-Path $appOBS 'basic\profiles\EventoDoDono') -ItemType Directory -Force | Out-Null
New-Item (Join-Path $appOBS 'basic\scenes') -ItemType Directory -Force | Out-Null
Set-Content (Join-Path $appOBS 'basic\profiles\EventoDoDono\service.json') '{"type":"rtmp_custom","settings":{"server":"rtmp://exemplo.invalid/live","key":"CHAVE-DE-MENTIRA-SO-PARA-O-TESTE"}}'
Set-Content (Join-Path $appOBS 'basic\profiles\EventoDoDono\basic.ini') "[General]`nName=EventoDoDono"
Set-Content (Join-Path $appOBS 'basic\scenes\CenasDoDono.json') '{"name":"CenasDoDono","sources":[]}'
Start-Sleep 2
$antesApp = Arvore $appOBS; $antesPd = Arvore $pdOBS
Diz "  pasta do OBS antes: $($antesApp.Count) arquivos em APPDATA, $($antesPd.Count) em ProgramData"

# ---------- 3. BW Estúdio pela primeira vez, do zero
Diz "--- 3. BW Estudio, primeira abertura (do zero)"
Confere 'nao havia pasta do BW antes' (-not (Test-Path $appBW))
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
SaiDaMesa $pb
$pb.Refresh()
Confere 'BW abriu e continua aberto' (-not $pb.HasExited)
Diz "  titulo da janela principal: '$($pb.MainWindowTitle)'"
Foto '2-bw-primeira-abertura'
Mata $pb
Confere 'BW criou a pasta propria' (Test-Path (Join-Path $appBW 'obs-studio\global.ini'))
# segunda abertura sem o assistente de primeira vez, sem o aviso de fechamento anormal e em português
$ui = Join-Path $appBW 'obs-studio\user.ini'
$conteudo = if (Test-Path $ui) { Get-Content $ui -Raw } else { '' }
if ($conteudo -notmatch '(?m)^FirstRun=true') {
    if ($conteudo -match '(?m)^\[General\]') { $conteudo = $conteudo -replace '(?m)^\[General\]', "[General]`nFirstRun=true`nLanguage=pt-BR" }
    else { $conteudo = "[General]`nFirstRun=true`nLanguage=pt-BR`n" + $conteudo }
} else { $conteudo = $conteudo -replace '(?m)^\[General\]', "[General]`nLanguage=pt-BR" }
[System.IO.File]::WriteAllText($ui, $conteudo, (New-Object System.Text.UTF8Encoding($false)))
Remove-Item (Join-Path $appBW 'obs-studio\.sentinel') -Recurse -Force -ErrorAction SilentlyContinue

# ---------- 4. BW sozinho, com tudo vigiado
Diz "--- 4. BW Estudio sozinho: pasta do OBS, rede e tela"
$procmon = $null
try {
    Invoke-WebRequest 'https://download.sysinternals.com/files/ProcessMonitor.zip' -OutFile "$Saida\pm.zip" -UseBasicParsing
    Expand-Archive "$Saida\pm.zip" "$Saida\pm" -Force; Remove-Item "$Saida\pm.zip"
    $procmon = "$Saida\pm\Procmon64.exe"
    Start-Process $procmon -ArgumentList '/AcceptEula', '/Quiet', '/Minimized', '/BackingFile', "$Saida\rastro.pml"
    & $procmon /AcceptEula /WaitForIdle | Out-Null
    Diz '  vigia de arquivos (Process Monitor, da Microsoft) ligado'
} catch { Diz "  vigia de arquivos NAO ligou: $($_.Exception.Message)"; $procmon = $null }
Clear-DnsClientCache
$logDns = 'Microsoft-Windows-DNS-Client/Operational'
try { wevtutil sl $logDns /e:false 2>$null; wevtutil cl $logDns 2>$null; wevtutil sl $logDns /e:true /ms:20971520 } catch { Diz "  registro de DNS nao ligou: $($_.Exception.Message)" }
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 35
SaiDaMesa $pb
# de fabrica o controle remoto (WebSocket) vem desligado: sem porta aberta, o Firewall do Windows nao tem o que perguntar
try {
    $portas = @(Get-NetTCPConnection -State Listen -OwningProcess $pb.Id -ErrorAction SilentlyContinue)
    $portasUdp = @(Get-NetUDPEndpoint -OwningProcess $pb.Id -ErrorAction SilentlyContinue | Where-Object { $_.LocalAddress -notin '127.0.0.1', '::1' })
    Diz "  portas de rede que o BW abriu para ouvir: TCP $($portas.Count) ($(($portas | ForEach-Object { $_.LocalAddress + ':' + $_.LocalPort }) -join ', ')); UDP fora do proprio PC $($portasUdp.Count)"
    Confere 'de fabrica o BW nao abre nenhuma porta de rede para ouvir (controle remoto desligado)' ($portas.Count -eq 0)
    Confere 'registro: o servidor do controle remoto nao foi iniciado' (-not (Get-ChildItem (Join-Path $appBW 'obs-studio\logs') -File | Sort-Object LastWriteTime | Select-Object -Last 1 | Get-Content | Where-Object { $_ -match 'WebSocket server is enabled|WebSocketServer::Start' }))
} catch { Diz "  portas: erro $($_.Exception.Message)" }
$pb.Refresh()
Confere 'BW abriu de novo e continua aberto' (-not $pb.HasExited)
$titulo = $pb.MainWindowTitle
Diz "  titulo da janela principal: '$titulo'"
Confere 'titulo comeca com BW Estudio 0.2.0 teste' ($titulo -match '^BW Est.dio 0\.2\.0 teste ')
Confere 'titulo sem OBS' (-not ($titulo -cmatch $soOBS))
Foto '3-bw-janela-principal'
$tela = TextosDaTela $pb.Id
$tela | Set-Content "$Saida\tela-principal.txt" -Encoding UTF8
$achados = @($tela | Where-Object { $_ -cmatch $soOBS })
Diz "  textos lidos da tela principal (janela e menus): $($tela.Count); com OBS: $($achados.Count)"
$achados | ForEach-Object { Diz "    $_" }
Confere 'tela principal sem a palavra OBS' ($achados.Count -eq 0)
# todos os menus, a janela Sobre e as Configurações: tudo que aparece é lido e guardado
$tudo = New-Object System.Collections.Generic.List[string]
$tela | ForEach-Object { $tudo.Add("principal|$_") }
try {
    $menus = @($tela | Where-Object { $_ -match '^MenuItem\|.*\|OBSApp\.OBSBasic\.menubar' } | ForEach-Object { ($_ -split '\|')[1] })
    foreach ($m in $menus) {
        $e = AchaPorNome $pb.Id ('^' + [regex]::Escape(($m -replace '&', '')) + '$') 'MenuItem'
        if ($e -and (Clica $e)) {
            $t = TextosDaTela $pb.Id; $n0 = $tudo.Count
            $itens = @($t | Where-Object { $_ -match '^MenuItem\|' -and $tela -notcontains $_ })
            if ($m -match '^(Ajuda|Help)') {
                Foto '4-bw-menu-ajuda'
                foreach ($sub in 'Arquivos de registro|Log Files', 'Relat.rios de erros|Crash Reports') {
                    $es = AchaPorNome $pb.Id "^($sub)( \(.\))?`$" 'MenuItem'
                    if ($es -and (Clica $es)) {
                        $t2 = TextosDaTela $pb.Id
                        $itens += @($t2 | Where-Object { $_ -match '^MenuItem\|' -and $tela -notcontains $_ -and $itens -notcontains $_ })
                        Tecla '{LEFT}'
                    }
                }
                $ruins = @($itens | Where-Object { $_ -match 'Atualiza|Update|Discord|Website|Visitar|Portal|Notas|Release|Reparar|Repair|Integridade|Enviar|Upload|Novidades|What' })
                $itens | ForEach-Object { Diz ("    " + ($_ -split '\|')[1]) }
                Confere 'menu Ajuda sem atualizacao, paginas do OBS e envio de registros' ($ruins.Count -eq 0 -and $itens.Count -ge 4) "($($ruins.Count) de $($itens.Count))"
            }
            $itens | ForEach-Object { $tudo.Add("menu $m|$_") }
            Diz "  menu '$m': $($itens.Count) itens"
            Tecla '{ESC}'; Tecla '{ESC}'
        } else { Diz "  menu '$m': nao abriu" }
    }
    # Sobre
    $e = AchaPorNome $pb.Id '^(Ajuda|Help)( \(.\))?$' 'MenuItem'
    if ($e -and (Clica $e)) {
        $s = AchaPorNome $pb.Id '^(Sobre|About)( \(.\))?$' 'MenuItem'
        if ($s -and (Clica $s)) {
            Start-Sleep 2; Foto '5-bw-sobre'
            $ts = TextosDaTela $pb.Id; $ts | Set-Content "$Saida\tela-sobre.txt" -Encoding UTF8
            $doSobre = @($ts | Where-Object { $tela -notcontains $_ })
            $doSobre | ForEach-Object { $tudo.Add("SOBRE|$_") }
            try {
                $condTb = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::AutomationIdProperty, 'OBSApp.OBSAbout.textBrowser')
                $tb = $null
                for ($vez = 0; $vez -lt 4 -and -not $tb; $vez++) { $tb = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condTb); if (-not $tb) { Start-Sleep 2 } }
                Diz "  Sobre: caixa do texto achada=$([bool]$tb); janela na frente='$(NaFrente)'"
                # 1o: pela acessibilidade, sem teclado. 2o: clicar na caixa e copiar.
                $copiado = TextoDe $tb
                if ($copiado) { Diz '  (texto do Sobre lido pela acessibilidade)' }
                else {
                    $js = AchaPorNome $pb.Id '^(Sobre|About)$' 'Window'
                    if ($js) { try { [BW.Mouse]::SetForegroundWindow([System.IntPtr]$js.Current.NativeWindowHandle) | Out-Null } catch {} }
                    if ($tb) { Clica $tb | Out-Null }
                    elseif ($js) { $r = $js.Current.BoundingRectangle; [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width * 0.7), [int]($r.Y + $r.Height * 0.62)) | Out-Null; Start-Sleep -Milliseconds 200; [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep 1 }
                    [System.Windows.Forms.Clipboard]::Clear(); Tecla '^a'; Tecla '^c'
                    $copiado = ([System.Windows.Forms.Clipboard]::GetText() -replace '\s+', ' ').Trim()
                    Diz "  (texto do Sobre pelo teclado: $($copiado.Length) letras; janela na frente='$(NaFrente)')"
                }
                if ($copiado) { $doSobre += "Texto|$copiado|OBSApp.OBSAbout.textBrowser"; $tudo.Add("SOBRE|Texto|$copiado|OBSApp.OBSAbout.textBrowser") }
            } catch { Diz "  (texto do Sobre: $($_.Exception.Message))" }
            $cred = @($doSobre | Where-Object { $_ -cmatch $soOBS })
            Diz "  janela Sobre: $($doSobre.Count) textos; com OBS (o credito): $($cred.Count)"
            $cred | ForEach-Object { Diz ("    " + $_.Substring(0, [Math]::Min(700, $_.Length))) }
            Confere 'Sobre mostra o credito ao OBS Studio e o nome BW Estudio' (($cred.Count -ge 1) -and [bool]($doSobre -match 'BW Est.dio'))
            $link = @($doSobre | Where-Object { $_ -match 'obsproject|Doar|Donate|Patreon|Contribu' })
            Confere 'Sobre sem pedido de doacao nem pagina do OBS' ($link.Count -eq 0) "($($link.Count))"
            $fechou = FechaJanela $pb.Id '^(Sobre|About)$'
            Diz "  Sobre fechado: $fechou"
        } else { Diz '  NAO consegui abrir o Sobre'; Tecla '{ESC}' }
    }
    # Configurações, página por página
    $cfgB = AchaPorNome $pb.Id '^(Configura..es|Settings|Ajustes)$' 'Button'
    if ($cfgB -and (Clica $cfgB)) {
        Start-Sleep 3; Foto '7-bw-configuracoes'
        $t0 = TextosDaTela $pb.Id
        $paginas = @($t0 | Where-Object { $_ -match '^ListItem\|.*OBSBasicSettings' } | ForEach-Object { ($_ -split '\|')[1] })
        for ($vez = 0; $vez -lt 3 -and $paginas.Count -eq 0; $vez++) { Start-Sleep 3; $t0 = TextosDaTela $pb.Id; $paginas = @($t0 | Where-Object { $_ -match '^ListItem\|.*OBSBasicSettings' } | ForEach-Object { ($_ -split '\|')[1] }) }
        Diz "  Configuracoes: paginas $($paginas -join ', ') (janela na frente='$(NaFrente)')"
        Confere 'Configuracoes abriu e as paginas foram lidas' ($paginas.Count -ge 5) "($($paginas.Count) paginas)"
        foreach ($pg in $paginas) {
            $e = AchaPorNome $pb.Id ('^' + [regex]::Escape($pg) + '$') 'ListItem'
            if ($e -and (Clica $e)) {
                TextosDaTela $pb.Id | Where-Object { $_ -match 'OBSBasicSettings' } | ForEach-Object { $tudo.Add("config $pg|$_") }
                if ($pg -match '^(Geral|General)$') { Foto '8-bw-configuracoes-geral' }
            }
        }
        $at = @($tudo | Where-Object { $_ -match '^config ' -and $_ -match 'atualiza|update' })
        Confere 'Configuracoes sem opcoes de atualizacao automatica' ($at.Count -eq 0) "($($at.Count))"
        $at | Select-Object -First 5 | ForEach-Object { Diz "    $_" }
        Tecla '{ESC}'
    } else { Diz '  NAO consegui abrir as Configuracoes' }
} catch { Diz "  menus/Sobre/Configuracoes: erro $($_.Exception.Message)" }
$tudo | Set-Content "$Saida\tela-tudo.txt" -Encoding UTF8
$fora = @($tudo | Where-Object { $_ -notmatch '^SOBRE\|' -and $_ -cmatch $soOBS })
Diz "  BUSCA POR OBS: $($tudo.Count) textos lidos (tela principal, menus, Sobre e Configuracoes); fora do Sobre com OBS: $($fora.Count)"
$fora | Select-Object -First 30 | ForEach-Object { Diz ("    " + $_.Substring(0, [Math]::Min(200, $_.Length))) }
Confere 'a palavra OBS so aparece no Sobre' ($fora.Count -eq 0 -and $tudo.Count -gt 300) "($($tudo.Count) textos)"
$processos = @{}; Get-Process | ForEach-Object { $processos[[int]$_.Id] = $_.ProcessName }
$idBW = $pb.Id
Mata $pb
try {
    $ev = @(Get-WinEvent -LogName $logDns -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'obsproject' })
    $quem = @($ev | ForEach-Object { "$($_.ProcessId)=" + $(if ($processos.ContainsKey([int]$_.ProcessId)) { $processos[[int]$_.ProcessId] } else { '?' }) } | Group-Object | ForEach-Object { "$($_.Name) ($($_.Count) eventos)" })
    Diz "  registro de DNS do Windows: $($ev.Count) eventos sobre obsproject; processo que perguntou: $($quem -join '; ') [o BW era o processo $idBW]"
    $ev | Sort-Object TimeCreated | Select-Object -First 4 | ForEach-Object { Diz ("    " + $_.TimeCreated.ToString('HH:mm:ss') + " id=$($_.Id) proc=$($_.ProcessId) " + ($_.Message -replace '\s+', ' ').Substring(0, [Math]::Min(150, ($_.Message -replace '\s+', ' ').Length))) }
    $doBWdns = @($ev | Where-Object { $_.ProcessId -eq $idBW })
    Confere 'DNS: o processo do BW nao perguntou por obsproject.com' ($doBWdns.Count -eq 0) "($($doBWdns.Count) eventos do BW)"
    $todosBW = @(Get-WinEvent -LogName $logDns -ErrorAction SilentlyContinue | Where-Object { $_.ProcessId -eq $idBW -and $_.Id -eq 3006 } | ForEach-Object { if ($_.Message -match 'name ([^ ,]+)') { $Matches[1] } } | Sort-Object -Unique)
    Diz "  nomes que o PROCESSO do BW perguntou: $($todosBW -join ', ')"
} catch { Diz "  registro de DNS: erro $($_.Exception.Message)" }
$dnsB = @(Get-DnsClientCache -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Entry -Unique)
Diz "  nomes que a maquina procurou na rede enquanto o BW esteve aberto: $($dnsB -join ', ')"
Diz ('  (cache de DNS da maquina inteira cita obsproject: ' + [bool]($dnsB -match 'obsproject') + ')')
if ($procmon) {
    try {
        & $procmon /Terminate | Out-Null; Start-Sleep 5
        $c = Start-Process $procmon -ArgumentList '/AcceptEula', '/OpenLog', "$Saida\rastro.pml", '/SaveAs', "$Saida\rastro.csv" -PassThru
        if (-not $c.WaitForExit(600000)) { $c.Kill(); throw 'conversao demorou demais' }
        $doBW = 0; $noOBS = New-Object System.Collections.Generic.List[string]
        foreach ($l in [System.IO.File]::ReadLines("$Saida\rastro.csv")) {
            if ($l -notmatch '"(bw-estudio|obs-browser-page|obs-ffmpeg-mux|obs-nvenc-test|obs-qsv-test|obs-amf-test)[^"]*\.exe"') { continue }
            $doBW++
            if ($l -match '\\obs-studio(\\|")' -and $l -notmatch '\\bw-estudio\\' -and $l -notmatch [regex]::Escape($Bw)) { $noOBS.Add($l) }
        }
        Diz "  vigia: $doBW acessos do BW a arquivos e ao registro; na pasta do OBS (fora da pasta do BW): $($noOBS.Count)"
        $noOBS | Set-Content "$Saida\acessos-na-pasta-do-obs.csv" -Encoding UTF8
        $noOBS | ForEach-Object { ($_ -split '","')[3..4] -join ' | ' } | Group-Object | Sort-Object Count -Descending | Select-Object -First 25 | ForEach-Object { Diz ("    {0}x {1}" -f $_.Count, $_.Name) }
        $cfg = @($noOBS | Where-Object { $_ -match [regex]::Escape($appOBS) })
        Confere 'vigia: nenhum acesso do BW a pasta de configuracao do OBS (APPDATA\obs-studio)' ($cfg.Count -eq 0 -and $doBW -gt 1000) "($($cfg.Count) acessos em $doBW)"
        Confere 'vigia: nenhum acesso do BW a NENHUMA pasta obs-studio (inclui o cache de sombreadores)' ($noOBS.Count -eq 0 -and $doBW -gt 1000) "($($noOBS.Count) acessos em $doBW)"
        Remove-Item "$Saida\rastro.pml", "$Saida\rastro.csv" -Force -ErrorAction SilentlyContinue
    } catch { Diz "  vigia: nao deu para ler o rastro: $($_.Exception.Message)" }
    Remove-Item "$Saida\pm" -Recurse -Force -ErrorAction SilentlyContinue
}
$depoisApp = Arvore $appOBS; $depoisPd = Arvore $pdOBS
Confere 'pasta de configuracao do OBS identica depois do BW (tamanho, data e SHA-256 de cada arquivo)' (-not (Compare-Object $antesApp $depoisApp)) "($($depoisApp.Count) arquivos)"
$difPd = @(Compare-Object $antesPd $depoisPd)
Confere 'ProgramData\obs-studio identica depois do BW' ($difPd.Count -eq 0) "($($difPd.Count) diferencas)"
$difPd | Select-Object -First 10 | ForEach-Object { Diz ("    " + $_.SideIndicator + ' ' + ($_.InputObject -split '\|')[0]) }
$log = Get-ChildItem (Join-Path $appBW 'obs-studio\logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1
Copy-Item $log.FullName "$Saida\registro-bw.txt"
$lt = Get-Content $log.FullName -Raw
Confere 'registro do BW nao cita as cenas, o perfil nem a chave de mentira do OBS' (-not ($lt -match 'CenasDoDono|EventoDoDono|CHAVE-DE-MENTIRA'))
Confere 'registro do BW diz o nome da edicao' ($lt -match 'BW Estudio 0\.2\.0 teste \(versao modificada do OBS Studio\)')
Diz "  pasta do BW: $((Get-ChildItem $appBW -Recurse -File).Count) arquivos em $appBW"

# ---------- 5. os dois abertos ao mesmo tempo
Diz "--- 5. OBS oficial e BW abertos juntos"
Remove-Item (Join-Path $appBW 'obs-studio\.sentinel') -Recurse -Force -ErrorAction SilentlyContinue
$po = Abre $Oficial 'obs64.exe'
Start-Sleep 15
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
SaiDaMesa $pb
$po.Refresh(); $pb.Refresh()
Confere 'os dois continuam abertos juntos' ((-not $po.HasExited) -and (-not $pb.HasExited))
Diz "  janelas: oficial='$($po.MainWindowTitle)' bw='$($pb.MainWindowTitle)'"
$tj = TextosDaTela $pb.Id
Confere 'BW nao mostrou aviso de "ja esta aberto"' (-not ($tj -match 'already running|j. est. em execu|j. est. aberto'))
Foto '6-os-dois-juntos'
Mata $pb; Mata $po

# ---------- 6. câmera virtual: as duas registradas, com nomes e identificadores diferentes
Diz "--- 6. camera virtual"
try {
    foreach ($d in @((Join-Path $Oficial 'data\obs-plugins\win-dshow\obs-virtualcam-module64.dll'), (Join-Path $Bw 'data\obs-plugins\win-dshow\obs-virtualcam-module64.dll'))) {
        $r = Start-Process regsvr32.exe -ArgumentList '/i', '/s', "`"$d`"" -Wait -PassThru
        Diz "  registro de $d : codigo $($r.ExitCode)"
    }
    $cams = Get-ChildItem 'Registry::HKEY_CLASSES_ROOT\CLSID\{860BB310-5D01-11d0-BD3B-00A0C911CE86}\Instance' -ErrorAction SilentlyContinue | ForEach-Object {
        $p = Get-ItemProperty $_.PSPath; "{0} = {1}" -f $p.FriendlyName, $_.PSChildName }
    $cams | ForEach-Object { Diz "    camera no Windows: $_" }
    Confere 'camera virtual do BW registrada com nome proprio' ([bool]($cams -match '^BW Estudio Camera = '))
    Confere 'camera virtual do OBS continua registrada, com outro identificador' ([bool]($cams -match '^OBS Virtual Camera = \{A3FCE0F5'))
    Confere 'identificador da camera do BW diferente do OBS' (-not ($cams -match '^BW Estudio Camera = \{A3FCE0F5'))
} catch { Diz "  camera virtual: erro $($_.Exception.Message)"; $falhas.Add('camera virtual') }

# ---------- 7. arquivos de captura de jogo de OUTRA versao do OBS em ProgramData\obs-studio-hook
Diz "--- 7. obs-studio-hook com arquivos de um OBS mais antigo"
$hook = Join-Path $env:ProgramData 'obs-studio-hook'
function Gancho { Get-ChildItem $hook -File -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object { "{0}|{1}|{2}|{3}" -f $_.Name, $_.Length, $_.VersionInfo.FileVersion, (Get-FileHash $_.FullName -Algorithm SHA256).Hash.Substring(0, 16) } }
try {
    Diz "  como o OBS oficial 32.2.2 deixou a pasta:"; Gancho | ForEach-Object { Diz "    $_" }
    $g0 = @(Gancho)
    Remove-Item (Join-Path $appBW 'obs-studio\.sentinel') -Recurse -Force -ErrorAction SilentlyContinue
    $pb = Abre $Bw 'bw-estudio.exe'; Start-Sleep 25; Mata $pb
    Confere 'obs-studio-hook da MESMA versao (32.2.2) nao foi trocado pelo BW' (-not (Compare-Object $g0 @(Gancho)))
    $origem = if ($Antigo) { Join-Path $Antigo 'data\obs-plugins\win-capture' } else { '' }
    if ($origem -and (Test-Path (Join-Path $origem 'graphics-hook64.dll'))) {
        foreach ($n in 'graphics-hook64.dll', 'graphics-hook32.dll', 'obs-vulkan64.json', 'obs-vulkan32.json') { Copy-Item (Join-Path $origem $n) (Join-Path $hook $n) -Force }
        $g1 = @(Gancho)
        Diz "  plantado um OBS mais antigo:"; $g1 | ForEach-Object { Diz "    $_" }
        Remove-Item (Join-Path $appBW 'obs-studio\.sentinel') -Recurse -Force -ErrorAction SilentlyContinue
        $pb = Abre $Bw 'bw-estudio.exe'; Start-Sleep 25; Mata $pb
        $g2 = @(Gancho)
        $trocou = [bool](Compare-Object $g1 $g2)
        Diz "  depois de abrir o BW:"; $g2 | ForEach-Object { Diz "    $_" }
        Confere 'com os arquivos de captura de um OBS mais antigo (30.2.3) plantados, o BW NAO troca nada' (-not $trocou)
    } else { Confere 'pacote do OBS antigo disponivel para o teste dos arquivos de captura' $false }
    $jogo = @(Get-ChildItem (Join-Path $appBW 'obs-studio\logs') -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1 | Get-Content | Where-Object { $_ -match 'game.capture|graphics-hook|\[game-capture' })
    Diz "  linhas do registro do BW sobre captura de jogo: $($jogo.Count)"; $jogo | Select-Object -First 5 | ForEach-Object { Diz "    $_" }
} catch { Diz "  obs-studio-hook: erro $($_.Exception.Message)" }

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
