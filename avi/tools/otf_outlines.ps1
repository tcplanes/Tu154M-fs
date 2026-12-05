# Dump the glyph outlines of an OTF/CFF font (cubic) as JSON through WPF GlyphTypeface (no external tools).
# usage: powershell -File otf_outlines.ps1 <font.otf> <out.json>
# JSON: { upem, ascent, descent, glyphs: [ { code, adv, contours: [ [ [cmd, x, y, ...], ... ] ] } ] }   (font units, y UP)
param([string]$Font, [string]$Out)
Add-Type -AssemblyName PresentationCore
$gt = New-Object System.Windows.Media.GlyphTypeface((New-Object System.Uri($Font)))
$upem = 1000.0
$inv = [System.Globalization.CultureInfo]::InvariantCulture
function F([double]$v) { return [Math]::Round($v, 2).ToString($inv) }
$sb = New-Object System.Text.StringBuilder
[void]$sb.Append('{"upem":1000,"ascent":' + (F ($gt.Baseline * $upem)) + ',"descent":' + (F (($gt.Height - $gt.Baseline) * $upem)) + ',"capHeight":' + (F ($gt.CapsHeight * $upem)) + ',"glyphs":[')
$first = $true
foreach ($kv in $gt.CharacterToGlyphMap.GetEnumerator()) {
	$code = [int]$kv.Key; $gi = [uint16]$kv.Value
	if ($code -gt 0xFFFF) { continue }
	$adv = $gt.AdvanceWidths[$gi] * $upem
	$geo = $gt.GetGlyphOutline($gi, $upem, $upem)
	$pg = [System.Windows.Media.PathGeometry]::CreateFromGeometry($geo)
	$cs = New-Object System.Collections.Generic.List[string]
	foreach ($fig in $pg.Figures) {
		$p = New-Object System.Collections.Generic.List[string]
		$p.Add('["M",' + (F $fig.StartPoint.X) + ',' + (F (-$fig.StartPoint.Y)) + ']')
		foreach ($seg in $fig.Segments) {
			$t = $seg.GetType().Name
			if ($t -eq 'LineSegment') { $p.Add('["L",' + (F $seg.Point.X) + ',' + (F (-$seg.Point.Y)) + ']') }
			elseif ($t -eq 'PolyLineSegment') { foreach ($q in $seg.Points) { $p.Add('["L",' + (F $q.X) + ',' + (F (-$q.Y)) + ']') } }
			elseif ($t -eq 'BezierSegment') { $p.Add('["C",' + (F $seg.Point1.X) + ',' + (F (-$seg.Point1.Y)) + ',' + (F $seg.Point2.X) + ',' + (F (-$seg.Point2.Y)) + ',' + (F $seg.Point3.X) + ',' + (F (-$seg.Point3.Y)) + ']') }
			elseif ($t -eq 'PolyBezierSegment') { $pts = $seg.Points; for ($i = 0; $i + 2 -lt $pts.Count + 0; $i += 3) { $p.Add('["C",' + (F $pts[$i].X) + ',' + (F (-$pts[$i].Y)) + ',' + (F $pts[$i+1].X) + ',' + (F (-$pts[$i+1].Y)) + ',' + (F $pts[$i+2].X) + ',' + (F (-$pts[$i+2].Y)) + ']') } }
			elseif ($t -eq 'QuadraticBezierSegment') { $p.Add('["Q",' + (F $seg.Point1.X) + ',' + (F (-$seg.Point1.Y)) + ',' + (F $seg.Point2.X) + ',' + (F (-$seg.Point2.Y)) + ']') }
			elseif ($t -eq 'PolyQuadraticBezierSegment') { $pts = $seg.Points; for ($i = 0; $i + 1 -lt $pts.Count + 0; $i += 2) { $p.Add('["Q",' + (F $pts[$i].X) + ',' + (F (-$pts[$i].Y)) + ',' + (F $pts[$i+1].X) + ',' + (F (-$pts[$i+1].Y)) + ']') } }
			else { Write-Error "segment type $t" }
		}
		$cs.Add('[' + ($p -join ',') + ']')
	}
	if (-not $first) { [void]$sb.Append(',') }; $first = $false
	[void]$sb.Append('{"code":' + $code + ',"adv":' + (F $adv) + ',"contours":[' + ($cs -join ',') + ']}')
}
[void]$sb.Append(']}')
[System.IO.File]::WriteAllText($Out, $sb.ToString())
Write-Output ("glyphs: " + $gt.CharacterToGlyphMap.Count + " baseline " + $gt.Baseline + " height " + $gt.Height)
