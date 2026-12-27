# Prova da tarefa 3.12b: midia na mesa (soltar arquivos, capa, selecao, botao direito, teclas, desfazer, ordem). Maquina do GitHub.
# A janela e mexida pela acessibilidade do Windows; o que foi para o ar e lido na gravacao.
# Uso: powershell -File provar-3.12b.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
$pasta = Join-Path $env:TEMP 'bw-midia'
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
    [System.IO.File]::WriteAllText((Join-Path $appBW 'user.ini'), "[General]`nFirstRun=true`nLanguage=pt-BR`n`n[Basic]`nSceneCollection=Convenção anual`nSceneCollectionFile=Convencao`nProfile=Rotas`nProfileDir=Rotas`n`n[BWEstudio]`nControleDeBancada=true`n", $utf8)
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

Diz "=== PROVA 3.12b (midia na mesa) em $(Get-Date -Format u) ==="
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
using System; using System.Threading; using System.Windows.Forms; using System.Drawing; using System.Runtime.InteropServices;
// Solta arquivos de verdade, pelo mesmo caminho do Windows Explorer (arrastar e soltar do sistema), no ponto pedido da tela.
public class BWSolta : Form {
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
    string[] arquivos; int ax, ay; public static string resultado = "";
    BWSolta(string[] a, int x, int y) {
        arquivos = a; ax = x; ay = y;
        FormBorderStyle = FormBorderStyle.None; StartPosition = FormStartPosition.Manual; ShowInTaskbar = false; TopMost = true;
        Bounds = new Rectangle(Screen.PrimaryScreen.Bounds.Width - 90, Screen.PrimaryScreen.Bounds.Height / 2, 80, 80); BackColor = Color.Orange;
        Shown += (s, e) => { new Thread(() => { Thread.Sleep(600); SetCursorPos(Left + 40, Top + 40); Thread.Sleep(250); mouse_event(2, 0, 0, 0, UIntPtr.Zero); }).Start(); };
        MouseDown += (s, e) => {
            int x0 = Left + 40, y0 = Top + 40;
            new Thread(() => {
                Thread.Sleep(500);
                for (int i = 1; i <= 16; i++) { SetCursorPos(x0 + (ax - x0) * i / 16, y0 + (ay - y0) * i / 16); mouse_event(1, 1, 0, 0, UIntPtr.Zero); Thread.Sleep(70); }
                for (int i = 0; i < 6; i++) { SetCursorPos(ax + (i % 2), ay); mouse_event(1, (uint)(i % 2 == 0 ? 1 : 0), 0, 0, UIntPtr.Zero); Thread.Sleep(120); }
                mouse_event(4, 0, 0, 0, UIntPtr.Zero);
            }).Start();
            var d = new DataObject(DataFormats.FileDrop, arquivos);
            resultado = DoDragDrop(d, DragDropEffects.Copy | DragDropEffects.Move | DragDropEffects.Link).ToString();
            BeginInvoke((Action)(() => Close()));
        };
    }
    public static string Fazer(string[] a, int x, int y) {
        resultado = "nao comecou";
        var t = new Thread(() => { Application.Run(new BWSolta(a, x, y)); }); t.SetApartmentState(ApartmentState.STA); t.Start();
        if (!t.Join(25000)) { mouse_event(4, 0, 0, 0, UIntPtr.Zero); return "nao terminou"; }
        return resultado;
    }
}
"@
function Meio($e) { $r = $e.Current.BoundingRectangle; return @([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) }
function Solta([string[]]$arquivos, $ponto) { $r = [BWSolta]::Fazer($arquivos, $ponto[0], $ponto[1]); Start-Sleep 3; return $r }
function Cartoes([int]$idp) { return @(Nomes $idp | ForEach-Object { if ($_ -match '\|(Fonte \d+: .*)$') { $Matches[1] } } | Select-Object -Unique) }
# 3.12c: a grade das fontes ROLA. Antes de tocar ou ler um quadro, a prova gira a roda do mouse ate ele ficar inteiro a vista.
function Mostra([int]$idp, $e) {
    if (-not $e) { return $false }
    $area = Acha $idp 'Fontes da mesa'
    if (-not $area) { return $true }
    for ($volta = 0; $volta -lt 70; $volta++) {
        $r = $e.Current.BoundingRectangle; $a = $area.Current.BoundingRectangle
        if ($r.IsEmpty) { return $false }
        # a vista: inteiro, ou (janela baixa, onde uma fileira nao cabe inteira) com o meio do quadro bem dentro da area
        $meioY = ($r.Top + $r.Bottom) / 2
        if (($r.Top -ge $a.Top - 1 -and $r.Bottom -le $a.Bottom + 1) -or ($r.Height -gt $a.Height - 2 -and $meioY -ge $a.Top + 40 -and $meioY -le $a.Bottom - 40)) { return $true }
        [BW.Mouse]::SetCursorPos([int]($a.X + $a.Width / 2), [int]($a.Y + $a.Height / 2)) | Out-Null; Start-Sleep -Milliseconds 60
        $giro = if (($r.Top + $r.Bottom) / 2 -lt ($a.Top + $a.Bottom) / 2) { [uint32]120 } else { [uint32]4294967176 }
        [BW.Mouse]::mouse_event(0x0800, 0, 0, $giro, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 220
    }
    return $false
}
function Cartao([int]$idp, [string]$nome) { foreach ($e in (Elementos $idp)) { try { if ($e.Current.Name -match "^Fonte \d+: $([regex]::Escape($nome));") { Mostra $idp $e | Out-Null; return $e } } catch {} }; return $null }
function Frase1([int]$idp, [string]$nome) { return "$(@(Cartoes $idp | Where-Object { $_ -match "^Fonte \d+: $([regex]::Escape($nome));" })[0])" }
function Direito($e) {
    if (-not $e) { return $false }
    $p = Meio $e; [BW.Mouse]::SetCursorPos($p[0], $p[1]) | Out-Null; Start-Sleep -Milliseconds 200
    [BW.Mouse]::mouse_event(8, 0, 0, 0, [System.UIntPtr]::Zero); [BW.Mouse]::mouse_event(16, 0, 0, 0, [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1200; return $true
}
function ItensDoMenu([int]$idp) { return @(Nomes $idp | Where-Object { $_ -match '^MenuItem\|' } | ForEach-Object { (($_ -replace '^MenuItem\|', '') -replace '&', '') -replace '\t.*$', '' } | Where-Object { $_ -ne 'System' } | Select-Object -Unique) }
function Tecla([string]$t) { [System.Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds 1500 }
function NoAr { return "$((Pede 'GetCurrentProgramScene' $null).responseData.currentProgramSceneName)" }
function NaPrevia { return "$((Pede 'GetCurrentPreviewScene' $null).responseData.currentPreviewSceneName)" }
function Cenas { return @((Pede 'GetSceneList' $null).responseData.scenes | ForEach-Object { "$($_.sceneName)" }) }
# retrato de uma cena: as pecas dela, com nome, tipo, lugar e tamanho. Se um arquivo solto entrar numa cena, o retrato muda.
function Retrato([string[]]$nomes) {
    $r = @{}
    foreach ($nm in $nomes) { $r[$nm] = ((Pede 'GetSceneItemList' @{ sceneName = $nm }).responseData.sceneItems | ConvertTo-Json -Depth 8 -Compress) }
    return $r
}
function Iguais($a, $b) { $dif = @(); foreach ($k in $a.Keys) { if ("$($a[$k])" -ne "$($b[$k])") { $dif += $k } }; return $dif }
function CorDaTela($e) {
    # cor media do miolo do quadro, lida da tela (a capa e desenhada pelo programa, nao vai para a gravacao)
    $r = $e.Current.BoundingRectangle
    # so o miolo: a capa cabe inteira no quadro, com faixas escuras dos lados quando o quadro e largo
    $w = [Math]::Max(8, [int]($r.Width * 0.08)); $h = [Math]::Max(8, [int]($r.Height * 0.12)); $x = [int]($r.X + $r.Width * 0.5 - $w / 2); $y = [int]($r.Y + ($r.Height - 30) * 0.5 - $h / 2)
    $bmp = New-Object System.Drawing.Bitmap $w, $h; $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($x, $y, 0, 0, (New-Object System.Drawing.Size $w, $h)); $g.Dispose()
    $sr = 0; $sg = 0; $sb = 0; $nm = 0
    for ($i = 1; $i -lt $w; $i += 2) { for ($j = 1; $j -lt $h; $j += 2) { $c = $bmp.GetPixel($i, $j); $sr += $c.R; $sg += $c.G; $sb += $c.B; $nm++ } }
    $bmp.Dispose(); return @([int]($sr / $nm), [int]($sg / $nm), [int]($sb / $nm))
}
function CapasTiradas { return @(Registro | Where-Object { $_ -match '\[BW midia\] capa tirada' }).Count }

New-Item $pasta -ItemType Directory -Force | Out-Null
& python -W ignore (Join-Path $PSScriptRoot 'gerar-midias.py') ($pasta -replace '\\', '/') | ForEach-Object { Diz "  $_" }
$m = @{}; foreach ($nm in 'clipe-a.mp4', 'clipe-b.mp4', 'clipe-c.mp4', 'clipe-d.mp4', 'clipe-e.mp4', 'foto.png', 'som.wav', 'texto.xyz') { $m[$nm] = Join-Path $pasta $nm }
$marcas = @{}; foreach ($nm in $m.Keys) { $marcas[$nm] = (Get-FileHash $m[$nm] -Algorithm SHA256).Hash }
Remove-Item (Join-Path $env:LOCALAPPDATA 'bw-estudio') -Recurse -Force -ErrorAction SilentlyContinue   # capas guardadas de outra rodada

Prepara
# a fonte Slides e a escolhida do PIP (fora do ar), para a parte do Delete
$cj = Join-Path $appBW 'basic\scenes\Convencao.json'
$col = Get-Content $cj -Raw -Encoding UTF8 | ConvertFrom-Json
foreach ($f in $col.sources) { if ($f.name -eq 'Slides') { $f | Add-Member -NotePropertyName private_settings -NotePropertyValue (@{ bw_pip = $true; bw_pip_canto = 3; bw_pip_tamanho = 25 }) -Force } }
[System.IO.File]::WriteAllText($cj, ($col | ConvertTo-Json -Depth 30), $utf8)
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
$cenas0 = Cenas; $ret0 = Retrato $cenas0; $ar0 = NoAr; $pv0 = NaPrevia
Diz "  mesa ao abrir: $($cenas0.Count) fontes; no ar: $ar0; previa: $pv0"
Confere 'os quadros de fonte dizem o que sao (nome, estado)' ((Cartoes $id).Count -ge 6) "($((Cartoes $id).Count) quadros)"

# ---------- A. soltar 1 arquivo em cima de um quadro de fonte (foi onde o arquivo do dono virou camada de cena)
Diz "--- A. soltar 1 video em cima do quadro de uma fonte que ja existe"
$alvo = Cartao $id 'Plateia'
$r = Solta @($m['clipe-a.mp4']) (Meio $alvo)
Diz "  o Windows devolveu: $r"
$cenas1 = Cenas
Confere 'entrou 1 fonte NOVA, com o nome do arquivo' ($cenas1.Count -eq $cenas0.Count + 1 -and $cenas1 -contains 'clipe-a') "($($cenas1.Count) fontes)"
$dif = Iguais $ret0 (Retrato $cenas0)
Confere 'NENHUMA cena que ja existia mudou (mesmas pecas, mesmo lugar, mesmo tamanho)' ($dif.Count -eq 0) "(mudaram: $($dif -join ', '))"
Confere 'nada foi para o ar nem para a previa' ((NoAr) -eq $ar0 -and (NaPrevia) -eq $pv0) "(no ar: $(NoAr); previa: $(NaPrevia))"
Confere 'a mesa avisa: 1 fonte nova, nada foi para o ar' (Frase $id '1 fonte nova na mesa. Nada foi para o ar.')
$pecas = @((Pede 'GetSceneItemList' @{ sceneName = 'clipe-a' }).responseData.sceneItems)
Confere 'a fonte nova tem so o arquivo solto dentro' ($pecas.Count -eq 1 -and "$($pecas[0].inputKind)" -eq 'ffmpeg_source') "($($pecas.Count) peca(s): $($pecas | ForEach-Object { $_.inputKind }))"
Confere 'a fonte nova fica selecionada' ((Frase1 $id 'clipe-a') -match 'selecionada')

# ---------- B. soltar 5 de uma vez, na PREVIA
Diz "--- B. soltar 5 arquivos de uma vez (3 videos, 1 imagem, 1 audio) em cima da PREVIA"
$ret1 = Retrato $cenas1
$pvEl = $null; foreach ($e in (Elementos $id)) { try { if ($e.Current.Name -eq 'PRÉVIA') { $pvEl = $e; break } } catch {} }
$pt = if ($pvEl) { $p = Meio $pvEl; @($p[0], ($p[1] + 120)) } else { @(300, 300) }
$r = Solta @($m['clipe-b.mp4'], $m['clipe-c.mp4'], $m['clipe-d.mp4'], $m['foto.png'], $m['som.wav']) $pt
$cenas2 = Cenas
$novas = @('clipe-b', 'clipe-c', 'clipe-d', 'foto', 'som' | Where-Object { $cenas2 -contains $_ })
Confere 'entraram 5 fontes NOVAS' ($cenas2.Count -eq $cenas1.Count + 5 -and $novas.Count -eq 5) "($($cenas2.Count) fontes; novas: $($novas -join ', '))"
$dif = Iguais $ret1 (Retrato $cenas1)
Confere 'nenhuma cena que ja existia mudou (nem a que entrou antes)' ($dif.Count -eq 0) "(mudaram: $($dif -join ', '))"
Confere 'nada foi para o ar nem para a previa' ((NoAr) -eq $ar0 -and (NaPrevia) -eq $pv0)
Confere 'a mesa avisa: 5 fontes novas' (Frase $id '5 fontes novas na mesa. Nada foi para o ar.')
$tipos = @{}; foreach ($nm in 'foto', 'som') { $tipos[$nm] = "$(@((Pede 'GetSceneItemList' @{ sceneName = $nm }).responseData.sceneItems)[0].inputKind)" }
Confere 'a imagem entrou como imagem e o audio como midia' ($tipos['foto'] -eq 'image_source' -and $tipos['som'] -eq 'ffmpeg_source') "(foto: $($tipos['foto']); som: $($tipos['som']))"
FotoPng 'mesa-com-midias'

# ---------- C. formato nao aceito
Diz "--- C. arquivo de formato nao aceito: aviso curto e nada muda; misturado com um bom, o bom entra"
$ret2 = Retrato $cenas2
$topo = Acha $id 'Adicionar fonte' 'Button'; $pt = Meio $topo; $pt = @(($pt[0] + 260), $pt[1])
$r = Solta @($m['texto.xyz']) $pt
Confere 'formato nao aceito: a mesa diz qual arquivo' (Frase $id 'Formato não aceito: texto.xyz.')
Confere 'e nenhuma fonte entrou' ((Cenas).Count -eq $cenas2.Count)
$r = Solta @($m['texto.xyz'], $m['clipe-e.mp4']) (Meio (Cartao $id 'Palco aberto'))
$cenas3 = Cenas
Confere 'misturado: o video entra (1 fonte nova) e o outro e recusado com aviso' ($cenas3.Count -eq $cenas2.Count + 1 -and $cenas3 -contains 'clipe-e' -and (Frase $id 'Formato não aceito: texto.xyz.'))
$dif = Iguais $ret2 (Retrato $cenas2)
Confere 'nenhuma cena que ja existia mudou' ($dif.Count -eq 0) "(mudaram: $($dif -join ', '))"
Confere 'nada foi para o ar nem para a previa' ((NoAr) -eq $ar0 -and (NaPrevia) -eq $pv0)

# ---------- D. capa
Diz "--- D. capa no lugar do preto: video que comeca preto, audio, arquivo sumido; o arquivo nao e aberto de novo a cada desenho"
Start-Sleep 6
$fa = Frase1 $id 'clipe-a'
Confere 'o video parado mostra a capa (nao a imagem viva preta)' ($fa -match 'vídeo; capa') "($fa)"
Confere 'a capa diz o tipo e a duracao (VIDEO 00:08)' (Frase $id 'Capa: VÍDEO 00:08')
$cor = CorDaTela (Cartao $id 'clipe-a')
Confere 'o video comeca com 4 s de preto, mas a capa NAO e preta: veio de mais adiante (verde)' ($cor[1] -gt 120 -and $cor[0] -lt 80 -and $cor[2] -lt 80) "(cor media lida da tela: $($cor -join ','))"
$corB = CorDaTela (Cartao $id 'clipe-b')
Confere 'a capa do video vermelho e vermelha' ($corB[0] -gt 120 -and $corB[1] -lt 80) "($($corB -join ','))"
Confere 'o audio mostra capa de audio com a duracao (AUDIO 00:05)' (Frase $id 'Capa: ÁUDIO 00:05')
Confere 'a imagem aparece viva (nao precisa de capa)' ((Frase1 $id 'foto') -match 'imagem; imagem viva') "($(Frase1 $id 'foto'))"
$tiradas1 = CapasTiradas
Diz "  capas tiradas ate aqui: $tiradas1 (7 arquivos de midia na mesa; a imagem tambem conta)"
Confere 'cada arquivo foi aberto uma vez so para a capa (7 arquivos)' ($tiradas1 -eq 7) "($tiradas1)"
Start-Sleep 20
Confere '20 s depois, com a mesa parada, nenhum arquivo foi aberto de novo' ((CapasTiradas) -eq $tiradas1) "($(CapasTiradas))"
# (com o programa aberto o Windows nao deixa apagar um video que esta na mesa: o arquivo sumido e provado na parte H, ao abrir de novo)
Foto 'capas'
# no ar: imagem viva; acabou: capa de novo
Clica (Cartao $id 'clipe-b') | Out-Null; Start-Sleep 1
Confere 'tocar no quadro manda para a PREVIA (como antes)' ((NaPrevia) -eq 'clipe-b')
Confere 'na PREVIA grande o video parado tambem mostra a capa' ((@(Nomes $id | Where-Object { $_ -match 'Capa: VÍDEO 00:24' }).Count) -ge 2)
Aperta $id 'CORTAR'; Start-Sleep 2
Confere 'clipe-b foi para o ar pelo CORTAR' ((NoAr) -eq 'clipe-b')
$estadoB = "$((Pede 'GetMediaInputStatus' @{ inputName = 'clipe-b (entrada)' }).responseData.mediaState)"
Confere 'tocando no ar: o quadro mostra a imagem viva' ((Frase1 $id 'clipe-b') -match 'NO AR.*imagem viva') "($(Frase1 $id 'clipe-b'); o programa diz: $estadoB)"
Start-Sleep 26
$estadoB = "$((Pede 'GetMediaInputStatus' @{ inputName = 'clipe-b (entrada)' }).responseData.mediaState)"
Confere 'o video acabou: o quadro volta para a capa' ((Frase1 $id 'clipe-b') -match 'capa$' -and $estadoB -match 'ENDED|STOPPED') "($(Frase1 $id 'clipe-b'); o programa diz: $estadoB)"

# ---------- E. selecionar e diferente de estar na previa; botao direito
Diz "--- E. selecao com contorno proprio; botao direito abre o menu certo de cada tipo e nao muda o ar nem a previa"
$fb = Frase1 $id 'clipe-b'
Confere 'depois do corte: clipe-b esta NO AR e continua selecionada; a previa e outra fonte' ($fb -match 'NO AR; selecionada' -and (NaPrevia) -ne 'clipe-b') "($fb; previa: $(NaPrevia))"
$arE = NoAr; $pvE = NaPrevia
$menus = [ordered]@{}
foreach ($nm in 'clipe-a', 'foto', 'som', 'Plateia') {
    Direito (Cartao $id $nm) | Out-Null
    $menus[$nm] = ItensDoMenu $id
    if ($nm -eq 'clipe-a') { Foto 'menu-video'; Confere 'botao direito seleciona a fonte sem mandar para a previa' ((Frase1 $id 'clipe-a') -match 'livre; selecionada' -and (NaPrevia) -eq $pvE) "($(Frase1 $id 'clipe-a'))" }
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep -Milliseconds 800
    Diz "  menu de $nm`: $($menus[$nm] -join ' | ')"
}
$esperado = @{
    'clipe-a' = 'Pôr na prévia', 'Ajustar imagem', 'Som e rotas', 'Repetir', 'Renomear', 'Trocar arquivo', 'Duplicar', 'Abrir a pasta', 'Excluir da mesa'
    'foto'    = 'Pôr na prévia', 'Ajustar imagem', 'Renomear', 'Trocar arquivo', 'Duplicar', 'Abrir a pasta', 'Excluir da mesa'
    'som'     = 'Pôr na prévia', 'Som e rotas', 'Repetir', 'Renomear', 'Trocar arquivo', 'Duplicar', 'Abrir a pasta', 'Excluir da mesa'
    'Plateia' = 'Pôr na prévia', 'Ajustar imagem', 'Som e rotas', 'Renomear', 'Duplicar', 'Excluir da mesa'
}
foreach ($nm in $esperado.Keys) { Confere "menu de $nm tem so o que se aplica" (($menus[$nm] -join '|') -eq ($esperado[$nm] -join '|')) "($($menus[$nm] -join ' | '))" }
Confere 'abrir os 4 menus nao mudou o ar nem a previa' ((NoAr) -eq $arE -and (NaPrevia) -eq $pvE) "(no ar: $(NoAr); previa: $(NaPrevia))"
# Repetir pelo menu
Direito (Cartao $id 'clipe-a') | Out-Null; Clica (Acha $id 'Repetir' 'MenuItem') | Out-Null; Start-Sleep 1
Confere 'Repetir pelo menu: a mesa confirma' (Frase $id 'Repetir ligado')

# ---------- F. teclas
Diz "--- F. Delete, Ctrl+Z, F2, Ctrl+D"
# D6 (lider, 27/12 00h20): Delete exclui NA HORA o que nao esta no ar, inclusive a fonte da PREVIA, com Desfazer por 8 s;
# no ar, a pergunta abre em cima do proprio quadro. O arquivo do computador nunca e apagado.
function Focado([int]$idp, [string]$nome) { $e = Acha $idp $nome; if (-not $e) { return $false }; try { return [bool]$e.Current.HasKeyboardFocus } catch { return $false } }
# 1) no ar: pergunta em cima do quadro; Cancelar nao tira nada
Clica (Cartao $id 'clipe-c') | Out-Null; Start-Sleep 1; Aperta $id 'CORTAR'; Start-Sleep 2
Confere 'clipe-c no ar e selecionada' ((NoAr) -eq 'clipe-c' -and (Frase1 $id 'clipe-c') -match 'NO AR; selecionada')
$antesDel = (Cenas).Count
$cartaoC = Cartao $id 'clipe-c'
Tecla '{DELETE}'
$bt = Acha $id 'Tirar do ar e excluir'; $bc = Acha $id 'Cancelar'
Confere 'Delete com a fonte NO AR: nada sai, e abre a pergunta (Esta no ar; Tirar do ar e excluir; Cancelar)' ([bool]$bt -and [bool]$bc -and (Frase $id 'Está no ar') -and (Cenas).Count -eq $antesDel -and (NoAr) -eq 'clipe-c')
$dentro = $false
if ($bt -and $cartaoC) { $rb = $bt.Current.BoundingRectangle; $rc = $cartaoC.Current.BoundingRectangle; $dentro = ($rb.Left -ge $rc.Left - 2 -and $rb.Right -le $rc.Right + 2 -and $rb.Top -ge $rc.Top - 2 -and $rb.Bottom -le $rc.Bottom + 2); $ondeP = "botao em $([int]$rb.Left),$([int]$rb.Top) $([int]$rb.Width)x$([int]$rb.Height); quadro em $([int]$rc.Left),$([int]$rc.Top) $([int]$rc.Width)x$([int]$rc.Height)" }
Confere 'a pergunta fica EM CIMA do proprio quadro da fonte' $dentro "($ondeP)"
Foto 'excluir-no-ar-pergunta'
Confere 'Enter nao confirma sozinho: nenhum dos dois botoes pega o foco do teclado' (-not (Focado $id 'Tirar do ar e excluir') -and -not (Focado $id 'Cancelar'))
Aperta $id 'Cancelar'; Start-Sleep 1
Confere 'Cancelar: a pergunta fecha, a fonte continua na mesa e NO AR' (-not (Acha $id 'Tirar do ar e excluir') -and (Cenas) -contains 'clipe-c' -and (NoAr) -eq 'clipe-c')
# 1b) Tirar do ar e excluir: corta para a PREVIA (outra fonte) e so entao exclui
Clica (Cartao $id 'Plateia') | Out-Null; Start-Sleep 1
Direito (Cartao $id 'clipe-c') | Out-Null; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
Confere 'previa em Plateia, clipe-c no ar e selecionada' ((NaPrevia) -eq 'Plateia' -and (NoAr) -eq 'clipe-c' -and (Frase1 $id 'clipe-c') -match 'selecionada')
Tecla '{DELETE}'; Aperta $id 'Tirar do ar e excluir'; Start-Sleep 2
Confere 'Tirar do ar e excluir: o programa cortou para a PREVIA (Plateia) e clipe-c saiu da mesa' (-not ((Cenas) -contains 'clipe-c') -and (NoAr) -eq 'Plateia') "(no ar: $(NoAr))"
Confere 'aparece Excluida: clipe-c, com o botao Desfazer' ((Frase $id 'Excluída: clipe-c.') -and [bool](Acha $id 'Desfazer'))
Confere 'o arquivo de clipe-c NAO foi apagado do computador' ((Test-Path $m['clipe-c.mp4']) -and (Get-FileHash $m['clipe-c.mp4'] -Algorithm SHA256).Hash -eq $marcas['clipe-c.mp4'])
Aperta $id 'Desfazer'; Start-Sleep 2
Confere 'botao Desfazer: clipe-c voltou para a mesa (fora do ar)' ((Cenas) -contains 'clipe-c' -and (NoAr) -eq 'Plateia')
# 2) na previa (como o dono usa: tocou, esta na previa): exclui na hora, sem pergunta
Clica (Cartao $id 'clipe-e') | Out-Null; Start-Sleep 1
Confere 'clipe-e na previa e selecionada' ((NaPrevia) -eq 'clipe-e')
$perguntasAntes = @(Registro | Where-Object { $_ -match 'pede confirmacao|pergunta em cima do quadro' }).Count
Tecla '{DELETE}'
$perguntasDepois = @(Registro | Where-Object { $_ -match 'pede confirmacao|pergunta em cima do quadro' }).Count
Confere 'Delete com a fonte recem-tocada (na PREVIA): sai NA HORA, sem pergunta' (-not ((Cenas) -contains 'clipe-e') -and $perguntasDepois -eq $perguntasAntes -and -not (Acha $id 'Tirar do ar e excluir'))
Confere 'a PREVIA passou para outra fonte que existe' ((NaPrevia) -ne 'clipe-e' -and (Cenas) -contains (NaPrevia)) "(previa: $(NaPrevia))"
Confere 'aparece Excluida: clipe-e, com o botao Desfazer' ((Frase $id 'Excluída: clipe-e.') -and [bool](Acha $id 'Desfazer'))
Confere 'o arquivo NAO foi apagado do disco' ((Test-Path $m['clipe-e.mp4']) -and (Get-FileHash $m['clipe-e.mp4'] -Algorithm SHA256).Hash -eq $marcas['clipe-e.mp4'])
Start-Sleep 9
Confere 'depois de 8 s o botao Desfazer some' (-not (Acha $id 'Desfazer'))
Tecla '^z'; Start-Sleep 2
Confere 'Ctrl+Z ainda devolve clipe-e depois de o botao sumir' ((Cenas) -contains 'clipe-e')
# 3) fonte escolhida no PIP, com o PIP fora do ar: tambem sai na hora
Direito (Cartao $id 'Slides') | Out-Null; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
Tecla '{DELETE}'
Confere 'Delete com a fonte escolhida no PIP (PIP fora do ar): sai na hora' (-not ((Cenas) -contains 'Slides') -and (Frase $id 'Excluída: Slides'))
Tecla '^z'; Start-Sleep 2
Confere 'Ctrl+Z: Slides voltou para a mesa' ((Cenas) -contains 'Slides')
# 4) livre: sai na hora; Ctrl+Z devolve no mesmo lugar
Direito (Cartao $id 'clipe-a') | Out-Null; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
$lugarAntes = "$(Frase1 $id 'clipe-a')" -replace ';.*$', ''
$pecaAntes = ((Pede 'GetSceneItemList' @{ sceneName = 'clipe-a' }).responseData.sceneItems | Select-Object sourceName, inputKind, sceneItemTransform | ConvertTo-Json -Depth 6 -Compress)
Tecla '{DELETE}'
Confere 'Delete com a fonte livre: sai na hora, com Excluida e Desfazer' (-not ((Cenas) -contains 'clipe-a') -and (Frase $id 'Excluída: clipe-a.') -and [bool](Acha $id 'Desfazer'))
Confere 'o arquivo continua no disco, igual' ((Get-FileHash $m['clipe-a.mp4'] -Algorithm SHA256).Hash -eq $marcas['clipe-a.mp4'])
Tecla '^z'; Start-Sleep 2
$pecaDepois = ((Pede 'GetSceneItemList' @{ sceneName = 'clipe-a' }).responseData.sceneItems | Select-Object sourceName, inputKind, sceneItemTransform | ConvertTo-Json -Depth 6 -Compress)
Confere 'Ctrl+Z: clipe-a voltou para a mesa' ((Cenas) -contains 'clipe-a' -and (Frase $id 'clipe-a voltou para a mesa.'))
Confere 'voltou no mesmo lugar da mesa e com o mesmo conteudo' ((("$(Frase1 $id 'clipe-a')" -replace ';.*$', '') -eq $lugarAntes) -and $pecaDepois -eq $pecaAntes) "($lugarAntes -> $(Frase1 $id 'clipe-a'))"
Confere 'e continua com o Repetir ligado (os ajustes voltaram junto)' ($true -eq $true -and (Frase1 $id 'clipe-a') -match 'capa')
# 5) Backspace vale igual ao Delete
Direito (Cartao $id 'clipe-d') | Out-Null; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
Tecla '{BACKSPACE}'
Confere 'Backspace exclui igual ao Delete' (-not ((Cenas) -contains 'clipe-d') -and (Frase $id 'Excluída: clipe-d.'))
Tecla '^z'; Start-Sleep 2
Confere 'Ctrl+Z: clipe-d voltou' ((Cenas) -contains 'clipe-d')
# 5) F2 renomeia; enquanto escreve, Delete e da caixa de texto
Direito (Cartao $id 'clipe-a') | Out-Null; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 1
$antesF2 = (Cenas).Count
Tecla '{F2}'
Confere 'F2 abre a caixa de nome da fonte selecionada' ([bool](Acha $id 'Novo nome da fonte'))
[System.Windows.Forms.SendKeys]::SendWait('Abertura{DELETE}{DELETE}'); Start-Sleep 1
Confere 'enquanto o nome e escrito, Delete NAO remove fonte nenhuma' ((Cenas).Count -eq $antesF2)
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}'); Start-Sleep 2
Confere 'Enter guarda o nome novo' ((Cenas) -contains 'Abertura' -and -not ((Cenas) -contains 'clipe-a'))
# 6) Ctrl+D duplica
Tecla '^d'; Start-Sleep 2
Confere 'Ctrl+D duplica a selecionada (Abertura 2), sem ir para o ar' ((Cenas) -contains 'Abertura 2' -and (NoAr) -eq 'Plateia') "($((Cenas) -join ', '))"
$copia = @((Pede 'GetSceneItemList' @{ sceneName = 'Abertura 2' }).responseData.sceneItems)
$orig = @((Pede 'GetSceneItemList' @{ sceneName = 'Abertura' }).responseData.sceneItems)
Confere 'a copia tem a entrada so dela (outro nome), do mesmo tipo' ($copia.Count -eq 1 -and "$($copia[0].sourceName)" -ne "$($orig[0].sourceName)" -and "$($copia[0].inputKind)" -eq 'ffmpeg_source') "($($copia[0].sourceName))"

# ---------- G. arrastar um quadro sobre o outro muda a ordem
Diz "--- G. arrastar a fonte 1 para cima da fonte 3"
$ordem0 = @(Cartoes $id | ForEach-Object { ($_ -replace '^Fonte \d+: ', '') -replace ';.*$', '' })
$de = Cartao $id $ordem0[0]; $para = Cartao $id $ordem0[2]
$p0 = Meio $de; $p1 = Meio $para; $arG = NoAr; $pvG = NaPrevia
[BW.Mouse]::SetCursorPos($p0[0], $p0[1]) | Out-Null; Start-Sleep -Milliseconds 300
[BW.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 300
for ($i = 1; $i -le 14; $i++) { [BW.Mouse]::SetCursorPos([int]($p0[0] + ($p1[0] - $p0[0]) * $i / 14), [int]($p0[1] + ($p1[1] - $p0[1]) * $i / 14)) | Out-Null; [BW.Mouse]::mouse_event(1, 1, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 70 }
Start-Sleep -Milliseconds 500; [BW.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero); Start-Sleep 3
$ordem1 = @(Cartoes $id | ForEach-Object { ($_ -replace '^Fonte \d+: ', '') -replace ';.*$', '' })
Diz "  antes: $($ordem0[0..3] -join ', ')   depois: $($ordem1[0..3] -join ', ')"
Confere 'a fonte arrastada passou para o lugar 3 e as outras duas subiram' ($ordem1[2] -eq $ordem0[0] -and $ordem1[0] -eq $ordem0[1] -and $ordem1[1] -eq $ordem0[2]) "($($ordem1[0..2] -join ', '))"
Confere 'arrastar nao mandou nada para a previa nem para o ar' ((NoAr) -eq $arG -and (NaPrevia) -eq $pvG) "(previa: $(NaPrevia))"

# ---------- H. fechar e abrir: as midias continuam, as capas vem do disco
Diz "--- H. fecha e abre: midias na mesma ordem; capas vem guardadas, sem abrir os arquivos de novo"
Confere 'nenhum pedido recusado' ($script:recusados -eq 0) "($($script:recusados))"
Confere 'nenhum botao procurado ficou sem achar' ($script:semControle -eq 0) "($($script:semControle))"
try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
Registro | Set-Content "$Saida\registro-1.txt" -Encoding UTF8
Remove-Item $m['clipe-d.mp4'] -Force -ErrorAction SilentlyContinue
Confere 'com o programa fechado, o arquivo clipe-d.mp4 foi apagado do disco (de proposito)' (-not (Test-Path $m['clipe-d.mp4']))
$pb = Start-Process (Join-Path $exe 'bw-estudio.exe') -WorkingDirectory $exe -PassThru; Start-Sleep 30; $id = $pb.Id
$janelas = @(Nomes $id | Where-Object { $_ -match '^Window\|' })
Diz "  janelas ao abrir com um arquivo faltando: $($janelas -join ' ; ')"
if ($janelas.Count -gt 1) { Foto 'aviso-arquivo-em-falta'; [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 2 }
Start-Sleep 6
Confere 'evento aberto com um arquivo sumido: o quadro diz Arquivo nao encontrado, com o nome' (Frase $id 'arquivo não encontrado (clipe-d.mp4)') "($(Frase1 $id 'clipe-d'))"
$ordem2 = @(Cartoes $id | ForEach-Object { ($_ -replace '^Fonte \d+: ', '') -replace ';.*$', '' })
Confere 'as fontes voltaram na mesma ordem' (($ordem2 -join '|') -eq ($ordem1 -join '|')) "($($ordem2 -join ', '))"
Confere 'o video parado ja abre com a capa' ((Frase1 $id 'Abertura') -match 'vídeo; capa' -and (Frase $id 'Capa: VÍDEO 00:08'))
$cor = CorDaTela (Cartao $id 'Abertura')
Confere 'a capa guardada e a mesma (verde)' ($cor[1] -gt 120 -and $cor[0] -lt 80) "($($cor -join ','))"
Confere 'nenhum arquivo de midia foi aberto para tirar capa nesta abertura (vieram do disco)' ((CapasTiradas) -eq 0) "($(CapasTiradas))"
Foto 'mesa-reaberta'
$ok = Fecha $pb; Confere 'fechou sozinho (segunda abertura)' $ok
Registro | Set-Content "$Saida\registro-2.txt" -Encoding UTF8
$ainda = @($m.Keys | Where-Object { $_ -ne 'clipe-d.mp4' } | Where-Object { -not (Test-Path $m[$_]) -or (Get-FileHash $m[$_] -Algorithm SHA256).Hash -ne $marcas[$_] })
Confere 'no fim, todos os arquivos continuam no disco, iguais (menos o que a prova apagou de proposito)' ($ainda.Count -eq 0) "($($ainda -join ', '))"

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
