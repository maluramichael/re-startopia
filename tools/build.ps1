# Baut startopia.exe und startopia_test.exe (Release, Win32, v141_xp) nach .local/bin und lässt den Test laufen.
#   pwsh -File tools/build.ps1 [-NoTest] [-Game <Spielordner>]
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
# Der Spielordner enthält die Installation unter app/; ohne -Game gilt .local/game, im Worktree die des
# Hauptarbeitsbaums. Ohne Spieldaten werden die Fälle mit Daten übersprungen.
param([switch]$NoTest, [string]$Game = "")
$ErrorActionPreference = "Stop"
# Der Rechner wird nebenher benutzt: niedrige Priorität, höchstens zwei schwere Builds gleichzeitig.
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Game) {
	$Game = Join-Path $repo ".local/game"
	if (-not (Test-Path $Game) -and (Test-Path (Join-Path $repo ".git"))) {
		$Game = Join-Path (Split-Path -Parent (git -C $repo rev-parse --path-format=absolute --git-common-dir)) ".local/game"
	}
}
$build = Join-Path $repo ".local/build"
$bin = Join-Path $repo ".local/bin"

# Doppelte Typnamen zwischen Modulen verletzen die ODR still.
& (Join-Path $PSScriptRoot "check-names.ps1")

$gate = [System.Threading.Semaphore]::new(2, 2, "re-build")
if (-not $gate.WaitOne(1800000)) { throw "nach 30 min noch zwei andere Builds: später erneut" }
try {
	if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
		cmake -S $repo -B $build -G "Visual Studio 17 2022" -A Win32 -T v141_xp
		if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
	}
	cmake --build $build --config Release -- /m:4 /nologo /v:minimal /p:XPDeprecationWarning=false
	if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
}
finally { $null = $gate.Release(); $gate.Dispose() }

New-Item -ItemType Directory -Force $bin | Out-Null
Copy-Item @("startopia.exe", "re-startopia-launcher.exe", "startopia_test.exe").ForEach({ Join-Path $build "bin/Release/$_" }) $bin -Force
Write-Host "gebaut: $bin/startopia.exe, $bin/re-startopia-launcher.exe, $bin/startopia_test.exe"

if (-not $NoTest) {
	$env:STARTOPIA_BACKGROUND = "1"
	& (Join-Path $bin "startopia_test.exe") $Game
	if ($LASTEXITCODE -ne 0) { throw "startopia_test fehlgeschlagen" }
}
