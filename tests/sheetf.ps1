param([string]$out,[string[]]$files,[int]$cx,[int]$cy,[int]$cw,[int]$ch,[int]$cols=3,[double]$scale=1.0)
Add-Type -AssemblyName System.Drawing
$tw=[int]($cw*$scale);$th=[int]($ch*$scale);$rows=[Math]::Ceiling($files.Count/$cols)
$bmp=New-Object System.Drawing.Bitmap ($cols*$tw),($rows*($th+14));$g=[System.Drawing.Graphics]::FromImage($bmp);$g.Clear([System.Drawing.Color]::Black)
$font=New-Object System.Drawing.Font 'Consolas',9;$k=0
foreach($f in $files){ $im=[System.Drawing.Bitmap]::FromFile($f);$x=($k%$cols)*$tw;$y=[Math]::Floor($k/$cols)*($th+14)
 $src=New-Object System.Drawing.Rectangle $cx,$cy,([Math]::Min($cw,$im.Width-$cx)),([Math]::Min($ch,$im.Height-$cy));$dst=New-Object System.Drawing.Rectangle $x,($y+14),$tw,$th
 $g.DrawImage($im,$dst,$src,[System.Drawing.GraphicsUnit]::Pixel);$g.DrawString([IO.Path]::GetFileName($f).Substring(0,12),$font,[System.Drawing.Brushes]::Yellow,$x+2,$y);$im.Dispose();$k++ }
$bmp.Save($out,[System.Drawing.Imaging.ImageFormat]::Png)
