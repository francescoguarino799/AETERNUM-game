# Heraldry, phase 2.12.1: every flag and insignia on cloth as the interface draws it, to check legibility, proportions
# and contrast (docs/reports/gui/PHASE_2_12_1_FLAGS.md). Each image is fitted into the 3:2 slot the interface gives a
# symbol (its proportions kept, never stretched), with the 1 px frame the game draws around flags, at the size of the
# top bar (36x26) and of the panel header (72x48), on the light parchment and on the dark green of the interface.
# Reads data/heraldry/image_quality.json (written by image_quality.js). A tool for the review, not the game.
#   powershell -File scripts/heraldry/flag_sheet.ps1 <repository root> <output png> [flag|coat_of_arms|emblem|seal|other|all]
# Phase 2.12.2: the kind to draw (default flag; "other" = arms, seals and emblems).
param([Parameter(Mandatory = $true)][string]$Root, [Parameter(Mandatory = $true)][string]$Out, [string]$Kind = 'flag')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$q = Get-Content -Raw -Encoding UTF8 (Join-Path $Root 'data/heraldry/image_quality.json') | ConvertFrom-Json
$items = @($q.images | Where-Object { $Kind -eq 'all' -or $_.kind -eq $Kind -or ($Kind -eq 'other' -and $_.kind -ne 'flag') })
$light = [System.Drawing.Color]::FromArgb(236, 226, 200)
$dark = [System.Drawing.Color]::FromArgb(24, 37, 31)
$ink = [System.Drawing.Color]::FromArgb(216, 201, 168)
$frameDark = [System.Drawing.Color]::FromArgb(60, 52, 40)
$frameGold = [System.Drawing.Color]::FromArgb(201, 168, 105)
$font = New-Object System.Drawing.Font('Segoe UI', 11, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$cols = 4; $cellW = 420; $cellH = 92; $pad = 10; $titleH = 40
$rows = [Math]::Ceiling($items.Count / $cols)
$bmp = New-Object System.Drawing.Bitmap(($cols * $cellW + $pad), ($titleH + $rows * $cellH + $pad))
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.InterpolationMode = 'HighQualityBicubic'; $g.SmoothingMode = 'HighQuality'; $g.TextRenderingHint = 'ClearTypeGridFit'
$g.Clear([System.Drawing.Color]::FromArgb(41, 39, 37))
$g.DrawString("Simboli ($Kind, $($items.Count)): 36x26 e 72x48, fondo chiaro e scuro, cornice di 1 px come nel gioco", (New-Object System.Drawing.Font('Segoe UI', 15, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)), (New-Object System.Drawing.SolidBrush($ink)), $pad, 10)
function Draw-Fitted($g, $img, $x, $y, $w, $h, $bg, $frame) {
  $g.FillRectangle((New-Object System.Drawing.SolidBrush($bg)), $x - 4, $y - 4, $w + 8, $h + 8)
  $s = [Math]::Min($w / $img.Width, $h / $img.Height)
  $iw = [Math]::Max(1, [int]($img.Width * $s)); $ih = [Math]::Max(1, [int]($img.Height * $s))
  $ix = [int]($x + ($w - $iw) / 2); $iy = [int]($y + ($h - $ih) / 2)
  $g.DrawRectangle((New-Object System.Drawing.Pen($frame, 1)), $ix - 1, $iy - 1, $iw + 1, $ih + 1)
  $g.DrawImage($img, $ix, $iy, $iw, $ih)
}
$i = 0
foreach ($it in $items) {
  $x = $pad + ($i % $cols) * $cellW; $y = $titleH + [Math]::Floor($i / $cols) * $cellH
  $img = [System.Drawing.Image]::FromFile((Join-Path $Root $it.file))
  Draw-Fitted $g $img ($x + 6) ($y + 10) 36 26 $light $frameDark
  Draw-Fitted $g $img ($x + 58) ($y + 10) 36 26 $dark $frameGold
  Draw-Fitted $g $img ($x + 110) ($y + 4) 72 48 $light $frameDark
  Draw-Fitted $g $img ($x + 196) ($y + 4) 72 48 $dark $frameGold
  $img.Dispose()
  $g.DrawString("$($it.entity)`n$($it.insignia)`n$($it.width)x$($it.height) ($($it.aspect))", $font, (New-Object System.Drawing.SolidBrush($ink)), ($x + 280), ($y + 2))
  $i++
}
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
"$Kind`: $($items.Count) -> $Out"
