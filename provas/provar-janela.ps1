# Prova do pacote 10: input de JANELA (Explorador inteiro; Chrome coberto pela mesa) e o mosaico de Adicionar input.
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

Diz "=== PROVA INPUT DE JANELA E MOSAICO em $(Get-Date -Format u) ==="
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

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System; using System.Runtime.InteropServices; using System.Text;
public class JJ { public delegate bool E(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(E e, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c); [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  public static IntPtr Por(string classe, string titulo) { IntPtr r = IntPtr.Zero; EnumWindows((h, l) => { var s = new StringBuilder(300); GetClassName(h, s, 300); if (s.ToString() != classe || !IsWindowVisible(h)) return true; var t = new StringBuilder(400); GetWindowText(h, t, 400); if (t.ToString().Contains(titulo)) { r = h; return false; } return true; }, IntPtr.Zero); return r; }
  public static string T(IntPtr h) { var t = new StringBuilder(400); GetWindowText(h, t, 400); return t.ToString(); } }
"@
function Captura([string]$fonte, [string]$arq) { Pede 'SaveSourceScreenshot' @{ sourceName = $fonte; imageFormat = 'png'; imageFilePath = (Join-Path $Saida "$arq.png") } | Out-Null; Start-Sleep 1; return [System.Drawing.Bitmap]::FromFile((Join-Path $Saida "$arq.png")) }
# parte dos pontos TOTALMENTE pretos numa faixa da imagem (de y0 a y1, em pontos)
function Pretos($b, [int]$y0, [int]$y1) { $n = 0; $p = 0; for ($y = $y0; $y -lt $y1; $y += 3) { for ($x = 12; $x -lt $b.Width - 12; $x += 9) { $c = $b.GetPixel($x, $y); $n++; if (($c.R + $c.G + $c.B) -lt 12) { $p++ } } }; return $p / $n }

Prepara $saidas
Start-Process explorer.exe 'C:\Windows'; Start-Sleep 6
$hx = [JJ]::Por('CabinetWClass', ''); Confere 'o Explorador de Arquivos abriu' ($hx -ne [IntPtr]::Zero) "($([JJ]::T($hx)))"
[JJ]::ShowWindow($hx, 3) | Out-Null
$pg = Join-Path $env:TEMP 'oc.html'
Set-Content $pg '<body style="margin:0;background:#c02060"><script>let n=0;(function f(){n++;document.body.style.background="rgb(200,"+(n%200)+",90)";requestAnimationFrame(f)})();setInterval(()=>{document.title="OCLU "+document.visibilityState+" "+n},300)</script>' -Encoding ascii
Start-Process 'C:\Program Files\Google\Chrome\Application\chrome.exe' -ArgumentList "--user-data-dir=$(Join-Path $env:TEMP 'pcbw')", '--no-first-run', '--no-default-browser-check', '--start-maximized', "file:///$($pg -replace '\\','/')"; Start-Sleep 10
$pb = Abre; Start-Sleep 25; $id = $pb.Id
Confere 'controle remoto ligou em 127.0.0.1 com senha' (Liga)
$hb = $pb.MainWindowHandle; $pb.Refresh(); $hb = $pb.MainWindowHandle
# minimizar e maximizar traz para a frente de verdade: o Windows nao deixa um programa de fora trocar a janela da frente
[JJ]::ShowWindow($hb, 6) | Out-Null; Start-Sleep 2; [JJ]::ShowWindow($hb, 3) | Out-Null; Start-Sleep 12; Foto 'janela-controle'
$hc = [JJ]::Por('Chrome_WidgetWin_1', 'OCLU')
Diz "  sem input de janela, a mesa por cima: Chrome diz '$([JJ]::T($hc))'"
Confere 'controle: coberto por janela opaca, o Chrome para de desenhar' ([JJ]::T($hc) -like '*hidden*')

Diz '--- 1. Explorador de Arquivos: a janela inteira, com as abas e a barra'
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Pasta'; inputKind = 'window_capture'; inputSettings = @{ window = "$([JJ]::T($hx)):CabinetWClass:explorer.exe"; priority = 1 } } | Out-Null; Start-Sleep 6
$b = Captura 'Pasta' 'janela-explorador'; $faixa = Pretos $b 4 130
Confere 'o alto da janela (abas e barra) nao sai preto' ($b.Width -gt 400 -and $faixa -lt 0.35) ("({0} x {1}; {2:P0} de pontos pretos nos primeiros 130)" -f $b.Width, $b.Height, $faixa); $b.Dispose()

Diz '--- 2. Chrome todo coberto pela mesa'
Pede 'CreateInput' @{ sceneName = 'Plateia'; inputName = 'Navegador'; inputKind = 'window_capture'; inputSettings = @{ window = 'OCLU:Chrome_WidgetWin_1:chrome.exe'; priority = 2 } } | Out-Null; Start-Sleep 12
[JJ]::SetForegroundWindow($hb) | Out-Null; Start-Sleep 8
$t1 = [JJ]::T($hc); Start-Sleep 3; $t2 = [JJ]::T($hc)
Confere 'com o input de janela na mesa, o Chrome continua desenhando mesmo coberto' ($t1 -like '*visible*' -and $t2 -like '*visible*' -and $t1 -ne $t2) "($t1 | $t2)"
$b = Captura 'Navegador' 'janela-chrome-1'; $c1 = $b.GetPixel([int]($b.Width / 2), [int]($b.Height * 0.7)); $b.Dispose(); $mudou = $false
foreach ($k in 2, 3, 4) { $b = Captura 'Navegador' "janela-chrome-$k"; $c2 = $b.GetPixel([int]($b.Width / 2), [int]($b.Height * 0.7)); $b.Dispose(); if ([Math]::Abs([int]$c1.G - [int]$c2.G) -gt 4) { $mudou = $true } }
Confere 'a imagem do Chrome no input esta viva (a cor da pagina muda)' ($mudou -and $c1.R -gt 150) "($c1 -> $c2)"
Pede 'SetCurrentProgramScene' @{ sceneName = 'Plateia' } | Out-Null; Start-Sleep 2; Foto 'janela-mesa'   # os quadros de video da mesa continuam aparecendo
$bmp = [System.Drawing.Bitmap]::FromFile((Join-Path $Saida 'janela-mesa.jpg')); $w = $bmp.Width; $h = $bmp.Height; $vivos = 0; for ($x = [int]($w * .55); $x -lt $w * .95; $x += 20) { for ($y = [int]($h * .3); $y -lt $h * .5; $y += 20) { $c = $bmp.GetPixel($x, $y); if (($c.R + $c.G + $c.B) -gt 60) { $vivos++ } } }; $bmp.Dispose()
Confere 'com a mesa a 254 de 255, o NO AR continua com imagem na tela' ($vivos -gt 40) "($vivos pontos)"

Diz '--- 3. Adicionar input: ampliado vira mosaico'
Aperta $id 'Adicionar input'; Start-Sleep 8; Maximiza 'Adicionar input'; Start-Sleep 2; Foto 'janela-quatro-blocos'
Aperta $id 'Ampliar: Telas e programas'; Start-Sleep 5; Foto 'janela-mosaico-telas'
Aperta $id 'Ampliar: Telas e programas'; Start-Sleep 2
Aperta $id 'Ampliar: Áudio'; Start-Sleep 2; Foto 'janela-mosaico-audio'
Confere 'todos os controles foram achados e aceitaram o comando' ($script:semControle -eq 0) "($($script:semControle) falhas)"
try { $script:ws.Dispose() } catch {}
Confere 'fechou sozinho com UM pedido' (FechaDizendo $pb 'janela-nao-fechou')
Registro | ForEach-Object { $_ -replace [regex]::Escape($senha), '(senha)' } | Set-Content "$Saida\registro-janela.txt" -Encoding UTF8
Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
