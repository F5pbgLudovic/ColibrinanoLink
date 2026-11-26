param([string]$proc = 'ColibrinanoLink', [string]$out = 'J:\claude\colibrinano\shots\wc.png')
Add-Type @"
using System; using System.Runtime.InteropServices; public class WC2 { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h); [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c); [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
Add-Type -AssemblyName System.Drawing
$p = Get-Process $proc | Select -First 1
[void][WC2]::ShowWindow($p.MainWindowHandle, 9)
[void][WC2]::SetWindowPos($p.MainWindowHandle, [IntPtr](-1), 0, 0, 0, 0, 0x0003)   # topmost, sans deplacer ni redimensionner
Start-Sleep -Milliseconds 900
$r = New-Object WC2+R; [void][WC2]::GetWindowRect($p.MainWindowHandle, [ref]$r)
"$($r.L) $($r.T) $($r.Rr) $($r.B)"
$w = $r.Rr - $r.L; $h = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $h; $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size $w, $h)); $g.Dispose()
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
[void][WC2]::SetWindowPos($p.MainWindowHandle, [IntPtr](-2), 0, 0, 0, 0, 0x0003)    # retire topmost
