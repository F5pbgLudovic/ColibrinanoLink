param([string]$proc='ExpertSDR3',[string]$out='J:\claude\colibrinano\shots\esdr1.png')
Add-Type @"
using System; using System.Runtime.InteropServices; public class PW { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
Add-Type -AssemblyName System.Drawing
$p = Get-Process $proc | Select -First 1
$r = New-Object PW+R; [void][PW]::GetWindowRect($p.MainWindowHandle,[ref]$r); $w=$r.Rr-$r.L; $h=$r.B-$r.T
$bmp = New-Object System.Drawing.Bitmap $w,$h; $g=[System.Drawing.Graphics]::FromImage($bmp); $dc=$g.GetHdc(); [void][PW]::PrintWindow($p.MainWindowHandle,$dc,2); $g.ReleaseHdc($dc); $g.Dispose()
$bmp.Save($out,[System.Drawing.Imaging.ImageFormat]::Png); "$w x $h"
