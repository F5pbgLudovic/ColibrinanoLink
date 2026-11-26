param([string]$out, [int]$from, [int]$to, [int]$cx, [int]$cy, [int]$cw, [int]$ch, [int]$cols = 4, [double]$scale = 1.0, [switch]$before)
Add-Type -AssemblyName System.Drawing
$dir = 'J:\claude\colibrinano\shots\demo'
$files = @()
for ($i = $from; $i -le $to; $i++) {
  $f = Get-ChildItem $dir -Filter ('{0:D3}_*.png' -f $i) | Where-Object { $_.Name -notmatch 'avant' } | Select -First 1
  if ($f) { $files += $f }
}
if (-not $files) { 'aucun'; return }
$tw = [int]($cw * $scale); $th = [int]($ch * $scale); $rows = [Math]::Ceiling($files.Count / $cols)
$bmp = New-Object System.Drawing.Bitmap ($cols * $tw), ($rows * ($th + 14))
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.Clear([System.Drawing.Color]::Black)
$font = New-Object System.Drawing.Font 'Consolas', 9; $br = [System.Drawing.Brushes]::Yellow
$k = 0
foreach ($f in $files) {
  $im = [System.Drawing.Bitmap]::FromFile($f.FullName)
  $x = ($k % $cols) * $tw; $y = [Math]::Floor($k / $cols) * ($th + 14)
  $src = New-Object System.Drawing.Rectangle $cx, $cy, ([Math]::Min($cw, $im.Width - $cx)), ([Math]::Min($ch, $im.Height - $cy))
  $dst = New-Object System.Drawing.Rectangle $x, ($y + 14), $tw, $th
  $g.DrawImage($im, $dst, $src, [System.Drawing.GraphicsUnit]::Pixel); $g.DrawString($f.Name.Substring(0, 3), $font, $br, $x + 2, $y)
  $im.Dispose(); $k++
}
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
