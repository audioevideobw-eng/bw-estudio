# Prova da tarefa 3.9b-3: painel Rotas e travas. Maquina do GitHub, sem aparelho de som.
# A tela e lida e clicada pela acessibilidade do Windows; o que cada clique fez e conferido por fora, pelo controle remoto.
# Uso: powershell -File provar-3.9b-3.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== PROVA 3.9b-3 (painel Rotas e travas) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: o Fone sai para um arquivo de bancada, o Telao aponta para um aparelho que nao existe"
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = @"
import numpy as np, wave, sys
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0)):
    t = np.arange(48000 * 120) / 48000.0
    x = (0.25 * np.sin(2 * np.pi * f * t) * 32767.0).astype('<i2')
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(np.column_stack([x, x]).tobytes()); w.close()
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'tons.py'), $py, $utf8)
& python (Join-Path $pasta 'tons.py') $pasta
$py2 = @"
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
if sys.argv[3] == 'antigo':
    d['AuxAudioDevice1']['mixers'] = 11
    d['AuxAudioDevice1']['private_settings'] = {'bw_rotas': True}
json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
"@
[System.IO.File]::WriteAllText((Join-Path $pasta 'evento.py'), $py2, $utf8)
$arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'
$saidas = "SaidasDeBancada=true`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`nSaidaTelao=$naoExiste`n"

# ---------- 1. o painel
Diz "--- 1. o painel"
Prepara $saidas
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
# uma fonte que captura o som do Zoom por aplicativo (o Zoom nao esta instalado aqui: so o que importa e para onde ela aponta)
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Zoom da reunião'; inputKind = 'wasapi_process_output_capture'; inputSettings = @{ window = 'Zoom Meeting:ZPContentViewWndClass:Zoom.exe' }; sceneItemEnabled = $true } | Out-Null
Confere 'fontes de prova criadas (2 tons e a captura do Zoom)' ($script:recusados -eq 0) "($($script:recusados) recusados)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
Start-Sleep 4

$botao = Acha $id 'Rotas' 'Button'
Confere 'a mesa tem o botao Rotas' ([bool]$botao)
Clica $botao | Out-Null
Start-Sleep 2
# desde a 3.14 no desenho, Som e rotas e uma TELA dentro da janela da mesa; nas versoes de antes era a janela Rotas de som
$janela = Acha $id 'Rotas de som' 'Window'
$tela = ((Nomes $id) -contains 'Text|Som e rotas')
Confere 'o botao abre Som e rotas (tela dentro da mesa; nas versoes de antes, a janela Rotas de som)' ([bool]$janela -or $tela)
Foto 'rotas-aberto'
$nomes = Nomes $id
$nomes | Where-Object { $_ -match ' em |Aparelho de|Rotas|tocando|procurando|sem aparelho|microfone da interface' } | Sort-Object -Unique | Set-Content "$Saida\nomes-do-painel.txt" -Encoding UTF8
$colunas = @('Gravação', 'Transmissão', 'Reunião', 'OUT PA SOM', 'OUT P2 FONE', 'OUT HDMI')
$faltam = @($colunas | Where-Object { -not ($nomes -contains "Text|$_") })
Confere 'as 6 saidas estao no cabecalho: Gravacao, Transmissao, Reuniao, Sala, Fone, Telao' ($faltam.Count -eq 0) "(faltam: $($faltam -join ', '))"
$fontes = @('Tom A', 'Tom B', 'Mesa de som', 'Som do computador', 'Zoom da reunião')
$chaves = @($nomes | Where-Object { $_ -match '^Button\|.+ em (Gravação|Transmissão|Reunião|OUT PA SOM|OUT P2 FONE|OUT HDMI): (ligada|desligada|travada|travada, toque para liberar)$' } | Sort-Object -Unique)
Confere 'cada som tem as 6 chaves: 5 sons x 6 saidas = 30 botoes' ($chaves.Count -eq 30) "($($chaves.Count))"
Confere 'fonte nova: ligada em Gravacao e Transmissao, desligada no resto' ((Tem $id 'Tom A em Gravação: ligada') -and (Tem $id 'Tom A em Transmissão: ligada') -and (Tem $id 'Tom A em Reunião: desligada') -and (Tem $id 'Tom A em OUT PA SOM: desligada') -and (Tem $id 'Tom A em OUT P2 FONE: desligada') -and (Tem $id 'Tom A em OUT HDMI: desligada'))
$pc = @($colunas | Where-Object { Tem $id "Som do computador em $($_): desligada" })
Confere 'som do PC inteiro: desligado nas 6' ($pc.Count -eq 6) "($($pc.Count))"
Confere 'trava a vista: Mesa de som em Sala aparece travada, com o convite para liberar' (Tem $id 'Mesa de som em OUT PA SOM: travada, toque para liberar')
Confere 'trava a vista: Zoom em Reuniao aparece travada' (Tem $id 'Zoom da reunião em Reunião: travada')
$travadas = @($chaves | Where-Object { $_ -match ': travada' })
Confere 'so essas duas estao travadas' ($travadas.Count -eq 2) "($($travadas.Count))"
Confere 'Reuniao nao finge que envia: diz "pelo microfone da interface"' ($nomes -contains 'Text|Reunião: pelo microfone da interface')
$caixas = @('OUT PA SOM', 'OUT P2 FONE', 'OUT HDMI' | Where-Object { Acha $id "Aparelho de $_" 'ComboBox' })
Confere 'Sala, Fone e Telao tem a caixa de escolher o aparelho' ($caixas.Count -eq 3) "($($caixas -join ', '))"
Confere 'Gravacao, Transmissao e Reuniao nao tem caixa de aparelho' (-not (Acha $id 'Aparelho de Gravação') -and -not (Acha $id 'Aparelho de Transmissão') -and -not (Acha $id 'Aparelho de Reunião'))
Confere 'estado das saidas: Sala sem aparelho' ($nomes -contains 'Text|OUT PA SOM: sem aparelho')
Confere 'estado das saidas: Telao procurando o aparelho (o programa segue)' ($nomes -contains 'Text|OUT HDMI: procurando o aparelho')
$fone = @($nomes | Where-Object { $_ -match '^Text\|OUT P2 FONE: tocando' })
Confere 'estado das saidas: Fone tocando' ($fone.Count -ge 1) "($($fone -join '; '))"

# ---------- 2. virar chaves
Diz "--- 2. virar chaves pelo painel"
$antesB = Trilhas 'Tom B'; $antesMesa = Trilhas 'Mesa de som'
Clica (Acha $id 'Tom A em OUT PA SOM: desligada' 'Button') | Out-Null
$ta = Trilhas 'Tom A'
Confere 'clicar em Tom A / Sala liga: o botao vira "ligada" e a fonte entra na mistura 4' ((Tem $id 'Tom A em OUT PA SOM: ligada') -and $ta -eq '1,2,4') "($ta)"
Confere 'mudar uma rota nao mexe nas outras fontes' ((Trilhas 'Tom B') -eq $antesB -and (Trilhas 'Mesa de som') -eq $antesMesa) "(Tom B $antesB; Mesa $antesMesa)"
Foto 'rotas-tom-a-na-sala'
Clica (Acha $id 'Tom A em OUT PA SOM: ligada' 'Button') | Out-Null
$ta = Trilhas 'Tom A'
Confere 'clicar de novo desliga' ((Tem $id 'Tom A em OUT PA SOM: desligada') -and $ta -eq '1,2') "($ta)"
Clica (Acha $id 'Tom B em Gravação: ligada' 'Button') | Out-Null
$tb = Trilhas 'Tom B'
Confere 'da para tirar um som so da Gravacao (fica na Transmissao)' ((Tem $id 'Tom B em Gravação: desligada') -and $tb -eq '2') "($tb)"
Clica (Acha $id 'Tom B em Gravação: desligada' 'Button') | Out-Null

# ---------- 3. travas
Diz "--- 3. travas"
Clica (Acha $id 'Mesa de som em OUT PA SOM: travada, toque para liberar' 'Button') | Out-Null
$tm = Trilhas 'Mesa de som'
Confere 'um toque na chave travada (Mesa de som / Sala) nao liga: vira a pergunta "Liberar mesmo?"' ((Tem $id 'Mesa de som em OUT PA SOM: travada, liberar mesmo?') -and $tm -eq '1,2') "($tm)"
Foto 'rotas-liberar-mesmo'
Start-Sleep 6
Confere 'sem o segundo toque, em 5 s a pergunta some e continua travada' ((Tem $id 'Mesa de som em OUT PA SOM: travada, toque para liberar') -and (Trilhas 'Mesa de som') -eq '1,2')
Clica (Acha $id 'Zoom da reunião em Reunião: travada' 'Button') | Out-Null
Confere 'a trava da Reuniao nao tem liberar: o toque nao muda nada' ((Tem $id 'Zoom da reunião em Reunião: travada') -and (Trilhas 'Zoom da reunião') -eq '1,2')
Pede 'SetInputAudioTracks' @{ inputName = 'Mesa de som'; inputAudioTracks = @{ '4' = $true } } | Out-Null
Start-Sleep 1
$tm = Trilhas 'Mesa de som'
Confere 'a trava vale tambem por fora do painel: pedido pelo controle remoto de por a Mesa de som na Sala e recusado' ($tm -eq '1,2') "($tm)"
Pede 'SetInputAudioTracks' @{ inputName = 'Zoom da reunião'; inputAudioTracks = @{ '3' = $true; '5' = $true } } | Out-Null
Start-Sleep 2
$tz = Trilhas 'Zoom da reunião'
Confere 'Zoom na Reuniao e recusado; no mesmo pedido, Zoom no Fone entra' ($tz -eq '1,2,5') "($tz)"
Confere 'o painel mostra o que mudou por fora: Zoom no Fone ligado' (Tem $id 'Zoom da reunião em OUT P2 FONE: ligada')
$reg = Registro
Confere 'registro: 2 linhas de rota travada recusada' (@($reg | Where-Object { $_ -match '\[BW rotas\] .*rota travada recusada' }).Count -eq 2)
# a mesma fonte apontada para outro programa deixa de ser reuniao: a trava sai
Pede 'SetInputSettings' @{ inputName = 'Zoom da reunião'; inputSettings = @{ window = 'Bloco de Notas:Notepad:notepad.exe' } } | Out-Null
Start-Sleep 3
Confere 'a mesma captura apontada para outro programa (Bloco de Notas) deixa de ser reuniao: destrava' (Tem $id 'Zoom da reunião em Reunião: desligada')
Pede 'SetInputSettings' @{ inputName = 'Zoom da reunião'; inputSettings = @{ window = 'Microsoft Teams:TeamsWebView:ms-teams.exe' } } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Zoom da reunião'; inputAudioTracks = @{ '3' = $true } } | Out-Null
Start-Sleep 3
$tz = Trilhas 'Zoom da reunião'
Confere 'apontada para o Teams, trava de novo' ((Tem $id 'Zoom da reunião em Reunião: travada') -and $tz -eq '1,2,5') "($tz)"
Foto 'rotas-travas'

# ---------- 3b. liberar a trava da Sala (a mesma entrada pode trazer o notebook do palestrante)
Diz "--- 3b. liberar a trava da Sala e travar de novo"
Clica (Acha $id 'Mesa de som em OUT PA SOM: travada, toque para liberar' 'Button') | Out-Null
Clica (Acha $id 'Mesa de som em OUT PA SOM: travada, liberar mesmo?' 'Button') | Out-Null
Confere 'dois toques liberam: a chave vira uma chave comum, desligada' ((Tem $id 'Mesa de som em OUT PA SOM: desligada') -and (Trilhas 'Mesa de som') -eq '1,2')
Confere 'liberar nao liga sozinho' ((Trilhas 'Mesa de som') -eq '1,2')
Confere 'aparece o botao de travar de novo' ([bool](Acha $id 'Travar Mesa de som no OUT PA SOM de novo' 'Button'))
Clica (Acha $id 'Mesa de som em OUT PA SOM: desligada' 'Button') | Out-Null
$tm = Trilhas 'Mesa de som'
Confere 'liberada, a Mesa de som liga na Sala' ((Tem $id 'Mesa de som em OUT PA SOM: ligada') -and $tm -eq '1,2,4') "($tm)"
Foto 'rotas-liberada'
Clica (Acha $id 'Travar Mesa de som no OUT PA SOM de novo' 'Button') | Out-Null
Start-Sleep 1
$tm = Trilhas 'Mesa de som'
Confere 'travar de novo desliga a rota e volta a travar' ((Tem $id 'Mesa de som em OUT PA SOM: travada, toque para liberar') -and $tm -eq '1,2' -and -not (Acha $id 'Travar Mesa de som no OUT PA SOM de novo' 'Button')) "($tm)"
$reg = Registro
Confere 'registro: liberada pelo operador e travada de novo' (@($reg | Where-Object { $_ -match "\[BW rotas\] 'Mesa de som': trava da OUT PA SOM liberada pelo operador" }).Count -eq 1 -and @($reg | Where-Object { $_ -match "\[BW rotas\] 'Mesa de som': OUT PA SOM travada de novo" }).Count -eq 1)
# deixa liberada e ligada, para conferir que fica salvo com o evento
Clica (Acha $id 'Mesa de som em OUT PA SOM: travada, toque para liberar' 'Button') | Out-Null
Clica (Acha $id 'Mesa de som em OUT PA SOM: travada, liberar mesmo?' 'Button') | Out-Null
Clica (Acha $id 'Mesa de som em OUT PA SOM: desligada' 'Button') | Out-Null
$deixei = Trilhas 'Mesa de som'

# ---------- 4. fechar
$jp = $null
if ($janela -and $janela.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$jp)) { $jp.Close() }
if ($tela) { Clica (Acha $id 'Voltar para a mesa') | Out-Null }
Start-Sleep 2
Confere 'fechar Som e rotas nao fecha o programa; a mesa continua' ((-not $pb.HasExited) -and -not (Acha $id 'Rotas de som' 'Window') -and -not ((Nomes $id) -contains 'Text|Som e rotas') -and [bool](Acha $id 'Rotas' 'Button'))
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-painel.txt" -Encoding UTF8

# ---------- 4b. a liberacao fica salva com o evento
Diz "--- 4b. abre de novo: a liberacao ficou salva com o evento"
$pb = Abre; Start-Sleep 25
if (Liga) {
    $tm = Trilhas 'Mesa de som'
    Confere 'ao abrir de novo, a Mesa de som continua liberada e ligada na Sala, como ficou' ($deixei -eq '1,2,4' -and $tm -eq '1,2,4') "(deixei $deixei; voltou $tm)"
    try { $script:ws.Dispose() } catch {}
} else { Confere 'controle remoto ligou (segunda abertura)' $false }
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

# ---------- 5. evento salvo antes de a trava existir
Diz "--- 5. evento antigo com a Mesa de som ligada na Sala"
Prepara '' $true
$pb = Abre; Start-Sleep 25
if (Liga) {
    $tm = Trilhas 'Mesa de som'
    $lin = @(Registro | Where-Object { $_ -match "\[BW rotas\] 'Mesa de som': rota travada desligada ao abrir" })
    Confere 'ao abrir, a rota travada que vinha ligada (Mesa de som na Sala) e desligada; as outras ficam' ($tm -eq '1,2' -and $lin.Count -eq 1) "($tm; $($lin.Count) linha)"
    try { $script:ws.Dispose() } catch {}
} else { Confere 'controle remoto ligou (evento antigo)' $false }
$ok = Fecha $pb; Confere 'fechou sozinho (evento antigo)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
