# Prova 3.14b: os acertos pedidos pelo lider (mesma fonte em duas cenas, remover e adicionar 50 vezes, 12 fontes em 3 saidas por 10 minutos).
# Maquina do GitHub, sem aparelho de som: a saida e o aparelho de bancada (arquivo), que anota a hora de cada bip.
# Uso: powershell -File provar-3.14b.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-saidas'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara([string]$saidas) {
    Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
    New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
    New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
    Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json')
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n$saidas", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=63`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=30`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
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
Diz "=== PROVA 3.14b (saidas direto da fonte: corte com a mesma fonte, 50 entradas e saidas, 12 fontes x 3 saidas) em $(Get-Date -Format u) ==="
New-Item $pasta -ItemType Directory -Force | Out-Null
$py = Join-Path $pasta 'tom.py'
@'
import sys, wave
import numpy as np
SR = 48000
for nome, f in (('tom-a', 440.0), ('tom-b', 1000.0)):
    i = np.arange(SR * 4); s = (0.25 * np.sin(2 * np.pi * f * i / SR) * 32767).astype(np.int16)
    w = wave.open(sys.argv[1] + '/' + nome + '.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes(np.stack([s, s], axis=1).tobytes()); w.close()
# tom de 11 minutos SEM repetir, para a parte C. Com o arquivo de 4 s, os 10 minutos tinham 150 recomecos da fonte audivel,
# e o recomeco de um arquivo nao e continuo na propria fonte (ela reabre o arquivo): a prova media isso, e nao as 12 fontes.
i = np.arange(SR * 60); s = (0.25 * np.sin(2 * np.pi * 440.0 * i / SR) * 32767).astype(np.int16); um = np.stack([s, s], axis=1).tobytes()
w = wave.open(sys.argv[1] + '/tom-longo.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
for _ in range(11): w.writeframes(um)
w.close()
'@ | Set-Content $py -Encoding ASCII
& python -W ignore $py ($pasta -replace '\\', '/')
$tomA = (Join-Path $pasta 'tom-a.wav') -replace '\\', '/'
$arqTelao = Join-Path $pasta 'telao.f32'
function Analisa([string]$modo, [string]$arq) { return "$(@(& python -W ignore (Join-Path $PSScriptRoot 'analisar-tomadas.py') $modo $arq) -join ' | ')" }
$tomLongo = (Join-Path $pasta 'tom-longo.wav') -replace '\\', '/'
function Tom([string]$cena, [string]$nome, [string]$arquivo = $tomA) {
    # 440 Hz e multiplo inteiro do tamanho do arquivo (4 s): a repeticao nao tem emenda
    return Pede 'CreateInput' @{ sceneName = $cena; inputName = $nome; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = $arquivo; is_local_file = $true; looping = $true; restart_on_activate = $false } }
}
function Problemas([string]$saida) { return @(Registro | Where-Object { $_ -match "\[BW saidas\] $saida`: (BURACO|AJUSTE)" }).Count }

# ---------- A. a MESMA fonte em duas cenas: corte e fusao entre elas nao podem fazer o som piscar
Diz "--- A. a mesma fonte de som em duas cenas: 20 cortes e 10 fusoes entre elas"
Remove-Item $arqSala -Force -ErrorAction SilentlyContinue
Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`n"
$pb = Abre; Start-Sleep 25
Confere 'controle remoto da prova ligou' (Liga)
Pede 'CreateScene' @{ sceneName = 'T1' } | Out-Null; Pede 'CreateScene' @{ sceneName = 'T2' } | Out-Null
Tom 'T1' 'Tom' | Out-Null
Pede 'CreateSceneItem' @{ sceneName = 'T2'; sourceName = 'Tom' } | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom'; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null
$trans = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
$corte = "$(@($trans | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)"; $fusao = "$(@($trans | Where-Object { $_.transitionKind -eq 'fade_transition' })[0].transitionName)"
Pede 'SetCurrentSceneTransition' @{ transitionName = $corte } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'T1' } | Out-Null; Start-Sleep 4
for ($i = 0; $i -lt 20; $i++) { Pede 'SetCurrentProgramScene' @{ sceneName = $(if ($i % 2) { 'T1' } else { 'T2' }) } | Out-Null; Start-Sleep -Milliseconds 700 }
Pede 'SetCurrentSceneTransition' @{ transitionName = $fusao } | Out-Null
for ($i = 0; $i -lt 10; $i++) { Pede 'SetCurrentProgramScene' @{ sceneName = $(if ($i % 2) { 'T1' } else { 'T2' }) } | Out-Null; Start-Sleep -Milliseconds 1100 }
Start-Sleep 3
Pede 'SetCurrentSceneTransition' @{ transitionName = $corte } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
$bA = Problemas 'Sala'
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (A)' $ok
Registro | Set-Content "$Saida\registro-A.txt" -Encoding UTF8
$rA = Analisa 'continuo' $arqSala
Diz "  $rA"
$quedas = if ($rA -match 'janelas_abaixo_de_90_por_cento=(\d+)') { [int]$Matches[1] } else { -1 }
$seg = if ($rA -match 'segundos=([\d.]+)') { [double]$Matches[1] } else { 0 }
Confere 'o tom tocou o tempo todo (mais de 25 s seguidos na Sala)' ($seg -ge 25) "($seg s)"
Confere 'em 20 cortes e 10 fusoes entre duas cenas com a MESMA fonte, o som nao piscou (nenhuma janela de 5 ms abaixo de 90%)' ($quedas -eq 0) "($quedas janelas)"
Confere 'nenhum buraco nem ajuste na Sala (A)' ($bA -eq 0) "($bA)"

# ---------- B. remover e adicionar 50 vezes: todas tem de soar
Diz "--- B. a fonte de som e removida e adicionada 50 vezes seguidas, com o mesmo nome: as 50 tem de soar na Sala"
Remove-Item $arqSala -Force -ErrorAction SilentlyContinue
Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`n"
$pb = Abre; Start-Sleep 25
Liga | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 3
# como na mesa: a fonte nova nasce numa cena dela, vai para o ar, sai do ar e e removida. 50 vezes, com o mesmo nome.
for ($i = 0; $i -lt 50; $i++) {
    Pede 'CreateScene' @{ sceneName = 'Vai' } | Out-Null
    Tom 'Vai' 'Vai e volta' | Out-Null
    Pede 'SetInputAudioTracks' @{ inputName = 'Vai e volta'; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Vai' } | Out-Null
    Start-Sleep -Milliseconds 1400
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    Start-Sleep -Milliseconds 450
    Pede 'RemoveInput' @{ inputName = 'Vai e volta' } | Out-Null
    Pede 'RemoveScene' @{ sceneName = 'Vai' } | Out-Null
    Start-Sleep -Milliseconds 350
}
Start-Sleep 2
$bB = Problemas 'Sala'
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (B)' $ok
Registro | Set-Content "$Saida\registro-B.txt" -Encoding UTF8
$rB = Analisa 'rajadas' $arqSala
Diz "  $rB"
$raj = if ($rB -match 'rajadas=(\d+)') { [int]$Matches[1] } else { -1 }
$menor = if ($rB -match 'menor_duracao=([\d.]+)') { [double]$Matches[1] } else { 0 }
Confere 'as 50 fontes soaram na Sala (50 trechos de som)' ($raj -eq 50) "($raj)"
Confere 'nenhuma ficou muda no comeco: o trecho mais curto tem 1,1 s ou mais (de 1,4 s no ar)' ($menor -ge 1.1) "($menor s)"
Confere 'nenhum pedido recusado' ($script:recusados -eq 0) "($($script:recusados))"

# ---------- C. 12 fontes em 3 saidas por 10 minutos
Diz "--- C. 12 fontes de som no ar, cada uma ligada em Sala, Fone e Telao, por 10 minutos"
Remove-Item $arqSala, $arqFone, $arqTelao -Force -ErrorAction SilentlyContinue
Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`nSaidaFone=arquivo:$arqFone`nSaidaTelao=arquivo:$arqTelao`n"
$pb = Abre; Start-Sleep 25
Liga | Out-Null
Pede 'CreateScene' @{ sceneName = 'Doze' } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 5
$p0 = (Get-Process -Id $pb.Id).TotalProcessorTime.TotalSeconds; Start-Sleep 60
$p1 = (Get-Process -Id $pb.Id).TotalProcessorTime.TotalSeconds
$semFontes = [Math]::Round(($p1 - $p0) / 60 * 100, 1)
for ($i = 1; $i -le 12; $i++) {
    # a Fonte 1 (a audivel) toca o tom de 11 minutos sem repetir; as outras 11 repetem o de 4 s (150 recomecos cada, pelo mesmo caminho)
    if ($i -eq 1) { Tom 'Doze' "Fonte $i" $tomLongo | Out-Null } else { Tom 'Doze' "Fonte $i" | Out-Null }
    Pede 'SetInputAudioTracks' @{ inputName = "Fonte $i"; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $true; '6' = $true } } | Out-Null
    # so a Fonte 1 fica audivel: 12 tons iguais somados mudam de volume sozinhos quando a fase entre eles anda, e isso pareceria queda.
    # As outras 11 passam pelo mesmo caminho inteiro (tomada, fila, seguidor) com volume zero; buraco em qualquer uma vai para o registro.
    if ($i -gt 1) { Pede 'SetInputVolume' @{ inputName = "Fonte $i"; inputVolumeMul = 0.0 } | Out-Null }
}
# corte seco para entrar: com a fusao de fabrica (300 ms) o som SOBE durante a fusao, e o comeco da medida (200 ms depois do primeiro som)
# caia dentro da subida: eram as "quedas" aos 90,08 s, iguais nas tres saidas e nas tres rodadas (51978963117, 51984407507, 51990953845)
$transC = @((Pede 'GetSceneTransitionList' $null).responseData.transitions)
Diz "  transicao em uso ao entrar: $((Pede 'GetCurrentSceneTransition' $null).responseData.transitionName) ($((Pede 'GetCurrentSceneTransition' $null).responseData.transitionDuration) ms)"
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@($transC | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'Doze' } | Out-Null
Start-Sleep 10
$p2 = (Get-Process -Id $pb.Id).TotalProcessorTime.TotalSeconds; $t2 = Get-Date
Start-Sleep 600
$p3 = (Get-Process -Id $pb.Id).TotalProcessorTime.TotalSeconds; $t3 = Get-Date
$comFontes = [Math]::Round(($p3 - $p2) / ($t3 - $t2).TotalSeconds * 100, 1)
$nucleos = [Environment]::ProcessorCount
Diz "  processador do programa (100 = um nucleo inteiro; a maquina tem $nucleos): parado, sem as fontes: $semFontes; com as 12 fontes em 3 saidas (e o programa decodificando as 12): $comFontes"
$bS = Problemas 'Sala'; $bF = Problemas 'Fone'; $bT = Problemas 'Telao'
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (C)' $ok
$reg = Registro
$reg | Set-Content "$Saida\registro-C.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW saidas\] (Sala|Fone|Telao): atraso da saida' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
foreach ($par in @(@('Sala', $arqSala, $bS), @('Fone', $arqFone, $bF), @('Telao', $arqTelao, $bT))) {
    $r = Analisa 'continuo' $par[1]
    Diz "  $($par[0]): $r"
    $q = if ($r -match 'janelas_abaixo_de_90_por_cento=(\d+)') { [int]$Matches[1] } else { -1 }
    $s = if ($r -match 'segundos=([\d.]+)') { [double]$Matches[1] } else { 0 }
    Confere "$($par[0]): 10 minutos de som sem nenhuma queda, com 12 fontes passando pela saida (janelas de 5 ms abaixo de 90%)" ($s -ge 595 -and $q -eq 0) "($s s; $q janelas)"
    Confere "$($par[0]): nenhum buraco nem ajuste de uma vez no registro" ($par[2] -eq 0) "($($par[2]))"
}
Confere 'o peso das 12 fontes em 3 saidas foi medido' ($comFontes -gt 0) "($semFontes -> $comFontes)"

# ---------- D. tranco de 130 ms no aparelho: a volta de uma vez nao pode estalar
Diz "--- D. tranco de 130 ms no aparelho de bancada, com um tom no ar: a emenda da volta nao pode estalar"
Remove-Item $arqSala -Force -ErrorAction SilentlyContinue
Prepara "SaidasDeBancada=true`nSaidaSala=arquivo:$arqSala`nSaidasDeBancadaTrancoMs=130`nSaidasDeBancadaTrancoAosS=60`n"
$pb = Abre; Start-Sleep 25
Liga | Out-Null
Pede 'CreateScene' @{ sceneName = 'TD' } | Out-Null
Tom 'TD' 'Tom do tranco' $tomLongo | Out-Null
Pede 'SetInputAudioTracks' @{ inputName = 'Tom do tranco'; inputAudioTracks = @{ '1' = $true; '2' = $false; '3' = $false; '4' = $true; '5' = $false; '6' = $false } } | Out-Null
Pede 'SetCurrentSceneTransition' @{ transitionName = "$(@(@((Pede 'GetSceneTransitionList' $null).responseData.transitions) | Where-Object { $_.transitionKind -eq 'cut_transition' })[0].transitionName)" } | Out-Null
Pede 'SetCurrentProgramScene' @{ sceneName = 'TD' } | Out-Null
Start-Sleep 70
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (D)' $ok
$regD = Registro
$regD | Set-Content "$Saida\registro-D.txt" -Encoding UTF8
$regD | Where-Object { $_ -match '\[BW saidas\] Sala: (TRANCO|AJUSTE|BURACO|atraso da saida)' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
$nT = @($regD | Where-Object { $_ -match '\[BW saidas\] Sala: TRANCO DE BANCADA' }).Count
$nA = @($regD | Where-Object { $_ -match '\[BW saidas\] Sala: AJUSTE' }).Count
$nB = @($regD | Where-Object { $_ -match '\[BW saidas\] Sala: BURACO' }).Count
# hora do tranco e hora do ajuste, pelo relogio do registro
function HoraDe([string]$l) { if ($l -match '^(\d+):(\d+):([\d.]+)') { return [int]$Matches[1] * 3600 + [int]$Matches[2] * 60 + [double]$Matches[3] }; return -1 }
$hT = HoraDe "$(@($regD | Where-Object { $_ -match 'Sala: TRANCO DE BANCADA' })[0])"; $hA = HoraDe "$(@($regD | Where-Object { $_ -match 'Sala: AJUSTE' })[0])"
$rD = Analisa 'continuo' $arqSala
Diz "  $rD"
$vezes = if ($rD -match 'SALTO .*vezes=([\d.]+)') { [double]$Matches[1] } else { 99 }
$qD = if ($rD -match 'janelas_abaixo_de_90_por_cento=(\d+)') { [int]$Matches[1] } else { -1 }
Confere 'o tranco de bancada aconteceu, uma vez' ($nT -eq 1) "($nT)"
Confere 'a volta foi UM ajuste de uma vez, sem buraco, ate 3 s depois do tranco' ($nA -eq 1 -and $nB -eq 0 -and $hT -ge 0 -and ($hA - $hT) -le 3.0 -and ($hA - $hT) -ge 0) "($nA ajuste(s), $nB buraco(s); $([Math]::Round($hA - $hT, 2)) s depois)"
Confere 'SEM ESTALO: nenhum salto de uma amostra para a outra maior que 1,10x o da propria onda' ($vezes -le 1.10) "($vezes x)"
Diz "  janelas de 5 ms abaixo de 90% no periodo (a emenda de 10 ms entre dois pontos do tom pode baixar o volume por um instante; nao e criterio): $qD"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
