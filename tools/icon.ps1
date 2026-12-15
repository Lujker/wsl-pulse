# Generate the icon at build time using only Windows drawing primitives.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$frames = @(16,20,24,32,40,48,64,128,256)
$out = [IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\..\build\pulse.ico"))
try {
    $out.Write([int16]0)
    $out.Write([int16]1)
    $out.Write([int16]$frames.Count)
    $offset = 6 + 16 * $frames.Count
    $images = [Collections.Generic.List[byte[]]]::new()
    foreach ($n in $frames) {
        $bmp = [Drawing.Bitmap]::new($n,$n)
        $g = [Drawing.Graphics]::FromImage($bmp)
        $g.SmoothingMode = 'AntiAlias'
        $g.ScaleTransform(($n/64),($n/64))
        $bg = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(17,34,52))
        $path = [Drawing.Drawing2D.GraphicsPath]::new()
        $path.AddArc(1,1,28,28,180,90)
        $path.AddArc(35,1,28,28,270,90)
        $path.AddArc(35,35,28,28,0,90)
        $path.AddArc(1,35,28,28,90,90)
        $path.CloseFigure()
        $g.FillPath($bg,$path)
        $pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(49,230,179),5.5)
        $pen.StartCap = $pen.EndCap = 'Round'
        $heights = @(7,18,37,22,10)
        for ($i=0; $i -lt 5; $i++) {
            $h = $heights[$i]
            $g.DrawLine($pen,(14+9*$i),(32-$h/2),(14+9*$i),(32+$h/2))
        }
        $buffer = [IO.MemoryStream]::new()
        $bmp.Save($buffer,[Drawing.Imaging.ImageFormat]::Png)
        $bytes = $buffer.ToArray()
        $images.Add($bytes)
        $out.Write([byte]($n%256))
        $out.Write([byte]($n%256))
        $out.Write([int16]0)
        $out.Write([int16]1)
        $out.Write([int16]32)
        $out.Write([int]$bytes.Length)
        $out.Write([int]$offset)
        $offset += $bytes.Length
        $buffer.Dispose()
        $path.Dispose()
        $pen.Dispose()
        $bg.Dispose()
        $g.Dispose()
        $bmp.Dispose()
    }
    foreach ($data in $images) { $out.Write($data) }
} finally { $out.Dispose() }
