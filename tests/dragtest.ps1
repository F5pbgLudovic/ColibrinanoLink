Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class DT { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
Add-Type -AssemblyName System.Drawing
$pid1=(Get-Process ColibrinanoLink | Where-Object { $_.Path -like '*colibrinano?bin?*' } | Select -First 1).Id
$h=[DT]::Find($pid1,'ColibrinanoLinkWnd')
function Shot($n){ $r=New-Object DT+R; [void][DT]::GetWindowRect($h,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T; $b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][DT]::PrintWindow($h,$dc,2); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save("J:/claude/colibrinano/shots/$n.png"); $b.Dispose() }
function L($x,$y){ return [IntPtr](($y -shl 16) -bor $x) }
Start-Sleep 2; Shot 'drag0'
[void][DT]::PostMessage($h,0x201,[IntPtr]1,(L 300 470)); Start-Sleep -Milliseconds 100
foreach($x in 320,360,420,500){ [void][DT]::PostMessage($h,0x200,[IntPtr]1,(L $x 470)); Start-Sleep -Milliseconds 60 }
Start-Sleep -Milliseconds 200; Shot 'drag1'
[void][DT]::PostMessage($h,0x202,[IntPtr]0,(L 500 470)); Start-Sleep -Milliseconds 400; Shot 'drag2'
