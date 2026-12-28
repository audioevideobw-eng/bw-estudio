# Item L (decisao do dono, 28/12 08h35): a CAMERA VIRTUAL tem imagem propria (PROGRAMA, PREVIA ou uma fonte), escolhida e ligada nas Rotas de video.
# Le a camera por OUTRO programa (OpenCV, pelo DirectShow) e confere a cor da imagem escolhida com OUTRA imagem no ar.
# A camera e registrada SO nesta maquina do GitHub (regsvr32 do modulo que vem no pacote). Nada disso no PC do dono.
# Uso: powershell -File provar-camera-virtual.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-painel'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara([string]$saidas, [bool]$eventoAntigo = $false) {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    # evento de exemplo; no "antigo", a Mesa de som ja vem marcada e com a Sala ligada (salvo antes de a trava existir)
    & python (Join-Path $pasta 'evento.py') (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json') $(if ($eventoAntigo) { 'antigo' } else { 'novo' })
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n$saidas", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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

function Cursor([int]$idp, [string]$nome) { return (Acha $idp $nome 'Slider') }
function PoeCursor([int]$idp, [string]$nome, [int]$valor) {
    $e = Cursor $idp $nome; $p = $null
    if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { $p.SetValue($valor); Start-Sleep -Milliseconds 500; return $true }
    Diz "  (nao achei o cursor '$nome')"; $script:semControle++; return $false
}
function Aperta([int]$idp, [string]$nome) { $e = Acha $idp $nome; if (-not $e) { Diz "  (nao achei '$nome')"; $script:semControle++; return }; Clica $e | Out-Null }
function Escolhe([int]$idp, [string]$fonte) { foreach ($e in (Elementos $idp)) { try { if ($e.Current.Name -like "Input de som: $fonte*") { Clica $e | Out-Null; return } } catch {} }; Diz "  (nao achei a fonte '$fonte')"; $script:semControle++ }
function Frase([int]$idp, [string]$pedaco) { return [bool](@(Nomes $idp | Where-Object { $_ -like "*$pedaco*" }).Count) }
function Foto([string]$nome) {
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h)); $bmp.Save((Join-Path $Saida "$nome.jpg"), [System.Drawing.Imaging.ImageFormat]::Jpeg) }
    catch { Diz "  (foto $nome falhou: $($_.Exception.Message))" }
    finally { $g.Dispose(); $bmp.Dispose() }
}
function Analisa($argumentos) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-somrotas.py') @argumentos 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    if (-not (@($saidaPy | Where-Object { "$_" -match '^\[(PASSOU|FALHOU)\]' }).Count)) { Confere "a analise ($($argumentos[0])) terminou" $false }
}
$script:semControle = 0

Diz "=== PROVA da tela SOM E ROTAS (3.14 no desenho) em $(Get-Date -Format u) ==="
Diz "=== PROVA NOITE SOM (A nomes, B Mistura, C Reuniao, I Ajustes, K Rotas de video) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som e com uma tela so: Fone e Telao saem para arquivos de bancada; um canto da tela faz as vezes de saida de video"
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0)):
    t = np.arange(48000 * 240) / 48000.0
    x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'tons.py'), $py, $utf8)
& python (Join-Path $pasta 'tons.py') $pasta
$py2 = @"
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'evento.py'), $py2, $utf8)
$arqFone = Join-Path $pasta 'fone.f32'; $arqTelao = Join-Path $pasta 'telao.f32'
Remove-Item $arqFone, $arqTelao -Force -ErrorAction SilentlyContinue
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'
$idTelao = "arquivo:$($arqTelao -replace '\\','/')"
$saidas = "SaidasDeBancada=true`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`nSaidaTelao=$idTelao`nSaidaSala=$naoExiste`nTelaDeBancada=40,40,480,270`n"
function Ini([string]$chave) { $l = @(Get-Content (Join-Path $appBW 'user.ini') -Encoding UTF8 | Where-Object { $_ -like "$chave=*" }); if ($l.Count) { return ($l[-1] -replace "^$chave=", '') }; return '(nao tem)' }
function Perfil([string]$chave) { $l = @(Get-Content (Join-Path $appBW 'basic\profiles\Rotas\basic.ini') -Encoding UTF8 | Where-Object { $_ -like "$chave=*" }); if ($l.Count) { return ($l[-1] -replace "^$chave=", '') }; return '(nao tem)' }
function Espera([scriptblock]$ate, [int]$segundos = 6) { for ($i = 0; $i -lt $segundos * 2; $i++) { if (& $ate) { return $true }; Start-Sleep -Milliseconds 500 }; return $false }
# Na maquina de teste a fila da mesa fica estreita e os botoes moram nos menus Som e Saidas (funcao DaFila do lider,
# com o nome do item do menu a parte: o botao "Mistura da gravação" aparece no menu como "Mistura").
function DaFila([string]$nome, [string]$grupo, [string[]]$noMenu = @()) {
    $m = Acha $id 'Ajustes' 'Button'; if (-not $m) { Diz "  (sem o botao Ajustes)"; $script:semControle++; return }
    Clica $m 900 | Out-Null
    foreach ($um in (@($nome) + $noMenu)) { $b = Acha $id $um 'Button'; if ($b -and $b.Current.BoundingRectangle.Width -gt 2) { Clica $b | Out-Null; return } }
    Diz "  (sem '$nome' no painel Ajustes)"; $script:semControle++; [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
}
# este texto esta no painel Ajustes (ou, a vista, na linha de cima)?
function NaFila([string]$texto, [string]$grupo) {
    $b = Acha $id $texto 'Button'; if ($b -and $b.Current.BoundingRectangle.Width -gt 2) { return $true }
    $m = Acha $id 'Ajustes' 'Button'; if (-not $m) { return $false }
    Clica $m 900 | Out-Null; $b = Acha $id $texto 'Button'; $tem = [bool]($b -and $b.Current.BoundingRectangle.Width -gt 2); [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1; return $tem
}
# fecha a janela solta pelo X dela (o rato e de verdade: janela aberta por cima da mesa rouba o clique do que esta embaixo)
function FechaJanela([string]$titulo) {
    $j = Acha $id $titulo 'Window'; $wp = $null
    try { if ($j -and $j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.Close(); Start-Sleep 1; return $true } } catch {}
    return $false
}
# UM pedido de fechar, como quem aperta o X da mesa. Se nao fechar em 25 s, diz o que estava aberto antes de encerrar a forca.
function FechaDizendo($p, [string]$foto) {
    $p.Refresh(); $p.CloseMainWindow() | Out-Null
    if ($p.WaitForExit(25000)) { return $true }
    $p.Refresh(); Diz "  NAO FECHOU em 25 s. Janela principal para o Windows: '$($p.MainWindowTitle)'. Janelas do programa agora:"
    foreach ($e in (Elementos $p.Id)) {
        try {
            if ($e.Current.ControlType.ProgrammaticName -match 'Window|Menu$') {
                $wp = $null; $modal = '?'
                if ($e.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $modal = "$($wp.Current.IsModal)" }
                Diz ("    {0} '{1}' (classe {2}; habilitada {3}; modal {4})" -f $e.Current.ControlType.ProgrammaticName, $e.Current.Name, $e.Current.ClassName, $e.Current.IsEnabled, $modal)
            }
        } catch {}
    }
    Foto $foto
    $ult = @(Registro | Select-Object -Last 6); $ult | ForEach-Object { Diz ("    registro: " + ($_ -replace '^[\d:.]+ ', '')) }
    try { Stop-Process -Id $p.Id -Force } catch {}; return $false
}
# vira um botao de marcar pelo proprio controle (sem rato): serve para o que esta fora da vista numa lista que rola
function Vira([int]$idp, [string]$nome) {
    $e = Acha $idp $nome; if (-not $e) { Diz "  (nao achei '$nome')"; $script:semControle++; return }
    $p = $null
    if ($e.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$p)) { $p.Toggle() }
    elseif ($e.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$p)) { $p.Invoke() }
    else { Diz "  ('$nome' nao aceita o comando)"; $script:semControle++; return }
    Start-Sleep -Milliseconds 1500
}
function Maximiza([string]$titulo) {
    $j = Acha $id $titulo 'Window'; $wp = $null
    try { if ($j -and $j.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$wp)) { $wp.SetWindowVisualState([System.Windows.Automation.WindowVisualState]::Maximized); Start-Sleep 2 } } catch {}
}
function Seis([string]$fonte, [int[]]$ligadas) { $t = @{}; foreach ($n in 1..6) { $t["$n"] = ($ligadas -contains $n) }; Pede 'SetInputAudioTracks' @{ inputName = $fonte; inputAudioTracks = $t } | Out-Null }

Diz "=== ITEM L: camera virtual com imagem propria, em $(Get-Date -Format u) ==="
$cores = @{}; (Get-Content (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') -Raw -Encoding UTF8 | ConvertFrom-Json).sources | Where-Object { $_.id -eq 'color_source' } | ForEach-Object { $c = [uint32]$_.settings.color; $cores[$_.name] = @([int]($c -band 255), [int](($c -shr 8) -band 255), [int](($c -shr 16) -band 255)) }
$cenaCor = @{ 'Palco aberto' = 'Cor 1'; 'Câmera do púlpito' = 'Cor 2'; 'Plateia' = 'Cor 3'; 'Celular BW' = 'Cor 4'; 'Slides' = 'Cor 5'; 'Reunião Teams' = 'Cor 6'; 'Vídeo de abertura' = 'Cor 7'; 'Notebook do palco' = 'Cor 8' }
$ler = @"
import sys, time, os
os.environ['OPENCV_LOG_LEVEL'] = 'OFF'
def diz(q, n, como):
    h, w = q.shape[:2]
    m = q[h // 4:3 * h // 4, w // 4:3 * w // 4].reshape(-1, 3).mean(axis=0)
    d = q.reshape(-1, 3).std(axis=0).max()
    print('COR %d %d %d %dx%d quadros=%d variacao=%.1f pelo %s' % (m[0], m[1], m[2], w, h, n, d, como))
erros = []
quem = sys.argv[1]
try:
    if quem != 'av': raise RuntimeError('pulado')
    import av
    c = av.open('video=BW Estudio Camera', format='dshow', options={'rtbufsize': '64M'})
    q = None; n = 0; t0 = time.time()
    for f in c.decode(video=0):
        q = f.to_ndarray(format='rgb24'); n += 1
        if n >= 30 or time.time() - t0 > 6: break
    c.close()
    if q is not None:
        diz(q, n, 'ffmpeg (DirectShow)'); sys.exit(0)
    erros.append('ffmpeg: sem quadro')
except Exception as e:
    erros.append('ffmpeg: %s' % str(e)[:120])
try:
    if quem != 'cv': raise RuntimeError('pulado')
    import cv2
    for i in (0, 1):
        cap = cv2.VideoCapture(i, cv2.CAP_DSHOW)
        if not cap.isOpened(): erros.append('opencv %d: nao abriu' % i); continue
        q = None; n = 0; t0 = time.time()
        while time.time() - t0 < 6 and n < 45:
            ok, f = cap.read()
            if ok and f is not None: q = f; n += 1
        cap.release()
        if q is not None:
            diz(q[:, :, ::-1], n, 'OpenCV (DirectShow)'); sys.exit(0)
        erros.append('opencv %d: sem quadro' % i)
except Exception as e:
    erros.append('opencv: %s' % str(e)[:120])
print('SEM CAMERA: ' + ' | '.join(erros))
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'ler-camera.py'), $ler, $utf8)
# o que o leitor escreve no canal de erro (avisos das bibliotecas) nao pode parar a prova: vai para o nada dentro do cmd
function LeCamera {
    $antes = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    try {
        $ditos = @()
        foreach ($quem in 'av', 'cv') {
            $err = Join-Path $pasta 'leitor.txt'
            $l = "$(@(& python (Join-Path $pasta 'ler-camera.py') $quem 2>$err | Where-Object { "$_" -match '^(COR|SEM)' }) | Select-Object -Last 1)"
            if ($l -match '^COR') { return $l }
            $ditos += "$quem codigo ${LASTEXITCODE}: $l $((Get-Content $err -Tail 1 -ErrorAction SilentlyContinue))"
        }
        return "SEM ($($ditos -join ' / '))"
    } finally { $ErrorActionPreference = $antes }
}
function EhCor([string]$lido, [string]$cena) {
    if ($lido -notmatch '^COR (\d+) (\d+) (\d+)') { return $false }
    $e = $cores[$cenaCor[$cena]]
    return ([math]::Abs([int]$Matches[1] - $e[0]) -le 30 -and [math]::Abs([int]$Matches[2] - $e[1]) -le 30 -and [math]::Abs([int]$Matches[3] - $e[2]) -le 30)
}
function Qual([string]$lido) { foreach ($c in $cenaCor.Keys) { if (EhCor $lido $c) { return $c } }; return 'nenhuma das 8 cenas' }
function Esperado([string]$cena) { $e = $cores[$cenaCor[$cena]]; return "$($e[0]) $($e[1]) $($e[2])" }
function Conta([string]$padrao) { return @(Registro | Where-Object { $_ -match $padrao }).Count }
function Ativa { return [bool](Pede 'GetVirtualCamStatus' $null).responseData.outputActive }
function Pulos { $s = (Pede 'GetStats' $null).responseData; return @([int]$s.renderSkippedFrames, [int]$s.outputSkippedFrames, [int]$s.renderTotalFrames) }
$clsid = 'HKLM:\SOFTWARE\Classes\CLSID\{A241F251-9EB7-48DC-90EE-43A72AAFE8AA}'
$modulo = Get-ChildItem $Bw -Recurse -Filter '*virtualcam-module64.dll' | Select-Object -First 1
$modulo32 = Get-ChildItem $Bw -Recurse -Filter '*virtualcam-module32.dll' | Select-Object -First 1
# os DOIS modulos: Zoom, Teams e navegador leem o de 64 bits; programa antigo de 32 bits le o outro
function Registra([switch]$tirar) {
    foreach ($par in @(@($modulo, "$env:SystemRoot\System32\regsvr32.exe"), @($modulo32, "$env:SystemRoot\SysWOW64\regsvr32.exe"))) {
        if (-not $par[0]) { continue }
        $a = @('/s'); if ($tirar) { $a = @('/u', '/s') }
        $r = Start-Process $par[1] -ArgumentList ($a + "`"$($par[0].FullName)`"") -Wait -PassThru; Diz "  regsvr32 $($a -join ' ') $($par[0].Name): codigo $($r.ExitCode)"
    }
}

try {
# ---------- 1. sem a camera registrada
Diz "--- 1. Sem a camera registrada no Windows: um toque no botao liga neste PC (aqui a maquina nao pergunta; no PC do dono o Windows pede o Sim)"
Confere 'preparo: a camera do BW nao esta registrada nesta maquina' (-not (Test-Path $clsid))
Prepara $saidas
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
DaFila 'Rotas de vídeo' 'Saídas'; Start-Sleep 3
Maximiza 'Rotas de vídeo'
Confere 'a coluna diz: Câmera virtual não registrada neste PC' (Tem $id 'Câmera virtual: não registrada neste PC')
Confere 'as linhas da coluna existem (PROGRAMA, PREVIEW e as fontes) e as duas que o motor nao tem dizem isso' ((Frase $id 'PROGRAMA (NO AR) em Câmera virtual:') -and (Frase $id 'PREVIEW em Câmera virtual:') -and (Frase $id 'Plateia em Câmera virtual:') -and (Tem $id 'PROGRAMA sem GC em Câmera virtual: não tem') -and (Tem $id 'TELA PRETA em Câmera virtual: não tem'))
Foto 'camera-ligar-neste-pc'
Vira $id 'Câmera virtual: não registrada neste PC'; [void](Espera { (Test-Path $clsid) -and (Tem $id 'Câmera virtual: desligada') } 20)
Confere 'um toque registra a camera, com o programa aberto, e nao liga sozinha' ((Test-Path $clsid) -and (Tem $id 'Câmera virtual: desligada') -and -not (Ativa))
Vira $id 'Câmera virtual: desligada'; [void](Espera { Ativa } 8); Start-Sleep 2
$l = LeCamera; Confere 'na mesma abertura, OUTRO programa ja le a camera' ((Ativa) -and $l -match '^COR') "(lido: $l)"
Confere 'a mesa mostra a camera virtual ligada' (Frase $id 'Saídas de imagem ligadas: Câmera virtual')
Vira $id 'Câmera virtual: ligada'; [void](Espera { -not (Ativa) } 8)
Foto 'camera-sem-registro'
[void](FechaJanela 'Rotas de vídeo')
try { $script:ws.Dispose() } catch {}
Confere 'o programa fechou sozinho' (FechaDizendo $pb 'camera-nao-fechou-1')

# ---------- 2. registrada (so nesta maquina)
Diz "--- 2. Camera registrada nesta maquina de teste (regsvr32 do modulo do pacote: $($modulo.Name))"
Confere 'o pacote traz os dois modulos da camera (64 e 32 bits)' ([bool]$modulo -and [bool]$modulo32)
Confere 'camera registrada (so aqui, na maquina do GitHub)' (Test-Path $clsid)
Diz "  antes de o BW ligar, outro programa le a camera assim: $(LeCamera)"
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou de novo' (Liga)
if (-not (Pede 'GetStudioModeEnabled' $null).responseData.studioModeEnabled) { Pede 'SetStudioModeEnabled' @{ studioModeEnabled = $true } | Out-Null; Start-Sleep 2 }
Pede 'SetCurrentProgramScene' @{ sceneName = 'Palco aberto' } | Out-Null; Start-Sleep 2
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Slides' } | Out-Null; Start-Sleep 2
DaFila 'Rotas de vídeo' 'Saídas'; Start-Sleep 3
Maximiza 'Rotas de vídeo'
Confere 'de fabrica: desligada e no PROGRAMA' ((Tem $id 'Câmera virtual: desligada') -and (Tem $id 'PROGRAMA (NO AR) em Câmera virtual: escolhida') -and -not (Ativa))
$p0 = Pulos; Start-Sleep 30; $p1 = Pulos
Diz ("  30 s com a camera DESLIGADA: quadros de desenho pulados {0} de {1}; de saida pulados {2}" -f ($p1[0] - $p0[0]), ($p1[2] - $p0[2]), ($p1[1] - $p0[1]))

Vira $id 'Plateia em Câmera virtual: não'
Confere 'marcar Plateia: fica escolhida, PROGRAMA desmarca, e a camera NAO liga sozinha' ((Tem $id 'Plateia em Câmera virtual: escolhida') -and (Tem $id 'PROGRAMA (NO AR) em Câmera virtual: não') -and -not (Ativa))
Vira $id 'Câmera virtual: desligada'
[void](Espera { Ativa } 8)
Confere 'ligar no alto da coluna: a camera liga' ((Ativa) -and (Tem $id 'Câmera virtual: ligada') -and (Tem $id 'Plateia em Câmera virtual: na câmera'))
Start-Sleep 2
$noAr = (Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName
$l = LeCamera
Confere 'OUTRO programa le a camera: e a Plateia, com o Palco aberto NO AR' ((EhCor $l 'Plateia') -and $noAr -eq 'Palco aberto') "(lido: $l = $(Qual $l); esperado $(Esperado 'Plateia'); no ar: $noAr, que seria $(Esperado 'Palco aberto'))"
Foto 'camera-ligada-na-plateia'

# trocar sem cair: fonte -> PREVIA -> outra fonte
$paradas = Conta 'Virtual Camera Stop'; $reinicios = Conta 'BW camera virtual\] reiniciada'
Vira $id 'PREVIEW em Câmera virtual: não'; Start-Sleep 2
$l = LeCamera
Confere 'trocar para a PREVIEW com ela ligada: a camera NAO cai e mostra a previa (Slides)' ((Ativa) -and (Conta 'Virtual Camera Stop') -eq $paradas -and (EhCor $l 'Slides') -and (Tem $id 'PREVIEW em Câmera virtual: na câmera')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Slides'))"
Pede 'SetCurrentPreviewScene' @{ sceneName = 'Reunião Teams' } | Out-Null; Start-Sleep 3
$l = LeCamera
Confere 'a previa mudou na mesa: a camera acompanha (Reunião Teams), sem cair' ((Ativa) -and (Conta 'Virtual Camera Stop') -eq $paradas -and (EhCor $l 'Reunião Teams')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Reunião Teams'))"
Vira $id 'Notebook do palco em Câmera virtual: não'; Start-Sleep 2
$l = LeCamera
Confere 'trocar para outra fonte: sem cair, mostra o Notebook do palco' ((Ativa) -and (Conta 'Virtual Camera Stop') -eq $paradas -and (Conta 'BW camera virtual\] reiniciada') -eq $reinicios -and (EhCor $l 'Notebook do palco')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Notebook do palco'))"

# entre PROGRAMA e as outras: o motor pede reinicio; o BW faz sozinho e mede
Vira $id 'PROGRAMA (NO AR) em Câmera virtual: não'
[void](Espera { (Conta 'BW camera virtual\] reiniciada') -gt $reinicios } 10)
$linhaR = "$(@(Registro | Where-Object { $_ -match 'BW camera virtual\] reiniciada' }) | Select-Object -Last 1)"
$ms1 = if ($linhaR -match '(\d+) ms sem sinal') { [int]$Matches[1] } else { -1 }
Start-Sleep 2; $l = LeCamera
Confere 'voltar ao PROGRAMA com ela ligada: reinicia sozinha, volta ligada e mostra o que esta NO AR' ((Ativa) -and $ms1 -ge 0 -and (EhCor $l 'Palco aberto') -and (Tem $id 'PROGRAMA (NO AR) em Câmera virtual: na câmera')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Palco aberto'))"
Diz "  MEDIDA: do pedido ate a camera voltar (PROGRAMA <- fonte): $ms1 ms sem sinal"
Confere 'o aviso do reinicio aparece na tela' (Frase $id 'reiniciou para trocar de imagem')
$p0 = Pulos; Start-Sleep 30; $p1 = Pulos
Diz ("  30 s com a camera LIGADA (no PROGRAMA): quadros de desenho pulados {0} de {1}; de saida pulados {2}" -f ($p1[0] - $p0[0]), ($p1[2] - $p0[2]), ($p1[1] - $p0[1]))

# fonte apagada com a camera ligada: volta ao PROGRAMA e avisa; nunca imagem parada
$reinicios = Conta 'BW camera virtual\] reiniciada'
Vira $id 'Vídeo de abertura em Câmera virtual: não'
[void](Espera { (Conta 'BW camera virtual\] reiniciada') -gt $reinicios } 10)
$linhaR = "$(@(Registro | Where-Object { $_ -match 'BW camera virtual\] reiniciada' }) | Select-Object -Last 1)"
$ms2 = if ($linhaR -match '(\d+) ms sem sinal') { [int]$Matches[1] } else { -1 }
Diz "  MEDIDA: do pedido ate a camera voltar (PROGRAMA -> fonte): $ms2 ms sem sinal"
Start-Sleep 2; $l = LeCamera
Confere 'preparo: a camera mostra o Vídeo de abertura' ((Ativa) -and (EhCor $l 'Vídeo de abertura')) "(lido: $l = $(Qual $l))"
$p0 = Pulos; Start-Sleep 30; $p1 = Pulos
Diz ("  30 s com a camera LIGADA (numa FONTE, imagem propria): quadros de desenho pulados {0} de {1}; de saida pulados {2}" -f ($p1[0] - $p0[0]), ($p1[2] - $p0[2]), ($p1[1] - $p0[1]))
$voltas = Conta 'BW camera virtual\] a fonte escolhida saiu'
Pede 'RemoveScene' @{ sceneName = 'Vídeo de abertura' } | Out-Null
[void](Espera { (Conta 'BW camera virtual\] a fonte escolhida saiu') -gt $voltas } 10)
[void](Espera { Ativa } 10); Start-Sleep 3
$l = LeCamera
Confere 'fonte apagada com a camera ligada: volta ao PROGRAMA, continua ligada e avisa' ((Conta 'BW camera virtual\] a fonte escolhida saiu') -gt $voltas -and (Ativa) -and (EhCor $l 'Palco aberto') -and (Tem $id 'PROGRAMA (NO AR) em Câmera virtual: na câmera')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Palco aberto'))"
$l2 = LeCamera
Confere 'e nao ficou a imagem da fonte apagada parada' (-not (EhCor $l2 'Vídeo de abertura')) "(lido: $l2)"

# guardada no evento
Vira $id 'PREVIEW em Câmera virtual: não'; Start-Sleep 3
Vira $id 'Câmera virtual: ligada'
[void](Espera { -not (Ativa) } 8)
Confere 'desligar no alto da coluna: a camera desliga' ((-not (Ativa)) -and (Tem $id 'Câmera virtual: desligada'))
Foto 'camera-previa-desligada'
[void](FechaJanela 'Rotas de vídeo')
try { $script:ws.Dispose() } catch {}
Confere 'o programa fechou sozinho (2)' (FechaDizendo $pb 'camera-nao-fechou-2')
$arq = Get-Content (Join-Path $appBW 'basic\scenes\Convencao.json') -Raw -Encoding UTF8
Confere 'a escolha esta no arquivo do evento (modules/bw_camera_virtual)' ($arq -match 'bw_camera_virtual')
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou (3)' (Liga)
DaFila 'Rotas de vídeo' 'Saídas'; Start-Sleep 3
Maximiza 'Rotas de vídeo'
Confere 'evento reaberto: a PREVIEW continua escolhida e a camera NAO liga sozinha' ((Tem $id 'PREVIEW em Câmera virtual: escolhida') -and (Tem $id 'Câmera virtual: desligada') -and -not (Ativa))
Vira $id 'Plateia em Câmera virtual: não'; Start-Sleep 2
[void](FechaJanela 'Rotas de vídeo')
try { $script:ws.Dispose() } catch {}
Confere 'o programa fechou sozinho (3)' (FechaDizendo $pb 'camera-nao-fechou-3')
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou (4)' (Liga)
DaFila 'Rotas de vídeo' 'Saídas'; Start-Sleep 3
Maximiza 'Rotas de vídeo'
Confere 'evento reaberto com uma FONTE escolhida: a Plateia continua escolhida' (Tem $id 'Plateia em Câmera virtual: escolhida')
Vira $id 'Câmera virtual: desligada'
[void](Espera { Ativa } 8); Start-Sleep 2
$l = LeCamera
Confere 'ligada depois de reabrir: mostra a Plateia' ((Ativa) -and (EhCor $l 'Plateia')) "(lido: $l = $(Qual $l); esperado $(Esperado 'Plateia'))"
Vira $id 'Câmera virtual: ligada'; [void](Espera { -not (Ativa) } 8)
$erros = @(Registro | Where-Object { $_ -match 'BW camera virtual\].*(nao aceitou|nao voltou)' })
Confere 'nenhuma troca recusada pelo motor nem camera que nao voltou' ($erros.Count -eq 0) "($($erros.Count))"
Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content (Join-Path $Saida 'registro-camera-virtual.txt') -Encoding UTF8
[void](FechaJanela 'Rotas de vídeo')
try { $script:ws.Dispose() } catch {}
Confere 'o programa fechou sozinho (4)' (FechaDizendo $pb 'camera-nao-fechou-4')
Registra -tirar
} catch {
    Diz "A PROVA PAROU NO MEIO: $($_.Exception.Message) (linha $($_.InvocationInfo.ScriptLineNumber))"
    $falhas.Add('a prova parou no meio')
    try { Foto 'camera-parou-no-meio' } catch {}
    try { Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content (Join-Path $Saida 'registro-camera-virtual.txt') -Encoding UTF8 } catch {}
} finally {
    # nada fica de pe segurando a maquina: o programa, o leitor da camera e o registro da camera
    Get-Process bw-estudio, python -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Registra -tirar
}
Diz "pedidos recusados pelo controle remoto: $($script:recusados); controles nao achados: $($script:semControle)"
Diz ("=== FIM: {0} falha(s) ===" -f $falhas.Count)
