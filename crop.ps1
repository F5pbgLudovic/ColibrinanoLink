param($src,$out,$x,$y,$w,$h)
Add-Type -AssemblyName System.Drawing
$b=[System.Drawing.Bitmap]::FromFile($src); $r=New-Object System.Drawing.Rectangle $x,$y,$w,$h
$c=$b.Clone($r,$b.PixelFormat); $c.Save($out,[System.Drawing.Imaging.ImageFormat]::Png); $c.Dispose(); $b.Dispose()
