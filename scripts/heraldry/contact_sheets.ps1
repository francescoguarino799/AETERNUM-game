# Heraldry, phase 2.11: the contact sheets of the review (docs/reports/gui/PHASE_2_11_HERALDRY_REVIEW.md), drawn from
# the list that review_inventory.js writes (contact_sheets.json): one PNG per group, every symbol in a 240x180 box on
# white (its proportions kept), with the state, its id, kind and role, documentary class, human review status and the
# source in short under it. Windows PowerShell 5.1 and System.Drawing only; a tool for the review, not the game.
#   powershell -File scripts/heraldry/contact_sheets.ps1 artifacts/phase-2.11/heraldry
param([Parameter(Mandatory = $true)][string]$OutDir)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$sheets = Get-Content -Raw -Encoding UTF8 (Join-Path $OutDir 'contact_sheets.json') | ConvertFrom-Json
$dir = Join-Path $OutDir 'sheets'
New-Item -ItemType Directory -Force $dir | Out-Null
$cols = 6; $cellW = 264; $cellH = 300; $boxW = 240; $boxH = 180; $pad = 12; $titleH = 56
$ink = [System.Drawing.Color]::FromArgb(216, 201, 168)
$bg = [System.Drawing.Color]::FromArgb(24, 37, 31)
$cell = [System.Drawing.Color]::FromArgb(41, 39, 37)
$fontTitle = New-Object System.Drawing.Font('Segoe UI', 18, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$fontName = New-Object System.Drawing.Font('Segoe UI', 14, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$fontLine = New-Object System.Drawing.Font('Segoe UI', 12, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
foreach ($sheet in $sheets) {
  $n = @($sheet.items).Count
  $rows = [Math]::Max(1, [Math]::Ceiling($n / $cols))
  $w = $cols * $cellW + $pad; $h = $titleH + $rows * $cellH + $pad
  $bmp = New-Object System.Drawing.Bitmap($w, $h)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = 'HighQuality'; $g.InterpolationMode = 'HighQualityBicubic'; $g.TextRenderingHint = 'ClearTypeGridFit'
  $g.Clear($bg)
  $brush = New-Object System.Drawing.SolidBrush($ink)
  $g.DrawString("$($sheet.label) - $n simboli", $fontTitle, $brush, $pad, 14)
  $i = 0
  foreach ($item in $sheet.items) {
    $x = $pad + ($i % $cols) * $cellW; $y = $titleH + [Math]::Floor($i / $cols) * $cellH
    $g.FillRectangle((New-Object System.Drawing.SolidBrush($cell)), $x, $y, $cellW - $pad, $cellH - $pad)
    $g.FillRectangle([System.Drawing.Brushes]::White, $x + 6, $y + 6, $boxW, $boxH)
    $img = [System.Drawing.Image]::FromFile($item.image)
    $s = [Math]::Min($boxW / $img.Width, $boxH / $img.Height)
    $iw = [int]($img.Width * $s); $ih = [int]($img.Height * $s)
    $g.DrawImage($img, [int]($x + 6 + ($boxW - $iw) / 2), [int]($y + 6 + ($boxH - $ih) / 2), $iw, $ih)
    $img.Dispose()
    $ty = $y + $boxH + 12
    $j = 0
    foreach ($line in $item.lines) {
      if ([string]::IsNullOrEmpty($line)) { continue }
      $f = if ($j -eq 0) { $fontName } else { $fontLine }
      $rect = New-Object System.Drawing.RectangleF(($x + 6), $ty, ($cellW - $pad - 10), 18)
      $g.DrawString($line, $f, $brush, $rect)
      $ty += if ($j -eq 0) { 19 } else { 16 }
      $j++
    }
    $i++
  }
  $file = Join-Path $dir ($sheet.key + '.png')
  $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
  "$($sheet.key): $n symbols, ${w}x$h -> $file"
}
