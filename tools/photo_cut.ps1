# The cores-screen picture, step 1: cuts the machine out of the photo along
# the outline below (the photo's background is a room, so it can't be cut by
# colour), stands it on the other cores' navy floor and writes 258 x 108 raw
# RGB for tools\photo_nxi.py.
#   powershell -File photo_cut.ps1 photo.jpg out.rgb
param($photo, $out)
Add-Type -AssemblyName System.Drawing
$im = [Drawing.Image]::FromFile((Resolve-Path $photo).Path)
$k = $im.Width / 1280.0
# (in pixels of the 1280 x 960 copy of Compaq_Portable_486c.jpg)
$pts = 245,38, 1083,34, 1081,60, 1062,462, 1055,485, 1046,487, 1041,558, 1078,565, 1188,922, 1186,936, 1150,948, 1085,920, 187,851, 78,841, 66,826, 66,808, 256,548, 275,522, 283,520, 281,487, 263,470, 260,440, 266,437
$poly = @(); for ($i = 0; $i -lt $pts.Count; $i += 2) { $poly += New-Object Drawing.PointF ($pts[$i] * $k), ($pts[$i + 1] * $k) }
$path = New-Object Drawing.Drawing2D.GraphicsPath; $path.AddPolygon([Drawing.PointF[]]$poly)
$cut = New-Object Drawing.Bitmap $im.Width, $im.Height
$g = [Drawing.Graphics]::FromImage($cut); $g.SmoothingMode = 'AntiAlias'
$g.FillPath((New-Object Drawing.TextureBrush $im), $path); $g.Dispose()
$W = 258; $H = 108
$b = New-Object Drawing.Bitmap $W, $H, ([Drawing.Imaging.PixelFormat]::Format24bppRgb)
$g = [Drawing.Graphics]::FromImage($b)
$g.Clear([Drawing.Color]::FromArgb(36, 36, 109))
$g.FillRectangle((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(0, 0, 72))), 0, 84, $W, 24)
$g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'
$r = $path.GetBounds(); $h1 = 100; $w1 = [int][math]::Round($r.Width * $h1 / $r.Height)
$g.DrawImage($cut, (New-Object Drawing.Rectangle ([int](($W - $w1) / 2)), (104 - $h1), $w1, $h1), $r.X, $r.Y, $r.Width, $r.Height, 'Pixel'); $g.Dispose()
$o = New-Object byte[] ($W * $H * 3); $n = 0
for ($y = 0; $y -lt $H; $y++) { for ($x = 0; $x -lt $W; $x++) { $c = $b.GetPixel($x, $y); $o[$n] = $c.R; $o[$n + 1] = $c.G; $o[$n + 2] = $c.B; $n += 3 } }
[IO.File]::WriteAllBytes($out, $o)