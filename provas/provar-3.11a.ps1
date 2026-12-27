# Prova da tarefa 3.11a: janela Ajustar imagem. Maquina do GitHub, sem placa de video e sem camera.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao, quadro a quadro.
# Uso: powershell -File provar-3.11a.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-ajustar'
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

Diz "=== PROVA 3.11a (janela Ajustar imagem) em $(Get-Date -Format u) ==="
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

Prepara
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Cartão' } | Out-Null
Start-Sleep 3
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Cartão' } | Out-Null
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
Confere 'a fonte de prova (Cartão), criada como a mesa cria, esta no ar e na previa' ($noAr -eq 'Cartão' -and $script:recusados -eq 0) "($noAr)"

Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date
# peso: 15 s gravando com a janela FECHADA, para comparar depois com ela aberta (maquina sem placa de video: so vale a comparacao)
$q0 = Quadros; Start-Sleep 15; $q1 = Quadros
$pesoFechada = Peso 'gravando, janela Ajustar fechada' $q0 $q1
Marca 'antes de tudo'

# ---------- a janela
$botao = Acha $id 'Ajustar imagem' 'Button'
Confere 'a mesa tem o botao Ajustar imagem' ([bool]$botao)
Clica $botao | Out-Null; Start-Sleep 2
$janela = Acha $id 'Ajustar imagem' 'Window'
$pv = Acha $id 'Prévia do ajuste'; $jp0 = (Acha $id 'Voltar para a mesa' 'Button')
$topoJ = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $id)))
$dentroDaJanela = $false
if ($pv -and $topoJ) { $a = $pv.Current.BoundingRectangle; $b = $topoJ.Current.BoundingRectangle; $dentroDaJanela = ($a.Left -ge $b.Left -and $a.Right -le $b.Right -and $a.Top -ge $b.Top -and $a.Bottom -le $b.Bottom -and $a.Width -ge 300) }
Confere 'D4: o botao abre a tela Ajustar imagem DENTRO da janela da mesa (nenhuma janela nova), com a previa la dentro' ((-not $janela) -and [bool]$jp0 -and $dentroDaJanela -and -not (Tem $id 'CORTAR'))
Start-Sleep 3
Confere 'D4: a previa esta desenhando e a tela diz (Imagem em tempo real)' ((TemTexto $id 'Imagem em tempo real') -and [bool](@(Registro | Where-Object { $_ -match '\[BW ajustar\] previa: tela de video existe, \d+ x \d+, ligada; [1-9]\d* desenhos' }).Count)) "($(@(Registro | Where-Object { $_ -match '\[BW ajustar\] previa:' } | Select-Object -Last 1) -replace '^.*previa: ', ''))"
$nomes = Nomes $id
$nomes | Sort-Object -Unique | Set-Content "$Saida\nomes-da-janela.txt" -Encoding UTF8
$faltam = @()
foreach ($par in @(@('Chroma-key', @('Semelhança da cor', 'Suavidade da borda', 'Tirar reflexo da cor', 'Opacidade da pessoa')), @('Corte e zoom', @('Zoom', 'Para os lados', 'Para cima e para baixo', 'Cortar à esquerda', 'Cortar à direita', 'Cortar em cima', 'Cortar embaixo')), @('Cor', @('Brilho', 'Contraste', 'Saturação')))) {
    Aba $id $par[0]
    $faltam += @($par[1] | Where-Object { -not (Acha $id $_ 'Slider') })
}
Confere 'os 14 controles estao la, em tres abas: chroma-key (4), corte e zoom (7), cor (3)' ($faltam.Count -eq 0) "(faltam: $($faltam -join ', '))"
Aba $id 'Chroma-key'
Confere 'botoes de fundo: Nao recortar, Verde, Azul, Vermelho, e o Conta-gotas' ((Tem $id 'Fundo: Não recortar') -and (Tem $id 'Fundo: Verde') -and (Tem $id 'Fundo: Azul') -and (Tem $id 'Fundo: Vermelho') -and (Tem $id 'Conta-gotas'))
Confere 'niveis do recorte: Leve, Medio, Agressivo, Manual' ((Tem $id 'Nível: Leve') -and (Tem $id 'Nível: Médio') -and (Tem $id 'Nível: Agressivo') -and (Tem $id 'Nível: Manual'))
Confere 'Ver: Imagem e Mascara; fundo da previa: Xadrez, Preto, Branco' ((Tem $id 'Ver: Imagem') -and (Tem $id 'Ver: Máscara') -and (Tem $id 'Fundo da prévia: Xadrez') -and (Tem $id 'Fundo da prévia: Preto') -and (Tem $id 'Fundo da prévia: Branco'))
Confere 'botoes Ver antes, Voltar ao original, Aplicar no ar e Voltar para a mesa' ((Tem $id 'Ver antes') -and (Tem $id 'Voltar ao original') -and (Tem $id 'Aplicar no ar') -and (Tem $id 'Voltar para a mesa'))
Confere 'aviso a vista: os ajustes aparecem so aqui' (TemTexto $id 'Os ajustes aparecem só aqui')
$c0 = PontoDaPrevia $id 0.5 0.12; $c1 = PontoDaPrevia $id 0.5 0.5
Confere 'a previa mostra a fonte: verde no alto, branco no meio (lido da tela)' ((Verde $c0) -and (Branco $c1)) "(alto $($c0 -join ','); meio $($c1 -join ','))"
Foto 'ajustar-aberto'

# ---------- recorte de fundo
Aperta $id 'Fundo: Verde'
Confere 'mexeu sem aplicar: o aviso muda para "ainda NAO foram para o ar"' (TemTexto $id 'ainda NÃO foram para o ar')
Start-Sleep 1
# 3.15: o que a previa mostra com o recorte (lido da tela): xadrez, branco, preto e a mascara
$cx = PontoDaPrevia $id 0.5 0.12; $cm = PontoDaPrevia $id 0.5 0.5
Confere '3.15: com o verde recortado, a previa mostra o XADREZ onde era verde e a pessoa (branco) continua' ((Xadrez $cx) -and (Branco $cm)) "(onde era verde $($cx -join ','); meio $($cm -join ','))"
Foto 'ajustar-verde-sem-aplicar'
Aperta $id 'Fundo da prévia: Branco'; Start-Sleep 1; $cb = PontoDaPrevia $id 0.5 0.12
Aperta $id 'Fundo da prévia: Preto'; Start-Sleep 1; $cp = PontoDaPrevia $id 0.5 0.12
Confere '3.15: fundo da previa Branco e Preto aparecem onde o verde saiu' ((Branco $cb) -and (Preto $cp)) "(branco $($cb -join ','); preto $($cp -join ','))"
Aperta $id 'Ver: Máscara'; Start-Sleep 1
$m0 = PontoDaPrevia $id 0.5 0.12; $m1 = PontoDaPrevia $id 0.5 0.5; $m2 = PontoDaPrevia $id 0.18 0.5
Confere '3.15: Mascara em preto e branco: preto onde o verde sai, branco no que fica (quadrado branco e quadrado vermelho)' ((Preto $m0) -and (Branco $m1) -and (Branco $m2)) "(verde $($m0 -join ','); branco $($m1 -join ','); vermelho $($m2 -join ','))"
Foto 'ajustar-mascara'
Aperta $id 'Ver antes'; Start-Sleep 1; $ma = PontoDaPrevia $id 0.5 0.12
Confere '3.15: Ver antes com a mascara: nada recortado, tudo branco' (Branco $ma) "($($ma -join ','))"
Aperta $id 'Ver antes'; Start-Sleep 1
# vermelho e conta-gotas, ainda na mascara
Aperta $id 'Fundo: Vermelho'; Start-Sleep 1
$v0 = PontoDaPrevia $id 0.18 0.5; $v1 = PontoDaPrevia $id 0.5 0.12
Confere '3.15: Vermelho: o quadrado vermelho sai (preto na mascara) e o verde fica (branco)' ((Preto $v0) -and (Branco $v1)) "(vermelho $($v0 -join ','); verde $($v1 -join ','))"
Aperta $id 'Conta-gotas'
$pvE = Acha $id 'Prévia do ajuste'; $rp = $pvE.Current.BoundingRectangle
$escP = [Math]::Min($rp.Width / 16.0, $rp.Height / 9.0)
[BW.Mouse]::SetCursorPos([int]($rp.X + ($rp.Width - 16.0 * $escP) / 2 + 16.0 * $escP * 0.818), [int]($rp.Y + ($rp.Height - 9.0 * $escP) / 2 + 9.0 * $escP * 0.5)) | Out-Null; Start-Sleep -Milliseconds 300
[BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep 2
$pega = "$(@(Registro | Where-Object { $_ -match 'conta-gotas: cor #' } | Select-Object -Last 1))"
$corOk = $false
if ($pega -match 'cor #([0-9A-F]{2})([0-9A-F]{2})([0-9A-F]{2})') { $corOk = ([Convert]::ToInt32($Matches[1], 16) -lt 40 -and [Convert]::ToInt32($Matches[2], 16) -lt 40 -and [Convert]::ToInt32($Matches[3], 16) -gt 215) }
Confere '3.15: Conta-gotas: tocar no quadrado azul pega o azul da imagem (ate 40 de diferenca por cor)' $corOk "($($pega -replace '^.*conta-gotas: ', ''))"
$g0 = PontoDaPrevia $id 0.818 0.5; $g1 = PontoDaPrevia $id 0.5 0.12
Confere '3.15: com a cor pega, o quadrado azul sai (preto na mascara) e o verde fica (branco)' ((Preto $g0) -and (Branco $g1)) "(azul $($g0 -join ','); verde $($g1 -join ','))"
Aperta $id 'Nível: Agressivo'; $nA = Valor $id 'Semelhança da cor'
Aperta $id 'Nível: Leve'; $nL = Valor $id 'Semelhança da cor'
Confere '3.15: os niveis prontos mudam as medidas (Agressivo 44, Leve 30 de semelhanca)' ($nA -eq 44 -and $nL -eq 30) "(agressivo $nA; leve $nL)"
Aperta $id 'Nível: Médio'
Aperta $id 'Ver: Imagem'; Aperta $id 'Fundo da prévia: Xadrez'
Aperta $id 'Fundo: Verde'; Start-Sleep 1
Marca 'verde escolhido, SEM aplicar'
Aperta $id 'Aplicar no ar'
Confere 'depois de aplicar, o aviso diz a hora' (TemTexto $id 'Aplicado às')
Marca 'verde aplicado'

# ---------- zoom
Aba $id 'Corte e zoom'
Desliza $id 'Zoom' 200
Marca 'zoom 200 escolhido, SEM aplicar'
Aperta $id 'Aplicar no ar'
Marca 'zoom 200 aplicado'
Desliza $id 'Para os lados' -100
Aperta $id 'Aplicar no ar'
Foto 'ajustar-zoom-esquerda'
Marca 'zoom para a esquerda aplicado'

# ---------- voltar ao original
Aperta $id 'Voltar ao original'
Marca 'voltar ao original, SEM aplicar'
Aperta $id 'Aplicar no ar'
Marca 'original aplicado'

# ---------- so cor, 20 vezes, numa imagem com verde: o verde nao pode faltar no ar em NENHUM quadro (gravacao a 60)
Aba $id 'Cor'
$script:faixas = @()
$de = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3)
for ($k = 0; $k -lt 20; $k++) {
    Desliza $id 'Saturação' -30; Aperta $id 'Aplicar no ar'
    Desliza $id 'Saturação' 0; Aperta $id 'Aplicar no ar'
}
Start-Sleep 2
$script:faixas += , @{ nome = 'aplicar so cor 40 vezes (20 ligando e 20 tirando) numa imagem com verde'; de = $de; ate = [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3) }

# ---------- cor
Desliza $id 'Saturação' -100
Aperta $id 'Aplicar no ar'
Marca 'sem cor aplicado'

# ---------- corte
Desliza $id 'Saturação' 0
Aba $id 'Corte e zoom'
Desliza $id 'Cortar à esquerda' 40
Aperta $id 'Aplicar no ar'
Foto 'ajustar-corte'
Marca 'corte de 40% a esquerda aplicado'

# peso com a janela ABERTA e parada: 15 s
$q2 = Quadros; Start-Sleep 15; $q3 = Quadros
$pesoAberta = Peso 'gravando, janela Ajustar aberta' $q2 $q3
Diz "  (so informa: esta maquina desenha sem placa de video. O que conta e medir no PC do dono.)"

# ---------- fechar sem aplicar descarta
Desliza $id 'Zoom' 300
Aperta $id 'Voltar para a mesa'
Start-Sleep 2
Confere 'Voltar para a mesa fecha a tela e a mesa volta (o programa continua aberto)' ((-not $pb.HasExited) -and (Tem $id 'CORTAR') -and -not (Tem $id 'Prévia do ajuste'))
Marca 'zoom 300 escolhido e janela fechada SEM aplicar'
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentProgramScene' @{ sceneName = 'Cartão' } | Out-Null
Marca 'depois de cortar para outra cena e voltar'
Confere 'todos os controles e botoes foram achados e aceitaram o comando' ($script:semControle -eq 0) "($($script:semControle) falhas)"

$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 5
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-ajustar.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW ajustar\]' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'registro: 46 aplicacoes (6 dos passos e 40 de so cor), todas com a fonte no ar' (@($reg | Where-Object { $_ -match '\[BW ajustar\] .*ajustes aplicados; a fonte esta no ar' }).Count -eq 46)
$pesos = @($reg | ForEach-Object { if ($_ -match '\[BW ajustar\] aplicacao n\. (\d+): (\d+) quadros atrasados no desenho e (\d+) pulados na codificacao, em (\d+) quadros') { [pscustomobject]@{ n = [int]$Matches[1]; atrasados = [int]$Matches[2]; pulados = [int]$Matches[3]; quadros = [int]$Matches[4] } } })
Confere 'registro: cada aplicacao anota os quadros atrasados no segundo seguinte' ($pesos.Count -eq 46) "($($pesos.Count) linhas)"
if ($pesos.Count) {
    $primeira = $pesos | Where-Object { $_.n -eq 1 } | Select-Object -First 1
    Diz ("  quadros atrasados no segundo depois de aplicar: 1a aplicacao (cria o filtro) {0} de {1}; soma das 46: {2} de {3}; pior: {4}" -f $primeira.atrasados, $primeira.quadros, ($pesos | Measure-Object atrasados -Sum).Sum, ($pesos | Measure-Object quadros -Sum).Sum, ($pesos | Measure-Object atrasados -Maximum).Maximum)
}
Confere 'registro: fechar sem aplicar descartou' (@($reg | Where-Object { $_ -match '\[BW ajustar\] janela fechada com ajustes que nao foram para o ar: descartados' }).Count -eq 1)
$mj = Join-Path $Saida 'marcas.json'
[System.IO.File]::WriteAllText($mj, (@{ marcas = $script:marcas; faixas = $script:faixas } | ConvertTo-Json -Depth 4), $utf8)
if ($grav -and (Test-Path $grav)) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-ajustar.py') $grav $mj 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    Remove-Item $grav -Force -ErrorAction SilentlyContinue
} else { Confere 'gravacao existe' $false }

# ---------- salvo com o evento
Diz "--- abre de novo: o ajuste aplicado ficou salvo com o evento"
$pb = Abre; Start-Sleep 25
if (Liga) {
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Cartão' } | Out-Null; Start-Sleep 3
    Pede 'StartRecord' $null | Out-Null; $script:t0 = Get-Date; $script:marcas = @()
    Marca 'programa aberto de novo'
    $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 5
    try { $script:ws.Dispose() } catch {}
    $mj2 = Join-Path $Saida 'marcas-2.json'
    [System.IO.File]::WriteAllText($mj2, (@{ marcas = $script:marcas } | ConvertTo-Json -Depth 4), $utf8)
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-ajustar.py') $grav $mj2 2>&1
        foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    } else { Confere 'gravacao existe (segunda abertura)' $false }
} else { Confere 'controle remoto ligou (segunda abertura)' $false }
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

# D4: a mesma tela com a escala do Windows em 125% (o PC do dono usa 125%)
Diz "--- D4: Ajustar imagem com a tela em 125%"
$env:QT_SCALE_FACTOR = '1.25'
$pb = Abre; Start-Sleep 25; $id = $pb.Id
$env:QT_SCALE_FACTOR = $null
$b125 = Acha $id 'Ajustar imagem' 'Button'
Clica $b125 | Out-Null; Start-Sleep 5
Confere '125%: a tela abre dentro da janela e a previa desenha (Imagem em tempo real)' ((Tem $id 'Voltar para a mesa') -and (TemTexto $id 'Imagem em tempo real'))
$e0 = PontoDaPrevia $id 0.5 0.12; $e1 = PontoDaPrevia $id 0.5 0.5
Diz "  (antes de zerar: alto $($e0 -join ','); meio $($e1 -join ','))"
Aperta $id 'Voltar ao original'; Start-Sleep 1
$e0 = PontoDaPrevia $id 0.5 0.12; $e1 = PontoDaPrevia $id 0.5 0.5
Confere '125%: a previa mostra a fonte no lugar certo (verde no alto, branco no meio, lido da tela)' ((Verde $e0) -and (Branco $e1)) "(alto $($e0 -join ','); meio $($e1 -join ','))"
Aba $id 'Chroma-key'; Aperta $id 'Fundo: Verde'; Start-Sleep 1
$e2 = PontoDaPrevia $id 0.5 0.12
Confere '125%: recortar o verde mostra o xadrez na previa' (Xadrez $e2) "($($e2 -join ','))"
Foto 'ajustar-125'
Aperta $id 'Voltar para a mesa'; Start-Sleep 2
$ok = Fecha $pb; Confere 'fechou sozinho (125%)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
