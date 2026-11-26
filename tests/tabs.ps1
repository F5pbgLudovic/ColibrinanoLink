Add-Type @"
using System; using System.Runtime.InteropServices; public class TB { [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t); [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; } }
"@
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class EW2 { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
$pid1=(Get-Process ColibrinanoLink | Where-Object { $_.Path -like '*colibrinano?bin?*' } | Select -First 1).Id
$h=[IntPtr]::Zero; for($i=0;$i -lt 40 -and $h -eq [IntPtr]::Zero;$i++){ Start-Sleep 1; $h=[EW2]::Find($pid1,'CLForm') }
if($h -eq [IntPtr]::Zero){ "pas de fenetre"; exit 1 }
Start-Sleep 1
$c = New-Object TB+R; [void][TB]::GetClientRect($h,[ref]$c); "client $($c.Rr) x $($c.B)"
function Shot($n){ $r=New-Object TB+R; [void][TB]::GetWindowRect($h,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T; $b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][TB]::PrintWindow($h,$dc,0); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save("J:\claude\colibrinano\shots\$n.png"); $b.Dispose() }
$tab=[TB]::FindWindowEx($h,[IntPtr]::Zero,'SysTabControl32',$null); $tw = ($c.Rr-24)/8
for($t=0;$t -lt 8;$t++){ $x=[int]($tw*$t+$tw/2); $l=[IntPtr](14 -shl 16 -bor $x); [void][TB]::PostMessage($tab,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][TB]::PostMessage($tab,0x202,[IntPtr]0,$l); Start-Sleep -Milliseconds 700; Shot "tab$t" }
[void][TB]::PostMessage($h,0x10,[IntPtr]0,[IntPtr]0); Start-Sleep 2

