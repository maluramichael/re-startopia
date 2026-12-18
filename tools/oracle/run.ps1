# Orakel-Lauf: das Original unsichtbar und stumm spielen lassen und Bilder aus dem Spiel holen (docs/oracle.md).
#   pwsh -File tools/oracle/run.ps1 tools/oracle/scenarios/mission1.txt [-Out <ordner>] [-Seconds 120] [-Keep]
# Braucht: Spieldaten in .local/game/app und dgVoodoo 2 (DDraw.dll, D3DImm.dll aus MS/x86) in .local/oracle/wrapper,
# beides im Hauptarbeitsbaum. Gespielt wird in einer Kopie unter .local/oracle/game, die vor jedem Lauf wieder auf
# den Stand der Installation gesetzt wird (-Keep lässt Profile und Spielstände stehen).
# Exitcode des Runners: 0 gut, 1 Verstoß, 2 Aufbau, 3 erstes Bild falsch (Bilder nicht verwenden), 4 Schritt gescheitert.
param(
	[Parameter(Mandatory)][string]$Scenario,
	[string]$Out = "",
	[int]$Seconds = 120,
	[string]$Size = "640x480",
	[switch]$Keep
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$main = Split-Path -Parent (git -C $repo rev-parse --path-format=absolute --git-common-dir)
$source = Join-Path $main ".local/game/app"
$work = Join-Path $main ".local/oracle"
$game = Join-Path $work "game"
$bin = Join-Path $work "bin"
if (-not (Test-Path (Join-Path $source "startopia.exe"))) { throw "keine Installation unter $source" }
foreach ($f in "DDraw.dll", "D3DImm.dll") {
	if (-not (Test-Path (Join-Path $work "wrapper/$f"))) { throw "$f fehlt in $work/wrapper (docs/oracle.md)" }
}

# Runner und Haken bauen, wenn eine Quelle neuer ist (x86, weil das Spiel 32 Bit ist).
$sources = Get-ChildItem $PSScriptRoot -Include *.cpp, *.h -Recurse
$built = Get-Item (Join-Path $bin "runner.exe"), (Join-Path $bin "hook.dll") -ErrorAction Ignore
if (@($built).Count -lt 2 -or ($sources | Where-Object LastWriteTime -gt ($built | Sort-Object LastWriteTime)[0].LastWriteTime)) {
	New-Item -ItemType Directory -Force $bin | Out-Null
	$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
	$cl = "cl /nologo /W4 /WX /O2 /MT /EHsc /utf-8"
	$cmd = @"
@echo off
call "$vs\VC\Auxiliary\Build\vcvars32.bat" >NUL || exit /b 1
cd /d "$bin" || exit /b 1
$cl /LD "$PSScriptRoot\hook.cpp" /Fe:hook.dll /link user32.lib gdi32.lib dxguid.lib || exit /b 1
$cl "$PSScriptRoot\runner.cpp" /Fe:runner.exe /link user32.lib gdi32.lib ole32.lib || exit /b 1
"@
	Set-Content (Join-Path $bin "build.cmd") $cmd -Encoding oem
	cmd /c (Join-Path $bin "build.cmd")
	if ($LASTEXITCODE -ne 0) { throw "Build des Orakels fehlgeschlagen" }
}

# Jeder Lauf beginnt mit demselben Stand. /MIR löscht im Ziel: das Ziel ist die eigene Kopie unter .local/oracle.
if (-not $Keep -or -not (Test-Path (Join-Path $game "startopia.exe"))) {
	robocopy $source $game /MIR /NJH /NJS /NDL /NFL /NP | Out-Null
	if ($LASTEXITCODE -ge 8) { throw "Kopie des Spiels fehlgeschlagen ($LASTEXITCODE)" }
}
Copy-Item (Join-Path $work "wrapper/DDraw.dll"), (Join-Path $work "wrapper/D3DImm.dll") $game -Force
Copy-Item (Join-Path $PSScriptRoot "dgVoodoo.conf") $game -Force
# Unter anderem Namen, ohne Adminrechte: Windows kennt startopia.exe und verlangt sonst eine Erhöhung.
Copy-Item (Join-Path $game "startopia.exe") (Join-Path $game "st-oracle.exe") -Force
Copy-Item (Join-Path $PSScriptRoot "game.manifest") (Join-Path $game "st-oracle.exe.manifest") -Force

if (-not $Out) { $Out = Join-Path $work "runs/$(Get-Date -Format 'MMdd-HHmmss')-$([IO.Path]::GetFileNameWithoutExtension($Scenario))" }
$Out = [IO.Path]::GetFullPath($Out, (Get-Location).Path)
New-Item -ItemType Directory -Force $Out | Out-Null
$env:ORACLE_SIZE = $Size
$env:ORACLE_FIRST = Join-Path $game "data/Screens/loading screen.tga"
& (Join-Path $bin "runner.exe") $game (Resolve-Path $Scenario).Path $Out $Seconds | Tee-Object (Join-Path $Out "runner.log")
$code = $LASTEXITCODE
"Ausgabe: $Out (Exitcode $code)"
exit $code
