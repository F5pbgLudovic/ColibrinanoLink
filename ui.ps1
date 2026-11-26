param([string]$act,[int]$x=0,[int]$y=0,[string]$out="",[int]$w=0,[int]$h=0,[string]$keys="")
$env:TEMP='C:\Users\Ludovic\AppData\Local\Temp\claude\b0096518aecda486\73d4798b-6991-4bdf-b5cb-84b514e07b61\scratchpad'; $env:TMP=$env:TEMP
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class U { [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] public static extern void mouse_event(int f,int dx,int dy,int d,int e); }
"@
[U]::SetProcessDPIAware() | Out-Null
if($act -eq 'click'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(2,0,0,0,0); Start-Sleep -Milliseconds 60; [U]::mouse_event(4,0,0,0,0) }
if($act -eq 'rclick'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(8,0,0,0,0); Start-Sleep -Milliseconds 60; [U]::mouse_event(16,0,0,0,0) }
if($act -eq 'move'){ [U]::SetCursorPos($x,$y) }
if($act -eq 'keys'){ [System.Windows.Forms.SendKeys]::SendWait($keys) }
if($act -eq 'shot'){
  $b=[System.Windows.Forms.SystemInformation]::VirtualScreen
  if($w -eq 0){$x=$b.X;$y=$b.Y;$w=$b.Width;$h=$b.Height}
  $bmp=New-Object System.Drawing.Bitmap $w,$h
  $g=[System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($x,$y,0,0,(New-Object System.Drawing.Size $w,$h))
  $bmp.Save($out,[System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
}
if($act -eq 'wrect'){ Add-Type -Namespace W -Name R -MemberDefinition '[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r); [StructLayout(LayoutKind.Sequential)] public struct RECT {public int L,T,R,B;}'; $p=Get-Process $out -ErrorAction SilentlyContinue | Select -First 1; $r=New-Object W.R+RECT; [W.R]::GetWindowRect($p.MainWindowHandle,[ref]$r) | Out-Null; "$($r.L) $($r.T) $($r.R) $($r.B)" }
if($act -eq 'size'){ Add-Type -Namespace W2 -Name M -MemberDefinition '[DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h,int x,int y,int w,int ht,bool r);'; $p=Get-Process $out -ErrorAction SilentlyContinue | Select -First 1; [W2.M]::MoveWindow($p.MainWindowHandle,$x,$y,$w,$h,$true) | Out-Null }
if($act -eq 'wheel'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(0x800,0,0,$w,0) }
if($act -eq 'mclick'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(0x20,0,0,0,0); Start-Sleep -Milliseconds 60; [U]::mouse_event(0x40,0,0,0,0) }
if($act -eq 'ldrag'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(2,0,0,0,0); Start-Sleep -Milliseconds 100; [U]::SetCursorPos($w,$h); Start-Sleep -Milliseconds 200; [U]::mouse_event(4,0,0,0,0) }
if($act -eq 'rdrag'){ [U]::SetCursorPos($x,$y); Start-Sleep -Milliseconds 150; [U]::mouse_event(8,0,0,0,0); Start-Sleep -Milliseconds 100; [U]::SetCursorPos($w,$h); Start-Sleep -Milliseconds 200; [U]::mouse_event(16,0,0,0,0) }
