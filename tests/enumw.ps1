param([string]$proc='ColibrinanoLink')
Add-Type @"
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Text;
public class EW { public delegate bool EP(IntPtr h, IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(EP p, IntPtr l); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
 public static List<string> Run(int[] ids){ var r=new List<string>(); EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h,out q); if(Array.IndexOf(ids,(int)q)>=0){ var t=new StringBuilder(120); GetWindowText(h,t,120); var c=new StringBuilder(80); GetClassName(h,c,80); r.Add(h+" "+c+" vis="+IsWindowVisible(h)+" '"+t+"'"); } return true; }, IntPtr.Zero); return r; } }
"@
[EW]::Run([int[]](Get-Process $proc).Id)
