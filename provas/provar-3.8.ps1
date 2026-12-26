# Prova da tarefa 3.8: controle remoto (so neste computador, sempre com senha) e atalhos do BW. Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.8.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-controle'
$senha = [Guid]::NewGuid().ToString('N')   # sorteada nesta maquina; nao vai para o registro nem para o resumo
$arqSala = Join-Path $pasta 'sala.f32'; $arqFone = Join-Path $pasta 'fone.f32'
$naoExiste = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'

function Prepara([bool]$limpar = $true) {
    if ($limpar) {
        Remove-Item (Join-Path $env:APPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue
        New-Item (Join-Path $appBW 'basic\scenes') -ItemType Directory -Force | Out-Null
        New-Item (Join-Path $appBW 'basic\profiles\Rotas') -ItemType Directory -Force | Out-Null
        New-Item (Join-Path $appBW 'plugin_config\obs-websocket') -ItemType Directory -Force | Out-Null
        Copy-Item (Join-Path $PSScriptRoot 'cenas-de-exemplo.json') (Join-Path $appBW 'basic\scenes\Convencao.json')
    }
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n", $utf8)
    # 60 quadros por segundo e som sem perda, para medir a sincronia com folga
    [System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\basic.ini'), "[General]`nName=Rotas`n`n[Output]`nMode=Advanced`n`n[AdvOut]`nRecType=Standard`nRecFormat2=mkv`nRecTracks=1`nRecEncoder=obs_x264`nRecAudioEncoder=ffmpeg_pcm_s24le`n`n[Video]`nBaseCX=1280`nBaseCY=720`nOutputCX=640`nOutputCY=360`nFPSType=0`nFPSCommon=60`n`n[Audio]`nSampleRate=48000`nChannelSetup=Stereo`n`n[BWEstudio]`nSaidaInteiraConferida=true`n", $utf8)
    $cfg = @{ first_load = $false; server_enabled = $true; server_port = 4455; alerts_enabled = $false; auth_required = $true; server_password = $senha } | ConvertTo-Json
    [System.IO.File]::WriteAllText((Join-Path $appBW 'plugin_config\obs-websocket\config.json'), $cfg, $utf8)
}
function Registro { $l = Get-ChildItem (Join-Path $appBW 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1; Get-Content $l.FullName -Encoding UTF8 }
function Abre { return (Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru) }
function Fecha($p) { $p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(25000)) { $p.Refresh(); Diz "  (nao fechou sozinho em 25 s; janela da frente: '$($p.MainWindowTitle)'; encerrado a forca)"; try { Stop-Process -Id $p.Id -Force } catch {}; return $false }; return $true }

$ct = [Threading.CancellationToken]::None
$script:tudo = New-Object System.Text.StringBuilder   # tudo o que o controle remoto respondeu, para procurar a chave de mentira
function Recebe {
    $buf = New-Object byte[] 262144; $ms = New-Object IO.MemoryStream
    do { $seg = New-Object 'ArraySegment[byte]' (, $buf); $t = $script:ws.ReceiveAsync($seg, $ct); if (-not $t.Wait(15000)) { throw 'controle remoto nao respondeu' }; $ms.Write($buf, 0, $t.Result.Count) } while (-not $t.Result.EndOfMessage)
    $txt = [Text.Encoding]::UTF8.GetString($ms.ToArray()); $script:tudo.Append($txt) | Out-Null
    return ($txt | ConvertFrom-Json)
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
function FotoPng([string]$nome) {
    $w = [BW.Mouse]::GetSystemMetrics(0); $h = [BW.Mouse]::GetSystemMetrics(1)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try { $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $w, $h)); $bmp.Save((Join-Path $Saida "$nome.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
    catch { Diz "  (foto $nome falhou: $($_.Exception.Message))" }
    finally { $g.Dispose(); $bmp.Dispose() }
}
$script:raizCurta = $null
function Elementos([int]$idProcesso) {
    # com um video tocando, a janela muda o texto a toda hora e a leitura da tela pode falhar no meio: tenta de novo
    # com $script:raizCurta (a janela Videos), le so o que esta dentro dela: e rapido o bastante para agir no meio de um video de 6 s
    if ($script:raizCurta) {
        for ($vez = 0; $vez -lt 25; $vez++) {
            try { return $script:raizCurta.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition) } catch { Start-Sleep -Milliseconds 100 }
        }
        return @()
    }
    $raiz = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $idProcesso)
    for ($vez = 0; $vez -lt 25; $vez++) {
        try { return $raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond) } catch { Start-Sleep -Milliseconds 300 }
    }
    return @()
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
function Clica($e, [int]$espera = 1500) {
    if (-not $e) { return $false }
    $r = $e.Current.BoundingRectangle
    if ($r.IsEmpty -or $r.Width -lt 2) { return $false }
    [BW.Mouse]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) | Out-Null
    Start-Sleep -Milliseconds 150
    [BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds $espera
    return $true
}
function Tem([int]$idProcesso, [string]$nomeExato) { return [bool](Acha $idProcesso $nomeExato) }



$script:semControle = 0
function Aperta([int]$idProcesso, [string]$nome) {
    # botao de ligar e desligar pode aparecer para a acessibilidade com outro tipo: vale o nome
    $e = Acha $idProcesso $nome 'Button'
    if (-not $e) { $e = Acha $idProcesso $nome }
    if (-not $e) { Diz "  (nao achei o botao '$nome')"; $script:semControle++; return }
    Clica $e 500 | Out-Null
}
function Frase([int]$idProcesso, [string]$pedaco) { return [bool](@(Nomes $idProcesso | Where-Object { $_ -like "*$pedaco*" }).Count) }
function Linhas([int]$idProcesso) { return @(Nomes $idProcesso | Where-Object { $_ -match '^ListItem\|\d+  ' } | ForEach-Object { ($_ -replace '^ListItem\|', '') }) }
function Marca([int]$idProcesso, [int]$linha) {
    foreach ($e in (Elementos $idProcesso)) {
        try {
            if ($e.Current.ControlType.ProgrammaticName -match 'ListItem' -and $e.Current.Name -match "^$linha  ") {
                $p = $null
                if ($e.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$p)) { $p.Select(); Start-Sleep -Milliseconds 300; return $true }
            }
        } catch {}
    }
    $script:semControle++; return $false
}
function Seg { return [math]::Round(((Get-Date) - $script:t0).TotalSeconds, 3) }

Diz "=== PROVA 3.8 (controle remoto e atalhos) em $(Get-Date -Format u) ==="
Diz "o endereco desta maquina na rede e a senha NAO sao escritos neste resumo"
$cfg = Join-Path $appBW 'plugin_config\obs-websocket\config.json'
# liga uma vez so, com a senha dada; devolve 'ok', 'recusado' (senha errada ou faltando) ou 'fechado' (ninguem atende)
function Tenta([string]$servidor, [string]$comSenha) {
    try {
        $w = New-Object Net.WebSockets.ClientWebSocket
        if (-not $w.ConnectAsync([Uri]"ws://$($servidor):4455", $ct).Wait(4000)) { return 'fechado' }
        $script:ws = $w
        $ola = Recebe; $idn = @{ rpcVersion = 1; eventSubscriptions = 0 }
        if ($ola.d.authentication -and $comSenha) { $idn.authentication = Sha ((Sha ($comSenha + $ola.d.authentication.salt)) + $ola.d.authentication.challenge) }
        Manda @{ op = 1; d = $idn }
        try { $r = Recebe; if ($r.op -eq 2) { return 'ok' } } catch {}
        return 'recusado'
    } catch { return 'fechado' }
}
function PortaAberta([string]$servidor) {
    try { $c = New-Object Net.Sockets.TcpClient; $t = $c.ConnectAsync($servidor, 4455); $ok = $t.Wait(2500) -and $c.Connected; $c.Close(); return [bool]$ok } catch { return $false }
}
function Ligado([int]$idProcesso, [string]$nome) { $e = Acha $idProcesso $nome; if (-not $e) { return $null }; try { return [bool]$e.Current.IsEnabled } catch { return $null } }
function LeSenha([int]$idProcesso) {
    $e = Acha $idProcesso 'Senha do controle remoto'; $vp = $null
    if ($e -and $e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$vp)) { return $vp.Current.Value }
    return ''
}
$daRede = @(Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue | Where-Object { $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' } | ForEach-Object { $_.IPAddress })
Confere 'esta maquina tem pelo menos um endereco de rede alem do 127.0.0.1 (para provar que por ele ninguem entra)' ($daRede.Count -ge 1) "($($daRede.Count) endereco(s))"

# ---------- A. de fabrica: desligado
Diz "--- A. de fabrica (nenhum ajuste guardado): desligado"
Prepara
Remove-Item $cfg -Force -ErrorAction SilentlyContinue
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'de fabrica ninguem atende em 127.0.0.1' (-not (PortaAberta '127.0.0.1'))
$botao = Acha $id 'Controle remoto' 'Button'
Confere 'a mesa tem o botao Controle remoto' ([bool]$botao)
Clica $botao | Out-Null; Start-Sleep 2
$janela = Acha $id 'Controle remoto' 'Window'
Confere 'o botao abre a janela Controle remoto' ([bool]$janela)
$script:raizCurta = $janela
Confere 'a janela diz Controle remoto desligado' (Frase $id 'Controle remoto desligado.')
$escondida = LeSenha $id
Foto 'controle-desligado'

# ---------- B. so neste PC
Diz "--- B. So neste PC: atende em 127.0.0.1 com a senha sorteada aqui, e em nenhum outro endereco"
Aperta $id 'Só neste PC'; Start-Sleep 3
Confere 'a janela diz LIGADO: so neste PC, com senha' (Frase $id 'Controle remoto LIGADO: só neste PC, com senha.')
Confere 'a janela mostra servidor 127.0.0.1 e a porta 4455' (Frase $id 'Servidor 127.0.0.1 · porta 4455')
Aperta $id 'Mostrar a senha'; Start-Sleep 1
$lida = LeSenha $id
Confere 'ha uma senha sorteada neste computador (16 letras ou mais)' ($lida.Length -ge 16) "($($lida.Length) letras)"
Aperta $id 'Esconder a senha'
Confere 'em 127.0.0.1 a porta esta aberta' (PortaAberta '127.0.0.1')
$fora = @($daRede | Where-Object { PortaAberta $_ })
Confere 'pelos enderecos de rede desta maquina a porta esta FECHADA: de outro aparelho ninguem entra' ($fora.Count -eq 0 -and $daRede.Count -ge 1) "($($fora.Count) de $($daRede.Count) endereco(s) atenderam)"
Confere 'sem senha: recusado' ((Tenta '127.0.0.1' '') -eq 'recusado')
Confere 'com senha errada: recusado' ((Tenta '127.0.0.1' 'senha-errada-de-proposito') -eq 'recusado')
$senha = $lida
Confere 'com a senha da janela: entra' ((Tenta '127.0.0.1' $lida) -eq 'ok')
Start-Sleep 3
Confere 'a janela conta o programa ligado' (Frase $id 'Programas ligados agora: 1.')
Foto 'controle-ligado'

# ---------- C. atalhos do BW pelo nome (como o Stream Deck faz)
Diz "--- C. atalhos do BW, disparados pelo nome"
$lista = @((Pede 'GetHotkeyList' $null).responseData.hotkeys)
$nomes = @('BW.Vinheta.Trocar', 'BW.PIP.Alternar', 'BW.Nome.Alternar', 'BW.Logo.Alternar', 'BW.Cronometro.Alternar', 'BW.Cronometro.ComecarParar', 'BW.Videos.TocarDoComeco', 'BW.Videos.PausarContinuar', 'BW.Videos.Proximo')
$faltam = @($nomes | Where-Object { $lista -notcontains $_ })
Confere 'os 9 atalhos do BW estao na lista de atalhos do programa' ($faltam.Count -eq 0) "(faltam: $($faltam -join ', '))"
Pede 'TriggerHotkeyByName' @{ hotkeyName = 'BW.Cronometro.Alternar' } | Out-Null; Start-Sleep 1
Pede 'TriggerHotkeyByName' @{ hotkeyName = 'BW.Cronometro.ComecarParar' } | Out-Null; Start-Sleep 3
Pede 'TriggerHotkeyByName' @{ hotkeyName = 'BW.Cronometro.ComecarParar' } | Out-Null; Start-Sleep 1
Pede 'TriggerHotkeyByName' @{ hotkeyName = 'BW.Cronometro.Alternar' } | Out-Null; Start-Sleep 1
$reg = Registro
$ordem = @($reg | Where-Object { $_ -match '\[BW camadas\] cronometro' } | ForEach-Object { if ($_ -match 'NO AR') { 'no ar' } elseif ($_ -match 'contando') { 'contando' } elseif ($_ -match 'parado em') { 'parado' } elseif ($_ -match 'fora do ar') { 'fora' } })
Confere 'os atalhos fizeram o que dizem: cronometro no ar, contando, parado, fora do ar' (($ordem -join ',') -eq 'no ar,contando,parado,fora') "($($ordem -join ', '))"
$parado = @($reg | ForEach-Object { if ($_ -match 'cronometro parado em (\d\d:\d\d)') { $Matches[1] } })
Confere 'o cronometro contou de verdade entre os dois atalhos (parou entre 04:55 e 04:57)' ($parado.Count -eq 1 -and $parado[0] -match '^04:5[567]$') "($($parado -join ', '))"
Confere 'nenhum pedido recusado' ($script:recusados -eq 0) "($($script:recusados))"
Confere 'a senha NAO aparece no registro do programa' (-not [bool](@($reg | Where-Object { $_.Contains($lida) }).Count))
Confere 'antes de pedir para mostrar, a janela NAO entrega a senha a quem le a tela (campo escondido)' ($escondida -ne $lida) "(lido antes de mostrar: $($escondida.Length) letras; a senha tem $($lida.Length))"
try { $script:ws.Dispose() } catch {}
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_.Replace($lida, '(senha)') } | Set-Content "$Saida\registro-controle.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW controle\]|WebSocketServer::Start\] BW' } | Select-Object -First 12 | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }

# ---------- D. fica como foi deixado; desligar fecha a porta
Diz "--- D. abre de novo: continua ligado so neste PC, com a mesma senha; Desligado fecha a porta"
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
Confere 'ao abrir de novo, atende em 127.0.0.1 com a mesma senha' ((Tenta '127.0.0.1' $lida) -eq 'ok')
$fora = @($daRede | Where-Object { PortaAberta $_ })
Confere 'e continua fechado pelos enderecos de rede' ($fora.Count -eq 0) "($($fora.Count) de $($daRede.Count))"
try { $script:ws.Dispose() } catch {}
Clica (Acha $id 'Controle remoto' 'Button') | Out-Null; Start-Sleep 2
$script:raizCurta = Acha $id 'Controle remoto' 'Window'
Aperta $id 'Desligado'; Start-Sleep 3
Confere 'Desligado: a janela diz desligado e ninguem mais atende em 127.0.0.1' ((Frase $id 'Controle remoto desligado.') -and -not (PortaAberta '127.0.0.1'))
$script:raizCurta = $null
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok

# ---------- E. ajuste antigo com a senha desligada nao vale
Diz "--- E. ajuste guardado com a senha DESLIGADA e vazia: o programa liga a senha e sorteia uma"
$ruim = @{ first_load = $false; server_enabled = $true; server_port = 4455; alerts_enabled = $false; auth_required = $false; server_password = '' } | ConvertTo-Json
[System.IO.File]::WriteAllText($cfg, $ruim, $utf8)
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
Confere 'sem senha: recusado, mesmo com o ajuste dizendo que nao precisava' ((Tenta '127.0.0.1' '') -eq 'recusado')
$agora = Get-Content $cfg -Raw | ConvertFrom-Json
Confere 'o ajuste guardado passou a exigir senha e ganhou uma senha sorteada' ($agora.auth_required -eq $true -and "$($agora.server_password)".Length -ge 16) "(exige senha: $($agora.auth_required); $("$($agora.server_password)".Length) letras)"
Confere 'com a senha sorteada: entra' ((Tenta '127.0.0.1' "$($agora.server_password)") -eq 'ok')
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (terceira abertura)' $ok

# ---------- F. o controle remoto opera, mas nao entrega a chave nem deixa mexer em ajuste, arquivo ou montagem
Diz "--- F. pedidos cortados respondem que nao existem; a chave de transmissao (de mentira) nao sai em resposta nenhuma"
$chaveDeMentira = 'chave-de-mentira-' + [Guid]::NewGuid().ToString('N')
$servico = @{ type = 'rtmp_custom'; settings = @{ server = 'rtmp://127.0.0.1/ao-vivo'; key = $chaveDeMentira; use_auth = $false } } | ConvertTo-Json
[System.IO.File]::WriteAllText((Join-Path $appBW 'basic\profiles\Rotas\service.json'), $servico, $utf8)
$agora = Get-Content $cfg -Raw | ConvertFrom-Json
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 25; $id = $pb.Id
$senha = "$($agora.server_password)"
Confere 'entra com a senha' ((Tenta '127.0.0.1' $senha) -eq 'ok')
function Codigo([string]$tipo, $dados) {
    $script:n++; $d = @{ requestType = $tipo; requestId = "p$($script:n)" }; if ($dados) { $d.requestData = $dados }
    Manda @{ op = 6; d = $d }
    for ($k = 0; $k -lt 20; $k++) { $r = Recebe; if ($r.op -eq 7 -and $r.d.requestId -eq "p$($script:n)") { return [int]$r.d.requestStatus.code } }
    return -1
}
$nunca = 'GetStreamServiceSettings', 'SetStreamServiceSettings'
$cortados = 'GetProfileParameter', 'SetProfileParameter', 'SetRecordDirectory', 'SaveSourceScreenshot', 'CallVendorRequest', 'BroadcastCustomEvent', 'GetPersistentData', 'SetPersistentData', 'SetCurrentSceneCollection', 'CreateSceneCollection', 'SetCurrentProfile', 'CreateProfile', 'RemoveProfile', 'SetVideoSettings', 'GetOutputSettings', 'SetOutputSettings', 'GetSourcePrivateSettings', 'SetSourcePrivateSettings', 'GetSceneItemPrivateSettings', 'SetSceneItemPrivateSettings', 'CreateScene', 'RemoveScene', 'SetSceneName', 'CreateInput', 'RemoveInput', 'SetInputName', 'GetInputSettings', 'SetInputSettings', 'PressInputPropertiesButton', 'SetCurrentSceneTransitionSettings', 'CreateSourceFilter', 'RemoveSourceFilter', 'SetSourceFilterName', 'SetSourceFilterSettings', 'CreateSceneItem', 'RemoveSceneItem', 'DuplicateSceneItem'
$dadosDeTeste = @{ sceneName = 'Palco aberto'; inputName = 'Mesa de som'; sourceName = 'Palco aberto'; parameterCategory = 'Output'; parameterName = 'Mode'; realm = 'OBS_WEBSOCKET_DATA_REALM_PROFILE'; slotName = 'x'; outputName = 'adv_stream'; recordDirectory = 'C:\'; imageFormat = 'png'; imageFilePath = 'C:\p\saida\nao-pode.png'; streamServiceType = 'rtmp_custom'; streamServiceSettings = @{ server = 'rtmp://127.0.0.1/x'; key = 'outra' } }
$naoCortou = @(); foreach ($q in ($nunca + $cortados)) { $c = Codigo $q $dadosDeTeste; if ($c -ne 204) { $naoCortou += "$q=$c" } }
Confere "os $(($nunca + $cortados).Count) pedidos cortados respondem 'pedido nao existe' (codigo 204)" ($naoCortou.Count -eq 0) "($($naoCortou -join ', '))"
Confere 'nenhum arquivo foi gravado pelo pedido de foto cortado' (-not (Test-Path 'C:\p\saida\nao-pode.png'))
$versao = (Pede 'GetVersion' $null).responseData
$naLista = @(($nunca + $cortados) | Where-Object { $versao.availableRequests -contains $_ })
Confere 'os pedidos cortados nao aparecem na lista de pedidos do programa' ($naLista.Count -eq 0) "($($naLista -join ', '))"
Diz "  pedidos que o controle remoto atende: $(@($versao.availableRequests).Count)"
# o que o Stream Deck precisa continua valendo
$precisa = 'GetSceneList', 'GetCurrentProgramScene', 'SetCurrentPreviewScene', 'TriggerStudioModeTransition', 'SetCurrentProgramScene', 'GetInputList', 'GetInputMute', 'SetInputMute', 'ToggleInputMute', 'GetInputVolume', 'SetInputVolume', 'GetRecordStatus', 'StartRecord', 'StopRecord', 'GetStreamStatus', 'StartStream', 'StopStream', 'GetHotkeyList', 'TriggerHotkeyByName', 'GetStudioModeEnabled', 'SetSceneItemEnabled', 'GetSourceScreenshot'
$faltou = @($precisa | Where-Object { $versao.availableRequests -notcontains $_ })
Confere 'corte, cena, som, gravar, transmitir e atalhos continuam na lista' ($faltou.Count -eq 0) "($($faltou -join ', '))"
foreach ($q in 'GetSceneList', 'GetInputList', 'GetSpecialInputs', 'GetOutputList', 'GetStreamStatus', 'GetRecordStatus', 'GetProfileList', 'GetSceneCollectionList', 'GetVideoSettings', 'GetRecordDirectory', 'GetStats', 'GetHotkeyList', 'GetSceneTransitionList', 'GetMonitorList') { Codigo $q $null | Out-Null }
foreach ($saida in 'adv_stream', 'simple_stream', 'adv_file_output') { Codigo 'GetOutputStatus' @{ outputName = $saida } | Out-Null }
$antes = "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 1
Confere 'o corte por controle remoto continua funcionando' ("$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" -eq 'Plateia') "(antes: $antes)"
$respostas = $script:tudo.ToString()
Diz "  respostas lidas nesta prova: $([int]($respostas.Length / 1024)) KB"
Confere 'a chave de transmissao de mentira NAO aparece em nenhuma resposta do controle remoto' (-not $respostas.Contains($chaveDeMentira))
$guardada = Get-Content (Join-Path $appBW 'basic\profiles\Rotas\service.json') -Raw
Confere 'e a chave guardada no computador nao foi trocada pelo pedido cortado' ($guardada.Contains($chaveDeMentira))
Confere 'a chave de mentira nao aparece no registro do programa' (-not [bool](@(Registro | Where-Object { $_.Contains($chaveDeMentira) }).Count))
Confere 'o registro nao avisa modo de bancada (esta prova roda como no PC do dono)' (-not [bool](@(Registro | Where-Object { $_ -match 'BANCADA: o controle remoto' }).Count))
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho (quarta abertura)' $ok

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
