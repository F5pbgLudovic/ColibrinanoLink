param([string]$lang='en')
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class OS { public delegate bool EP(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f); [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 public static IntPtr Find(int pid, string cls){ IntPtr f=IntPtr.Zero; EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if((int)q==pid){ var c=new StringBuilder(80); GetClassName(h,c,80); if(c.ToString()==cls) f=h; } return true; }, IntPtr.Zero); return f; } }
"@
Add-Type -AssemblyName System.Drawing
$pid1=(Get-Process ColibrinanoLink | Where-Object { $_.Path -like '*colibrinano?bin?*' } | Select -First 1).Id
$h=[OS]::Find($pid1,'ColibrinanoLinkWnd'); $c=New-Object OS+R; [void][OS]::GetClientRect($h,[ref]$c); "client $($c.Rr) x $($c.B)"
$y=$c.B-156; $l=[IntPtr](($y -shl 16) -bor 68); [void][OS]::PostMessage($h,0x201,[IntPtr]1,$l); Start-Sleep -Milliseconds 80; [void][OS]::PostMessage($h,0x202,[IntPtr]0,$l); Start-Sleep 2
$o=[OS]::Find($pid1,'CLOptions'); "options: $o"
if($o -ne [IntPtr]::Zero){ $r=New-Object OS+R; [void][OS]::GetWindowRect($o,[ref]$r); $w=$r.Rr-$r.L; $hh=$r.B-$r.T; $b=New-Object System.Drawing.Bitmap $w,$hh; $g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc(); [void][OS]::PrintWindow($o,$dc,0); $g.ReleaseHdc($dc); $g.Dispose(); $b.Save("J:\claude\colibrinano\shots\opt_$lang.png"); $b.Dispose() }
