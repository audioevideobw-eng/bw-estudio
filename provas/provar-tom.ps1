# Controle pedido pelo lider (28/12 03h35): o Tom A caiu por um quarto de segundo, 2 s antes do primeiro toque, em 2 de 5 rodadas.
# Mesma gravacao, do mesmo jeito, 5 vezes SEM abrir a Mistura e 5 vezes COM ela aberta (sem tocar em nada). No pacote 7 a Mistura nao existe: so as 5 SEM.
# Uso: powershell -File provar-tom.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
Diz "=== CONTROLE DO TOM A (por que ele falha um quarto de segundo no comeco da gravacao) em $(Get-Date -Format u) ==="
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
    $b = Acha $id $nome 'Button'
    if ($b -and $b.Current.BoundingRectangle.Width -gt 2) { Clica $b | Out-Null; return }
    $m = Acha $id "Menu: $grupo"; if (-not $m) { Diz "  (nem o botao '$nome' nem o menu '$grupo')"; $script:semControle++; return }
    Clica $m | Out-Null
    foreach ($n in (@($nome) + $noMenu)) { $i = Acha $id $n 'MenuItem'; if ($i) { Clica $i | Out-Null; return } }
    Diz "  (sem '$nome' no menu '$grupo'; itens: $((@(Nomes $id | Where-Object { $_ -like 'MenuItem|*' }) -join ' ; '))"; $script:semControle++
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
}
# o texto do botao da fila (ou do item do menu, se a fila esta estreita) e este?
function NaFila([string]$texto, [string]$grupo) {
    $b = Acha $id $texto 'Button'; if ($b -and $b.Current.BoundingRectangle.Width -gt 2) { return $true }
    $m = Acha $id "Menu: $grupo"; if (-not $m) { return $false }
    Clica $m | Out-Null; $tem = [bool](Acha $id $texto 'MenuItem'); [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1; return $tem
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

$temMistura = $null
$tabela = @()
function Volta([string]$modo, [int]$n) {
    Prepara $saidas
    $pb = Abre; Start-Sleep 25
    $script:id = $pb.Id
    if (-not (Liga)) { Diz "  [$modo $n] o controle remoto nao ligou"; try { Stop-Process -Id $pb.Id -Force } catch {}; return }
    Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom A'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-a.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
    Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Tom B'; inputKind = 'ffmpeg_source'; inputSettings = @{ local_file = (Join-Path $pasta 'tom-b.wav'); is_local_file = $true; looping = $true }; sceneItemEnabled = $true } | Out-Null
    Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null
    $aberta = $false
    if ($modo -like 'IGUAL*') {
        # os MESMOS passos da prova da noite ate a gravacao comecar (parte A inteira e a abertura da Mistura), no mesmo ritmo
        Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Zoom da reunião'; inputKind = 'wasapi_process_output_capture'; inputSettings = @{ window = 'Zoom Meeting:ZPContentViewWndClass:Zoom.exe' }; sceneItemEnabled = $true } | Out-Null
        Start-Sleep 4
        DaFila 'Rotas de áudio' 'Som'; Start-Sleep 3
        Maximiza 'Rotas de áudio'
        $nomes = Nomes $script:id
        [void](Tem $script:id 'Aparelho de OUT PA SOM'); [void](Tem $script:id 'Aparelho de OUT HDMI'); [void](Tem $script:id 'OUT HDMI acompanha a tela: sim, mas o aparelho foi escolhido à mão')
        Aperta $script:id 'OUT HDMI acompanha a tela: sim, mas o aparelho foi escolhido à mão'; Start-Sleep 1
        [void](Tem $script:id 'OUT HDMI acompanha a tela: não')
        Aperta $script:id 'OUT HDMI acompanha a tela: não'; Start-Sleep 1
        [void](Tem $script:id 'OUT HDMI acompanha a tela: sim')
        Foto "tom-$modo-$n-rotas"
        Aperta $script:id 'Mesa de som em OUT PA SOM: travada, toque para liberar'
        Aperta $script:id 'Mesa de som em OUT PA SOM: travada, liberar mesmo?'; Start-Sleep 1
        Aperta $script:id 'Mesa de som em OUT PA SOM: desligada'; Start-Sleep 2
        [void](Trilhas 'Mesa de som')
        [void](FechaJanela 'Rotas de áudio')
        if ($modo -eq 'IGUAL') {
            DaFila 'Mistura da gravação' 'Som' @('Mistura'); Start-Sleep 3
            $aberta = [bool](Acha $script:id 'Tom A: entra na gravação'); [void](Frase $script:id 'O REC grava a mistura própria')
        } else { Start-Sleep 6 }   # o mesmo tempo, sem abrir a Mistura
        Foto "tom-$modo-$n-antes"
        Pede 'StartRecord' $null | Out-Null; Start-Sleep 14
        $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
    } else {
    Start-Sleep 30   # na prova da noite a gravacao comeca uns 60 a 70 s depois de as fontes nascerem
    if ($modo -eq 'COM') {
        DaFila 'Mistura da gravação' 'Som' @('Mistura'); Start-Sleep 3
        $aberta = [bool](Acha $script:id 'Tom A: entra na gravação')
        if (-not $aberta) { Diz "  [$modo $n] a janela Mistura nao abriu nesta versao" }
    } else { Start-Sleep 5 }
    Start-Sleep 20
    Pede 'StartRecord' $null | Out-Null; Start-Sleep 14
    $grav = (Pede 'StopRecord' $null).responseData.outputPath; Start-Sleep 4
    }
    $reg = Registro
    $atrasados = "$(@($reg | Where-Object { $_ -match 'Number of lagged frames' }) | Select-Object -Last 1)" -replace '^.*stalls: ', ''
    $fila = @($reg | Where-Object { $_ -match 'audio buffering' }).Count
    $linha = 'sem arquivo'
    if ($grav -and (Test-Path $grav)) {
        $saidaPy = @(& python (Join-Path $PSScriptRoot 'analisar-tom.py') $grav 2>&1)
        $linha = "$(@($saidaPy | Where-Object { "$_" -match '^TOM' }) | Select-Object -First 1)"
        foreach ($l in $saidaPy) { if ("$l" -notmatch '^TOM') { Diz "      $l" } }
        Remove-Item $grav -Force -ErrorAction SilentlyContinue
    }
    Diz ("  [{0} {1}] {2} | quadros atrasados: {3} | avisos de fila de som no registro: {4}{5}" -f $modo, $n, $linha, $(if ($atrasados) { $atrasados } else { '0' }), $fila, $(if ($modo -in 'COM', 'IGUAL') { " | Mistura aberta: $aberta" } else { '' }))
    $script:tabela += [pscustomobject]@{ modo = $modo; n = $n; caiu = ($linha -match 'CAIU'); aberta = $aberta; linha = $linha }
    if ($modo -eq 'COM' -and $n -eq 1) { $script:temMistura = $aberta }
    $reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-tom-$modo-$n.txt" -Encoding UTF8
    try { $script:ws.Dispose() } catch {}
    $p = $pb; foreach ($i in 1..6) { $p.Refresh(); try { $p.CloseMainWindow() | Out-Null } catch {}; if ($p.WaitForExit(6000)) { break } }
    if (-not $p.HasExited) { try { Stop-Process -Id $p.Id -Force } catch {}; Diz "  [$modo $n] encerrado a forca" }
    Start-Sleep 3
}
Diz "limite, o mesmo da prova da noite: o Tom A (440 Hz) nao pode mudar mais de 1 dB em nenhum quarto de segundo do arquivo"
$serie = "$(Get-Content (Join-Path $PSScriptRoot '..\pedidos\provar-tom.txt') -TotalCount 2 | Select-Object -Last 1)".Trim()
if ($serie -eq 'igual') {
    Diz "serie IGUAL: os mesmos passos da prova da noite ate a gravacao, 6 vezes com a Mistura aberta e 6 sem abrir, alternadas"
    foreach ($n in 1..6) { Volta 'IGUAL' $n; Volta 'IGUAL-SEM' $n }
    $ig = @($tabela | Where-Object { $_.modo -eq 'IGUAL' }); $is = @($tabela | Where-Object { $_.modo -eq 'IGUAL-SEM' })
    Diz ("RESULTADO DA SERIE IGUAL: com a Mistura aberta, o Tom A caiu em {0} de {1}; sem abrir a Mistura, em {2} de {3}" -f @($ig | Where-Object { $_.caiu }).Count, $ig.Count, @($is | Where-Object { $_.caiu }).Count, $is.Count)
    Diz "=== FIM ==="
    exit 0
}
foreach ($n in 1..5) { Volta 'SEM' $n }
Volta 'COM' 1
if ($temMistura) { foreach ($n in 2..5) { Volta 'COM' $n } } else { Diz "  esta versao nao tem a janela Mistura: so o lado SEM vale" }
$sem = @($tabela | Where-Object { $_.modo -eq 'SEM' }); $com = @($tabela | Where-Object { $_.modo -eq 'COM' -and $_.aberta })
Diz ("RESULTADO: SEM a Mistura aberta, o Tom A caiu em {0} de {1} gravacoes; COM ela aberta, em {2} de {3}" -f @($sem | Where-Object { $_.caiu }).Count, $sem.Count, @($com | Where-Object { $_.caiu }).Count, $com.Count)
Confere 'SEM a Mistura aberta: o Tom A nao cai em nenhuma das gravacoes' (@($sem | Where-Object { $_.caiu }).Count -eq 0 -and $sem.Count -eq 5) "($(@($sem | Where-Object { $_.caiu }).Count) de $($sem.Count))"
if ($com.Count) { Confere 'COM a Mistura aberta: o Tom A nao cai em nenhuma das gravacoes' (@($com | Where-Object { $_.caiu }).Count -eq 0) "($(@($com | Where-Object { $_.caiu }).Count) de $($com.Count))" }
Diz "=== FIM: $($falhas.Count) falha(s) ==="
exit 0
