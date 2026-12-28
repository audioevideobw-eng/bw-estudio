# Prova do Fone seguindo o Master, medido no SOM que sai no Fone (D7 e 3.14). Maquina do GitHub.
# A tela e lida e clicada pela acessibilidade do Windows; o que cada clique fez e conferido por fora, pelo controle remoto.
# Uso: powershell -File provar-fone-master.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
function Escolhe([int]$idp, [string]$fonte) { foreach ($e in (Elementos $idp)) { try { if ($e.Current.Name -like "Fonte de som: $fonte*") { Clica $e | Out-Null; return } } catch {} }; Diz "  (nao achei a fonte '$fonte')"; $script:semControle++ }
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

Diz "=== PROVA: o FONE seguindo o MASTER, medido no som; em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: o Fone sai para um arquivo de bancada e o nivel e medido nesse arquivo"
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
t = np.arange(48000 * 240) / 48000.0
x = (0.25 * np.sin(2 * np.pi * 440.0 * t) * 32767.0).astype('<i2')
w = wave.open(sys.argv[1] + '/tom-a.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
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
$arqFone = Join-Path $pasta 'fone.f32'
Remove-Item $arqFone -Force -ErrorAction SilentlyContinue
Prepara "SaidasDeBancada=true`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`n"
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Start-Sleep 3
# as SEIS chaves, sempre (lider, 27/12 11h25): so o Fone
Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '1' = $false; '2' = $false; '3' = $false; '4' = $false; '5' = $true; '6' = $false } } | Out-Null
Start-Sleep 1
$ta = Trilhas 'Tom A'
Confere 'Tom A criado e ligado so no Fone (mistura 5)' ($script:recusados -eq 0 -and $ta -eq '5') "($ta)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
function Master([int]$idp, [int]$meios) { $e = Acha $idp 'Volume do MASTER' 'Slider'; $p = $null; if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern, [ref]$p)) { $p.SetValue($meios); Start-Sleep -Milliseconds 500; return $true }; Diz '  (nao achei o volume do MASTER)'; $script:semControle++; return $false }
function Segue([int]$idp, [string]$de) {
    # a chave fica na tela Som e rotas: vai, toca e volta para a mesa (onde esta o MASTER)
    Clica (Acha $idp 'Rotas' 'Button') | Out-Null; Start-Sleep 2
    Aperta $idp "OUT P2 FONE segue o Master: $de"
    $agora = @(Nomes $idp | Where-Object { $_ -match 'OUT P2 FONE segue o Master: ' }) -join ' ; '
    Aperta $idp 'Voltar para a mesa'; Start-Sleep 1
    return $agora
}
if (-not (Acha $id 'Volume do MASTER' 'Slider')) { Clica (Acha $id 'Som' 'Button') | Out-Null; Start-Sleep 2 }
Confere 'na mesa, o MASTER tem volume e Mudo' ([bool](Acha $id 'Volume do MASTER' 'Slider') -and [bool](Acha $id 'Mudo do MASTER: desligado'))
Start-Sleep 5                                             # patamar 1: tudo em 0 dB
Master $id -24 | Out-Null; Start-Sleep 5                  # ainda patamar 1: MASTER em -12 dB e o Fone NAO segue: nao pode mudar
$e1 = Segue $id 'não'; Start-Sleep 5                      # patamar 2: o Fone passa a seguir: -12 dB
Confere 'a chave virou: Fone segue o Master: sim' ($e1 -match 'OUT P2 FONE segue o Master: sim') "($e1)"
Aperta $id 'Mudo do MASTER: desligado'; Start-Sleep 5     # patamar 3: Mudo do MASTER: silencio no Fone
Confere 'o botao mostra Mudo do MASTER: LIGADO' ([bool](Acha $id 'Mudo do MASTER: LIGADO'))
Aperta $id 'Mudo do MASTER: LIGADO'; Start-Sleep 5        # patamar 4: de volta a -12 dB
$e2 = Segue $id 'sim'; Start-Sleep 5                      # patamar 5: deixa de seguir: volta ao nivel de origem com o MASTER ainda em -12 dB
Confere 'a chave voltou: Fone segue o Master: não' ($e2 -match 'OUT P2 FONE segue o Master: não') "($e2)"
Aperta $id 'Mudo do MASTER: desligado'; Start-Sleep 5     # ainda patamar 5: Mudo do MASTER sem seguir: o Fone NAO pode calar
Aperta $id 'Mudo do MASTER: LIGADO'; Master $id 0 | Out-Null; Start-Sleep 2
Pede 'SetInputAudioTracks' @{ inputName = 'Tom A'; inputAudioTracks = @{ '1' = $false; '2' = $false; '3' = $false; '4' = $false; '5' = $false; '6' = $false } } | Out-Null
Start-Sleep 5                                             # patamar 6: rota desligada
Foto 'fone-master'
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
Analisa @('niveis', $arqFone, '1,0.2512,0,0.2512,1,0', 'sem seguir: MASTER em 0 dB e depois em -12 dB, o OUT P2 FONE nao muda|seguindo: MASTER em -12 dB|seguindo: Mudo do MASTER|seguindo: Mudo desligado, -12 dB de novo|deixou de seguir: nivel de origem, mesmo com o MASTER em -12 dB e depois em Mudo|rota desligada')
$reg = Registro
$reg | Where-Object { $_ -match '\[BW master\]|segue' } | Select-Object -Last 12 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
