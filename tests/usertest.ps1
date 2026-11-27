Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class UT { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
Add-Type -AssemblyName System.Drawing
$p=Get-Process ColibrinanoLink | Where-Object { $_.Path -like '*colibrinano?bin?*' } | Select -First 1
$h=[UT]::Find($p.Id,'ColibrinanoLinkWnd'); $c=New-Object UT+R; [void][UT]::GetClientRect($h,[ref]$c); $CH=$c.B
function Shot($n){ $r=New-Object UT+R; [void][UT]::GetWindowRect($h,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T; $b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][UT]::PrintWindow($h,$dc,2); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save("J:/claude/colibrinano/shots/$n.png"); $b.Dispose() }
function Clk($x,$y){ $l=[IntPtr](($y -shl 16) -bor $x); [void][UT]::PostMessage($h,0x200,[IntPtr]0,$l); Start-Sleep -Milliseconds 120; [void][UT]::PostMessage($h,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][UT]::PostMessage($h,0x202,[IntPtr]0,$l); Start-Sleep -Milliseconds 600 }
$y=$CH-166
Start-Sleep 2; Shot 'u0'; Clk 165 $y; Shot 'u1'; Clk 397 $y; Shot 'u2'
