# Prova do item 2 do ramo proximo/depois-do-3: Ajustar imagem ganha "Encolher a borda" e "Meus ajustes".
# Maquina do GitHub, sem placa de video. O que foi para o ar e MEDIDO na gravacao: a largura e a altura do quadrado branco.
# Uso: powershell -File provar-ajustar2.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-ajustar2'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    # evento de exemplo + uma fonte como a mesa cria (cena "Cartão" com uma imagem dentro, cabendo na tela inteira)
    & python (Join-Path $pasta 'evento.py') (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json') (Join-Path $pasta 'cartao.png')
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Simple`n`n[SimpleOutput]`nRecQuality=Small`nRecFormat2=mkv`nRecEncoder=x264`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=60`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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
function Elementos([int]$idProcesso) {
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)
    return $raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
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
function Clica($e) {
    if (-not $e) { return $false }
    $r = $e.Current.BoundingRectangle
    if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null
    Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1500
    return $true
}
function Tem([int]$idProcesso, [string]$nomeExato) { return [bool](Acha $idProcesso $nomeExato) }


function Desliza([int]$idProcesso, [string]$nome, [int]$valor) {
    $e = Acha $idProcesso $nome 'Slider'
    if (-not $e) { Diz "  (nao achei o controle '$nome')"; $script:semControle++; return }
    $p = $null
    if ($e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { $p.SetValue($valor); Start-Sleep -Milliseconds 600 }
    else { Diz "  (o controle '$nome' nao aceita valor)"; $script:semControle++ }
}
function Aperta([int]$idProcesso, [string]$nome) {
    # botao que liga e desliga aparece para o leitor de tela como caixa de marcar
    $e = Acha $idProcesso $nome 'Button|CheckBox'
    if (-not $e) { Diz "  (nao achei o botao '$nome')"; $script:semControle++; return }
    Clica $e | Out-Null
}
# D4: os ajustes ficam em abas; so a aba aberta esta na tela
function Aba([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso "Aba: $nome" 'Button'; if (-not $e) { Diz "  (nao achei a aba '$nome')"; $script:semControle++; return }; Clica $e | Out-Null }
function Valor([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome 'Slider'; $p = $null; if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { return [int]$p.Current.Value }; return $null }
# cor media de um ponto da PREVIA do ajuste, lida da tela. fx e fy sao partes da imagem (0 a 1); a imagem e 16 por 9 e cabe inteira
function PontoDaPrevia([int]$idProcesso, [double]$fx, [double]$fy) {
    $e = Acha $idProcesso 'Prévia do ajuste'; if (-not $e) { return @(-1, -1, -1) }
    $r = $e.Current.BoundingRectangle
    $esc = [Math]::Min($r.Width / 16.0, $r.Height / 9.0); $lw = 16.0 * $esc; $lh = 9.0 * $esc
    $x = [int]($r.X + ($r.Width - $lw) / 2 + $lw * $fx) - 3; $y = [int]($r.Y + ($r.Height - $lh) / 2 + $lh * $fy) - 3
    $bmp = New-Object System.Drawing.Bitmap 6, 6; $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($x, $y, 0, 0, (New-Object System.Drawing.Size 6, 6)); $g.Dispose()
    $sr = 0; $sg = 0; $sb = 0
    for ($i = 0; $i -lt 6; $i++) { for ($j = 0; $j -lt 6; $j++) { $c = $bmp.GetPixel($i, $j); $sr += $c.R; $sg += $c.G; $sb += $c.B } }
    $bmp.Dispose(); return @([int]($sr / 36), [int]($sg / 36), [int]($sb / 36))
}
function Verde($c) { return ($c[1] -gt 170 -and $c[0] -lt 90 -and $c[2] -lt 90) }
function Branco($c) { return ($c[0] -gt 215 -and $c[1] -gt 215 -and $c[2] -gt 215) }
function Preto($c) { return ($c[0] -lt 30 -and $c[1] -lt 30 -and $c[2] -lt 30) }
# o xadrez da previa e feito de dois cinzas azulados (74,80,96 e 46,51,64)
function Xadrez($c) { return ($c[0] -ge 36 -and $c[0] -le 84 -and $c[1] -ge 41 -and $c[1] -le 90 -and $c[2] -ge 54 -and $c[2] -le 106 -and $c[2] -gt $c[0]) }
$script:marcas = @(); $script:semControle = 0
function Marca([string]$nome) { Start-Sleep -Milliseconds 2500; $script:marcas += , @{ nome = $nome; t = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3) }; Start-Sleep -Milliseconds 1200 }
function Quadros { $r = (Pede 'GetStats' $null).responseData; return @{ atrasados = [int]$r.renderSkippedFrames; total = [int]$r.renderTotalFrames } }
function Peso([string]$quando, $de, $ate) {
    $t = $ate.total - $de.total; $a = $ate.atrasados - $de.atrasados
    $p = if ($t -gt 0) { [math]::Round(100.0 * $a / $t, 1) } else { -1 }
    Diz "  peso no desenho, $($quando): $a quadros atrasados em $t ($p%)"
    return $p
}
function TemTexto([int]$idProcesso, [string]$pedaco) { return [bool](@(Nomes $idProcesso | Where-Object { $_ -like "*$pedaco*" }).Count) }

Diz "=== PROVA AJUSTAR 2 (Encolher a borda e Meus ajustes) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem placa de video e sem camera: a fonte e um cartao de cores; o que foi para o ar e lido na gravacao"
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import sys
import numpy as np
import av
img = np.zeros((1080, 1920, 3), dtype=np.uint8); img[:, :] = (0, 255, 0)
img[340:740, 760:1160] = (255, 255, 255)
img[390:690, 200:500] = (255, 0, 0)
img[390:690, 1420:1720] = (0, 0, 255)
img[0:200, 0:200] = (255, 255, 255)
img[880:1080, 1720:1920] = (255, 0, 255)
av.VideoFrame.from_ndarray(img, format='rgb24').to_image().save(sys.argv[1])
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'cartao.py'), $py, $utf8)
& python -m pip install --quiet pillow
& python (Join-Path $pasta 'cartao.py') (Join-Path $pasta 'cartao.png')
Confere 'cartao de cores criado' (Test-Path (Join-Path $pasta 'cartao.png'))
$py2 = @"
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
modelo = [x for x in d['sources'] if x['name'] == 'Notebook do palco'][0]
entrada = json.loads(json.dumps([x for x in d['sources'] if x['id'] == 'color_source'][0]))
entrada.update({'name': 'Cartão (entrada)', 'id': 'image_source', 'versioned_id': 'image_source', 'settings': {'file': sys.argv[3].replace('\\', '/')}})
cena = json.loads(json.dumps(modelo)); cena['name'] = 'Cartão'
item = cena['settings']['items'][0]
item.update({'name': 'Cartão (entrada)', 'bounds_type': 2, 'bounds_align': 0, 'bounds': {'x': 1280.0, 'y': 720.0}, 'pos': {'x': 0.0, 'y': 0.0}, 'align': 5})
cena['private_settings'] = {'bw_fonte_tipo': 'imagem', 'bw_fonte_chave': sys.argv[3], 'bw_fonte_entrada': 'Cartão (entrada)', 'bw_fonte_ordem': 1}
d['sources'].insert(0, entrada); d['sources'].append(cena); d['scene_order'].append({'name': 'Cartão'})
json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'evento.py'), $py2, $utf8)
function Escreve([int]$idProcesso, [string]$nome, [string]$texto) {
    $e = Acha $idProcesso $nome 'Edit'
    if (-not $e) { Diz "  (nao achei o campo '$nome')"; $script:semControle++; return }
    $p = $null
    if ($e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$p)) { $p.SetValue($texto); Start-Sleep -Milliseconds 400 }
    else { Diz "  (o campo '$nome' nao aceita texto)"; $script:semControle++ }
}
function Topo([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome 'Slider'; if ($e) { return [double]$e.Current.BoundingRectangle.Top }; return -1 }
function GuardaAjuste([int]$idProcesso, [string]$nome) {
    Aperta $idProcesso 'Salvar este ajuste'; Start-Sleep -Milliseconds 600
    Escreve $idProcesso 'Nome do ajuste' $nome
    Aperta $idProcesso 'Guardar o ajuste com este nome'; Start-Sleep -Milliseconds 800
}
function Analisa([string]$grav, [string]$arquivoDasMarcas, [string]$base) {
    [System.IO.File]::WriteAllText($arquivoDasMarcas, (@{ marcas = $script:marcas } | ConvertTo-Json -Depth 4), $utf8)
    $achada = ''
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-encolher.py') $grav $arquivoDasMarcas $base 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) }; if ($l -match 'LARGURA_BASE=([\d.]+) ALTURA_BASE=([\d.]+)') { $achada = "$($Matches[1]),$($Matches[2])" } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    } else { Confere 'gravacao existe' $false }
    return $achada
}

Prepara
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0; $script:semControle = 0; $script:marcas = @()
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Cartão' } | Out-Null
Start-Sleep 3
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'a fonte de prova (Cartão) esta no ar e na previa' ($noAr -eq 'Cartão' -and $script:recusados -eq 0) "($noAr)"
Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
Marca 'antes de tudo'

# ---------- a tela
Clica (Acha $id 'Ajustar imagem' 'Button') | Out-Null; Start-Sleep 4
Aba $id 'Chroma-key'
$tReflexo = Topo $id 'Tirar reflexo da cor'; $tEncolher = Topo $id 'Encolher a borda'; $tOpacidade = Topo $id 'Opacidade da pessoa'
Confere 'a aba Chroma-key tem o controle Encolher a borda, ENTRE Tirar reflexo da cor e Opacidade da pessoa (como no desenho)' ($tEncolher -gt $tReflexo -and $tOpacidade -gt $tEncolher -and $tReflexo -ge 0) "(alturas na tela: $tReflexo, $tEncolher, $tOpacidade)"
Confere 'Encolher a borda nasce em 0' ((Valor $id 'Encolher a borda') -eq 0) "($(Valor $id 'Encolher a borda'))"
Confere 'a parte Meus ajustes esta la, com o botao Salvar este ajuste e nenhum ajuste guardado ainda' ((TemTexto $id 'Meus ajustes') -and (Tem $id 'Salvar este ajuste') -and -not (TemTexto $id 'Meu ajuste: '))
Aperta $id 'Salvar este ajuste'; Start-Sleep 1
Confere 'sem cor de fundo escolhida, Salvar este ajuste avisa e nao guarda' ((TemTexto $id 'Escolha a cor do fundo antes de salvar') -and -not (TemTexto $id 'Meu ajuste: '))
Foto 'ajustar2-aberto'

# ---------- encolher a borda, medido no ar
Aperta $id 'Fundo: Verde'; Start-Sleep 1
Aperta $id 'Aplicar no ar'
Marca 'verde aplicado, encolher 0'
Desliza $id 'Encolher a borda' 50
Confere 'mexer em Encolher a borda sem aplicar: o aviso diz que ainda NAO foi para o ar' (TemTexto $id 'ainda NÃO foram para o ar')
Marca 'encolher 50 escolhido, SEM aplicar'
Aperta $id 'Aplicar no ar'
Marca 'encolher 50 aplicado'
Desliza $id 'Encolher a borda' 100
Aperta $id 'Aplicar no ar'
Foto 'ajustar2-encolher-100'
Marca 'encolher 100 aplicado'

# ---------- meus ajustes
GuardaAjuste $id 'Estúdio de prova'
Confere 'Salvar este ajuste pede o nome NA PROPRIA TELA (nenhuma janela nova) e cria o botao do ajuste' ((Tem $id 'Meu ajuste: Estúdio de prova') -and -not (Acha $id 'Salvar este ajuste' 'Window')) 
Confere 'o aviso diz que o ajuste foi guardado com o evento e que nada foi para o ar' (TemTexto $id 'Ajuste guardado com o evento')
Marca 'ajuste guardado (nada muda no ar)'
Aperta $id 'Voltar ao original'
Confere 'Voltar ao original zera Encolher a borda' ((Valor $id 'Encolher a borda') -eq 0) "($(Valor $id 'Encolher a borda'))"
Aperta $id 'Aplicar no ar'
Marca 'original aplicado'
Aperta $id 'Meu ajuste: Estúdio de prova'; Start-Sleep 1
Confere 'tocar no meu ajuste traz as medidas dele para a tela (Encolher 100, fundo Verde)' (((Valor $id 'Encolher a borda') -eq 100) -and (TemTexto $id 'ainda NÃO foram para o ar')) "(encolher $(Valor $id 'Encolher a borda'))"
Marca 'meu ajuste escolhido, SEM aplicar'
Aperta $id 'Aplicar no ar'
Marca 'meu ajuste aplicado'
# mesmo nome: fica o novo, nao dobra
Desliza $id 'Encolher a borda' 50
GuardaAjuste $id 'estúdio de prova'
$comONome = @(Nomes $id | Where-Object { $_ -like 'Meu ajuste: *' } | Sort-Object -Unique)
Confere 'guardar de novo com o mesmo nome troca o ajuste, nao cria outro' ($comONome.Count -eq 1) "($($comONome -join '; '))"
# limite de 8
foreach ($n in 2..8) { GuardaAjuste $id "Prova $n" }
$quantos = @(Nomes $id | Where-Object { $_ -like 'Meu ajuste: *' } | Sort-Object -Unique).Count
Confere 'cabem 8 ajustes guardados' ($quantos -eq 8) "($quantos)"
GuardaAjuste $id 'Prova 9'
$quantos9 = @(Nomes $id | Where-Object { $_ -like 'Meu ajuste: *' } | Sort-Object -Unique).Count
Confere 'o nono nao entra e a tela diz por que' ($quantos9 -eq 8 -and (TemTexto $id 'Já são 8 ajustes guardados')) "($quantos9)"
Foto 'ajustar2-meus-ajustes'
Desliza $id 'Encolher a borda' 0
Aperta $id 'Aplicar no ar'
Marca 'encolher 0 de novo'
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
Confere 'todos os controles e botoes foram achados e aceitaram o comando' ($script:semControle -eq 0) "($($script:semControle) falhas)"

$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-ajustar2.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW ajustar\] (meu|meus|o desenho)' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'registro: o desenho de encolher a borda foi montado (nenhum aviso de erro)' (@($reg | Where-Object { $_ -match 'encolher a borda nao pode ser montado' }).Count -eq 0)
Confere 'registro: 9 ajustes guardados (8 + a troca do mesmo nome) e 1 usado, sem o nome de nenhum' ((@($reg | Where-Object { $_ -match '\[BW ajustar\] meu ajuste guardado' }).Count -eq 9) -and (@($reg | Where-Object { $_ -match '\[BW ajustar\] meu ajuste \d+ usado' }).Count -eq 1) -and (@($reg | Where-Object { $_ -match 'Estúdio de prova|Prova \d' }).Count -eq 0))
$base = Analisa $grav (Join-Path $Saida 'marcas.json') ''

# ---------- guardado com o evento (o arquivo do evento e o que a exportacao do Projeto leva)
$evento = Get-Content (Join-Path $appBW 'basic\scenes\Convencao.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$lista = @($evento.modules.bw_meus_ajustes.lista)
$primeiro = $lista | Where-Object { $_.nome -ieq 'estúdio de prova' } | Select-Object -First 1
Confere 'arquivo do evento: modules/bw_meus_ajustes tem os 8, e o trocado ficou com Encolher 50 e fundo Verde' ($lista.Count -eq 8 -and $primeiro -and [int]$primeiro.encolher -eq 50 -and [int]$primeiro.fundo -eq 1) "($($lista.Count) na lista; encolher $($primeiro.encolher); fundo $($primeiro.fundo))"
$cena = $evento.sources | Where-Object { $_.name -eq 'Cartão' } | Select-Object -First 1
$filtros = @($cena.filters | ForEach-Object { $_.name })
Confere 'arquivo do evento: com Encolher em 0 o filtro de encolher NAO fica na fonte (so o recorte)' (($filtros -contains 'BW recorte de fundo') -and -not ($filtros -contains 'BW encolher a borda')) "($($filtros -join '; '))"

Diz "--- abre de novo: os meus ajustes voltam com o evento e valem no ar"
$pb = Abre; Start-Sleep 25; $id = $pb.Id
if (Liga) {
    Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Cartão' } | Out-Null; Start-Sleep 3
    Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
    Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date; $script:marcas = @()
    Marca 'aberto de novo'
    Clica (Acha $id 'Ajustar imagem' 'Button') | Out-Null; Start-Sleep 4
    Aba $id 'Chroma-key'
    $voltaram = @(Nomes $id | Where-Object { $_ -like 'Meu ajuste: *' } | Sort-Object -Unique).Count
    Confere 'aberto de novo: os 8 ajustes guardados estao na tela' ($voltaram -eq 8) "($voltaram)"
    Aperta $id 'Meu ajuste: estúdio de prova'; Start-Sleep 1
    Confere 'aberto de novo: o ajuste trocado traz Encolher 50' ((Valor $id 'Encolher a borda') -eq 50) "($(Valor $id 'Encolher a borda'))"
    Aperta $id 'Aplicar no ar'
    Marca 'aberto de novo: meu ajuste (encolher 50) aplicado'
    Aperta $id 'Voltar para a mesa'; Start-Sleep 2
    $grav = (Pede 'StopRecord' $null).responseData.outputPath
    Start-Sleep 5
    try { $script:ws.Dispose() } catch {}
    Analisa $grav (Join-Path $Saida 'marcas-2.json') $base | Out-Null
} else { Confere 'aberto de novo: controle remoto ligou' $false }
$ok = Fecha $pb; Confere 'fechou sozinho (segunda vez)' $ok
$evento = Get-Content (Join-Path $appBW 'basic\scenes\Convencao.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$cena = $evento.sources | Where-Object { $_.name -eq 'Cartão' } | Select-Object -First 1
$f = $cena.filters | Where-Object { $_.name -eq 'BW encolher a borda' } | Select-Object -First 1
$ordem = @($cena.filters | ForEach-Object { $_.name })
Confere 'arquivo do evento: com Encolher 50 o filtro fica na fonte, DEPOIS do recorte, com raio de 7,2 pontos (1% de 720 linhas)' ($f -and [math]::Abs([double]$f.settings.raio - 7.2) -lt 0.01 -and ([array]::IndexOf($ordem, 'BW encolher a borda') -gt [array]::IndexOf($ordem, 'BW recorte de fundo'))) "(raio $($f.settings.raio); ordem: $($ordem -join '; '))"

Diz "NAO PROVADO AQUI: a exportacao do Projeto levando os meus ajustes (o arquivo do evento leva; a tela de exportar e do lider); o contorno numa pessoa de verdade com cabelo (aqui e um quadrado); o peso do filtro numa placa de video (maquina sem placa)."
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
