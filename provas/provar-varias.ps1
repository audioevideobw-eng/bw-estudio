# Prova do item 3 do ramo proximo/depois-do-3: Delete com varias fontes marcadas (Ctrl e Shift), um Desfazer so, uma pergunta para o conjunto.
# Maquina do GitHub. O rato e o teclado sao de verdade (Ctrl e Shift apertados no teclado do Windows); o que a mesa tem e lido pelo controle remoto.
# Uso: powershell -File provar-varias.ps1 -Bw C:\p\bw -Saida C:\p\saida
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
Add-Type -Namespace BW -Name Teclado -MemberDefinition @"
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);
"@
# toque do rato com uma tecla do teclado apertada (0x11 = Ctrl, 0x10 = Shift)
function ToqueCom($e, [byte]$tecla) {
    [BW.Teclado]::keybd_event($tecla, 0, 0, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 200
    $ok = Clica $e 400
    [BW.Teclado]::keybd_event($tecla, 0, 2, [System.UIntPtr]::Zero); Start-Sleep -Milliseconds 1200
    return $ok
}
function Marcadas([int]$idp) { return @(Cartoes $idp | Where-Object { $_ -match '; selecionada' } | ForEach-Object { ($_ -replace '^Fonte \d+: ', '') -replace ';.*$', '' }) }
function Mesmas($a, $b) { return (@($a | Sort-Object) -join '|') -eq (@($b | Sort-Object) -join '|') }
function Perguntas { return @(Registro | Where-Object { $_ -match '\[BW mesa\] excluir' -and $_ -match 'pergunta' }).Count }

Diz "=== PROVA VARIAS (Delete com varias fontes marcadas) em $(Get-Date -Format u) ==="
New-Item $pasta -ItemType Directory -Force | Out-Null
Prepara
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto da prova ligou' (Liga)
$cenas0 = Cenas; $ret0 = Retrato $cenas0
Diz "  mesa ao abrir: $($cenas0.Count) fontes; no ar: $(NoAr); previa: $(NaPrevia)"
Confere 'a mesa abre com as 8 fontes do evento de exemplo' ($cenas0.Count -eq 8) "($($cenas0.Count))"

# ---------- A. marcar com Ctrl
Diz "--- A. Ctrl + toque marca e desmarca, sem mexer na previa nem no ar"
Clica (Cartao $id 'Slides') | Out-Null
$ar = NoAr; $pv = NaPrevia
ToqueCom (Cartao $id 'Plateia') 0x11 | Out-Null
ToqueCom (Cartao $id 'Reunião Teams') 0x11 | Out-Null
$mk = Marcadas $id
Confere 'Ctrl + toque em mais duas: tres fontes marcadas (Slides, Plateia, Reuniao Teams)' (Mesmas $mk @('Slides', 'Plateia', 'Reunião Teams')) "($($mk -join ', '))"
Confere 'marcar NAO mexeu na previa nem no ar' ((NoAr) -eq $ar -and (NaPrevia) -eq $pv) "(no ar: $(NoAr); previa: $(NaPrevia))"
Confere 'a mesa diz quantas estao marcadas e o que o Delete faz' (Frase $id '3 fontes marcadas. Delete exclui todas')
Foto 'varias-tres-marcadas'
ToqueCom (Cartao $id 'Plateia') 0x11 | Out-Null
$mk = Marcadas $id
Confere 'Ctrl + toque numa marcada: so ela desmarca' (Mesmas $mk @('Slides', 'Reunião Teams')) "($($mk -join ', '))"

# ---------- B. intervalo com Shift
Diz "--- B. Shift + toque marca o intervalo; toque comum desfaz o conjunto"
Clica (Cartao $id 'Plateia') | Out-Null
$mk = Marcadas $id
Confere 'toque comum: fica so a tocada' (Mesmas $mk @('Plateia')) "($($mk -join ', '))"
$ar = NoAr; $pv = NaPrevia
ToqueCom (Cartao $id 'Reunião Teams') 0x10 | Out-Null
$mk = Marcadas $id
Confere 'Shift + toque: marca da selecionada ate a tocada (Plateia, Celular BW, Slides, Reuniao Teams)' (Mesmas $mk @('Plateia', 'Celular BW', 'Slides', 'Reunião Teams')) "($($mk -join ', '))"
Confere 'o intervalo NAO mexeu na previa nem no ar' ((NoAr) -eq $ar -and (NaPrevia) -eq $pv) "(no ar: $(NoAr); previa: $(NaPrevia))"

# ---------- C. Delete de tres fora do ar, um Desfazer
Diz "--- C. Delete com tres marcadas fora do ar: saem as tres, sem pergunta; Ctrl+Z traz as tres"
Clica (Cartao $id 'Celular BW') | Out-Null
ToqueCom (Cartao $id 'Slides') 0x11 | Out-Null
ToqueCom (Cartao $id 'Reunião Teams') 0x11 | Out-Null
$ar = NoAr; $p0 = Perguntas
Tecla '{DELETE}'
$c = Cenas
Confere 'as tres sairam da mesa de uma vez e nenhuma outra saiu' ($c.Count -eq 5 -and -not ($c -contains 'Celular BW') -and -not ($c -contains 'Slides') -and -not ($c -contains 'Reunião Teams')) "($($c -join ', '))"
Confere 'nenhuma pergunta (nenhuma estava no ar) e o programa nao mudou' ((Perguntas) -eq $p0 -and -not (Acha $id 'Tirar do ar e excluir') -and (NoAr) -eq $ar) "(no ar: $(NoAr))"
Confere 'a previa ficou numa fonte que continua na mesa' ($c -contains (NaPrevia)) "(previa: $(NaPrevia))"
Confere 'a barra diz Excluidas: 3 fontes, com UM botao Desfazer' ((Frase $id 'Excluídas: 3 fontes.') -and @(Elementos $id | Where-Object { try { ($_.Current.Name -replace '&', '') -eq 'Desfazer' } catch { $false } }).Count -eq 1)
Foto 'varias-excluidas'
Confere 'registro: excluidas de uma vez, 3 de 3, nenhuma no ar' (@(Registro | Where-Object { $_ -match '\[BW mesa\] excluidas de uma vez: 3 de 3 marcadas \(0 estavam no ar\)' }).Count -eq 1)
Tecla '^z'
$c = Cenas
Confere 'UM Ctrl+Z: as tres voltaram' ($c.Count -eq 8 -and $c -contains 'Celular BW' -and $c -contains 'Slides' -and $c -contains 'Reunião Teams') "($($c.Count) fontes)"
$dif = Iguais $ret0 (Retrato $cenas0)
Confere 'as fontes voltaram iguais (mesmas pecas, mesmo lugar, mesmo tamanho) e nada foi para o ar' ($dif.Count -eq 0 -and (NoAr) -eq $ar) "(mudaram: $($dif -join ', '); no ar: $(NoAr))"
Confere 'a mesa diz: 3 fontes voltaram' (Frase $id '3 fontes voltaram para a mesa')
Tecla '^z'
Confere 'segundo Ctrl+Z: nada para desfazer (as tres eram UM desfazer)' ((Frase $id 'Nada para desfazer') -and (Cenas).Count -eq 8)

# ---------- D. o botao Desfazer
Diz "--- D. o botao Desfazer da barra traz o conjunto"
Clica (Cartao $id 'Slides') | Out-Null
ToqueCom (Cartao $id 'Reunião Teams') 0x11 | Out-Null
Tecla '{DELETE}'
Confere 'duas marcadas sairam' ((Cenas).Count -eq 6 -and (Frase $id 'Excluídas: 2 fontes.'))
Aperta $id 'Desfazer'; Start-Sleep 2
Confere 'botao Desfazer: as duas voltaram' ((Cenas).Count -eq 8 -and (Cenas) -contains 'Slides' -and (Cenas) -contains 'Reunião Teams')

# ---------- E. uma das marcadas esta no ar
Diz "--- E. uma das marcadas esta NO AR: UMA pergunta, que vale para o conjunto"
Clica (Cartao $id 'Celular BW') | Out-Null          # previa = Celular BW (vai ficar na mesa)
$arE = NoAr
ToqueCom (Cartao $id $arE) 0x11 | Out-Null          # a que esta no ar
ToqueCom (Cartao $id 'Slides') 0x11 | Out-Null
ToqueCom (Cartao $id 'Celular BW') 0x11 | Out-Null  # desmarca a da previa
$mk = Marcadas $id
Confere "marcadas: a do ar ($arE) e Slides; previa em Celular BW" ((Mesmas $mk @($arE, 'Slides')) -and (NaPrevia) -eq 'Celular BW') "($($mk -join ', '); previa: $(NaPrevia))"
$p0 = Perguntas
Tecla '{DELETE}'
$botoes = @(Elementos $id | Where-Object { try { ($_.Current.Name -replace '&', '') -eq 'Tirar do ar e excluir' } catch { $false } }).Count
Confere 'Delete: NADA sai, e abre UMA pergunta so (1 das 2 esta no ar; Tirar do ar e excluir; Cancelar)' ((Cenas).Count -eq 8 -and (NoAr) -eq $arE -and $botoes -eq 1 -and [bool](Acha $id 'Cancelar') -and (Frase $id '1 das 2 está no ar') -and (Perguntas) -eq $p0 + 1) "($botoes botao(oes); no ar: $(NoAr))"
Foto 'varias-pergunta'
Aperta $id 'Cancelar'; Start-Sleep 1
Confere 'Cancelar: nenhuma sai, o programa continua igual' ((Cenas).Count -eq 8 -and (NoAr) -eq $arE -and -not (Acha $id 'Tirar do ar e excluir'))
$mk = Marcadas $id
Confere 'depois de Cancelar as duas continuam marcadas' (Mesmas $mk @($arE, 'Slides')) "($($mk -join ', '))"
Tecla '{DELETE}'; Aperta $id 'Tirar do ar e excluir'; Start-Sleep 2
$c = Cenas
Confere 'Tirar do ar e excluir: as DUAS saem, e o programa cortou para a PREVIA (Celular BW)' ($c.Count -eq 6 -and -not ($c -contains $arE) -and -not ($c -contains 'Slides') -and (NoAr) -eq 'Celular BW') "($($c -join ', '); no ar: $(NoAr))"
Confere 'a barra diz Excluidas: 2 fontes' (Frase $id 'Excluídas: 2 fontes.')
Confere 'registro: a do ar saiu por corte para a PREVIA (nao por tela preta)' (@(Registro | Where-Object { $_ -match "\[BW mesa\] excluir: '$([regex]::Escape($arE))' saiu do ar por corte para a PREVIA 'Celular BW'" }).Count -eq 1)
Tecla '^z'
$c = Cenas
Confere 'Ctrl+Z: as duas voltam para a mesa e NADA volta para o ar (continua Celular BW)' ($c.Count -eq 8 -and $c -contains $arE -and $c -contains 'Slides' -and (NoAr) -eq 'Celular BW') "(no ar: $(NoAr))"

# ---------- F. todas marcadas
Diz "--- F. todas marcadas: a mesa nao fica vazia"
$todos = Cartoes $id
$primeira = (($todos[0] -replace '^Fonte \d+: ', '') -replace ';.*$', ''); $ultima = (($todos[$todos.Count - 1] -replace '^Fonte \d+: ', '') -replace ';.*$', '')
Clica (Cartao $id $primeira) | Out-Null
ToqueCom (Cartao $id $ultima) 0x10 | Out-Null
Confere 'Shift da primeira a ultima: as 8 marcadas' ((Marcadas $id).Count -eq 8) "($((Marcadas $id).Count))"
Tecla '{DELETE}'
Confere 'Delete com todas marcadas: nenhuma sai e a mesa diz por que' ((Cenas).Count -eq 8 -and (Frase $id 'Pelo menos uma fonte fica na mesa') -and -not (Acha $id 'Tirar do ar e excluir'))

# ---------- G. uma so continua como era; historico misturado
Diz "--- G. uma fonte sozinha continua igual, e o historico mistura uma e varias"
Clica (Cartao $id 'Plateia') | Out-Null
Tecla '{DELETE}'
Confere 'uma so: Excluida: Plateia (como antes)' ((Cenas).Count -eq 7 -and (Frase $id 'Excluída: Plateia.'))
Clica (Cartao $id 'Slides') | Out-Null
ToqueCom (Cartao $id 'Reunião Teams') 0x11 | Out-Null
Tecla '{DELETE}'
Confere 'depois, duas de uma vez' ((Cenas).Count -eq 5)
Tecla '^z'
Confere 'primeiro Ctrl+Z devolve as DUAS (o ultimo Delete)' ((Cenas).Count -eq 7 -and (Cenas) -contains 'Slides' -and (Cenas) -contains 'Reunião Teams' -and -not ((Cenas) -contains 'Plateia'))
Tecla '^z'
Confere 'segundo Ctrl+Z devolve a Plateia (o Delete anterior)' ((Cenas).Count -eq 8 -and (Cenas) -contains 'Plateia')

# ---------- H. Corte direto: marcar nao corta
Diz "--- H. no Corte direto um toque comum corta; Ctrl + toque so marca"
Clica (Acha $id 'Corte direto' 'Button|CheckBox|RadioButton') | Out-Null; Start-Sleep 2
$arH = NoAr
$outra = @(Cenas | Where-Object { $_ -ne $arH })[0]
ToqueCom (Cartao $id $outra) 0x11 | Out-Null
Confere 'Corte direto: Ctrl + toque NAO pos a fonte no ar' ((NoAr) -eq $arH) "(no ar: $(NoAr); tocada: $outra)"
Clica (Cartao $id $outra) | Out-Null; Start-Sleep 1
Confere 'Corte direto: o toque comum continua cortando (a prova enxerga o corte)' ((NoAr) -eq $outra) "(no ar: $(NoAr))"
Clica (Acha $id 'Lado a lado' 'Button|CheckBox|RadioButton') | Out-Null; Start-Sleep 2

try { $script:ws.Dispose() } catch {}
$ok = Fecha $pb; Confere 'fechou sozinho' $ok
$reg = Registro
$reg | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-varias.txt" -Encoding UTF8
$reg | Where-Object { $_ -match '\[BW mesa\] (excluidas de uma vez|excluir varias|desfazer|marcadas)' } | ForEach-Object { Diz ("    " + ($_ -replace '^[\d:.]+ ', '')) }
Diz "NAO PROVADO AQUI: mais de 16 fontes na mesa; PIP ou overlay ligado dentro do conjunto (a conta e a mesma da fonte sozinha, mas nao foi medida); toque na tela (so rato)."
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
