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
    $e = Acha $idProcesso $nome 'Button'
    if (-not $e) { Diz "  (nao achei o botao '$nome')"; $script:semControle++; return }
    Clica $e | Out-Null
}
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
Confere 'o botao abre a janela Ajustar imagem' ([bool]$janela)
$nomes = Nomes $id
$nomes | Sort-Object -Unique | Set-Content "$Saida\nomes-da-janela.txt" -Encoding UTF8
$controles = @('Força do recorte', 'Borda suave', 'Tirar reflexo da cor', 'Zoom', 'Para os lados', 'Para cima e para baixo', 'Cortar à esquerda', 'Cortar à direita', 'Cortar em cima', 'Cortar embaixo', 'Brilho', 'Contraste', 'Saturação')
$faltam = @($controles | Where-Object { -not (Acha $id $_ 'Slider') })
Confere 'os 13 controles estao la: recorte (3), corte e zoom (7), cor (3)' ($faltam.Count -eq 0) "(faltam: $($faltam -join ', '))"
Confere 'botoes de fundo: Nao recortar, Verde, Azul' ((Tem $id 'Fundo: Não recortar') -and (Tem $id 'Fundo: Verde') -and (Tem $id 'Fundo: Azul'))
Confere 'botoes Ver antes, Voltar ao original e Aplicar no ar' ((Tem $id 'Ver antes') -and (Tem $id 'Voltar ao original') -and (Tem $id 'Aplicar no ar'))
Confere 'aviso a vista: os ajustes aparecem so aqui' (TemTexto $id 'Os ajustes aparecem só aqui')
Foto 'ajustar-aberto'

# ---------- recorte de fundo
Aperta $id 'Fundo: Verde'
Confere 'mexeu sem aplicar: o aviso muda para "ainda NAO foram para o ar"' (TemTexto $id 'ainda NÃO foram para o ar')
Foto 'ajustar-verde-sem-aplicar'
Marca 'verde escolhido, SEM aplicar'
Aperta $id 'Aplicar no ar'
Confere 'depois de aplicar, o aviso diz a hora' (TemTexto $id 'Aplicado às')
Marca 'verde aplicado'

# ---------- zoom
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
$jp = $null
if ($janela -and $janela.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$jp)) { $jp.Close() }
Start-Sleep 1
Confere 'fechar a janela nao fecha o programa' ((-not $pb.HasExited) -and -not (Acha $id 'Ajustar imagem' 'Window'))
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

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
