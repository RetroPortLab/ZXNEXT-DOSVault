# Draws the cores-screen pictures in assets\core_nxi (core_art.cs), 1 to 6, into a folder
#   powershell -File core_art.ps1
$d=Split-Path $PSScriptRoot; $o="$env:TEMP\core_art"; New-Item -ItemType Directory -Force $o | Out-Null
Add-Type -AssemblyName System.Drawing
Add-Type -Path "$PSScriptRoot\core_art.cs" -ReferencedAssemblies System.Drawing
$im=[Drawing.Image]::FromFile("$d\assets\Compaq_Portable_486c.jpg"); $k=$im.Width/1280.0
$pts = 245,38, 1083,34, 1081,60, 1062,462, 1055,485, 1046,487, 1041,558, 1078,565, 1188,922, 1186,936, 1150,948, 1085,920, 187,851, 78,841, 66,826, 66,808, 256,548, 275,522, 283,520, 281,487, 263,470, 260,440, 266,437
$poly=@(); for($i=0;$i -lt $pts.Count;$i+=2){$poly+=New-Object Drawing.PointF ($pts[$i]*$k),($pts[$i+1]*$k)}
$path=New-Object Drawing.Drawing2D.GraphicsPath; $path.AddPolygon([Drawing.PointF[]]$poly); $r=$path.GetBounds()
$cut=New-Object Drawing.Bitmap ([int]$r.Width),([int]$r.Height); $g=[Drawing.Graphics]::FromImage($cut); $g.SmoothingMode='AntiAlias'
$g.TranslateTransform(-$r.X,-$r.Y); $g.FillPath((New-Object Drawing.TextureBrush $im),$path); $g.Dispose()
[Art]::Make($o,[Func[string,Drawing.Bitmap]]{param($x) $cut})
$a="$d\assets\core_nxi"; New-Item -ItemType Directory -Force $a | Out-Null
$nm='Vault door','486 PC','Open vault','Floppy disk','DOS screen','Compaq photo in the vault'; $fn='1-vault-door','2-486-pc','3-open-vault','4-floppy-disk','5-dos-screen','6-compaq-in-vault'
$s=New-Object Drawing.Bitmap 1092,780; $g=[Drawing.Graphics]::FromImage($s); $g.Clear([Drawing.Color]::FromArgb(24,24,24)); $g.InterpolationMode='NearestNeighbor'; $g.PixelOffsetMode='Half'; $g.TextRenderingHint='AntiAlias'
$f=New-Object Drawing.Font 'Arial',20,([Drawing.FontStyle]::Bold),([Drawing.GraphicsUnit]::Pixel)
foreach($i in 1..6){
  & D:\AMDDesignTools\2026.2\tps\win64\python-3.13.0\python.exe $d\tools\core_art.py $i $o\p$i.rgb $d\assets\retro_port_lab_logo.txt "$a\$($fn[$i-1]).nxi" $o\prev$i.png
  $im=[Drawing.Image]::FromFile("$o\prev$i.png"); $x=(($i-1)%2)*546+14; $y=[math]::Floor(($i-1)/2)*260+6
  $g.DrawString("$i  $($nm[$i-1])",$f,[Drawing.Brushes]::White,$x,$y); $g.DrawImage($im,(New-Object Drawing.Rectangle $x,($y+28),516,216)); $im.Dispose() }
$g.Dispose(); $s.Save("$a\choices.png")