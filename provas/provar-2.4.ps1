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
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`n", $utf8)
}
function Botao([int]$id, [string]$padrao) { AchaPorNome $id $padrao 'Button' }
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

Diz "=== PROVA 2.4 (parte 1) em $(Get-Date -Format u) ==="
Diz "tela: $([System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Width)x$([System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Height); maquina sem placa de video"

# ---------- A. a mesa abre, mostra as fontes e os quatro formatos
Diz "--- A. mesa e formatos"
Prepara
$pb = Abre $Bw 'bw-estudio.exe'
Start-Sleep 30
$pb.Refresh()
Confere 'BW abriu com a mesa e continua aberto' (-not $pb.HasExited)
$j = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $pb.Id)))
try { $wp = $null; if ($j -and $j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.SetWindowVisualState([System.Windows.Automation.WindowVisualState]::Maximized); Start-Sleep 3 } } catch {}
$tela = TextosDaTela $pb.Id
$tela | Set-Content "$Saida\tela-mesa.txt" -Encoding UTF8
foreach ($f in $formatos + 'CORTAR', 'FUSÃO', 'GRAVAR', 'TRANSMITIR') { Confere "botao '$f' na tela" ([bool]($tela -match "^(Radio)?Button\|$([regex]::Escape($f))\|")) }
foreach ($n in 'Palco aberto', 'Plateia', 'Notebook do palco') { Confere "fonte '$n' na mesa" ([bool]($tela -match "^Text\|$([regex]::Escape($n))\|")) }
Confere 'palavras NO AR e PRÉVIA escritas (nao so a cor)' ([bool]($tela -match '^Text\|NO AR\|') -and [bool]($tela -match '^Text\|PRÉVIA\|'))
Confere 'quadros perdidos e disco a vista' ([bool]($tela -match 'Quadros perdidos') -and [bool]($tela -match 'Disco'))
$n = 0
foreach ($f in $formatos) {
    $n++
    $b = Botao $pb.Id ('^' + [regex]::Escape($f) + '$')
    if ($b -and (Clica $b)) { Start-Sleep 2; Foto "formato-$n-$($f -replace ' ', '-')" } else { Confere "abrir o formato $f" $false }
}
$b = Botao $pb.Id '^Lado a lado$'; Clica $b | Out-Null

# ---------- B. prévia, cortar, fusão, teclas e corte direto
Diz "--- B. corte"
function NoAr { @(Registro | ForEach-Object { if ($_ -match "\[BW mesa\] no ar: '([^']*)'") { $Matches[1] } }) }
$antes = @(NoAr).Count
$t = AchaPorNome $pb.Id '^Plateia$' 'Text'; Clica $t | Out-Null; Start-Sleep 2
Confere 'tocar numa fonte NAO muda o que esta no ar (vai para a previa)' (@(NoAr).Count -eq $antes)
Foto 'corte-1-plateia-na-previa'
Clica (Botao $pb.Id '^CORTAR$') | Out-Null; Start-Sleep 2
Confere 'CORTAR pos a Plateia no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Plateia')
Foto 'corte-2-plateia-no-ar'
$t = AchaPorNome $pb.Id '^Slides$' 'Text'; Clica $t | Out-Null; Start-Sleep 1
Clica (Botao $pb.Id '^FUSÃO$') | Out-Null; Start-Sleep 3
Confere 'FUSAO pos os Slides no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Slides')
Clica (AchaPorNome $pb.Id '^BW ESTÚDIO$' 'Text') | Out-Null
Tecla '7'; $a7 = @(NoAr).Count; Tecla '{ENTER}'; Start-Sleep 2
Confere 'tecla 7 escolhe e Enter corta' ((@(NoAr) | Select-Object -Last 1) -eq 'Vídeo de abertura') "(no ar: $((@(NoAr) | Select-Object -Last 1)))"
Clica (Botao $pb.Id '^Corte direto$') | Out-Null; Start-Sleep 2
$t = AchaPorNome $pb.Id '^Celular BW$' 'Text'; Clica $t | Out-Null; Start-Sleep 2
Confere 'Corte direto: tocar na fonte ja poe no ar' ((@(NoAr) | Select-Object -Last 1) -eq 'Celular BW')
Foto 'corte-3-direto-celular-no-ar'
Clica (Botao $pb.Id '^Lado a lado$') | Out-Null
$ok = Fecha $pb
Confere 'fechou sozinho, sem travar' $ok
Copy-Item (Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1).FullName "$Saida\registro-A.txt"

# ---------- C. gravando: 60 s parado (controle) e 60 s trocando de formato
foreach ($modo in 'mesa desligada', 'parado', 'trocando') {
    Diz "--- C. gravacao de 60 s, $modo"
    Prepara
    if ($modo -eq 'mesa desligada') { Add-Content (Join-Path $appBW 'user.ini') "`n[BWEstudio]`nMesa=false`n" -Encoding UTF8 }
    $pb = Abre $Bw 'bw-estudio.exe'
    Start-Sleep 25
    if ($modo -eq 'mesa desligada') {
        # controle: tela de montagem do programa, sem a mesa; grava pelo botão original
        Clica (Botao $pb.Id '^Iniciar grava..o$') | Out-Null; Start-Sleep 65
        Foto 'controle-mesa-desligada'
        Clica (Botao $pb.Id '^(Interromper|Parar) grava..o$') | Out-Null; Start-Sleep 2
        $s2 = AchaPorNome $pb.Id '^(Sim|Yes)$' 'Button'; if ($s2) { Clica $s2 | Out-Null }
        Start-Sleep 8
        $ok = Fecha $pb
        $reg = Registro; $reg | Set-Content "$Saida\registro-C-controle.txt" -Encoding UTF8
        $p = Perdas $reg
        Diz "  mesa desligada (controle): quadros gravados=$($p.total); atraso de desenho=$($p.desenho); pulados na codificacao=$($p.codificacao)"
        $arq = Get-ChildItem ([Environment]::GetFolderPath('MyVideos')) -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($arq) { Remove-Item $arq.FullName -Force }
        continue
    }
    Clica (Botao $pb.Id '^GRAVAR$') | Out-Null; Start-Sleep 5
    $gravando = [bool]((TextosDaTela $pb.Id) -match '^Button\|GRAVANDO ')
    Confere "gravacao comecou ($modo)" $gravando
    $trocas = 0; $fim = (Get-Date).AddSeconds(60)
    while ((Get-Date) -lt $fim) {
        if ($modo -eq 'trocando') {
            foreach ($f in $formatos) { $b = Botao $pb.Id ('^' + [regex]::Escape($f) + '$'); if ($b -and (Clica $b)) { $trocas++ } }
        } else { Start-Sleep 2 }
    }
    if ($modo -eq 'trocando') { Foto 'gravando-e-trocando' }
    $cenasNoAr = @(Registro | Where-Object { $_ -match "\[BW mesa\] no ar: '" }).Count - 1
    Clica (Botao $pb.Id '^GRAVANDO ') | Out-Null; Start-Sleep 2
    if ($modo -eq 'trocando') { Foto 'confirmar-encerrar-gravacao' }
    $sim = AchaPorNome $pb.Id '^(Sim|Yes)$' 'Button'
    Confere "encerrar a gravacao pede confirmacao ($modo)" ([bool]$sim)
    if ($sim) { Clica $sim | Out-Null }
    Start-Sleep 8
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
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
