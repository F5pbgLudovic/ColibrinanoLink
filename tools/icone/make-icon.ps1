# Genere src\colibri.ico (colibri + spectre + cascade) ; usage : powershell -File make-icon.ps1 [dossier de sortie]
param([string]$Out = (Join-Path $PSScriptRoot '..\..\src'))
Add-Type -AssemblyName System.Drawing
function Pt($x,$y){ New-Object Drawing.PointF([single]$x,[single]$y) }
function Draw($S){
  $bmp = New-Object Drawing.Bitmap $S,$S, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [Drawing.Graphics]::FromImage($bmp); $g.SmoothingMode='AntiAlias'; $g.Clear([Drawing.Color]::Transparent)
  $k = $S/256.0; $g.ScaleTransform($k,$k)
  # fond arrondi
  $rp = New-Object Drawing.Drawing2D.GraphicsPath; $r=44
  $rp.AddArc(0,0,$r,$r,180,90); $rp.AddArc(256-$r,0,$r,$r,270,90); $rp.AddArc(256-$r,256-$r,$r,$r,0,90); $rp.AddArc(0,256-$r,$r,$r,90,90); $rp.CloseFigure()
  $bg = New-Object Drawing.Drawing2D.LinearGradientBrush((Pt 0 0),(Pt 0 256),[Drawing.Color]::FromArgb(255,10,24,56),[Drawing.Color]::FromArgb(255,4,8,20))
  $g.FillPath($bg,$rp); $g.SetClip($rp)
  # cascade (bas) : bandes verticales type waterfall
  $rnd = New-Object Random 7
  for($row=0;$row -lt 9;$row++){ for($c=0;$c -lt 64;$c++){
     $v=0.85*[Math]::Exp(-[Math]::Pow(($c-40)/4.0,2))+0.45*[Math]::Exp(-[Math]::Pow(($c-15)/2.5,2))+0.12+$rnd.NextDouble()*0.4; $v=$v*(1-$row*0.05); $v=[Math]::Min(1,$v)
     if($v -lt 0.35){ $col=[Drawing.Color]::FromArgb(255,6,[int](20+60*$v),[int](60+200*$v)) } elseif($v -lt 0.7){ $u=($v-0.35)/0.35; $col=[Drawing.Color]::FromArgb(255,[int](30+50*$u),[int](90+150*$u),[int](130-60*$u)) } else { $u=($v-0.7)/0.3; $col=[Drawing.Color]::FromArgb(255,[int](80+175*$u),[int](240-60*$u),[int](70-30*$u)) }
     $b=New-Object Drawing.SolidBrush $col; $g.FillRectangle($b,$c*4,198+$row*6,4,6) } }  # spectre : courbe verte avec pic
  $pts=@(); for($x=0;$x -le 256;$x+=4){ $y=190-8-34*[Math]::Exp(-[Math]::Pow(($x-160)/16.0,2))-14*[Math]::Exp(-[Math]::Pow(($x-60)/10.0,2))-4*$rnd.NextDouble(); $pts+= (Pt $x $y) }
  $pen=New-Object Drawing.Pen ([Drawing.Color]::FromArgb(255,70,255,150)),3; $g.DrawLines($pen,[Drawing.PointF[]]$pts)
  # colibri tourne a gauche (bec long), ailes levees
  $teal=[Drawing.Color]::FromArgb(255,0,190,170); $green=[Drawing.Color]::FromArgb(255,40,215,110)
  # aile arriere
  $w2=New-Object Drawing.Drawing2D.GraphicsPath; $w2.AddBezier((Pt 128 100),(Pt 140 50),(Pt 175 20),(Pt 222 18)); $w2.AddBezier((Pt 222 18),(Pt 200 55),(Pt 175 85),(Pt 148 118)); $w2.CloseFigure()
  $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255,0,140,150))),$w2)
  # queue
  $tl=New-Object Drawing.Drawing2D.GraphicsPath; $tl.AddBezier((Pt 165 130),(Pt 190 150),(Pt 210 170),(Pt 236 176)); $tl.AddBezier((Pt 236 176),(Pt 205 150),(Pt 190 130),(Pt 172 108)); $tl.CloseFigure()
  $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255,0,120,130))),$tl)
  # corps
  $bd=New-Object Drawing.Drawing2D.GraphicsPath; $bd.AddBezier((Pt 88 82),(Pt 120 70),(Pt 170 90),(Pt 192 130)); $bd.AddBezier((Pt 192 130),(Pt 170 160),(Pt 120 150),(Pt 96 112)); $bd.CloseFigure()
  $lg=New-Object Drawing.Drawing2D.LinearGradientBrush((Pt 100 80),(Pt 180 150),$green,$teal); $g.FillPath($lg,$bd)
  # gorge rouge
  $th=New-Object Drawing.Drawing2D.GraphicsPath; $th.AddBezier((Pt 84 88),(Pt 92 100),(Pt 104 112),(Pt 118 114)); $th.AddBezier((Pt 118 114),(Pt 112 96),(Pt 100 84),(Pt 90 80)); $th.CloseFigure()
  $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255,255,60,50))),$th)
  # tete
  $g.FillEllipse((New-Object Drawing.SolidBrush $green),68,64,44,42)
  $g.FillEllipse((New-Object Drawing.SolidBrush ([Drawing.Color]::White)),80,76,10,10); $g.FillEllipse((New-Object Drawing.SolidBrush ([Drawing.Color]::Black)),82,78,6,6)
  # bec
  $bk=New-Object Drawing.Drawing2D.GraphicsPath; $bk.AddPolygon([Drawing.PointF[]]@((Pt 72 80),(Pt 72 88),(Pt 10 66)))
  $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255,235,235,235))),$bk)
  # aile avant
  $w1=New-Object Drawing.Drawing2D.GraphicsPath; $w1.AddBezier((Pt 112 104),(Pt 105 55),(Pt 120 22),(Pt 150 6)); $w1.AddBezier((Pt 150 6),(Pt 160 50),(Pt 160 90),(Pt 150 128)); $w1.CloseFigure()
  $g.FillPath((New-Object Drawing.Drawing2D.LinearGradientBrush((Pt 120 10),(Pt 150 120),[Drawing.Color]::FromArgb(255,90,255,210),[Drawing.Color]::FromArgb(255,0,170,170))),$w1)
  $g.Dispose(); return $bmp
}
$sizes=16,24,32,48,64,128,256; $png=@()
foreach($s in $sizes){ $b=Draw $s; $ms=New-Object IO.MemoryStream; $b.Save($ms,[Drawing.Imaging.ImageFormat]::Png); $png+=,$ms.ToArray(); if($s -eq 256){ $b.Save((Join-Path $env:TEMP 'colibri256.png'),[Drawing.Imaging.ImageFormat]::Png) }; $b.Dispose() }
$fs=[IO.File]::Create((Join-Path $Out 'colibri.ico')); $bw=New-Object IO.BinaryWriter $fs
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count); $off=6+16*$sizes.Count
for($i=0;$i -lt $sizes.Count;$i++){ $s=$sizes[$i]; $wb=if($s -ge 256){0}else{$s}; $bw.Write([byte]$wb); $bw.Write([byte]$wb); $bw.Write([byte]0); $bw.Write([byte]0); $bw.Write([uint16]1); $bw.Write([uint16]32); $bw.Write([uint32]$png[$i].Length); $bw.Write([uint32]$off); $off+=$png[$i].Length }
foreach($p in $png){ $bw.Write($p) }; $bw.Close(); $fs.Close()
