Add-Type -AssemblyName System.Drawing
$sizes=16,20,24,32,48,64
$buffer=[IO.MemoryStream]::new()
$writer=[IO.BinaryWriter]::new($buffer)
$writer.Write([int16]0)
$writer.Write([int16]1)
$writer.Write([int16]$sizes.Length)
$offset=6+16*$sizes.Length
$images=@()
foreach ($size in $sizes) {
    $canvas=[Drawing.Bitmap]::new($size,$size)
    $g=[Drawing.Graphics]::FromImage($canvas)
    $g.SmoothingMode=[Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.ScaleTransform($size/64,$size/64)
    $brush=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(0,119,109))
    $g.FillEllipse($brush,1,1,62,62)
    $g.FillPolygon([Drawing.Brushes]::White,[Drawing.Point[]]@(
      [Drawing.Point]::new(23,16),[Drawing.Point]::new(23,48),[Drawing.Point]::new(48,32)))
    $brush.Dispose()
    $g.Dispose()
    $img=[IO.MemoryStream]::new()
    $canvas.Save($img,[Drawing.Imaging.ImageFormat]::Png)
    $canvas.Dispose()
    $writer.Write([byte]$size)
    $writer.Write([byte]$size)
    $writer.Write([int16]0)
    $writer.Write([int16]1)
    $writer.Write([int16]32)
    $writer.Write([int32]$img.Length)
    $writer.Write([int32]$offset)
    $offset+=$img.Length
    $images+=$img
}
foreach ($image in $images) { $writer.Write($image.ToArray());$image.Dispose() }
[IO.File]::WriteAllBytes("$PSScriptRoot/../src/panel.ico",$buffer.ToArray())
$writer.Dispose()
$buffer.Dispose()
