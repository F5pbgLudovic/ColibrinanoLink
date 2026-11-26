Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text; public class EW4 { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] public static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
$out = 'J:\claude\colibrinano\hdsdr_copy\p3out.txt'
for ($i = 0; $i -lt 60; $i++) { if ((Get-Content $out -ErrorAction SilentlyContinue) -match 'ShowGUI appele') { break }; Start-Sleep 1 }
Start-Sleep 2
(Get-Content $out) | Select -Last 3
$p3 = (Get-Process probe3 -ErrorAction SilentlyContinue).Id
$cb = [EW4+EP]{ param($h, $l) $q = 0; [void][EW4]::GetWindowThreadProcessId($h, [ref]$q); if ($q -eq $p3 -and [EW4]::IsWindowVisible($h)) { $r = New-Object EW4+R; [void][EW4]::GetWindowRect($h, [ref]$r); $sb = New-Object Text.StringBuilder 100; [void][EW4]::GetWindowText($h, $sb, 100); "$h '$($sb.ToString())' $($r.L) $($r.T) $($r.Rr) $($r.B)" }; $true }
[void][EW4]::EnumWindows($cb, [IntPtr]::Zero)
