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
foreach($i in 1..6){ & D:\AMDDesignTools\2026.2\tps\win64\python-3.13.0\python.exe $d\tools\photo_nxi.py $o\p$i.rgb $o\core$i.nxi $o\prev$i.png }
& D:\AMDDesignTools\2026.2\tps\win64\python-3.13.0\python.exe $d\tools\flat_nxi.py $o\p5.rgb $o\core5.nxi $o\prev5.png
