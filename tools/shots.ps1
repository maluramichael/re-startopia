# Nimmt die Bilder der README neu auf: baut, lässt die Tests im Hintergrund Bilder schreiben und legt die
# ausgewählten als JPEG nach docs/images. Braucht Spieldaten wie tools/build.ps1.
#   pwsh -File tools/shots.ps1 [-Game <Spielordner>]
param([string]$Game = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$shots = Join-Path $repo ".local/shots"
New-Item -ItemType Directory -Force $shots, (Join-Path $repo "docs/images") | Out-Null

$env:STARTOPIA_SHOTS = $shots
try { & (Join-Path $PSScriptRoot "build.ps1") -Game $Game }
finally { $env:STARTOPIA_SHOTS = $null }

Add-Type -AssemblyName System.Drawing
$codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq "image/jpeg"
$quality = [System.Drawing.Imaging.EncoderParameters]::new(1)
$quality.Param[0] = [System.Drawing.Imaging.EncoderParameter]::new([System.Drawing.Imaging.Encoder]::Quality, 88L)
# README-Name = Bild aus dem Testlauf
foreach ($pair in @{ station = "gallery_station"; hire = "alien_panel"; berth = "berth_adjusting"; outside = "exterior" }.GetEnumerator()) {
	$picture = [System.Drawing.Image]::FromFile((Join-Path $shots "$($pair.Value).bmp"))
	try { $picture.Save((Join-Path $repo "docs/images/$($pair.Key).jpg"), $codec, $quality) }
	finally { $picture.Dispose() }
}
