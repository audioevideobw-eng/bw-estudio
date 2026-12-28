# Experiencia: quando o Chrome fica TODO coberto por outra janela, ele para de desenhar. Que janela por cima NAO o faz parar?
param([string]$Saida)
$ErrorActionPreference = 'Continue'
New-Item $Saida -ItemType Directory -Force | Out-Null
function Diz([string]$t) { Write-Host $t; Add-Content (Join-Path $Saida 'resumo.txt') $t -Encoding UTF8 }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
using System; using System.Runtime.InteropServices; using System.Text; using System.Windows.Forms;
public class Tampa : Form {
  public int Falta = -1, Mm = -1, Alfa = -1; public bool SemPe = false;
  protected override CreateParams CreateParams { get { var c = base.CreateParams; if (Alfa >= 0) c.ExStyle |= 0x80000; return c; } }
  protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); if (Alfa >= 0) J.SetLayeredWindowAttributes(Handle, 0, (byte)Alfa, 2); }
  [StructLayout(LayoutKind.Sequential)] public struct WP { public IntPtr h, a; public int x, y, cx, cy; public uint f; }
  protected override void WndProc(ref Message m) {
    if (m.Msg == 0x46 && Falta >= 0 && WindowState == FormWindowState.Maximized) { WP p = (WP)Marshal.PtrToStructure(m.LParam, typeof(WP)); var u = Screen.PrimaryScreen.WorkingArea; if ((p.f & 1) == 0) { p.cy = u.Bottom - Falta - p.y; Marshal.StructureToPtr(p, m.LParam, false); } }
    if (m.Msg == 0x83 && SemPe && WindowState == FormWindowState.Maximized) { base.WndProc(ref m); return; }
    base.WndProc(ref m);
    if (m.Msg == 0x24 && Mm >= 0) { var u = Screen.PrimaryScreen.WorkingArea; Marshal.WriteInt32(m.LParam, 12, u.Height + 16 - Mm); Marshal.WriteInt32(m.LParam, 36, u.Height + 16 - Mm); } }
}
public class J { public delegate bool E(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(E e, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i); [DllImport("user32.dll")] public static extern int SetWindowLong(IntPtr h, int i, int v);
  [DllImport("user32.dll")] public static extern bool SetLayeredWindowAttributes(IntPtr h, uint k, byte a, uint f);
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; } [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  public static string Titulo(string p) { string r = ""; EnumWindows((h, l) => { var s = new StringBuilder(400); GetWindowText(h, s, 400); if (s.ToString().Contains(p)) { r = s.ToString(); return false; } return true; }, IntPtr.Zero); return r; } }
"@
$pg = Join-Path $env:TEMP 'oc.html'
Set-Content $pg '<body style="background:#063"><script>let n=0;(function f(){n++;requestAnimationFrame(f)})();setInterval(()=>{document.title="OCLU "+document.visibilityState+" "+n},300)</script>' -Encoding ascii
$chrome = 'C:\Program Files\Google\Chrome\Application\chrome.exe'
Diz "Chrome $((Get-Item $chrome).VersionInfo.ProductVersion)"
foreach ($modo in '--start-maximized', '--start-fullscreen') {
  $perfil = Join-Path $env:TEMP ("pc" + [Guid]::NewGuid().ToString('N'))
  $c = Start-Process $chrome -ArgumentList "--user-data-dir=$perfil", '--no-first-run', '--no-default-browser-check', $modo, "file:///$($pg -replace '\\','/')" -PassThru; Start-Sleep 10
  foreach ($v in 'nada', 'normal', 'mm 1', 'mm 4', 'mm 8', 'mm 9', 'mm 10', 'alfa 254', 'alfa 255') {
    $f = $null
    if ($v -ne 'nada') {
      $f = New-Object Tampa; $f.Text = 'tampa'; $f.BackColor = 'Black'; if ($v -like 'mm*') { $f.Mm = [int]($v -split ' ')[1] }; if ($v -like 'alfa*') { $f.Alfa = [int]($v -split ' ')[1] }; if ($v -like 'falta*') { $f.Falta = [int]($v -split ' ')[1] }
      $f.WindowState = 'Maximized'; $f.Show(); [J]::SetForegroundWindow($f.Handle) | Out-Null
      if ($v -like 'camada*') { [J]::SetWindowLong($f.Handle, -20, ([J]::GetWindowLong($f.Handle, -20) -bor 0x80000)) | Out-Null; [J]::SetLayeredWindowAttributes($f.Handle, 0, [byte]($v -split ' ')[1], 2) | Out-Null }
      $r = New-Object 'J+R'; [J]::GetWindowRect($f.Handle, [ref]$r) | Out-Null
    }
    for ($i = 0; $i -lt 60; $i++) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 100 }
    $a = [J]::Titulo('OCLU '); for ($i = 0; $i -lt 20; $i++) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 100 }; $b = [J]::Titulo('OCLU ')
    Diz ("{0,-20} {1,-11} {2} | {3} | janela {4}" -f $modo, $v, ($a -replace ' - Google Chrome', ''), ($b -replace ' - Google Chrome', ''), $(if ($f) { "cliente $($f.ClientSize) $($r.l),$($r.t) a $($r.r),$($r.b); util $([System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea)" }))
    if ($f) { $f.Close(); $f.Dispose(); [System.Windows.Forms.Application]::DoEvents() }; Start-Sleep 2
  }
  Get-Process chrome -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue; Start-Sleep 3
}
exit 0
