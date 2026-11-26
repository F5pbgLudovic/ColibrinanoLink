param([int]$x,[int]$y,[string]$proc='ExpertSDR3')
Add-Type @"
using System; using System.Runtime.InteropServices; public class PC { [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); }
"@
$p = Get-Process $proc | Select -First 1; $l=[IntPtr](($y -shl 16) -bor $x)
[void][PC]::PostMessage($p.MainWindowHandle,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][PC]::PostMessage($p.MainWindowHandle,0x202,[IntPtr]0,$l)
