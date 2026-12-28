# Prova do pacote 10: a LISTA DE AUDIO (fusao, pausa, rotas, evento salvo) e os BOTOES (som, imagem por cima, janela).
# Maquina do GitHub. A tela e lida e clicada pela acessibilidade do Windows; o que cada clique fez e conferido por fora (controle remoto, arquivos, gravacao).
# Uso: powershell -File provar-noite-som.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== PROVA LISTA DE AUDIO E BOTOES em $(Get-Date -Format u) ==="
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
$pyM = @"
import numpy as np, wave, sys
for i, f in ((1, 500.0), (2, 800.0), (3, 1300.0)):
    t = np.arange(48000 * 20) / 48000.0
    x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
    w = wave.open(sys.argv[1] + '/m%d.wav' % i, 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'musicas.py'), $pyM, $utf8)
& python (Join-Path $pasta 'musicas.py') $pasta
$py2 = @"
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
import tempfile, os
p = os.path.join(tempfile.gettempdir(), 'bw-painel').replace('\\\\', '/').replace('\\', '/')
d.setdefault('modules', {})['bw_musicas'] = {'lista': [{'arquivo': p + '/m%d.wav' % i} for i in (1, 2, 3)], 'atual': 0, 'repetir': True, 'embaralhar': False, 'fusao_ms': 3000}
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
# mesa nova (28/12): as telas moram no painel Ajustes, em blocos. O grupo e os nomes de menu ficam so para nao mexer nas chamadas.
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

Prepara $saidas
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
Start-Sleep 3
# ---------- 1. o painel e a lista
Diz "--- 1. painel Ajustes e a janela Lista de audio"
$m = Acha $id 'Ajustes' 'Button'; Clica $m | Out-Null
Confere 'painel com os seis blocos' ((Tem $id 'Bloco: Imagem') -and (Tem $id 'Bloco: Criar listas') -and (Tem $id 'Bloco: Botões') -and (Tem $id 'Bloco: Evento'))
Foto 'listas-painel'; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
DaFila 'Lista de áudio' ''; Start-Sleep 3
Confere 'a lista do evento salvo abriu com tres musicas' ([bool](@(Nomes $id | Where-Object { $_ -match '\|1\. m1;' }).Count) -and [bool](@(Nomes $id | Where-Object { $_ -match '\|3\. m3;' }).Count))
Confere 'fonte Músicas nasceu so em Gravacao e Transmissao' ((Trilhas 'Músicas') -match '^1,2$') "($(Trilhas 'Músicas'))"
Aperta $id 'Sai em OUT P2 FONE'; Start-Sleep 1
Confere 'Sai em: a chave do fone e a mesma das Rotas de audio' ((Trilhas 'Músicas') -match '(^|,)5(,|$)') "($(Trilhas 'Músicas'))"
Foto 'listas-lista'
# ---------- 2. tocar gravando
Diz "--- 2. gravando: toca, corta camera, pausa, volta, passa sozinha com fusao"
Pede 'StartRecord' $null | Out-Null; Start-Sleep 3
Aperta $id 'Tocar a lista'; Start-Sleep 3
Confere 'a mesa mostra a musica tocando' (Frase $id 'Música tocando: m1')
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 3
Aperta $id 'Pausar a lista'; Start-Sleep 2
Aperta $id 'Tocar a lista'; Start-Sleep 17
Confere 'passou sozinha para a segunda' (Frase $id 'Música tocando: m2')
Foto 'listas-tocando'
Aperta $id 'Baixar e parar'; Start-Sleep 5
Confere 'baixou e parou: o aviso da mesa saiu' (-not (Frase $id 'Música tocando'))
$g1 = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
$pyA = @"
import sys, av, numpy as np
modo, arq = sys.argv[1], sys.argv[2]
c = av.open(arq); r = av.AudioResampler(format='fltp', layout='mono', rate=48000); p = []
for q in c.decode(audio=0):
    for s in r.resample(q): p.append(s.to_ndarray()[0])
x = np.concatenate(p) / 2 ** .5; S = 48000; n = 4800   # o leitor soma os dois canais com raiz de 2
def f(fr):
    w = np.exp(-2j * np.pi * fr * np.arange(n) / S)
    return np.array([2 * abs((x[i:i + n] * w).sum()) / n for i in range(0, len(x) - n, n)])
def diz(nome, ok, det=''): print('[%s] %s (%s)' % ('PASSOU' if ok else 'FALHOU', nome, det))
print('  arquivo com %.1f s de som' % (len(x) / S))
if modo == 'lista':
    a, b = f(500.0), f(800.0); toca = np.where(a > .2)[0]
    print('  500 Hz: ' + ' '.join('%.2f' % v for v in a[::5])); print('  800 Hz: ' + ' '.join('%.2f' % v for v in b[::5]))
    diz('a primeira musica esta na gravacao com o volume dela', abs(np.median(a[toca]) - .25) < .02, 'mediana %.3f' % np.median(a[toca]))
    juntos = np.where((a > .03) & (b > .03))[0]; dura = len(juntos) / 10.0
    diz('uma entra enquanto a outra sai, perto de 3 s', 2.0 < dura < 3.4, '%.1f s' % dura)
    if len(juntos):
        forca = np.sqrt(a[juntos] ** 2 + b[juntos] ** 2); diz('sem buraco no meio da troca', forca.min() > .21, 'menor %.3f' % forca.min())
    dentro = np.where((a > .2) | (b > .2))[0]; s = np.sqrt(a ** 2 + b ** 2)[dentro[0]:dentro[-1]]; calado = (s < .02).sum() / 10.0
    diz('a unica parada foi a pausa pedida', .8 < calado < 6.5, '%.1f s' % calado)
    d = np.abs(np.diff(x, 2)); limite = 1.35 * .25 * (2 * np.pi * 800 / S) ** 2 + .004
    print('  maior salto %.4f (limite %.4f)' % (d.max(), limite)); diz('sem estalo em nenhuma troca nem pausa', d.max() < limite, 'saltos %d' % (d > limite).sum())
else:
    e = np.array([np.sqrt((x[i:i + 480] ** 2).mean()) for i in range(0, len(x) - 480, 480)]); on = np.where(e > .02)[0]
    diz('o som do botao esta na gravacao', len(on) > 50, '%d blocos de 10 ms' % len(on))
print('FIM DA LEITURA')
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'ler.py'), $pyA, $utf8)
function Le([string]$modo, [string]$arq) {
    if (-not ($arq -and (Test-Path $arq))) { Confere "gravacao ($modo) existe" $false; return }
    $s = & python (Join-Path $pasta 'ler.py') $modo $arq 2>&1
    foreach ($l in $s) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    Confere "leitura ($modo) terminou" ([bool](@($s | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count)); Remove-Item $arq -Force -ErrorAction SilentlyContinue
}
Le 'lista' $g1
$pyF = @"
import sys, numpy as np
x = np.fromfile(sys.argv[1], np.float32)[::2]; S = 48000; n = 4800
def f(fr):
    w = np.exp(-2j * np.pi * fr * np.arange(n) / S)
    return max([2 * abs((x[i:i + n] * w).sum()) / n for i in range(0, len(x) - n, n)] or [0])
a, b = f(500.0), f(800.0)
print('[%s] a lista sai no OUT P2 FONE depois de ligada em Sai em (500 Hz %.3f; 800 Hz %.3f)' % ('PASSOU' if a > .1 and b > .1 else 'FALHOU', a, b))
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'fone.py'), $pyF, $utf8)
Copy-Item $arqFone (Join-Path $pasta 'fone-copia.f32') -Force
foreach ($l in (& python (Join-Path $pasta 'fone.py') (Join-Path $pasta 'fone-copia.f32') 2>&1)) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
Confere 'fechou a janela Lista de áudio pelo X' (FechaJanela 'Lista de áudio')
# ---------- 3. botoes
Diz "--- 3. Botoes: a janela, os efeitos que vem com o programa, som e imagem"
foreach ($f in 'aplausos.flac', 'buzina.flac', 'tambor.flac', 'sino.flac', 'coracoes.webm', 'risos.webm', 'palmas.webm', 'confete.webm', 'fogo.webm') { if (-not (Test-Path (Join-Path $Bw "data\obs-studio\bw\efeitos\$f"))) { Confere "efeito $f veio no pacote" $false } }
DaFila 'Abrir botões' ''; Start-Sleep 4
$tb = @(Nomes $id | Where-Object { $_ -match '\|Botão \d+: ' }); Confere 'doze botoes, oito prontos' ($tb.Count -eq 12 -and @($tb | Where-Object { $_ -match 'Vazio' }).Count -eq 4) "($($tb.Count))"
Add-Type -Namespace BW -Name Tecla -MemberDefinition '[DllImport("user32.dll")] public static extern void keybd_event(byte v, byte s, uint f, System.UIntPtr e);'
function Tecla([byte]$v) { [BW.Tecla]::keybd_event($v, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [BW.Tecla]::keybd_event($v, 0, 2, [System.UIntPtr]::Zero); Start-Sleep 2 }
function BotaoDa([int]$n) { foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -like "Botão ${n}: *") { return $e } } catch {} }; return $null }
function Imagem([string]$nome) {
    $r = Pede 'SaveSourceScreenshot' @{ sourceName = 'Plateia'; imageFormat = 'png'; imageFilePath = (Join-Path $Saida "$nome.png"); imageWidth = 640 }
}
Pede 'StartRecord' $null | Out-Null; Start-Sleep 2
$antes = (Registro).Count
Clica (BotaoDa 6) | Out-Null; Start-Sleep 3
Clica (BotaoDa 5) | Out-Null; Clica (BotaoDa 3) | Out-Null; Start-Sleep 1; Foto 'listas-botoes-no-ar'
Clica (BotaoDa 5) | Out-Null; Start-Sleep 7
$g2 = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
$novas = @(Registro | Select-Object -Skip $antes)
Confere 'registro: buzina com som, fogo e coracoes na tela, fogo parou no segundo toque' (@($novas | Where-Object { $_ -match 'botao 6: som tocando' }).Count -eq 1 -and @($novas | Where-Object { $_ -match 'botao 5: som nao tem, imagem na tela' }).Count -eq 1 -and @($novas | Where-Object { $_ -match 'botao 3: som nao tem, imagem na tela' }).Count -eq 1 -and @($novas | Where-Object { $_ -match 'botao 5: parou' }).Count -eq 1)
if ($g2 -and (Test-Path $g2)) {
    $pyV = @"
import sys, av, numpy as np
c = av.open(sys.argv[1]); q = []
for i, f in enumerate(c.decode(video=0)):
    if i % 5 == 0: q.append(f.to_ndarray(format='rgb24').astype(np.int16))
base = q[2]; dif = [float((np.abs(a - base).max(axis=2) > 40).mean()) for a in q]
print('  parte da imagem mudada: ' + ' '.join('%.2f' % d for d in dif))
m = max(dif); k = dif.index(m); print('[%s] o efeito aparece por cima da imagem na gravacao (%.0f%% da tela)' % ('PASSOU' if m > .08 else 'FALHOU', m * 100))
print('[%s] no fim a imagem volta limpa (%.1f%%)' % ('PASSOU' if dif[-1] < .02 else 'FALHOU', dif[-1] * 100))
from PIL import Image; Image.fromarray(q[k].astype(np.uint8)).save(sys.argv[2])
"@
    [System.IO.File]::WriteAllText((Join-Path $pasta 'ver.py'), $pyV, $utf8)
    foreach ($l in (& python (Join-Path $pasta 'ver.py') $g2 (Join-Path $Saida 'listas-gravacao.png') 2>&1)) { $l = "$l"; Diz $l; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
}
Le 'botao' $g2
Aperta $id 'Personalizar'; Start-Sleep 2; Clica (BotaoDa 9) | Out-Null
Confere 'Personalizar: o botao 9 (vazio) abriu para montar' ((Tem $id 'Nome do botão') -and (Tem $id 'Atalho do botão') -and (Tem $id 'Botão 9'))
Aperta $id 'Atalho do botão'; [System.Windows.Forms.SendKeys]::SendWait('{F9}'); Start-Sleep 2
Confere 'a tecla F9 foi guardada no botao 9' (Tem $id 'Botão 9: Vazio; atalho F9')
Clica (BotaoDa 8) | Out-Null; Aperta $id 'Atalho do botão'; [System.Windows.Forms.SendKeys]::SendWait('{F8}'); Start-Sleep 2; Foto 'listas-personalizar'
Aperta $id 'Personalizar'; Start-Sleep 1; $antes = (Registro).Count
Tecla 0x77
Confere 'a tecla F8 toca o Sino (botao 8)' (@(Registro | Select-Object -Skip $antes | Where-Object { $_ -match 'botao 8: som tocando' }).Count -ge 1)
Confere 'fechou a janela Botões pelo X' (FechaJanela 'Botões')
Confere 'todos os controles foram achados e aceitaram o comando' ($script:semControle -eq 0) "($($script:semControle) falhas)"
# ---------- 4. guardado
Diz "--- 4. fecha e abre: a lista, a rota e os botoes continuam"
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho com UM pedido' (FechaDizendo $pb 'listas-nao-fechou')
Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-listas.txt" -Encoding UTF8
$pb = Abre; Start-Sleep 25; $id = $pb.Id
if (Liga) {
    Start-Sleep 3
    Confere 'aberto de novo: UMA fonte Músicas, com o fone ligado' ((Trilhas 'Músicas') -match '^1,2,5$' -and (Trilhas 'Músicas 2') -eq 'ERRO') "($(Trilhas 'Músicas'))"
    Confere 'aberto de novo: UMA fonte Botões' ((Trilhas 'Botões') -match '^1,2$' -and (Trilhas 'Botões 2') -eq 'ERRO') "($(Trilhas 'Botões'))"
    $antes = (Registro).Count; Tecla 0x77
    Confere 'aberto de novo: a tecla F8 continua tocando' (@(Registro | Select-Object -Skip $antes | Where-Object { $_ -match 'botao 8: som tocando' }).Count -ge 1)
    try { $script:ws.Dispose() } catch {}
} else { Confere 'aberto de novo: controle remoto ligou' $false }
Confere 'fechou sozinho (segunda vez)' (FechaDizendo $pb 'listas-nao-fechou-2')
Diz "NAO PROVADO AQUI: som em caixa de verdade, atraso percebido no palco, arrastar arquivos do Windows para os botoes."
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
