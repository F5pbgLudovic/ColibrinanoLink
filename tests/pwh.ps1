param([long]$hwnd,[string]$out)
Add-Type @"
using System; using System.Runtime.InteropServices; public class PH { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
Add-Type -AssemblyName System.Drawing
$h=[IntPtr]$hwnd; $r=New-Object PH+R; [void][PH]::GetWindowRect($h,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T
$b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][PH]::PrintWindow($h,$dc,2); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save($out); "$w x $hh"
