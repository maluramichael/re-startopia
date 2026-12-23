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

# The launcher: a stand-in folder with every file it asks for, so that it shows our own title drawing and not the
# loading screen of the game. Named relatively, so that no path of this computer stands in the picture.
$stand = Join-Path $shots "StarTopia"
foreach ($file in "data/Screens/backdrop texture.tga.ddt", "data/Screens/loading screen.tga", "data/JohnTestFont1.tga",
	"data/Avatar/avatar.SSM", "data/sfx/music/menu.TFA", "missions/01/mish01.txt") {
	$path = Join-Path $stand $file
	New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
	Set-Content -Path $path -Value "x" -NoNewline
}
$launcher = Start-Process (Join-Path $repo ".local/bin/re-startopia-launcher.exe") -WorkingDirectory $shots -PassThru `
	-ArgumentList "-data StarTopia -size 960x640 -shot `"$(Join-Path $repo "docs/images/launcher.png")`" -quit"
if (-not $launcher.WaitForExit(60000)) { $launcher.Kill(); throw "the launcher did not end" }
if ($launcher.ExitCode -ne 0) { throw "launcher picture failed: $($launcher.ExitCode)" }
