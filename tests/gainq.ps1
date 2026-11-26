Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class GQ { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t); [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
Add-Type -Name GQ2 -Namespace X -MemberDefinition '[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);'
Add-Type -AssemblyName System.Drawing
$pid1=(Get-Process ColibrinanoLink | Select -First 1).Id
$h=[IntPtr]::Zero; for($i=0;$i -lt 40 -and $h -eq [IntPtr]::Zero;$i++){ Start-Sleep 1; $h=[GQ]::Find($pid1,'CLForm') }
if($h -eq [IntPtr]::Zero){ "pas de fenetre"; exit 1 }
$tab=[GQ]::FindWindowEx($h,[IntPtr]::Zero,'SysTabControl32',$null); $c = New-Object GQ+R; [void][GQ]::GetWindowRect($tab,[ref]$c); $tw=($c.Rr-$c.L-0)/7
$x=[int]($tw*5+$tw/2); $l=[IntPtr](14 -shl 16 -bor $x); [void][GQ]::PostMessage($tab,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][GQ]::PostMessage($tab,0x202,[IntPtr]0,$l); Start-Sleep 2
$r=New-Object GQ+R; [void][GQ]::GetWindowRect($h,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T; $b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][GQ]::PrintWindow($h,$dc,0); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save('J:\claude\colibrinano\shots\gain1.png'); $b.Dispose()
$btn=[IntPtr]::Zero; foreach($i in 1..12){ $n=[GQ]::FindWindowEx($h,$btn,'Button',$null); if($n -eq [IntPtr]::Zero){break}; $btn=$n; $sb=New-Object Text.StringBuilder 120; [void][X.GQ2]::GetWindowText($btn,$sb,120); if($sb.ToString() -like '*bande actuelle*'){break} }; "bouton: $btn"
[void][GQ]::PostMessage($btn,0x201,[IntPtr]1,[IntPtr]0x000A000A); Start-Sleep -Milliseconds 80; [void][GQ]::PostMessage($btn,0x202,[IntPtr]0,[IntPtr]0x000A000A)
