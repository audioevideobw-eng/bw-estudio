# Prova da tarefa 2.3: tema (cores, letras e botões). Tira as fotos para pôr ao lado do desenho aprovado.
# Uso: powershell -File provar-2.3.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
function MedeFontes([int]$id) {
    $jan = (Janela $id).Current.BoundingRectangle
    $r = @(Todos $id | Where-Object { try { $_.Current.AutomationId -match 'bwFonteNome$' } catch { $false } } | ForEach-Object { $_.Current.BoundingRectangle })
    if ($r.Count -eq 0) { return @{ n = 0; texto = 'nenhuma fonte achada' ; ok = $false } }
    $larg = @($r | ForEach-Object { [int]$_.Width }); $baixo = [int](($r | ForEach-Object { $_.Bottom } | Measure-Object -Maximum).Maximum)
    $dif = ($larg | Measure-Object -Maximum).Maximum - ($larg | Measure-Object -Minimum).Minimum
    $dentro = ($baixo -le [int]$jan.Bottom) -and (($r | ForEach-Object { $_.Right } | Measure-Object -Maximum).Maximum -le $jan.Right)
    return @{ n = $r.Count; ok = ($r.Count -eq 8 -and $dif -le 4 -and $dentro); texto = "8 fontes=$($r.Count -eq 8), larguras de $(($larg | Measure-Object -Minimum).Minimum) a $(($larg | Measure-Object -Maximum).Maximum) px, base das fontes em $baixo de $([int]$jan.Bottom)" }
}
function NoAr { @(Registro | ForEach-Object { if ($_ -match "\[BW mesa\] no ar: '([^']*)'") { $Matches[1] } }) }
function Cortes { @(Registro | Where-Object { $_ -match '\[BW mesa\] corte pedido' }).Count }

Diz "=== PROVA 2.3 em $(Get-Date -Format u) ==="
Prepara
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
$pb.Refresh()
Confere 'BW abriu e continua aberto' (-not $pb.HasExited)
Diz "  tela: $([BW.Mouse]::GetSystemMetrics(0))x$([BW.Mouse]::GetSystemMetrics(1))"
Maximiza $pb.Id
$ini = Get-Content (Join-Path $appBW 'user.ini') -Raw -Encoding UTF8
Diz "  tema guardado: $(([regex]::Match($ini, 'Theme=.*')).Value)"
$reg = Registro
Confere 'nenhum tema falhou ao carregar' (-not ($reg | Where-Object { $_ -match 'Loading theme .* failed|theme.*error' }))
$reg | Where-Object { $_ -match '(?i)theme|font' } | Select-Object -First 8 | ForEach-Object { Diz "    registro: $_" }
$n = 0
foreach ($f in $formatos) { $n++; if (Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$'))) { Start-Sleep 2; Foto "mesa-$n-$($f -replace ' ', '-')" } }
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null
Clica (Botao $pb.Id '^Adicionar fonte$') | Out-Null; Start-Sleep 4
if (Botao $pb.Id '^Tela e janelas$') { Clica (Botao $pb.Id '^Tela e janelas$') | Out-Null; Start-Sleep 5 }; Foto 'adicionar-fonte'
Clica (Botao $pb.Id '^Voltar para a mesa$') | Out-Null; Start-Sleep 3
Clica (Botao $pb.Id '^Ajustes$') | Out-Null; Start-Sleep 4; Foto 'configuracoes'
$ap = AchaPorNome $pb.Id '^Apar.ncia$' ''
if (Clica $ap) { Start-Sleep 3; Foto 'configuracoes-aparencia'; $t = TextosDaTela $pb.Id; $t | Set-Content "$Saida\tela-aparencia.txt" -Encoding UTF8; Confere 'tema BW Estudio aparece em Aparencia' ([bool]($t -match 'BW Est.dio')) }
Tecla '{ESC}'; Start-Sleep 2
Clica (BotaoMontar $pb.Id) | Out-Null; Start-Sleep 4; Foto 'montagem'
$aj = AchaPorNome $pb.Id '^Ajuda( \(.\))?$' 'MenuItem'
if (Clica $aj) { Start-Sleep 1; $so = AchaPorNome $pb.Id '^Sobre( \(.\))?$' 'MenuItem'; if (Clica $so) { Start-Sleep 3; Foto 'sobre'; Tecla '{ESC}' } }
Tecla '{F9}'; Start-Sleep 3
try { Set-DisplayResolution -Width 1366 -Height 768 -Force; Start-Sleep 4 } catch { Diz "  1366x768 nao aceita: $($_.Exception.Message)" }
Maximiza $pb.Id; Start-Sleep 2; Foto 'mesa-em-1366x768'
try { Set-DisplayResolution -Width 1920 -Height 1080 -Force; Start-Sleep 4 } catch { Diz "  1920x1080 nao aceita: $($_.Exception.Message)" }
Maximiza $pb.Id; Start-Sleep 2; Diz "  tela: $([BW.Mouse]::GetSystemMetrics(0))x$([BW.Mouse]::GetSystemMetrics(1))"; Foto 'mesa-em-1920x1080'
$ok = Fecha $pb
Confere 'fechou sozinho' $ok
Registro | Set-Content "$Saida\registro.txt" -Encoding UTF8
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
