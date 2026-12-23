# Draws the title picture of the launcher: a ring station before a planet, our own drawing, nothing from the game. With a
# game folder the launcher shows the game's loading screen instead.
#   pwsh -File tools/make-title.ps1 [-Out launcher/art/title.png]
param([string]$Out = "launcher/art/title.png")
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
$repo = Split-Path -Parent $PSScriptRoot
$w = 960; $h = 720
$bmp = [System.Drawing.Bitmap]::new($w, $h, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
function Color([string]$hex, [int]$a = 255) {
	[System.Drawing.Color]::FromArgb($a, [Convert]::ToInt32($hex.Substring(0, 2), 16), [Convert]::ToInt32($hex.Substring(2, 2), 16), [Convert]::ToInt32($hex.Substring(4, 2), 16))
}
function Brush([string]$hex, [int]$a = 255) { [System.Drawing.SolidBrush]::new((Color $hex $a)) }
# A soft light: from the colour in the middle to nothing at the rim.
function Glow([float]$x, [float]$y, [float]$rx, [float]$ry, [string]$hex, [int]$a) {
	$p = [System.Drawing.Drawing2D.GraphicsPath]::new()
	$p.AddEllipse($x - $rx, $y - $ry, 2 * $rx, 2 * $ry)
	$b = [System.Drawing.Drawing2D.PathGradientBrush]::new($p)
	$b.CenterColor = Color $hex $a
	$b.SurroundColors = @((Color $hex 0))
	$g.FillPath($b, $p)
}
$g.Clear((Color "070b18"))
Glow 200 170 420 300 "3a2a78" 190
Glow 120 560 380 260 "1c3f6e" 160
Glow 620 120 300 200 "6a2a6e" 110
$random = [System.Random]::new(7)  # the same sky on every run
for ($i = 0; $i -lt 420; $i++) {
	$r = if ($i % 23 -eq 0) { 2.6 } elseif ($i % 5 -eq 0) { 1.6 } else { 1.0 }
	$g.FillEllipse((Brush "ffffff" ($random.Next(60, 230))), [float]$random.Next(0, $w), [float]$random.Next(0, $h), [float]$r, [float]$r)
}
# The planet, lit from the upper left rim.
$g.FillEllipse((Brush "151b33"), 520, 90, 760, 760)
$g.DrawArc([System.Drawing.Pen]::new((Color "7ee0ff" 210), 5), 520, 90, 760, 760, 150, 120)
$g.DrawArc([System.Drawing.Pen]::new((Color "7ee0ff" 60), 16), 514, 84, 772, 772, 150, 120)
Glow 540 260 230 230 "fff0d0" 200
# The station: a ring with spokes around a hub, seen at a slant.
$g.TranslateTransform(285, 330)
$g.RotateTransform(-18)
$spoke = [System.Drawing.Pen]::new((Color "8a93a8"), 6)
for ($i = 0; $i -lt 6; $i++) {
	$angle = [Math]::PI * $i / 3 + 0.3
	$g.DrawLine($spoke, 0, 0, [float](215 * [Math]::Cos($angle)), [float](125 * [Math]::Sin($angle)))
}
$g.DrawEllipse([System.Drawing.Pen]::new((Color "2b3247"), 52), -215, -125, 430, 250)
$g.DrawEllipse([System.Drawing.Pen]::new((Color "59627a"), 26), -215, -131, 430, 250)
$g.DrawArc([System.Drawing.Pen]::new((Color "c9d6ee"), 5), -228, -144, 456, 276, 190, 130)
for ($i = 0; $i -lt 40; $i++) {
	$angle = [Math]::PI * $i / 20
	$g.FillEllipse((Brush "ffd02e" (110 + 140 * ($i % 2))), [float](215 * [Math]::Cos($angle) - 3.5), [float](125 * [Math]::Sin($angle) + 6), 7.0, 7.0)
}
$g.FillEllipse((Brush "2b3247"), -52, -36, 104, 72)
$g.FillEllipse((Brush "59627a"), -40, -44, 80, 56)
$g.FillEllipse((Brush "7ee0ff"), -12, -30, 24, 16)
$g.FillRectangle((Brush "59627a"), -5, -92, 10, 50)
$g.FillEllipse((Brush "e8352c"), -8, -100, 16, 16)
$g.ResetTransform()
$g.Dispose()
$target = Join-Path $repo $Out
New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
$bmp.Save($target, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Host "written: $Out"
