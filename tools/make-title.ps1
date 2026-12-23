# Takes the title picture of the launcher: a screenshot of the engine in mission 1 (the dock with a ship), cut to
# portrait so that nothing of the interface is in it. Needs the game data; build first. With a game folder the launcher
# shows the game's loading screen instead.
#   pwsh -File tools/make-title.ps1 [-Game <folder with startopia data>]
param([string]$Game = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Game) {
	# In a worktree the game data lies in the main working tree.
	$main = Split-Path -Parent (git -C $repo rev-parse --path-format=absolute --git-common-dir)
	$Game = Join-Path $main ".local/game/app"
}
$shots = Join-Path $repo ".local/shots"
New-Item -ItemType Directory -Force $shots | Out-Null
$shot = Join-Path $shots "title.bmp"
$env:STARTOPIA_BACKGROUND = "1"
$engine = Start-Process (Join-Path $repo ".local/bin/startopia.exe") -PassThru -ArgumentList `
	"-game `"$Game`" -station 1 -skipintro -background -res 1920x1440 -shot `"$shot`" -quit"
if (-not $engine.WaitForExit(120000)) { $engine.Kill(); throw "the engine did not end" }
if ($engine.ExitCode -ne 0) { throw "screenshot failed: $($engine.ExitCode)" }

Add-Type -AssemblyName System.Drawing
$source = [System.Drawing.Image]::FromFile($shot)
$title = [System.Drawing.Bitmap]::new(768, 960)
$g = [System.Drawing.Graphics]::FromImage($title)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
# Right of the panel at the top left, the whole height.
$g.DrawImage($source, [System.Drawing.Rectangle]::new(0, 0, 768, 960), [System.Drawing.Rectangle]::new(270, 0, 1152, 1440), [System.Drawing.GraphicsUnit]::Pixel)
$g.Dispose()
$title.Save((Join-Path $repo "launcher/art/title.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$title.Dispose()
$source.Dispose()
