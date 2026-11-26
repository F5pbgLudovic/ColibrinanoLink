param([int]$x,[int]$y,[string]$proc='ExpertSDR3',[int]$right=0,[int]$wheel=0)
Add-Type @"
using System; using System.Runtime.InteropServices; public class MC { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h); [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y); [DllImport("user32.dll")] public static extern void mouse_event(uint f,int dx,int dy,int d,int e); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
$p = Get-Process $proc | Select -First 1; $h=$p.MainWindowHandle
[void][MC]::SetForegroundWindow($h); Start-Sleep -Milliseconds 400
if ([MC]::GetForegroundWindow() -ne $h) { "ABORT: fenetre pas au premier plan"; exit 1 }
$r = New-Object MC+R; [void][MC]::GetWindowRect($h,[ref]$r)
[void][MC]::SetCursorPos($r.L+$x,$r.T+$y); Start-Sleep -Milliseconds 150
if ($wheel -ne 0) { [MC]::mouse_event(0x800,0,0,$wheel,0) }
elseif ($right) { [MC]::mouse_event(8,0,0,0,0); Start-Sleep -Milliseconds 60; [MC]::mouse_event(16,0,0,0,0) }
else { [MC]::mouse_event(2,0,0,0,0); Start-Sleep -Milliseconds 60; [MC]::mouse_event(4,0,0,0,0) }
"clic ok"
