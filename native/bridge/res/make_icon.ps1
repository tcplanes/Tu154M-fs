# Fallback only: the shipped tu154m.ico is the tcplanes brand mark from tools\release\art\brand\apply_brand.ps1. This builds
# the brand-coloured "ТУ" badge (same as logwin.cpp make_icon, used by exes without resources) as tu154m.ico.
# powershell -ExecutionPolicy Bypass -File native\bridge\res\make_icon.ps1
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot 'tu154m.ico'
$sizes = 16, 24, 32, 48, 64, 256
$frames = @()
foreach ($px in $sizes) {
  $bmp = New-Object Drawing.Bitmap $px, $px, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.Clear([Drawing.Color]::Transparent)
  $rad = [Math]::Max(3, [int]($px / 4))
  $path = New-Object Drawing.Drawing2D.GraphicsPath
  $path.AddArc(0, 0, $rad, $rad, 180, 90); $path.AddArc($px - $rad - 1, 0, $rad, $rad, 270, 90)
  $path.AddArc($px - $rad - 1, $px - $rad - 1, $rad, $rad, 0, 90); $path.AddArc(0, $px - $rad - 1, $rad, $rad, 90, 90); $path.CloseFigure()
  $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 0x1F, 0x3B, 0x2D))), $path)
  $font = New-Object Drawing.Font 'Arial', ([single]($px * 0.52)), ([Drawing.FontStyle]::Bold), ([Drawing.GraphicsUnit]::Pixel)
  $sf = New-Object Drawing.StringFormat; $sf.Alignment = 'Center'; $sf.LineAlignment = 'Center'
  $g.DrawString([string][char]0x0422 + [char]0x0423, $font, (New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 0xD9, 0xF2, 0x6B))), (New-Object Drawing.RectangleF 0, ([single]($px * 0.03)), $px, $px), $sf)
  $g.Dispose()
  $ms = New-Object IO.MemoryStream; $bmp.Save($ms, [Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
  $frames += , @($px, $ms.ToArray())
}
$fs = [IO.File]::Create($out); $w = New-Object IO.BinaryWriter $fs
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$frames.Count)
$off = 6 + 16 * $frames.Count
foreach ($f in $frames) {
  $d = if ($f[0] -ge 256) { 0 } else { $f[0] }
  $w.Write([byte]$d); $w.Write([byte]$d); $w.Write([byte]0); $w.Write([byte]0)
  $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$f[1].Length); $w.Write([uint32]$off); $off += $f[1].Length
}
foreach ($f in $frames) { $w.Write($f[1]) }
$w.Close()
"wrote $out ($((Get-Item $out).Length) bytes)"
