Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class CF { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
 [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
$p=Get-Process ColibrinanoLink | Where-Object { $_.Path -like '*colibrinano?bin?*' } | Select -First 1
$h=[CF]::Find($p.Id,'ColibrinanoLinkWnd'); $c=New-Object CF+R; [void][CF]::GetClientRect($h,[ref]$c); $CH=$c.B
function Clk($x,$y){ $l=[IntPtr](($y -shl 16) -bor $x); [void][CF]::PostMessage($h,0x200,[IntPtr]0,$l); Start-Sleep -Milliseconds 100; [void][CF]::PostMessage($h,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][CF]::PostMessage($h,0x202,[IntPtr]0,$l); Start-Sleep -Milliseconds 400 }
"client H=$CH ; titre avant : " + (Get-Process -Id $p.Id).MainWindowTitle
Clk 167 ($CH-110)
Start-Sleep 4
"titre apres : " + (Get-Process -Id $p.Id).MainWindowTitle
