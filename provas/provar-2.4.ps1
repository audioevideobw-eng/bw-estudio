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
foreach ($f in $formatos + 'CORTAR', 'FUSÃO', 'GRAVAR', 'TRANSMITIR', 'Montar cenas', 'Ajustes') { Confere "botao '$f' na tela" ([bool]($tela -match "^(Radio)?Button\|$([regex]::Escape($f))\|")) }
Confere 'na mesa o menu de cima some' (-not ($tela -match '^MenuItem\|(Arquivo|Editar|Ferramentas)'))
foreach ($n in 'Palco aberto', 'Plateia', 'Notebook do palco') { Confere "fonte '$n' na mesa" ([bool]($tela -match "^Text\|$([regex]::Escape($n))\|")) }
Confere 'palavras NO AR e PRÉVIA escritas (nao so a cor)' ([bool]($tela -match '^Text\|NO AR\|') -and [bool]($tela -match '^Text\|PRÉVIA\|'))
Confere 'quadros perdidos e disco a vista' ([bool]($tela -match 'Quadros perdidos') -and [bool]($tela -match 'Disco'))
foreach ($res in @(@(1600, 900), @(1366, 768))) {
    try { Set-DisplayResolution -Width $res[0] -Height $res[1] -Force; Start-Sleep 4 } catch { Diz "  resolucao $($res[0])x$($res[1]) nao aceita: $($_.Exception.Message)" }
    $real = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    Maximiza $pb.Id
    $n = 0
    foreach ($f in $formatos) {
        $n++
        if (Clica (Botao $pb.Id ('^' + [regex]::Escape($f) + '$'))) {
            Start-Sleep 2; Foto "formato-$($real.Width)x$($real.Height)-$n-$($f -replace ' ', '-')"
            $m = MedeFontes $pb.Id
            Confere "$($real.Width)x$($real.Height) $f : fontes com a mesma largura e inteiras na tela" $m.ok "($($m.texto))"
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
Clica (Botao $pb.Id '^Montar cenas$') | Out-Null; Start-Sleep 3
$t5 = TextosDaTela $pb.Id
Confere 'Montar cenas: o menu volta' ([bool]($t5 -match '^MenuItem\|Arquivo'))
$fer = AchaPorNome $pb.Id '^Ferramentas( \(.\))?$' 'MenuItem'
if (Clica $fer) {
    Start-Sleep 1; Foto 'montagem-menu-ferramentas'
    $itens = @(TextosDaTela $pb.Id | Where-Object { $_ -match '^MenuItem\|' -and $t5 -notcontains $_ } | ForEach-Object { ($_ -split '\|')[1] })
    Diz "  Ferramentas: $($itens -join ' / ')"
    $ruins = @($itens | Where-Object { $_ -match 'Assistente|Legendas|Temporizador|Alternador|autom.tic. de cena|Scripts|Wizard|Captions|Timer|Switcher' })
    Confere 'Ferramentas sem assistente, legendas, temporizador, troca automatica e scripts' ($ruins.Count -eq 0 -and $itens.Count -ge 1) "($($ruins -join ', '))"
    Tecla '{ESC}'; Tecla '{ESC}'
} else { Confere 'abrir o menu Ferramentas' $false }
Clica (AchaPorNome $pb.Id '^Cenas$' '') | Out-Null
Tecla '{F9}'; Start-Sleep 3
$t6 = TextosDaTela $pb.Id
Confere 'F9 volta para a mesa' ([bool]($t6 -match '^Button\|CORTAR\|') -and -not ($t6 -match '^MenuItem\|Arquivo'))
$ok = Fecha $pb
Confere 'fechou sozinho, sem travar' $ok
Registro | Set-Content "$Saida\registro-A.txt" -Encoding UTF8

# ---------- C. gravando: controle sem a mesa, mesa parada e mesa trocando de formato
foreach ($modo in 'mesa desligada', 'parado', 'trocando') {
    Diz "--- C. gravacao de 60 s, $modo"
    Prepara
    if ($modo -eq 'mesa desligada') { Add-Content (Join-Path $appBW 'user.ini') "`n[BWEstudio]`nMesa=false`n" -Encoding UTF8 }
    $pb = Abre $Bw 'bw-estudio.exe'
    Start-Sleep 25
    Maximiza $pb.Id
    if ($modo -eq 'mesa desligada') {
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
    Clica (Botao $pb.Id '^GRAVANDO ') | Out-Null; Start-Sleep 1
    $sim = Botao $pb.Id '^Encerrar gravação$'
    Confere "encerrar a gravacao pede confirmacao ($modo)" ([bool]$sim)
    Clica $sim | Out-Null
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
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
