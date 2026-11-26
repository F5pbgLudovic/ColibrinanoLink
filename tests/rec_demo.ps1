# Enregistre une demonstration d'HDSDR : captures de la fenetre (clics souris + changements d'ecran) et journal des clics.
# Arret : creer le fichier J:\claude\colibrinano\shots\demo\STOP
param([string]$dir = 'J:\claude\colibrinano\shots\demo')
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class DemoNative {
  [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int vk);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
New-Item -ItemType Directory -Force $dir | Out-Null
Remove-Item "$dir\STOP" -ErrorAction SilentlyContinue
$log = "$dir\journal.txt"; "Demo demarree $(Get-Date -Format 'HH:mm:ss')" | Set-Content $log -Encoding UTF8
function Get-HdsdrRect {
  $p = Get-Process HDSDR -ErrorAction SilentlyContinue | Select -First 1
  if (-not $p -or $p.MainWindowHandle -eq 0) { return $null }
  $r = New-Object DemoNative+RECT; [void][DemoNative]::GetWindowRect($p.MainWindowHandle, [ref]$r); return $r
}
function Shot($r, $name) {
  $w = $r.R - $r.L; $h = $r.B - $r.T; if ($w -lt 100 -or $h -lt 100) { return $null }
  $bmp = New-Object System.Drawing.Bitmap $w, $h
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size $w, $h)); $g.Dispose()
  $bmp.Save("$dir\$name.png", [System.Drawing.Imaging.ImageFormat]::Png)
  $small = New-Object System.Drawing.Bitmap $bmp, 48, 27; $bmp.Dispose(); return $small
}
function Diff($a, $b) { if (-not $a -or -not $b) { return 999 }; $s = 0
  for ($x = 0; $x -lt 48; $x += 2) { for ($y = 0; $y -lt 27; $y += 2) { $p = $a.GetPixel($x, $y); $q = $b.GetPixel($x, $y); $s += [Math]::Abs($p.R - $q.R) + [Math]::Abs($p.G - $q.G) + [Math]::Abs($p.B - $q.B) } }
  return $s / 350 }
$n = 0; $prev = $null; $down = @{1 = $false; 2 = $false; 4 = $false}; $pendingShot = 0; $pendingName = ''; $lastAuto = Get-Date
while (-not (Test-Path "$dir\STOP")) {
  $r = Get-HdsdrRect
  if ($r) {
    $pt = New-Object DemoNative+POINT; [void][DemoNative]::GetCursorPos([ref]$pt)
    foreach ($vk in 1, 2, 4) {
      $st = ([DemoNative]::GetAsyncKeyState($vk) -band 0x8000) -ne 0
      if ($st -and -not $down[$vk]) {
        $n++; $btn = @{1 = 'gauche'; 2 = 'droit'; 4 = 'milieu'}[$vk]
        $rx = $pt.X - $r.L; $ry = $pt.Y - $r.T
        $name = '{0:D3}_clic_{1}' -f $n, $btn
        "{0} clic {1} a ({2},{3}) dans la fenetre -> {4}.png" -f (Get-Date -Format 'HH:mm:ss'), $btn, $rx, $ry, $name | Add-Content $log -Encoding UTF8
        $pre = Shot $r ('{0:D3}_avant_{1}' -f $n, $btn); if ($pre) { $pre.Dispose() }
        $pendingShot = (Get-Date).AddMilliseconds(600); $pendingName = $name
      }
      $down[$vk] = $st
    }
    if ($pendingShot -ne 0 -and (Get-Date) -ge $pendingShot) { $s = Shot $r $pendingName; if ($s) { $prev = $s }; $pendingShot = 0; $lastAuto = Get-Date }
    elseif (((Get-Date) - $lastAuto).TotalMilliseconds -ge 900 -and $pendingShot -eq 0) {
      $cur = Shot $r 'tmp'; if ($cur) { if ((Diff $prev $cur) -gt 6) { $n++; $nm = '{0:D3}_changement' -f $n; Copy-Item "$dir\tmp.png" "$dir\$nm.png" -Force; "{0} changement d'ecran -> {1}.png (curseur {2},{3})" -f (Get-Date -Format 'HH:mm:ss'), $nm, ($pt.X - $r.L), ($pt.Y - $r.T) | Add-Content $log -Encoding UTF8; $prev = $cur } else { $cur.Dispose() } }
      $lastAuto = Get-Date }
  }
  Start-Sleep -Milliseconds 40
}
"Demo terminee $(Get-Date -Format 'HH:mm:ss'), $n evenements" | Add-Content $log -Encoding UTF8
