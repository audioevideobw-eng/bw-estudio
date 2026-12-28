# Prova da tela Som e rotas (3.14 no desenho): volume por fonte e por saida, modelos, o exemplo do dono. Maquina do GitHub.
# A tela e lida e clicada pela acessibilidade do Windows; o que cada clique fez e conferido por fora, pelo controle remoto.
# Uso: powershell -File provar-3.14c.ps1 -Bw C:\p\bw -Saida C:\p\saida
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

Diz "=== PROVA da tela SOM E ROTAS (3.14 no desenho) em $(Get-Date -Format u) ==="
Diz "maquina do GitHub, sem aparelho de som: Fone e Telao saem para arquivos de bancada (o som medido e o desses arquivos); a Sala aponta para um aparelho que nao existe"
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
$saidas = "SaidasDeBancada=true`nSaidaFone=arquivo:$($arqFone -replace '\\','/')`nSaidaTelao=arquivo:$($arqTelao -replace '\\','/')`nSaidaSala=$naoExiste`n"

# ---------- A. a tela
Diz "--- A. a tela"
Prepara $saidas
$pb = Abre; Start-Sleep 25
$id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$script:recusados = 0
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Confere 'fontes de prova criadas (2 tons)' ($script:recusados -eq 0) "($($script:recusados) recusados)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
Start-Sleep 4
Clica (Acha $id 'Rotas' 'Button') | Out-Null
Start-Sleep 2
$nomes = Nomes $id
Confere 'o botao Rotas abre a tela Som e rotas dentro da janela da mesa (sem janela solta)' (($nomes -contains 'Text|Som e rotas') -and -not (Acha $id 'Rotas de som' 'Window'))
Foto 'som-e-rotas'
$nomes | Sort-Object -Unique | Set-Content "$Saida\nomes-da-tela.txt" -Encoding UTF8
Confere 'cada fonte tem o nome (que escolhe), o nivel, o volume e o Aberto/Mudo' ((Frase $id 'Fonte de som: Tom B') -and [bool](Cursor $id 'Volume de Tom A') -and [bool](Cursor $id 'Volume de Tom B') -and (Tem $id 'Tom A: Aberto') -and (Tem $id 'Tom B: Aberto'))
$volumes = @('Gravação', 'Transmissão', 'Reunião', 'OUT PA SOM', 'OUT P2 FONE', 'OUT HDMI' | Where-Object { Cursor $id "Volume da saída $_" })
Confere 'cada uma das 6 saidas tem o volume dela, em 100%' ($volumes.Count -eq 6 -and ($nomes -contains 'Text|Volume da saída OUT P2 FONE: 100%') -and ($nomes -contains 'Text|Volume da saída Gravação: 100%')) "($($volumes -join ', '))"
Confere 'saidas de aparelho mostram o estado: Sala procurando o aparelho (nao existe), Fone e Telao tocando' (($nomes -contains 'Text|OUT PA SOM: procurando o aparelho') -and [bool](@($nomes | Where-Object { $_ -match '^Text\|OUT P2 FONE: tocando' }).Count) -and [bool](@($nomes | Where-Object { $_ -match '^Text\|OUT HDMI: tocando' }).Count))
Confere 'quem segue o Master, de fabrica: Transmissao, Sala e Telao sim; Fone nao; Gravacao e Reuniao nao tem a chave' ((Tem $id 'Transmissão segue o Master: sim') -and (Tem $id 'OUT PA SOM segue o Master: sim') -and (Tem $id 'OUT HDMI segue o Master: sim') -and (Tem $id 'OUT P2 FONE segue o Master: não') -and -not (Frase $id 'Gravação segue o Master') -and -not (Frase $id 'Reunião segue o Master'))
Confere 'os tres modelos estao la: Todos ouvem, Só no fone, Só gravação e ao vivo' ((Tem $id 'Modelo: Todos ouvem') -and (Tem $id 'Modelo: Só no fone') -and (Tem $id 'Modelo: Só gravação e ao vivo'))

# ---------- B. volume e mudo da fonte, conferidos por fora (controle remoto)
Diz "--- B. volume e Aberto/Mudo da fonte"
PoeCursor $id 'Volume de Tom B' -18 | Out-Null
$vb = (Pede 'GetInputVolume' @{ inputName = 'Tom B' }).responseData.inputVolumeDb
Confere 'cursor de Tom B em -9 dB: o programa diz -9 dB e a tela escreve -9 dB' ([Math]::Abs($vb + 9) -le 0.1 -and (Tem $id 'Volume de Tom B: -9 dB')) "($vb dB)"
PoeCursor $id 'Volume de Tom B' 0 | Out-Null
Aperta $id 'Tom B: Aberto'
$mb = (Pede 'GetInputMute' @{ inputName = 'Tom B' }).responseData.inputMuted
Confere 'Aberto vira Mudo: a fonte fica muda no programa' ($mb -eq $true -and (Tem $id 'Tom B: Mudo'))
Aperta $id 'Tom B: Mudo'
$mb = (Pede 'GetInputMute' @{ inputName = 'Tom B' }).responseData.inputMuted
Confere 'Mudo vira Aberto de novo' ($mb -eq $false -and (Tem $id 'Tom B: Aberto'))

# ---------- C. o som medido no arquivo do Fone
Diz "--- C. volume da saida, volume da fonte na saida, volume da fonte e Mudo, medidos no som que saiu no Fone"
Escolhe $id 'Tom A'
Confere 'tocar no nome escolhe a fonte: Tom A escolhida, e o pe da tela fala dela' ((Tem $id 'Fonte de som: Tom A (escolhida)') -and ($nomes = Nomes $id) -contains 'Text|Tom A: volume em cada saída')
Aperta $id 'Tom A em OUT P2 FONE: desligada'; Start-Sleep 4
PoeCursor $id 'Volume da saída OUT P2 FONE' 50 | Out-Null; Start-Sleep 4
PoeCursor $id 'Volume de Tom A em OUT P2 FONE' 50 | Out-Null; Start-Sleep 4
PoeCursor $id 'Volume de Tom A' -24 | Out-Null; Start-Sleep 4
Foto 'som-e-rotas-volumes'
Confere 'a tela escreve os tres volumes: saida Fone 50%, Tom A no Fone 50%, Tom A -12 dB' ((Tem $id 'Volume da saída OUT P2 FONE: 50%') -and (Tem $id 'Volume de Tom A em OUT P2 FONE: 50%') -and (Tem $id 'Volume de Tom A: -12 dB'))
PoeCursor $id 'Volume de Tom A' 0 | Out-Null; PoeCursor $id 'Volume de Tom A em OUT P2 FONE' 100 | Out-Null; PoeCursor $id 'Volume da saída OUT P2 FONE' 100 | Out-Null; Start-Sleep 4
Aperta $id 'Tom A: Aberto'; Start-Sleep 4
Aperta $id 'Tom A: Mudo'; Start-Sleep 4
Aperta $id 'Tom A em OUT P2 FONE: ligada'; Start-Sleep 4
Analisa @('niveis', $arqFone, '1,0.5,0.25,0.0628,1,0,1,0')

# ---------- D. modelos
Diz "--- D. os tres modelos, na fonte escolhida"
Escolhe $id 'Tom B'
Aperta $id 'Modelo: Só no fone'
$tb = Trilhas 'Tom B'
Confere 'Só no fone: Tom B fica so no Fone (mistura 5)' ($tb -eq '5') "($tb)"
Confere 'a frase de baixo diz para onde a fonte vai' (Frase $id 'Tom B toca só em: OUT P2 FONE. Não entra em: Gravação, Ao vivo, Reunião, OUT PA SOM e OUT HDMI.')
Aperta $id 'Modelo: Só gravação e ao vivo'
$tb = Trilhas 'Tom B'
Confere 'Só gravação e ao vivo: Tom B em Gravacao e Transmissao (1 e 2)' ($tb -eq '1,2') "($tb)"
Aperta $id 'Modelo: Todos ouvem'
$tb = Trilhas 'Tom B'
Confere 'Todos ouvem: Tom B nas 6' ($tb -eq '1,2,3,4,5,6' -and (Frase $id 'Tom B vai para todas as saídas.')) "($tb)"
Escolhe $id 'Mesa de som'
Aperta $id 'Modelo: Todos ouvem'
$tm = Trilhas 'Mesa de som'
Confere 'modelo nao passa por cima de trava: Mesa de som com Todos ouvem entra em tudo MENOS na Sala (microfonia)' ($tm -eq '1,2,3,5,6' -and (Tem $id 'Mesa de som em OUT PA SOM: travada, toque para liberar')) "($tm)"
Aperta $id 'Modelo: Só gravação e ao vivo'
$ta = Trilhas 'Tom A'
Confere 'modelo so mexe na fonte escolhida: Tom A continua como estava (1 e 2)' ($ta -eq '1,2') "($ta)"

# ---------- E. o exemplo do dono: um som que toca so numa saida de aparelho
Diz "--- E. exemplo do dono: Tom B toca SO no Telao; nao vai para a gravacao, nem para o Fone, nem para a Sala que sumiu"
Aperta $id 'Tom A: Aberto'      # o Tom A sai de cena (mudo): a gravacao so pode ter o que o Tom B mandar
Escolhe $id 'Tom B'
Aperta $id 'Modelo: Só no fone'
Aperta $id 'Tom B em OUT P2 FONE: ligada'
Aperta $id 'Tom B em OUT HDMI: desligada'
Aperta $id 'Tom B em OUT PA SOM: desligada'    # a Sala aponta para um aparelho que nao existe: o som dela nao pode cair em outra saida
$tb = Trilhas 'Tom B'
Confere 'Tom B ligado so no Telao e na Sala (misturas 4 e 6)' ($tb -eq '4,6') "($tb)"
Confere 'a frase: Tom B vai para Sala e Telão; nao entra em Gravação, Ao vivo, Reunião e Fone' (Frase $id 'Tom B vai para: OUT PA SOM e OUT HDMI. Não entra em: Gravação, Ao vivo, Reunião e OUT P2 FONE.')
Foto 'som-e-rotas-exemplo'
Pede 'StartRecord' $null | Out-Null; Start-Sleep 6
$grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
Copy-Item $arqFone (Join-Path $pasta 'fone-agora.f32') -Force; Copy-Item $arqTelao (Join-Path $pasta 'telao-agora.f32') -Force
if ($grav -and (Test-Path $grav)) { Analisa @('exemplo', $grav, (Join-Path $pasta 'fone-agora.f32'), (Join-Path $pasta 'telao-agora.f32')); Remove-Item $grav -Force -ErrorAction SilentlyContinue } else { Confere 'gravacao do exemplo existe' $false }
Confere 'a Sala continua procurando o aparelho; o programa segue' ((Nomes $id) -contains 'Text|OUT PA SOM: procurando o aparelho')

# ---------- F. Segue o Master e o que fica guardado
Diz "--- F. Segue o Master por saida, e o que fica guardado com o evento"
Aperta $id 'OUT P2 FONE segue o Master: não'
Confere 'a chave do Fone vira: Fone segue o Master: sim' (Tem $id 'OUT P2 FONE segue o Master: sim')
PoeCursor $id 'Volume da saída OUT HDMI' 80 | Out-Null
PoeCursor $id 'Volume de Tom B em OUT HDMI' 70 | Out-Null
Confere 'saida Telao em 80% e Tom B no Telao em 70%' ((Tem $id 'Volume da saída OUT HDMI: 80%') -and (Tem $id 'Volume de Tom B em OUT HDMI: 70%'))
Aperta $id 'Voltar para a mesa'; Start-Sleep 1
Confere 'Voltar para a mesa: a tela some e a mesa volta, com o botao Rotas' (-not ((Nomes $id) -contains 'Text|Som e rotas') -and [bool](Acha $id 'Rotas' 'Button'))
Confere 'todos os controles foram achados' ($script:semControle -eq 0) "($($script:semControle) nao achados)"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-som-e-rotas.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW (rotas|master)\]' } | Select-Object -Last 14 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

$pb = Abre; Start-Sleep 25; $id = $pb.Id
if (Liga) {
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
    Clica (Acha $id 'Rotas' 'Button') | Out-Null; Start-Sleep 2
    Escolhe $id 'Tom B'
    Confere 'ao abrir de novo: Telao em 80%, Tom B no Telao em 70% e o Fone seguindo o Master continuam' ((Tem $id 'Volume da saída OUT HDMI: 80%') -and (Tem $id 'Volume de Tom B em OUT HDMI: 70%') -and (Tem $id 'OUT P2 FONE segue o Master: sim'))
    Confere 'ao abrir de novo: as rotas do Tom B continuam (Sala e Telao)' ((Trilhas 'Tom B') -eq '4,6')
    Foto 'som-e-rotas-reaberto'
    try { $script:ws.Dispose() } catch {}
} else { Confere 'controle remoto ligou (segunda abertura)' $false }
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
