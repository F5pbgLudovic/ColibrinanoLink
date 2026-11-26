param([int]$x,[int]$y,[string]$btn="L",[int]$wait=700)
Add-Type @"
using System.Runtime.InteropServices; public class MC { [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y); [DllImport("user32.dll")] public static extern void mouse_event(int f,int x,int y,int d,int e); }
"@
[MC]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150
if($btn -eq "R"){[MC]::mouse_event(8,0,0,0,0);[MC]::mouse_event(16,0,0,0,0)}else{[MC]::mouse_event(2,0,0,0,0);[MC]::mouse_event(4,0,0,0,0)}
Start-Sleep -Milliseconds $wait
