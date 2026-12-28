# Prova dos itens de SOM da noite de 28/12: nomes das saidas (A), Mistura da gravacao (B), Reuniao (C), Ajustes (I) e Rotas de video (K).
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
$script:recusados = 0
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Zoom da reunião'; inputKind = 'wasapi_process_output_capture'; inputSettings = @{ window = 'Zoom Meeting:ZPContentViewWndClass:Zoom.exe' }; sceneItemEnabled = $true } | Out-Null
Confere 'fontes de prova criadas (2 tons e a captura do som do Zoom)' ($script:recusados -eq 0) "($($script:recusados) recusados)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
Start-Sleep 4

# ---------- A. nomes das saidas e o botao Som da tela
Diz "--- A. nomes: OUT PA SOM, OUT HDMI, OUT P2 FONE; Rotas de audio; o OUT HDMI acompanha a tela"
DaFila 'Rotas de áudio' 'Som'; Start-Sleep 3
Maximiza 'Rotas de áudio'   # a janela nasce estreita e rola de lado: cheia, todas as colunas ficam a vista do rato
$nomes = Nomes $id
Confere 'a janela chama Rotas de áudio' ($nomes -contains 'Text|Rotas de áudio')
Confere 'as tres saidas de aparelho tem os nomes novos' ((Tem $id 'Aparelho de OUT PA SOM') -and (Tem $id 'Aparelho de OUT HDMI') -and (Tem $id 'Aparelho de OUT P2 FONE'))
# maiusculas contam: "Só no fone" (nome de modelo, com minuscula) nao e o nome antigo da saida
$velhos = @($nomes | Where-Object { $_ -cmatch '(^|[^A-Za-zÀ-ú])(Sala|Telão|Fone)([^A-Za-zÀ-ú]|$)' })
Confere 'nenhum nome antigo (Sala, Telão, Fone) sobrou na tela' ($velhos.Count -eq 0) "($($velhos.Count): $(($velhos | Select-Object -First 4) -join ' ; '))"
Confere 'as chaves guardadas NAO mudaram (SaidaSala, SaidaFone, SaidaTelao continuam no arquivo)' ((Ini 'SaidaSala') -eq $naoExiste -and (Ini 'SaidaTelao') -eq $idTelao -and (Ini 'SaidaFone') -like 'arquivo:*')
Confere 'OUT HDMI que ja tinha aparelho antes desta versao conta como escolhido a mao' (Tem $id 'OUT HDMI acompanha a tela: sim, mas o aparelho foi escolhido à mão')
Aperta $id 'OUT HDMI acompanha a tela: sim, mas o aparelho foi escolhido à mão'; Start-Sleep 1
Confere 'o botao Som da tela desliga' (Tem $id 'OUT HDMI acompanha a tela: não')
Aperta $id 'OUT HDMI acompanha a tela: não'; Start-Sleep 1
Confere 'ligar de novo solta a trava da escolha a mao' (Tem $id 'OUT HDMI acompanha a tela: sim')
Foto 'noite-rotas-de-audio'
# para o item C: libera a Mesa de som no PA (microfonia) e liga, com a reuniao ainda desligada
Aperta $id 'Mesa de som em OUT PA SOM: travada, toque para liberar'
Aperta $id 'Mesa de som em OUT PA SOM: travada, liberar mesmo?'; Start-Sleep 1
Aperta $id 'Mesa de som em OUT PA SOM: desligada'; Start-Sleep 2
$tm = Trilhas 'Mesa de som'
Confere 'preparo do item C: Mesa de som liberada e ligada no OUT PA SOM (mistura 4)' ($tm -match '(^|,)4(,|$)') "($tm)"

# ---------- B. Mistura da gravacao
Diz "--- B. Mistura da gravacao: marcar e desmarcar GRAVANDO, sem parar o arquivo"
Confere 'fechou a janela Rotas de áudio pelo X' (FechaJanela 'Rotas de áudio')
DaFila 'Som da gravação' 'Som'; Start-Sleep 3
Confere 'a janela abre com uma linha por fonte de som, marcadas as que entram no arquivo' ((Tem $id 'Tom A: entra na gravação') -and (Tem $id 'Tom B: entra na gravação'))
Confere 'o estado diz que o REC grava a mistura propria' (Frase $id 'O REC grava o que está marcado aqui')
Foto 'noite-mistura'
Pede 'StartRecord' $null | Out-Null; $t0 = Get-Date; Start-Sleep 5
$tb0 = Trilhas 'Tom B'
$bt = Acha $id 'Tom B: entra na gravação'; $tFora = ((Get-Date) - $t0).TotalSeconds; Clica $bt | Out-Null; Start-Sleep 5   # a marca e batida ANTES do clique
$tb1 = Trilhas 'Tom B'
Confere 'desmarcar Tom B gravando: sai so da Gravacao (mistura 1); a Transmissao (2) fica' ($tb0 -match '^1,2' -and $tb1 -notmatch '^1' -and $tb1 -match '(^|,)2(,|$)' -and (Tem $id 'Tom B: fora da gravação')) "($tb0 -> $tb1)"
Confere 'a gravacao NAO parou' ([bool](Pede 'GetRecordStatus' $null).responseData.outputActive)
Confere 'a tela conta: 1 fonte a menos no arquivo, e diz que esta gravando' ((Frase $id 'GRAVANDO o que está marcado aqui') -and (Frase $id 'inputs entram no arquivo'))
$bt = Acha $id 'Tom B: fora da gravação'; $tVolta = ((Get-Date) - $t0).TotalSeconds; Clica $bt | Out-Null; Start-Sleep 5
Confere 'marcar de novo: Tom B volta para a Gravacao' ((Trilhas 'Tom B') -match '^1,2' -and (Tem $id 'Tom B: entra na gravação'))
$grav = (Pede 'StopRecord' $null).responseData.outputPath
Start-Sleep 4
Confere 'registro: a troca foi com rampa e gravando, sem parar o arquivo' (@(Registro | Where-Object { $_ -match "\[BW mistura\] 'Tom B' (sai|entra) da gravacao \(com rampa\); GRAVANDO, sem parar o arquivo" }).Count -eq 2)
# a hora do toque vem do registro do programa: numa maquina lenta, a resposta do StartRecord chega segundos depois de a gravacao comecar
function HoraDe([string]$oque, [int]$qual = -1) { $l = @(Registro | Where-Object { $_ -match $oque }); if ($l.Count) { return [TimeSpan]::Parse(($l[$qual] -split ': ')[0]).TotalSeconds }; return $null }
$h0 = HoraDe 'Recording Start'; $h1 = HoraDe "'Tom B' em 1: desligada"; $h2 = HoraDe "'Tom B' em 1: ligada"
if ($h0 -and $h1 -and $h2) { Diz ("  toques pelo registro: {0:F2} e {1:F2} s (pelo relogio da prova: {2:F2} e {3:F2})" -f ($h1 - $h0), ($h2 - $h0), $tFora, $tVolta); $tFora = $h1 - $h0; $tVolta = $h2 - $h0 }
if ($grav -and (Test-Path $grav)) {
    $saidaPy = & python (Join-Path $PSScriptRoot 'analisar-mistura.py') $grav ("{0:F2}" -f $tFora) ("{0:F2}" -f $tVolta) 2>&1
    foreach ($l in $saidaPy) { $l = "$l"; Diz "  $l"; if ($l -match '^\[FALHOU\] (.*)$') { $falhas.Add($Matches[1]) } }
    Confere 'a analise do arquivo gravado terminou' ([bool](@($saidaPy | Where-Object { "$_" -match '^FIM DA LEITURA' }).Count))
    Remove-Item $grav -Force -ErrorAction SilentlyContinue
} else { Confere 'o arquivo da gravacao existe' $false }
Aperta $id 'Desmarcar todos'; Start-Sleep 2
Confere 'Desmarcar todas: a tela avisa que o arquivo sai sem som, e nenhuma fonte fica na Gravacao' ((Frase $id 'Nenhum input marcado: o arquivo sai sem som') -and (Trilhas 'Tom A') -notmatch '^1' -and (Trilhas 'Tom B') -notmatch '^1')
Aperta $id 'Marcar todos'; Start-Sleep 2
Confere 'Marcar todas: voltam' ((Trilhas 'Tom A') -match '^1' -and (Trilhas 'Tom B') -match '^1')

Confere 'fechou a janela Mistura da gravação pelo X' (FechaJanela 'Som da gravação')

# ---------- C. Reuniao
Diz "--- C. Reuniao: LIBERAR PARA O PA comeca desligado; o remoto nao vai ao PA nem ao HDMI; a mesa de som nao volta ao PA"
DaFila 'Reunião' 'Som' @('Reunião NO PA'); Start-Sleep 3
Confere 'a tela abre com a reuniao desligada e o remoto NAO liberado' ((Tem $id 'Reunião: desligada') -and (Tem $id 'Remoto liberado para o PA: não'))
Confere 'a tela diz onde apontar o alto-falante do Zoom' (Frase $id 'aponte o alto-falante para um aparelho que NÃO vá para a mesa de som')
Aperta $id 'Reunião: desligada'; Start-Sleep 1
Confere 'Reuniao ligada; o remoto achado sozinho e o Zoom da reunião, e NAO vai para o PA' ((Tem $id 'Reunião: ligada') -and (Frase $id 'Zoom da reunião NÃO vai para o PA nem para o HDMI'))
$ok = Espera { (Trilhas 'Mesa de som') -notmatch '(^|,)4(,|$)' } 5
Confere 'trava da mesa: com a reuniao ligada, a Mesa de som SAI do OUT PA SOM (estava liberada e ligada)' $ok "($(Trilhas 'Mesa de som'))"
Seis 'Mesa de som' @(1, 2, 4); Start-Sleep 3
Confere 'pedido de fora para por a Mesa de som no PA: recusado' ((Trilhas 'Mesa de som') -notmatch '(^|,)4(,|$)') "($(Trilhas 'Mesa de som'))"
Seis 'Zoom da reunião' @(1, 2, 4, 6); Start-Sleep 3
$tz = Trilhas 'Zoom da reunião'
Confere 'pedido de fora para por o remoto no PA (4) e no HDMI (6) sem liberar: recusado' ($tz -notmatch '(^|,)4(,|$)' -and $tz -notmatch '(^|,)6(,|$)') "($tz)"
Aperta $id 'Ouvir o remoto no fone: desligado'; Start-Sleep 2
Confere 'Ouvir no fone: o remoto entra no OUT P2 FONE (5) e continua fora do PA' ((Trilhas 'Zoom da reunião') -match '(^|,)5(,|$)' -and (Trilhas 'Zoom da reunião') -notmatch '(^|,)4(,|$)' -and (Tem $id 'Ouvir o remoto no fone: ligado')) "($(Trilhas 'Zoom da reunião'))"
Foto 'noite-reuniao-fechada'
Aperta $id 'Remoto liberado para o PA: não'; Start-Sleep 2
$tz = Trilhas 'Zoom da reunião'
Confere 'LIBERAR PARA O PA: o remoto entra no OUT PA SOM (4) e no OUT HDMI (6)' ($tz -match '(^|,)4(,|$)' -and $tz -match '(^|,)6(,|$)' -and (Tem $id 'Remoto liberado para o PA: sim')) "($tz)"
Confere 'a mesa mostra Reunião NO PA no botao (ou no item do menu Som, com a fila estreita)' (NaFila 'Reunião NO PA' 'Som')
Foto 'noite-reuniao-no-pa'
Aperta $id 'Remoto liberado para o PA: sim'
$ok = Espera { $t = Trilhas 'Zoom da reunião'; $t -notmatch '(^|,)4(,|$)' -and $t -notmatch '(^|,)6(,|$)' } 5
Confere 'tirar do PA: o remoto sai do PA e do HDMI em ate 5 s' $ok "($(Trilhas 'Zoom da reunião'))"
Aperta $id 'Remoto liberado para o PA: não'; Start-Sleep 2
Confere 'liberado de novo, para fechar o programa com o remoto NO PA' ((Trilhas 'Zoom da reunião') -match '(^|,)4(,|$)')

# a janela Reunião fica ABERTA e a reuniao LIGADA ate o fim, de proposito: e assim que a rodada 52225614259 nao fechou
Diz "  (a janela Reunião fica aberta, com a reuniao ligada e o remoto no PA, ate fechar o programa)"

# ---------- I. Ajustes
Diz "--- I. Ajustes: perfis, mesmas chaves das Configuracoes, trava gravando"
DaFila 'Ajustes do programa' ''; Start-Sleep 3
Confere 'a janela Ajustes abre com os tres perfis e as partes' ((Tem $id 'Perfil: Evento com transmissão') -and (Tem $id 'Perfil: Só gravação') -and (Tem $id 'Perfil: Reunião') -and (Tem $id 'Tamanho da imagem'))
$v0 = (Pede 'GetVideoSettings' $null).responseData
Aperta $id 'Perfil: Só gravação'; Start-Sleep 1
Confere 'o perfil so poe na tela: nada muda antes de Aplicar' ((Frase $id 'Toque em Aplicar para valer') -and (Pede 'GetVideoSettings' $null).responseData.baseWidth -eq $v0.baseWidth)
Aperta $id 'Aplicar'; Start-Sleep 4
$v1 = (Pede 'GetVideoSettings' $null).responseData
Confere 'Aplicar o perfil Só gravação: imagem em 1920 x 1080 a 60 quadros, de verdade no motor' ($v1.baseWidth -eq 1920 -and $v1.baseHeight -eq 1080 -and $v1.outputWidth -eq 1920 -and ($v1.fpsNumerator / $v1.fpsDenominator) -eq 60) "($($v1.baseWidth) x $($v1.baseHeight), saida $($v1.outputWidth) x $($v1.outputHeight), $($v1.fpsNumerator)/$($v1.fpsDenominator))"
Confere 'gravado pelas MESMAS chaves das Configuracoes (perfil: Video/BaseCX, OutputCX, FPSCommon)' ((Perfil 'BaseCX') -eq '1920' -and (Perfil 'OutputCX') -eq '1920' -and (Perfil 'FPSCommon') -eq '60') "(BaseCX $(Perfil 'BaseCX'), OutputCX $(Perfil 'OutputCX'), FPSCommon $(Perfil 'FPSCommon'))"
Pede 'StartRecord' $null | Out-Null; Start-Sleep 4
Confere 'gravando: a tela avisa que esta travado' (Frase $id 'No ar ou gravando: tamanho, quadros, som e servidor ficam travados')
Aperta $id 'Aplicar'; Start-Sleep 2
$v2 = (Pede 'GetVideoSettings' $null).responseData
Confere 'gravando: Aplicar nao muda a imagem e a gravacao continua' ($v2.baseWidth -eq 1920 -and [bool](Pede 'GetRecordStatus' $null).responseData.outputActive -and (Frase $id 'nada que derruba o sinal foi mudado'))
$g2 = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
if ($g2) { Remove-Item $g2 -Force -ErrorAction SilentlyContinue }
Aperta $id 'Perfil: Reunião'; Aperta $id 'Aplicar'; Start-Sleep 4
$v3 = (Pede 'GetVideoSettings' $null).responseData
Confere 'perfil Reunião aplicado: 1280 x 720 a 30 quadros' ($v3.baseWidth -eq 1280 -and $v3.baseHeight -eq 720 -and ($v3.fpsNumerator / $v3.fpsDenominator) -eq 30) "($($v3.baseWidth) x $($v3.baseHeight), $($v3.fpsNumerator)/$($v3.fpsDenominator))"
Confere 'a qualidade do perfil foi para a chave do motor (SimpleOutput/VBitrate = 2500)' ((Perfil 'VBitrate') -eq '2500') "($(Perfil 'VBitrate'))"
Foto 'noite-ajustes'
$comChave = @(Nomes $id | Where-Object { $_ -match 'live2|rtmp://|rtmps://' })
Confere 'nenhum servidor nem chave de transmissao aparece escrito na tela' ($comChave.Count -eq 0) "($($comChave.Count))"

Confere 'fechou a janela Ajustes pelo X' (FechaJanela 'Ajustes')

# ---------- K. Rotas de video
Diz "--- K. Rotas de video: uma coluna por saida, escolha unica, marcar nao liga"
DaFila 'Rotas de vídeo' 'Saídas'; Start-Sleep 3
$nomes = Nomes $id
Confere 'as duas partes estao la: SAÍDAS DE VÍDEO e EXTERNO' ([bool](@($nomes | Where-Object { $_ -like '*SAÍDAS DE VÍDEO*' }).Count) -and [bool](@($nomes | Where-Object { $_ -like '*EXTERNO*' }).Count))
Confere 'EXTERNO: a Transmissão mostra sempre o PROGRAMA e esta parada; a Câmera virtual diz que nao esta registrada' ((Frase $id 'Transmissão: mostra sempre o PROGRAMA') -and (Frase $id 'Transmissão: parada') -and (Frase $id 'Câmera virtual: não registrada neste PC'))
$colunas = @($nomes | ForEach-Object { if ($_ -match '\|PROGRAMA \(NO AR\) em (.+): (escolhida|na tela|não)$') { $Matches[1] } } | Where-Object { $_ -ne 'Câmera virtual' } | Sort-Object -Unique)
Diz "  colunas de saida de video: $($colunas -join ', ')"
$daMesa = $colunas | Select-Object -First 1; $cabeca = $colunas | Select-Object -Last 1   # a primeira e a tela da mesa; a ultima, o canto de bancada
if ($colunas.Count -ge 2) {
    Aperta $id "${daMesa}: desligada"; Start-Sleep 1
    Confere 'a tela da MESA aparece dita, e ligar nela e recusado com o motivo' ((Tem $id "${daMesa}: desligada") -and (Frase $id 'Esta é a tela da mesa')) "($daMesa)"
}
Confere 'a saida de bancada aparece como coluna, desligada' ([bool]$cabeca -and (Tem $id "${cabeca}: desligada")) "($cabeca)"
if ($cabeca) {
    Confere 'a coluna nasce com o PROGRAMA escolhido e nao ligada' (Tem $id "PROGRAMA (NO AR) em ${cabeca}: escolhida")
    Aperta $id "Palco aberto em ${cabeca}: não"; Start-Sleep 1
    $marcadas = @(Nomes $id | Where-Object { $_ -like "* em ${cabeca}: *" -and $_ -notlike '*: não' })
    Confere 'marcar Palco aberto (linha a vista do rato): so ela fica marcada na coluna (escolha unica) e a tela NAO liga' ($marcadas.Count -eq 1 -and $marcadas[0] -like "*Palco aberto em ${cabeca}: escolhida" -and (Tem $id "${cabeca}: desligada")) "($($marcadas -join ' ; '))"
    $hdmiAntes = Ini 'SaidaTelao'
    Aperta $id "${cabeca}: desligada"; Start-Sleep 2
    Confere 'ligar no alto da coluna: a saida liga e a celula passa a dizer na tela' ((Tem $id "${cabeca}: ligada") -and (Tem $id "Palco aberto em ${cabeca}: na tela"))
    Confere 'a mesa mostra que ha saida ligada' (Frase $id 'Saídas de imagem ligadas:')
    Foto 'noite-rotas-de-video'
    Aperta $id "PREVIEW em ${cabeca}: não"; Start-Sleep 1
    Confere 'trocar com a tela ligada: PRÉVIA na tela, Palco aberto desmarcada' ((Tem $id "PREVIEW em ${cabeca}: na tela") -and (Tem $id "Palco aberto em ${cabeca}: não"))
    # item A: a tela ligada nao tem aparelho de som com o nome dela: avisa e NAO troca o OUT HDMI
    $linhaHdmi = @(Registro | Where-Object { $_ -match '\[BW saidas\] tela ligada' })
    Confere 'item A: ao ligar a tela, o OUT HDMI procurou o som dela, nao achou (bancada) e NAO trocou de aparelho' ($linhaHdmi.Count -ge 1 -and "$($linhaHdmi[-1])" -match 'nao trocou' -and (Ini 'SaidaTelao') -eq $hdmiAntes) "($(("$($linhaHdmi | Select-Object -Last 1)") -replace '^[\d:.]+ ', ''))"
    Aperta $id "${cabeca}: ligada"; Start-Sleep 1
    Confere 'desligar no alto da coluna' (Tem $id "${cabeca}: desligada")
}
Confere 'fechou a janela Rotas de vídeo pelo X' (FechaJanela 'Rotas de vídeo')
Confere 'todos os controles foram achados e aceitaram o comando' ($script:semControle -eq 0) "($($script:semControle) falhas)"

try { $script:ws.Dispose() } catch {}
$ok = FechaDizendo $pb 'noite-nao-fechou'; Confere 'fechou sozinho com UM pedido (janela Reunião aberta, reuniao ligada, remoto no PA)' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-noite-som.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW (reuniao|mistura|ajustes|rotas de video)\]|\[BW saidas\] (tela ligada|OUT HDMI)' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Confere 'arquivo deste PC: o OUT HDMI acompanha a tela e a trava da escolha a mao foi solta' ((Ini 'HdmiSegueATela') -eq 'true' -and (Ini 'SaidaTelaoAMao') -eq 'false') "(HdmiSegueATela=$(Ini 'HdmiSegueATela'); SaidaTelaoAMao=$(Ini 'SaidaTelaoAMao'))"
$evento = Get-Content (Join-Path $appBW 'basic\scenes\Convencao.json') -Raw -Encoding UTF8 | ConvertFrom-Json
Confere 'arquivo do evento: a reuniao ligada e guardada; o liberado NAO e guardado' ($evento.modules.bw_reuniao.ligada -eq $true -and $null -eq $evento.modules.bw_reuniao.liberada) "(ligada=$($evento.modules.bw_reuniao.ligada))"

Diz "--- abre de novo: fechou com o remoto NO PA; tem de abrir com o PA fechado"
$pb = Abre; Start-Sleep 25; $id = $pb.Id
if (Liga) {
    Start-Sleep 3
    $tz = Trilhas 'Zoom da reunião'
    Confere 'aberto de novo: o remoto NAO esta no PA nem no HDMI (o evento foi salvo com ele la)' ($tz -notmatch '(^|,)4(,|$)' -and $tz -notmatch '(^|,)6(,|$)') "($tz)"
    Confere 'registro: evento aberto com a reuniao ligada e o remoto NAO liberado' (@(Registro | Where-Object { $_ -match '\[BW reuniao\] evento aberto: reuniao ligada; remoto NAO liberado' }).Count -eq 1)
    DaFila 'Reunião' 'Som' @('Reunião NO PA'); Start-Sleep 3
    Confere 'aberto de novo: a tela mostra Reunião ligada e LIBERAR desligado' ((Tem $id 'Reunião: ligada') -and (Tem $id 'Remoto liberado para o PA: não'))
    Seis 'Zoom da reunião' @(1, 2, 4); Start-Sleep 3
    Confere 'aberto de novo: pedido de fora para por o remoto no PA continua recusado' ((Trilhas 'Zoom da reunião') -notmatch '(^|,)4(,|$)')
    try { $script:ws.Dispose() } catch {}
} else { Confere 'aberto de novo: controle remoto ligou' $false }
$ok = FechaDizendo $pb 'noite-nao-fechou-2'; Confere 'fechou sozinho (segunda vez)' $ok

Diz "NAO PROVADO AQUI: o casamento da tela com o aparelho de som do HDMI (a maquina nao tem monitor nem som de verdade: so o caminho de NAO trocar); a troca de servico, servidor e chave de transmissao nos Ajustes; o botao Avancado; os atalhos repetidos; Mistura com o REC em Master, Switcher ou Interface; as escutas recusadas com a reuniao ligada; a imagem que sai na tela pelas Rotas de video (a prova 3.17 mede o motor); os botoes Zoom, Teams e Meet com os programas de verdade."
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
