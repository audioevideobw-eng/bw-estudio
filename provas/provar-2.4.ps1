# Prova da tarefa 2.4, parte 1: a mesa com os formatos. Roda em máquina do GitHub, SEM placa de vídeo.
# Uso: powershell -File provar-2.4.ps1 -Bw C:\p\bw -Saida C:\p\saida
param([string]$Bw, [string]$Saida)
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
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h)); $bmp.Save((Join-Path $Saida "$nome.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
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
[DllImport("user32.dll")] public static extern int GetSystemMetrics(int n);
"@
function Clica($e) {
    if (-not $e) { return $false }
    Mostra $e
    $r = $e.Current.BoundingRectangle
    if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null
    Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1200
    return $true
}
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 700 }

$appBW = Join-Path $env:APPDATA 'bw-estudio\obs-studio'
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Prepara {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json')
    # perfil de bancada: a mesma tela de trabalho (1600 x 900) e a mesma saida (1280 x 720) que o programa escolhia sozinho antes do A4
    New-Item (Join-Path $appBW 'basic\profiles\Bancada') -ItemType Directory -Force | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Bancada\basic.ini'), "[General]`nName=Bancada`n`n[Video]`nBaseCX=1600`nBaseCY=900`nOutputCX=1280`nOutputCY=720`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Bancada`nProfileDir=Bancada`n`n[BWEstudio]`nControleDeBancada=true`n", $utf8)
}
function Botao([int]$id, [string]$padrao) { AchaPorNome $id $padrao 'Button' }
# do pacote 3.12a em diante Montar cenas fica no menu Mais; antes era um botao da linha principal
function BotaoMontar([int]$idp) { $b = AchaPorNome $idp '^Montar cenas$' 'Button'; if ($b) { return $b }; $m = AchaPorNome $idp '^Mais$' 'Button'; if ($m) { Clica $m | Out-Null; Start-Sleep -Milliseconds 900; return (AchaPorNome $idp '^Montar cenas$' 'MenuItem') }; return $null }

function Registro { $l = Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1; Get-Content $l.FullName -Encoding UTF8 }
function Fecha($p) {
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(25000)) { Diz '  (nao fechou sozinho em 25 s; encerrado a forca)'; Mata $p; return $false }
    return $true
}
function Perdas([string[]]$reg) {
    $r = @{ desenho = '0 (linha ausente)'; codificacao = '0 (linha ausente)'; total = '?' }
    foreach ($l in $reg) {
        if ($l -match "lagged frames due to rendering lag/stalls: (\d+) \(([\d.]+)%\)") { $r.desenho = "$($Matches[1]) ($($Matches[2])%)" }
        if ($l -match "skipped frames due to encoding lag: (\d+)/(\d+) \(([\d.]+)%\)") { $r.codificacao = "$($Matches[1])/$($Matches[2]) ($($Matches[3])%)" }
        if ($l -match "Total frames output: (\d+)") { $r.total = $Matches[1] }
    }
    return $r
}
$formatos = 'Lado a lado', 'Programa grande', 'Mosaico', 'Corte direto'
Add-Type -Namespace BW -Name Teclado -MemberDefinition @"
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);
"@
function Todos([int]$id) {
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $id)
    [System.Windows.Automation.AutomationElement]::RootElement.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
}
function Janela([int]$id) {
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $id)
    [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
}
function Maximiza([int]$id) {
    try { $j = Janela $id; $wp = $null; if ($j -and $j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.SetWindowVisualState([System.Windows.Automation.WindowVisualState]::Maximized); Start-Sleep 3 } } catch {}
}
# Medidas da mesa (lider, 26/12 22h40; trocam "todas as fontes inteiras na tela"):
# (a) PREVIA, NO AR, faixa do CORTAR e barra OVERLAY sempre inteiras na janela; (b) ao menos uma fileira de fontes inteira a
# vista; (c) nenhum quadro com menos de 150 de largura; (e) quadros da mesma largura. As fontes podem rolar.
# O (d), fonte selecionada rola ate aparecer, tem conferencia propria (FonteAVista).
function Ret($lista, [string]$nome) {
    foreach ($e in $lista) { try { if ($e.Current.Name -eq $nome) { $q = $e.Current.BoundingRectangle; if (-not $q.IsEmpty -and $q.Width -gt 2 -and -not $e.Current.IsOffscreen) { return $q } } } catch {} }
    return $null
}
function MedeFontes([int]$id) {
    $jan = (Janela $id).Current.BoundingRectangle
    $lista = @(Todos $id)
    $cartoes = @($lista | Where-Object { try { $_.Current.Name -match '^Fonte \d+: ' } catch { $false } } | ForEach-Object { $_.Current.BoundingRectangle } | Where-Object { -not $_.IsEmpty })
    if ($cartoes.Count -eq 0) { return @{ n = 0; texto = 'nenhuma fonte achada'; ok = $false } }
    $area = Ret $lista 'Fontes da mesa'
    $partes = @(); $inteiras = $true
    foreach ($nomeP in 'Quadro NO AR', 'Quadro da PRÉVIA', 'Faixa do corte', 'Barra OVERLAY') {
        $q = Ret $lista $nomeP
        if (-not $q) { if ($nomeP -eq 'Quadro NO AR') { $inteiras = $false; $partes += "$nomeP NAO ACHADO" }; continue }
        $dentroP = ($q.Left -ge $jan.Left - 1 -and $q.Right -le $jan.Right + 1 -and $q.Top -ge $jan.Top - 1 -and $q.Bottom -le $jan.Bottom + 1 -and $q.Width -ge 100 -and $q.Height -ge 30)
        if (-not $dentroP) { $inteiras = $false }
        $partes += "$nomeP $([int]$q.Width)x$([int]$q.Height)$(if (-not $dentroP) { ' CORTADO' })"
    }
    $larg = @($cartoes | ForEach-Object { [int]$_.Width })
    $menor = ($larg | Measure-Object -Minimum).Minimum; $maior = ($larg | Measure-Object -Maximum).Maximum
    $colunasM = @($cartoes | ForEach-Object { [int]$_.Left } | Select-Object -Unique).Count
    $teto = if ($area) { $area.Top } else { $jan.Top }; $chao = if ($area) { [Math]::Min($area.Bottom, $jan.Bottom) } else { $jan.Bottom }
    $aVista = @($cartoes | Where-Object { $_.Top -ge $teto - 1 -and $_.Bottom -le $chao + 1 -and $_.Right -le $jan.Right + 1 }).Count
    $fileira = $aVista -ge [Math]::Min($colunasM, $cartoes.Count)
    $avisos = @($lista | Where-Object { try { $_.Current.Name -match '^Entendi o aviso' -and -not $_.Current.IsOffscreen } catch { $false } }).Count
    $ok = ($cartoes.Count -ge 8 -and $inteiras -and $fileira -and $menor -ge 150 -and ($maior - $menor) -le 4)
    $larguraDaArea = if ($area) { [int]$area.Width } else { 0 }
    return @{ n = $cartoes.Count; ok = $ok; texto = "$($cartoes.Count) fontes em $colunasM coluna(s), larguras de $menor a $maior px, $aVista inteira(s) a vista, grade de $larguraDaArea px; $($partes -join '; '); $avisos aviso(s) aberto(s)" }
}
# (d) a fonte selecionada (tecla do numero dela) rola sozinha ate aparecer inteira
function FonteAVista([int]$id, [int]$numero) {
    $lista = @(Todos $id); $area = Ret $lista 'Fontes da mesa'
    $c = $lista | Where-Object { try { $_.Current.Name -match "^Fonte $numero`: " } catch { $false } } | Select-Object -First 1
    if (-not $c -or -not $area) { return $false }
    $q = $c.Current.BoundingRectangle
    return ($q.Top -ge $area.Top - 1 -and $q.Bottom -le $area.Bottom + 1)
}
# a grade rola: antes de tocar no nome de uma fonte, gira a roda ate o quadro ficar a vista
function Mostra($e) {
    if (-not $e) { return }
    try { if ($e.Current.AutomationId -notmatch 'bwFonteNome$') { return } } catch { return }
    $area = Ret @(Todos $e.Current.ProcessId) 'Fontes da mesa'
    if (-not $area) { return }
    for ($volta = 0; $volta -lt 70; $volta++) {
        $q = $e.Current.BoundingRectangle
        $meioY = ($q.Top + $q.Bottom) / 2
        if ($q.IsEmpty -or ($q.Top -ge $area.Top + 2 -and $q.Bottom -le $area.Bottom - 2) -or ($meioY -ge $area.Top + 12 -and $meioY -le $area.Bottom - 12 -and $q.Height -lt 60)) { return }
        [BW.Mouse]::SetCursorPos([int]($area.X + $area.Width / 2), [int]($area.Y + $area.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 60
        $giro = if ($q.Top -lt $area.Top + 2) { [uint32]120 } else { [uint32]4294967176 }
        [BW.Mouse]::mouse_event(0x0800, 0, 0, $giro, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 220
    }
}
function DuploClique($e) {
    Mostra $e
    $r = $e.Current.BoundingRectangle
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 200
    foreach ($k in 1, 2) { [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 90 }
    Start-Sleep -Milliseconds 900
}
function PorId([int]$id, [string]$padraoId) { @(Todos $id | Where-Object { try { $_.Current.AutomationId -match $padraoId } catch { $false } }) }
# quantas cores diferentes existem dentro do quadro NO AR (imagem parada de uma cor so = 1 ou 2)
function CoresNoAr([int]$id) {
    $p = PorId $id 'bwNoArPalavra$' | Select-Object -First 1
    if (-not $p) { return -1 }
    $r = $p.Current.BoundingRectangle
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h; $g = [System.Drawing.Graphics]::FromImage($bmp)
    $cores = New-Object System.Collections.Generic.HashSet[int]
    try {
        $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h))
        for ($x = 0; $x -lt 24; $x++) { for ($y = 0; $y -lt 12; $y++) { $px = [int]($r.Left + 60 + $x * 16); $py = [int]($r.Bottom + 24 + $y * 14); if ($px -lt $w -and $py -lt $h) { [void]$cores.Add($bmp.GetPixel($px, $py).ToArgb()) } } }
    } finally { $g.Dispose(); $bmp.Dispose() }
    return $cores.Count
}
# acha pelo nome exato numa busca so, feita pelo Windows: bem mais rapida que ler a tela inteira (a pergunta some em 5 s)
function AchaRapido([int]$id, [string]$nome) {
    $c = New-Object System.Windows.Automation.AndCondition((New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $id)), (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, $nome)))
    return [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
}
function NoAr { @(Registro | ForEach-Object { if ($_ -match "\[BW mesa\] no ar: '([^']*)'") { $Matches[1] } }) }
function Cortes { @(Registro | Where-Object { $_ -match '\[BW mesa\] corte pedido' }).Count }

Diz "=== PROVA 2.4 em $(Get-Date -Format u) ==="
Diz "maquina sem placa de video"

# ---------- A. a mesa abre, sem menu, com as fontes e os quatro formatos, em duas resolucoes
Diz "--- A. mesa e formatos"
Prepara
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
$pb.Refresh()
Confere 'BW abriu com a mesa e continua aberto' (-not $pb.HasExited)
Diz "  titulo: '$($pb.MainWindowTitle)'"
Confere 'titulo BW Estudio 0.2.0 teste' ($pb.MainWindowTitle -match '^BW Est.dio 0\.2\.0 teste ')
Maximiza $pb.Id
$tela = TextosDaTela $pb.Id
$tela | Set-Content "$Saida\tela-mesa.txt" -Encoding UTF8
foreach ($f in $formatos + 'CORTAR', 'FUSÃO', 'GRAVAR', 'TRANSMITIR', 'Adicionar fonte', 'Ajustes', 'Som') { Confere "botao '$f' na tela" ([bool]($tela -match "^(RadioButton|Button|CheckBox)\|$([regex]::Escape($f))\|")) }
Confere 'na mesa o menu de cima some' (-not ($tela -match '^MenuItem\|(Arquivo|Editar|Ferramentas)'))
foreach ($n in 'Palco aberto', 'Plateia', 'Notebook do palco') { Confere "fonte '$n' na mesa" ([bool]($tela -match "^Text\|$([regex]::Escape($n))\|")) }
Confere 'palavras NO AR e PRÉVIA escritas (nao so a cor)' ([bool]($tela -match '^Text\|NO AR\|') -and [bool]($tela -match '^Text\|PRÉVIA\|'))
Confere 'quadros perdidos e disco a vista' ([bool]($tela -match 'Quadros perdidos') -and [bool]($tela -match 'Disco'))
foreach ($res in @(@(1600, 900), @(1366, 768))) {
    try { Set-DisplayResolution -Width $res[0] -Height $res[1] -Force; Start-Sleep 4 } catch { Diz "  resolucao $($res[0])x$($res[1]) nao aceita: $($_.Exception.Message)" }
    $real = @{ Width = [BW.Mouse]::GetSystemMetrics(0); Height = [BW.Mouse]::GetSystemMetrics(1) }
    Confere "a tela ficou em $($res[0])x$($res[1])" ($real.Width -eq $res[0] -and $real.Height -eq $res[1]) "($($real.Width)x$($real.Height))"
    Maximiza $pb.Id
    $n = 0
    foreach ($f in $formatos) {
        $n++
        if (Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$'))) {
            Start-Sleep 2; Foto "formato-$($real.Width)x$($real.Height)-$n-$($f -replace ' ', '-')"
            $m = MedeFontes $pb.Id
            Confere "$($real.Width)x$($real.Height) $f : telas, faixa e barra inteiras; uma fileira de fontes a vista; nenhum quadro com menos de 150; mesma largura" $m.ok "($($m.texto))"
            if ($f -ne 'Corte direto') {
                Tecla '8'; Start-Sleep 1; $v8 = FonteAVista $pb.Id 8; Tecla '1'; Start-Sleep 1; $v1 = FonteAVista $pb.Id 1
                Confere "$($real.Width)x$($real.Height) $f : a fonte selecionada rola sozinha ate aparecer (tecla 8, depois tecla 1)" ($v8 -and $v1) "(8: $v8; 1: $v1)"
            }
        } else { Confere "abrir o formato $f" $false }
    }
}
try { Set-DisplayResolution -Width 1600 -Height 900 -Force; Start-Sleep 3 } catch {}
Maximiza $pb.Id
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null

# ---------- B. previa, cortar, fusao, teclas, tecla segurada, corte direto
Diz "--- B. corte"
$antes = @(NoAr).Count
Clica (AchaPorNome $pb.Id '^Plateia$' 'Text') | Out-Null; Start-Sleep 2
Confere 'tocar numa fonte NAO muda o que esta no ar (vai para a previa)' (@(NoAr).Count -eq $antes)
Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 2
Confere 'CORTAR pos a Plateia no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Plateia')
Clica (AchaPorNome $pb.Id '^Slides$' 'Text') | Out-Null; Start-Sleep 1
Clica (Botao $pb.Id '^FUSÃO$') | Out-Null; Start-Sleep 3
Confere 'FUSAO pos os Slides no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Slides')
Clica (AchaPorNome $pb.Id '^BW ESTÚDIO$' 'Text') | Out-Null
Tecla '7'; Tecla '{ENTER}'; Start-Sleep 2
Confere 'tecla 7 escolhe e Enter corta' ((@(NoAr) | Select-Object -Last 1) -eq 'Vídeo de abertura') "(no ar: $((@(NoAr) | Select-Object -Last 1)))"
# a) Enter segurado por 3 s: a tecla repete 30 vezes, como no teclado de verdade
Tecla '2'; Start-Sleep 1
$c0 = Cortes
for ($k = 0; $k -lt 30; $k++) { [BW.Teclado]::keybd_event(0x0D, 0x1C, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 100 }
[BW.Teclado]::keybd_event(0x0D, 0x1C, 2, [System.UIntPtr]::Zero); Start-Sleep 2
$feitos = (Cortes) - $c0
Confere 'Enter segurado 3 s faz 1 corte so' ($feitos -eq 1 -and (@(NoAr) | Select-Object -Last 1) -eq 'Câmera do púlpito') "($feitos corte(s); no ar: $((@(NoAr) | Select-Object -Last 1)))"
# tecla de fonte segurada: continua na mesma fonte, nada vai para o ar
$a0 = @(NoAr).Count
for ($k = 0; $k -lt 30; $k++) { [BW.Teclado]::keybd_event(0x35, 0x06, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 100 }
[BW.Teclado]::keybd_event(0x35, 0x06, 2, [System.UIntPtr]::Zero); Start-Sleep 1
Confere 'tecla 5 segurada 3 s nao poe nada no ar' (@(NoAr).Count -eq $a0)
Clica (Botao $pb.Id '^Corte direto$') | Out-Null; Start-Sleep 2
Clica (AchaPorNome $pb.Id '^Celular BW$' 'Text') | Out-Null; Start-Sleep 2
Confere 'Corte direto: tocar na fonte ja poe no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Celular BW')
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null

# ---------- B2. transmitir pede confirmacao; Ajustes; Montar cenas e o menu
Diz "--- B2. confirmacoes, Ajustes e montagem"
Clica (Botao $pb.Id '^TRANSMITIR$') | Out-Null; Start-Sleep 1
Foto 'confirmar-entrar-ao-vivo'
$t2 = TextosDaTela $pb.Id
Confere 'TRANSMITIR pergunta antes de entrar ao vivo' ([bool]($t2 -match '^Button\|Entrar ao vivo\|') -and [bool]($t2 -match '^Button\|TRANSMITIR\|'))
Start-Sleep 7
$t3 = TextosDaTela $pb.Id
Confere 'a pergunta some sozinha e NAO entra ao vivo' (-not ($t3 -match '^Button\|Entrar ao vivo\|') -and [bool]($t3 -match '^Button\|TRANSMITIR\|'))
Clica (Botao $pb.Id '^Ajustes$') | Out-Null; Start-Sleep 3
$t4 = TextosDaTela $pb.Id
Confere 'Ajustes abre as Configuracoes' ([bool]($t4 -match 'OBSBasicSettings'))
Foto 'ajustes'
Tecla '{ESC}'; Start-Sleep 2
Clica (BotaoMontar $pb.Id) | Out-Null; Start-Sleep 3
$t5 = TextosDaTela $pb.Id
Confere 'Montar cenas: o menu volta' ([bool]($t5 -match '^MenuItem\|Arquivo'))
# D3 (teste do dono, 27/12): nada que cria ou troca colecao de cenas fica ao alcance, nem na tela de montagem
$colecao = @($t5 | Where-Object { $_ -match '^MenuItem\|' -and ($_ -replace '&', '') -match 'Cole..o de cena' })
Confere 'D3: na tela de montagem NAO existe o menu Colecao de cenas' ($colecao.Count -eq 0 -and [bool](@(Registro | Where-Object { $_ -match 'menu de colecao de cenas escondido' }).Count)) "($($colecao -join ' ; '))"
$fer = AchaPorNome $pb.Id '^Ferramentas( \(.\))?$' 'MenuItem'
if (-not $fer) {
    # do pacote com o controle remoto dentro (3.8) em diante o menu Ferramentas ficou sem itens e some da barra
    Confere 'Ferramentas sem assistente, legendas, temporizador, troca automatica, scripts e gerenciador de plugins' $true '(o menu nao tem mais nenhum item e saiu da barra)'
} elseif (Clica $fer) {
    Start-Sleep 1; Foto 'montagem-menu-ferramentas'
    $itens = @(TextosDaTela $pb.Id | Where-Object { $_ -match '^MenuItem\|' -and $t5 -notcontains $_ } | ForEach-Object { ($_ -split '\|')[1] })
    Diz "  Ferramentas: $($itens -join ' / ')"
    $ruins = @($itens | Where-Object { $_ -match 'Assistente|Legendas|Temporizador|Alternador|autom.tic. de cena|Scripts|Wizard|Captions|Timer|Switcher|Gerenciador|Plugin' })
    Confere 'Ferramentas sem assistente, legendas, temporizador, troca automatica, scripts e gerenciador de plugins' ($ruins.Count -eq 0 -and $itens.Count -ge 1) "($($ruins -join ', '))"
    Tecla '{ESC}'; Tecla '{ESC}'
} else { Confere 'abrir o menu Ferramentas' $false }
Clica (AchaPorNome $pb.Id '^Cenas$' '') | Out-Null
Tecla '{F9}'; Start-Sleep 3
$t6 = TextosDaTela $pb.Id
Confere 'F9 volta para a mesa' ([bool]($t6 -match '^Button\|CORTAR\|') -and -not ($t6 -match '^MenuItem\|Arquivo'))
# ---------- B3. renomear fonte com dois cliques no nome
Diz "--- B3. renomear"
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null; Start-Sleep 1
$ar0 = @(NoAr).Count; $ct0 = Cortes
$nomeEl = PorId $pb.Id 'bwFonteNome$' | Where-Object { $_.Current.Name -eq 'Plateia' } | Select-Object -First 1
DuploClique $nomeEl
Confere 'dois cliques no nome abrem a caixa de escrever' ([bool](AchaPorNome $pb.Id '^Novo nome da fonte$' ''))
Foto 'renomear-caixa'
Tecla '^a'; Tecla 'Plateia 2'; Tecla '{ENTER}'; Start-Sleep 2
$ren = @(Registro | Where-Object { $_ -match "\[BW mesa\] fonte renomeada: 'Plateia' -> 'Plateia 2'" }).Count
Confere 'Enter guarda o nome novo (Plateia vira Plateia 2)' ($ren -eq 1 -and [bool](PorId $pb.Id 'bwFonteNome$' | Where-Object { $_.Current.Name -eq 'Plateia 2' }))
Confere 'escrever o nome nao cortou nem pos nada no ar (Enter e a tecla 2 foram para a caixa)' ((Cortes) -eq $ct0 -and @(NoAr).Count -eq $ar0)
$prev = (PorId $pb.Id 'bwPreviaNome$' | Select-Object -First 1).Current.Name
Confere 'a tecla 2 escrita no nome nao trocou a previa' ($prev -eq 'Plateia 2') "(previa: $prev)"
Foto 'renomear-depois'
$nomeEl = PorId $pb.Id 'bwFonteNome$' | Where-Object { $_.Current.Name -eq 'Slides' } | Select-Object -First 1
DuploClique $nomeEl; Tecla '^a'; Tecla 'Outro nome'; Tecla '{ESC}'; Start-Sleep 1
Confere 'Esc desiste: Slides continua Slides' ([bool](PorId $pb.Id 'bwFonteNome$' | Where-Object { $_.Current.Name -eq 'Slides' }) -and -not (Registro | Where-Object { $_ -match "renomeada: 'Slides'" }))
DuploClique $nomeEl; Tecla '^a'; Tecla 'Plateia 2'; Tecla '{ENTER}'
Confere 'nome repetido nao entra e a mesa avisa' ([bool]((TextosDaTela $pb.Id) -match 'J. existe uma fonte chamada Plateia 2') -and -not (Registro | Where-Object { $_ -match "renomeada: 'Slides'" }))
Tecla '5'; Tecla '{ENTER}'; Start-Sleep 2
Confere 'depois de renomear, as teclas voltam a cortar (5 + Enter)' ((@(NoAr) | Select-Object -Last 1) -eq 'Slides')
Clica (Botao $pb.Id '^Corte direto$') | Out-Null; Start-Sleep 2
$ar1 = @(NoAr).Count
$nomeEl = PorId $pb.Id 'bwFonteNome$' | Where-Object { $_.Current.Name -eq 'Celular BW' } | Select-Object -First 1
DuploClique $nomeEl
Confere 'no Corte direto dois cliques no nome NAO abrem a caixa (la o clique poe no ar)' (-not (AchaPorNome $pb.Id '^Novo nome da fonte$' ''))
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null
$ok = Fecha $pb
Confere 'fechou sozinho, sem travar' $ok
Registro | Set-Content "$Saida\registro-A.txt" -Encoding UTF8

# ---------- D. painel Som e tela Adicionar fonte
Diz "--- D. painel Som"
Prepara
# a camera virtual do proprio BW serve de "camera" nesta maquina, que nao tem nenhuma
$modulo = Join-Path $Bw 'data\obs-plugins\win-dshow\obs-virtualcam-module64.dll'
try { $r = Start-Process regsvr32.exe -ArgumentList '/s', "`"$modulo`"" -Wait -PassThru; Diz "  camera virtual do BW registrada para o teste: codigo $($r.ExitCode)" } catch { Diz "  camera virtual nao registrada: $($_.Exception.Message)" }
$img = Join-Path $env:TEMP 'tela de espera BW.png'
$bmp = New-Object System.Drawing.Bitmap 1280, 720; $g = [System.Drawing.Graphics]::FromImage($bmp); $g.Clear([System.Drawing.Color]::FromArgb(196, 38, 46)); $g.Dispose(); $bmp.Save($img, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
$mapa = Start-Process charmap.exe -PassThru; Start-Sleep 3
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
Maximiza $pb.Id
$t = TextosDaTela $pb.Id
$t | Set-Content "$Saida\tela-mesa-com-som.txt" -Encoding UTF8
$sons = @($t | Where-Object { $_ -match '^Button\|.+: (Ligado|Aberto|Mudo)\|' } | ForEach-Object { ($_ -split '\|')[1] })
Diz "  painel Som: $($sons -join ' / ')"
Foto 'painel-som'
Confere 'painel Som aparece com o titulo' ([bool]($t -match '^Text\|Som\|'))
if ($sons.Count -ge 1) {
    $alvo = ($sons[0] -replace ': (Ligado|Aberto|Mudo)$', '')
    Clica (Botao $pb.Id ('^' + [regex]::Escape($alvo) + ': (Ligado|Aberto)$')) | Out-Null; Start-Sleep 2
    Confere "botao deixa '$alvo' mudo" ([bool](Botao $pb.Id ('^' + [regex]::Escape($alvo) + ': Mudo$')) -and [bool](Registro | Where-Object { $_ -match "\[BW som\] '.*': mudo" }))
    Foto 'painel-som-mudo'
    Clica (Botao $pb.Id ('^' + [regex]::Escape($alvo) + ': Mudo$')) | Out-Null; Start-Sleep 2
    Confere "botao liga '$alvo' de novo" ([bool](Botao $pb.Id ('^' + [regex]::Escape($alvo) + ': (Ligado|Aberto)$')))
} else { Diz '  (esta maquina nao tem nenhuma fonte com som: botao Ligado/Mudo NAO provado aqui)' }
$m1 = MedeFontes $pb.Id
Clica (AchaPorNome $pb.Id '^Som$' 'CheckBox') | Out-Null; Start-Sleep 2
$t = TextosDaTela $pb.Id
$m2 = MedeFontes $pb.Id
Confere 'botao Som esconde o painel e os quadros ganham o espaco' (-not ($t -match '^Text\|Som\|') -and $m2.ok -and $m2.texto -ne $m1.texto) "(antes: $($m1.texto); depois: $($m2.texto))"
Clica (AchaPorNome $pb.Id '^Som$' 'CheckBox') | Out-Null; Start-Sleep 2
Confere 'botao Som mostra o painel de novo' ([bool]((TextosDaTela $pb.Id) -match '^Text\|Som\|'))
foreach ($f in $formatos) { Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$')) | Out-Null; Start-Sleep 1; $m = MedeFontes $pb.Id; Confere "com o painel Som, $f : medidas da mesa em ordem" $m.ok "($($m.texto))" }
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null

Diz "--- D2. Adicionar fonte"
function Cartoes([int]$id) { @(TextosDaTela $id | Where-Object { $_ -match '^Button\|(Adicionar (?!fonte\|)|Tirar )' } | ForEach-Object { ($_ -split '\|')[1] }) }
function Adicionadas { @(Registro | ForEach-Object { if ($_ -match "\[BW fontes\] adicionada a mesa: '([^']*)'") { $Matches[1] } }) }
function Tiradas { @(Registro | Where-Object { $_ -match '\[BW fontes\] tirada da mesa' }).Count }
$arAntes = @(NoAr).Count
Clica (Botao $pb.Id '^Adicionar fonte$') | Out-Null; Start-Sleep 4
$t = TextosDaTela $pb.Id
$t | Set-Content "$Saida\tela-adicionar-fonte.txt" -Encoding UTF8
$blocos = [bool]($t -match '\|Telas e programas\|')   # B6 (27/12): quatro blocos no lugar das tres abas
if ($blocos) { foreach ($n in 'Câmeras e placas', 'Telas e programas', 'Áudio', 'Mídia', 'Voltar para a mesa') { Confere "Adicionar fonte: '$n'" ([bool]($t -match "\|$([regex]::Escape($n))\|")) } }
else { foreach ($n in 'Câmeras e placas', 'Tela e janelas', 'Vídeos e imagens', 'Voltar para a mesa') { Confere "Adicionar fonte: botao '$n'" ([bool]($t -match "^(Radio)?Button\|$([regex]::Escape($n))\|")) } }
Confere 'Adicionar fonte: sem jogo, navegador, NDI, reuniao ou celular (ficam para depois)' (-not ($t -match 'Jogo|Navegador|NDI|Reuni.o on|Celular BW\|bwTipo'))
Foto 'adicionar-cameras'
$c = @(Cartoes $pb.Id | Where-Object { -not $blocos -or $_ -notmatch '^(Adicionar|Tirar) (Tela \d|Entrada padr|charmap)|^Tirar ' })
if ($blocos) { $c = @() }   # nos blocos, a prova da camera e a provar-b6
Diz "  cameras e placas: $($c -join ' / ')"
if ($c.Count -ge 1) {
    $nome = ($c[0] -replace '^Adicionar ', '')
    Clica (Botao $pb.Id ('^' + [regex]::Escape($c[0]) + '$')) | Out-Null; Start-Sleep 4
    Confere "camera '$nome' entrou na mesa" ((Adicionadas) -contains $nome -and [bool](Botao $pb.Id ('^Tirar ' + [regex]::Escape($nome) + '$')))
    Foto 'adicionar-camera-na-mesa'
} else { Confere 'sem camera, a tela diz isso em portugues' ([bool]($t -match 'Nenhuma câmera ou placa (de captura )?encontrada')); Diz '  (camera NAO provada nesta maquina)' }
if (-not $blocos) { Clica (Botao $pb.Id '^Tela e janelas$') | Out-Null; Start-Sleep 5 }
Foto 'adicionar-telas'
$c = @(Cartoes $pb.Id); if ($blocos) { $c = @($c | Where-Object { $_ -match '^Adicionar Tela \d' }) + @($c | Where-Object { $_ -notmatch '^Adicionar Tela \d' }) }
Diz "  tela e janelas: $($c -join ' / ')"
Confere 'Tela e janelas lista pelo menos a tela' ($c.Count -ge 1)
Confere 'a janela do proprio BW nao entra na lista' (-not ($c -match '(?i)bw.est.dio'))
Confere 'a tela aparece com nome de operador: Tela 1 (principal)' ([bool]($c -contains 'Adicionar Tela 1 (principal)')) "($($c[0]))"
Confere 'nenhum nome do sistema na lista (HyperVMonitor, .exe, colchetes)' (-not ($c -match 'Monitor:|\.exe|\['))
$nomeTela = ''
if ($c.Count -ge 1) {
    $nomeTela = ($c[0] -replace '^Adicionar ', '')
    Clica (Botao $pb.Id ('^' + [regex]::Escape($c[0]) + '$')) | Out-Null; Start-Sleep 4
    Confere "tela '$nomeTela' entrou na mesa e o botao virou Na mesa" ((Adicionadas) -contains $nomeTela -and [bool](Botao $pb.Id ('^Tirar ' + [regex]::Escape($nomeTela) + '$')))
    Foto 'adicionar-tela-na-mesa'
}
$nomeJanela = ''
$cj = @($c | Where-Object { $_ -match '(?i)^Adicionar charmap' } | Select-Object -First 1)
if ($cj.Count -ge 1) {
    $nomeJanela = ($cj[0] -replace '^Adicionar ', '')
    Clica (Botao $pb.Id ('^' + [regex]::Escape($cj[0]) + '$')) | Out-Null; Start-Sleep 4
    Confere "janela '$nomeJanela' (nome do programa) entrou na mesa" ((Adicionadas) -contains $nomeJanela)
} else { Confere 'a janela do Mapa de caracteres aparece em Tela e janelas' $false "($($c -join ' / '))" }
if (-not $blocos) { Clica (Botao $pb.Id '^Vídeos e imagens$') | Out-Null; Start-Sleep 3 }
Clica (Botao $pb.Id '^Escolher (vídeo ou imagem|arquivos) do computador$') | Out-Null; Start-Sleep 4
Foto 'adicionar-escolher-arquivo'
[System.Windows.Forms.Clipboard]::SetText($img)
Tecla '%n'; Tecla '^v'; Tecla '{ENTER}'; Start-Sleep 5
Confere 'imagem escolhida entrou na mesa' ((Adicionadas) -contains 'tela de espera BW') "(adicionadas: $((Adicionadas) -join ' / '))"
Foto 'adicionar-arquivos'
$alt = @(Todos $pb.Id | Where-Object { try { $_.Current.AutomationId -match 'bwTipo$' } catch { $false } } | ForEach-Object { [int]$_.Current.BoundingRectangle.Height })
if (-not $blocos) { Confere 'botoes de tipo com a altura do desenho (56 a 60)' ($alt.Count -eq 3 -and ($alt | Measure-Object -Minimum).Minimum -ge 54) "($($alt -join ', '))" }
$c0 = Cortes; Clica (AchaPorNome $pb.Id '^Adicionar fonte$' 'Text') | Out-Null; Tecla '{ENTER}'; Tecla '3'; Start-Sleep 1
Confere 'Enter e teclas de fonte nao fazem nada com a tela Adicionar fonte na frente' ((Cortes) -eq $c0)
Confere 'adicionar fontes nao mudou o que estava no ar' (@(NoAr).Count -eq $arAntes)
Clica (Botao $pb.Id '^Voltar para a mesa$') | Out-Null; Start-Sleep 4
$t = TextosDaTela $pb.Id
$nFontes = @($t | Where-Object { $_ -match '\|[^|]*bwFonteNome$' }).Count
$esperadas = 8 + @(Adicionadas).Count
Confere 'as fontes novas aparecem na mesa' ($nFontes -eq $esperadas -and $nFontes -gt 8) "($nFontes fontes na mesa; esperadas $esperadas)"
$ordem = @($t | Where-Object { $_ -match '\|[^|]*bwFonteNome$' } | ForEach-Object { ($_ -split '\|')[1] })
Diz "  ordem na mesa: $($ordem -join ' / ')"
Confere 'fonte nova entra no FIM: as 8 primeiras continuam com o mesmo numero' ($ordem.Count -ge 9 -and $ordem[0] -eq 'Palco aberto' -and $ordem[7] -eq 'Notebook do palco' -and $ordem[8] -eq $nomeTela -and $ordem[-1] -eq 'tela de espera BW')
Foto 'mesa-com-fontes-novas'
foreach ($f in $formatos) { Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$')) | Out-Null; Start-Sleep 1; Foto "mesa-fontes-novas-$($f -replace ' ', '-')" }
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null
if ($nomeTela) {
    # no ar: nao pode tirar
    Clica (AchaPorNome $pb.Id ('^' + [regex]::Escape($nomeTela) + '$') 'Text') | Out-Null; Start-Sleep 1
    Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 2
    Confere "a tela adicionada vai para o ar pela mesa" ((@(NoAr) | Select-Object -Last 1) -eq $nomeTela)
    Foto 'tela-adicionada-no-ar'
    $cores = CoresNoAr $pb.Id
    Confere 'captura de TELA funcionando: o quadro NO AR mostra imagem de verdade (varias cores)' ($cores -ge 6) "($cores cores em 288 pontos)"
    if ($nomeJanela) {
        Clica (AchaPorNome $pb.Id ('^' + [regex]::Escape($nomeJanela) + '$') 'Text') | Out-Null; Start-Sleep 1
        Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 3
        Foto 'janela-adicionada-no-ar'
        $coresJ = CoresNoAr $pb.Id
        Confere 'captura de JANELA funcionando: a janela do Mapa de caracteres no ar mostra imagem de verdade' ((@(NoAr) | Select-Object -Last 1) -eq $nomeJanela -and $coresJ -ge 3) "($coresJ cores em 288 pontos)"
        Clica (AchaPorNome $pb.Id ('^' + [regex]::Escape($nomeTela) + '$') 'Text') | Out-Null; Start-Sleep 1
        Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 2
    }
    $errosCap = @(Registro | Where-Object { $_ -match '(?i)(monitor.capture|duplicator|window.capture|wgc).*(fail|error)' })
    Confere 'registro sem erro de captura de tela ou de janela' ($errosCap.Count -eq 0) "($($errosCap.Count))"; $errosCap | Select-Object -First 4 | ForEach-Object { Diz "    $_" }
    Clica (Botao $pb.Id '^Adicionar fonte$') | Out-Null; Start-Sleep 3
    if (-not $blocos) { Clica (Botao $pb.Id '^Tela e janelas$') | Out-Null; Start-Sleep 5 }
    $x0 = Tiradas
    Clica (Botao $pb.Id ('^Tirar ' + [regex]::Escape($nomeTela) + '$')) | Out-Null
    Clica (Botao $pb.Id ('^Confirmar: tirar ' + [regex]::Escape($nomeTela) + '$')) | Out-Null; Start-Sleep 2
    $t = TextosDaTela $pb.Id
    Confere 'fonte NO AR nao sai da mesa nem com os dois toques, e a tela avisa' ((Tiradas) -eq $x0 -and [bool]($t -match 'está NO AR'))
    Foto 'tirar-no-ar-recusado'
    Clica (Botao $pb.Id '^Voltar para a mesa$') | Out-Null; Start-Sleep 3
    Tecla '1'; Tecla '{ENTER}'; Start-Sleep 2; Tecla '2'; Start-Sleep 1
    Clica (Botao $pb.Id '^Adicionar fonte$') | Out-Null; Start-Sleep 3
    if (-not $blocos) { Clica (Botao $pb.Id '^Tela e janelas$') | Out-Null; Start-Sleep 5 }
    if (-not $blocos) {
    Clica (Botao $pb.Id ('^Tirar ' + [regex]::Escape($nomeTela) + '$')) | Out-Null
    Foto 'tirar-pergunta'
    Confere 'o 1o toque NAO tira: o botao vira Tirar?' ((Tiradas) -eq $x0 -and [bool](Botao $pb.Id ('^Confirmar: tirar ' + [regex]::Escape($nomeTela) + '$')))
    Start-Sleep 7
    Confere 'sem o 2o toque em 5 s, volta para Na mesa e nada sai' ((Tiradas) -eq $x0 -and [bool](Botao $pb.Id ('^Tirar ' + [regex]::Escape($nomeTela) + '$')) -and -not (Botao $pb.Id '^Confirmar: tirar '))
    }
    for ($vez = 0; $vez -lt 3 -and (Tiradas) -eq $x0; $vez++) {
        Clica (Botao $pb.Id ('^Tirar ' + [regex]::Escape($nomeTela) + '$')) | Out-Null
        $cf = Botao $pb.Id ('^Confirmar: tirar ' + [regex]::Escape($nomeTela) + '$'); if ($cf) { Clica $cf | Out-Null; Start-Sleep 3 }
    }
    Start-Sleep 2; Confere 'fora do ar e da previa, a fonte sai da mesa' ((Tiradas) -eq ($x0 + 1) -and [bool](Botao $pb.Id ('^Adicionar ' + [regex]::Escape($nomeTela) + '$')))
    Clica (Botao $pb.Id '^Voltar para a mesa$') | Out-Null; Start-Sleep 3
}
$ok = Fecha $pb
Confere 'fechou sozinho depois de adicionar e tirar fontes' $ok
# abre de novo: o que foi adicionado continua na colecao
$pb = Abre $Bw 'bw-estudio.exe'; Start-Sleep 25
$t = TextosDaTela $pb.Id
Confere 'ao abrir de novo, a imagem adicionada continua na mesa' ([bool]($t -match '^Text\|tela de espera BW\|'))
$ok = Fecha $pb
Registro | Set-Content "$Saida\registro-D.txt" -Encoding UTF8
try { Start-Process regsvr32.exe -ArgumentList '/s', '/u', "`"$modulo`"" -Wait } catch {}
try { if ($mapa -and -not $mapa.HasExited) { Stop-Process -Id $mapa.Id -Force } } catch {}

# ---------- C. gravando: controle sem a mesa, mesa parada e mesa trocando de formato
foreach ($modo in 'mesa desligada', 'parado', 'trocando') {
    Diz "--- C. gravacao de 60 s, $modo"
    Prepara
    if ($modo -eq 'mesa desligada') { Add-Content (Join-Path $appBW 'user.ini') "Mesa=false`n" -Encoding UTF8 }
    $pb = Abre $Bw 'bw-estudio.exe'
    Start-Sleep 25
    Maximiza $pb.Id
    if ($modo -eq 'mesa desligada') {
        if (-not (Botao $pb.Id '^Iniciar grava..o$')) { Clica (BotaoMontar $pb.Id) | Out-Null; Start-Sleep 4 }   # o programa abre sempre na mesa: vai para a montagem pela mao
        Clica (Botao $pb.Id '^Iniciar grava..o$') | Out-Null; Start-Sleep 65
        Clica (Botao $pb.Id '^(Interromper|Parar) grava..o$') | Out-Null; Start-Sleep 2
        $s2 = AchaPorNome $pb.Id '^(Sim|Yes)$' 'Button'; if ($s2) { Clica $s2 | Out-Null }
        Start-Sleep 8
        $ok = Fecha $pb
        $p = Perdas (Registro)
        Diz "  mesa desligada (controle): quadros gravados=$($p.total); atraso de desenho=$($p.desenho); pulados na codificacao=$($p.codificacao)"
        $arq = Get-ChildItem ([Environment]::GetFolderPath('MyVideos')) -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($arq) { Remove-Item $arq.FullName -Force }
        continue
    }
    Clica (Botao $pb.Id '^GRAVAR$') | Out-Null; Start-Sleep 5
    Confere "gravacao comecou ($modo)" ([bool]((TextosDaTela $pb.Id) -match '^Button\|GRAVANDO '))
    $trocas = 0; $fim = (Get-Date).AddSeconds(60)
    while ((Get-Date) -lt $fim) {
        if ($modo -eq 'trocando') { foreach ($f in $formatos) { if (Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$'))) { $trocas++ } } } else { Start-Sleep 2 }
    }
    $cenasNoAr = @(NoAr).Count - 1
    if ($modo -eq 'trocando') {
        Foto 'gravando-e-trocando'
        Clica (Botao $pb.Id '^Lado a lado$') | Out-Null
        # b) com a pergunta aberta, a mesa continua cortando; sem resposta, some em 5 s e nao encerra
        Clica (Botao $pb.Id '^GRAVANDO ') | Out-Null; Start-Sleep 1
        Foto 'confirmar-encerrar-gravacao'
        Confere 'encerrar a gravacao pergunta dentro da mesa, em portugues' ([bool]((TextosDaTela $pb.Id) -match '^Button\|Encerrar gravação\|'))
        Clica (AchaPorNome $pb.Id '^Slides$' 'Text') | Out-Null
        Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 1
        Confere 'com a pergunta aberta da para cortar' ((@(NoAr) | Select-Object -Last 1) -eq 'Slides')
        Start-Sleep 6
        $t7 = TextosDaTela $pb.Id
        Confere 'sem resposta, a pergunta some e a gravacao continua' (-not ($t7 -match '^Button\|Encerrar gravação\|') -and [bool]($t7 -match '^Button\|GRAVANDO '))
    }
    # a pergunta some em 5 s e a leitura da tela nesta maquina e lenta: acha e clica sem esperar; se sumiu, pede de novo
    $sim = $null
    $tentativas = 0
    for ($vez = 0; $vez -lt 4 -and -not (Registro | Where-Object { $_ -match 'Recording Stop' }); $vez++) {
        $tentativas++
        $gr = Botao $pb.Id '^GRAVANDO '
        $t0 = Get-Date
        Clica $gr | Out-Null
        $achou = AchaRapido $pb.Id 'Encerrar gravação'
        if ($achou) { $sim = $achou; Clica $sim | Out-Null; Diz ("  tentativa {0}: sim clicado {1:n1} s depois da pergunta" -f $tentativas, ((Get-Date) - $t0).TotalSeconds); Start-Sleep 4 } else { Diz "  tentativa ${tentativas}: a pergunta nao foi achada a tempo"; Start-Sleep 6 }
    }
    Confere "encerrar a gravacao pede confirmacao ($modo)" ([bool]$sim)
    Start-Sleep 8
    Confere "a gravacao encerrou depois do sim ($modo)" ([bool]((TextosDaTela $pb.Id) -match '^Button\|GRAVAR\|'))
    $ok = Fecha $pb
    $reg = Registro; $reg | Set-Content "$Saida\registro-C-$modo.txt" -Encoding UTF8
    $p = Perdas $reg
    $trocasReg = @($reg | Where-Object { $_ -match '\[BW mesa\] formato \d' }).Count
    Diz "  $modo : trocas de formato pedidas=$trocas, registradas=$trocasReg; quadros gravados=$($p.total); atraso de desenho=$($p.desenho); pulados na codificacao=$($p.codificacao)"
    Confere "trocar de formato nao mudou o que estava no ar ($modo)" ($cenasNoAr -eq 0) "($cenasNoAr trocas de cena no registro)"
    $arq = Get-ChildItem ([Environment]::GetFolderPath('MyVideos')) -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
    Confere "arquivo gravado existe ($modo)" ([bool]$arq -and $arq.Length -gt 100000) "($($arq.Name), $($arq.Length) bytes)"
    if ($arq) { Remove-Item $arq.FullName -Force }
}
# ---------- E. troca de formato: quadros atrasados por troca, no jeito antigo e no jeito novo (ordem 2.8)
Diz "--- E. troca de formato: contagem por troca (maquina sem placa de video: serve para comparar, nao para aprovar)"
$somaModo = @{ 'de uma vez' = 0; 'aos poucos' = 0 }; $trocasModo = @{ 'de uma vez' = 0; 'aos poucos' = 0 }; $quadrosModo = @{ 'de uma vez' = 0; 'aos poucos' = 0 }
$nRodada = 0
foreach ($modoTroca in 'de uma vez', 'aos poucos', 'de uma vez', 'aos poucos') {
    $nRodada++
    Prepara
    if ($modoTroca -eq 'de uma vez') { Add-Content (Join-Path $appBW 'user.ini') "TrocaDeUmaVez=true`n" -Encoding UTF8 }
    $pb = Abre $Bw 'bw-estudio.exe'
    Start-Sleep 30
    Maximiza $pb.Id
    $pontos = @(foreach ($f in $formatos) { $b = Botao $pb.Id ('^' + [regex]::Escape($f) + '$'); $r = $b.Current.BoundingRectangle; , @([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) })
    for ($k = 0; $k -lt 24; $k++) {
        $pt = $pontos[($k + 1) % 4]
        [BW.Mouse]::SetCursorPos($pt[0], $pt[1]) | Out-Null; Start-Sleep -Milliseconds 100
        [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
        Start-Sleep -Milliseconds 1300
    }
    Start-Sleep 3
    if ($nRodada -eq 2) { Foto 'depois-de-24-trocas-aos-poucos' }
    $reg = Registro
    $linhas = @($reg | ForEach-Object { if ($_ -match 'troca de formato n\. (\d+) \((\d) -> (\d), (de uma vez|aos poucos)\): (\d+) quadros atrasados no desenho e (\d+) pulados na codificacao, em (\d+) quadros') { [pscustomobject]@{ n = [int]$Matches[1]; modo = $Matches[4]; atrasados = [int]$Matches[5]; pulados = [int]$Matches[6]; quadros = [int]$Matches[7] } } })
    $soma = ($linhas | Measure-Object atrasados -Sum).Sum; $qd = ($linhas | Measure-Object quadros -Sum).Sum; $pior = ($linhas | Measure-Object atrasados -Maximum).Maximum
    $somaModo[$modoTroca] += $soma; $trocasModo[$modoTroca] += $linhas.Count; $quadrosModo[$modoTroca] += $qd
    Diz ("  rodada {0} ({1}): {2} trocas no registro; {3} quadros atrasados em {4} ({5:n2} por troca; pior troca: {6}); por troca: {7}" -f $nRodada, $modoTroca, $linhas.Count, $soma, $qd, ($(if ($linhas.Count) { $soma / $linhas.Count } else { 0 })), $pior, (($linhas | ForEach-Object atrasados) -join ' '))
    Confere "o registro conta os quadros de cada troca, uma linha por troca ($modoTroca, rodada $nRodada)" ($linhas.Count -eq 24 -and -not ($linhas | Where-Object { $_.modo -ne $modoTroca }))
    $voltas = @($reg | ForEach-Object { if ($_ -match 'quadros de volta depois da troca: (\d+)') { [int]$Matches[1] } })
    if ($modoTroca -eq 'aos poucos') { Confere "aos poucos: depois de cada troca todos os quadros voltam a ser desenhados (10, ou 9 no Corte direto) (rodada $nRodada)" ($voltas.Count -ge 23 -and -not ($voltas | Where-Object { $_ -ne 9 -and $_ -ne 10 })) "($($voltas.Count) voltas: $(($voltas | Sort-Object -Unique) -join ', '))" }
    else { Confere "de uma vez: nenhum quadro e pausado (rodada $nRodada)" ($voltas.Count -eq 0) }
    $arr = @($reg | Where-Object { $_ -match 'quadros perdidos: a conta comeca agora; (\d+) quadros atrasados no arranque ficaram fora' })
    Confere "os 10 s depois de abrir ficam fora de Quadros perdidos (rodada $nRodada)" ($arr.Count -eq 1) "($(if ($arr.Count) { ($arr[0] -replace '^.*agora; ', '') }))"
    Confere "trocar de formato 24 vezes nao mudou o que estava no ar (rodada $nRodada)" (@(NoAr).Count -eq 1)
    $ok = Fecha $pb
    Confere "fechou sozinho depois das trocas (rodada $nRodada)" $ok
    Registro | Set-Content "$Saida\registro-E-$nRodada.txt" -Encoding UTF8
}
foreach ($m in 'de uma vez', 'aos poucos') { Diz ("  TOTAL {0}: {1} quadros atrasados em {2} trocas ({3:n2} por troca; {4:n3}% de {5} quadros)" -f $m, $somaModo[$m], $trocasModo[$m], ($(if ($trocasModo[$m]) { $somaModo[$m] / $trocasModo[$m] } else { 0 })), ($(if ($quadrosModo[$m]) { 100.0 * $somaModo[$m] / $quadrosModo[$m] } else { 0 })), $quadrosModo[$m]) }

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
