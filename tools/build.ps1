# Baut startopia.exe, Launcher, Setup und Test (Release, Win32, v141_xp) nach .local/bin, packt die portable Zip und
# lässt den Test laufen.
#   pwsh -File tools/build.ps1 [-NoTest] [-Game <Spielordner>] [-Version 1.2.3]
# Ohne -Version bleibt die Versionsnummer aus dem CMake-Cache (bzw. die aus CMakeLists.txt).
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
# Der Spielordner enthält die Installation unter app/; ohne -Game gilt .local/game, im Worktree die des
# Hauptarbeitsbaums. Ohne Spieldaten werden die Fälle mit Daten übersprungen.
param([switch]$NoTest, [string]$Game = "", [string]$Version = "")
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

# Two slots shared by all re repos, so keep the names. Mutexes, not a semaphore: a semaphore slot is lost for good
# when its holder is killed before finally runs, the mutex of a dead process passes on as "abandoned".
$slots = [System.Threading.WaitHandle[]]@([System.Threading.Mutex]::new($false, "re-build-slot-1"), [System.Threading.Mutex]::new($false, "re-build-slot-2"))
try { $slot = [System.Threading.WaitHandle]::WaitAny($slots, 1800000) }
catch [System.Threading.AbandonedMutexException] { $slot = $_.Exception.MutexIndex }   # ours now
if ($slot -eq [System.Threading.WaitHandle]::WaitTimeout) { $slots | ForEach-Object Dispose; throw "nach 30 min noch zwei andere Builds: später erneut" }
try {
	if ($Version -or -not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
		$define = @(if ($Version) { "-DSTARTOPIA_VERSION=$Version" })
		cmake -S $repo -B $build -G "Visual Studio 17 2022" -A Win32 -T v141_xp @define
		if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
	}
	cmake --build $build --config Release -- /m:4 /nologo /v:minimal /p:XPDeprecationWarning=false
	if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
}
finally { $slots[$slot].ReleaseMutex(); $slots | ForEach-Object Dispose }

New-Item -ItemType Directory -Force $bin | Out-Null
$programs = "startopia.exe", "re-startopia-launcher.exe", "re-startopia-setup.exe", "startopia_test.exe"
Copy-Item $programs.ForEach({ Join-Path $build "bin/Release/$_" }) $bin -Force
Write-Host "gebaut in ${bin}: $($programs -join ', ')"

# Portable Fassung: dieselben Exes wie im Setup als Zip zum Entpacken, ohne Registry und Startmenü.
$number = (Select-String -Path (Join-Path $build "CMakeCache.txt") -Pattern '^STARTOPIA_VERSION:\w+=(.*)$').Matches[0].Groups[1].Value
$stage = Join-Path $repo ".local/portable/re-startopia"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item (Join-Path $bin "startopia.exe"), (Join-Path $bin "re-startopia-launcher.exe") $stage
Copy-Item (Join-Path $repo "LICENSE") (Join-Path $stage "LICENSE.txt")
Copy-Item (Join-Path $repo "NOTICE") (Join-Path $stage "NOTICE.txt")
# The fonts the launcher embeds come with their licence.
Copy-Item (Join-Path $build "_deps/anvil-src/third_party/archivo/OFL.txt") (Join-Path $stage "OFL.txt")
Copy-Item (Join-Path $repo "setup/portable-readme.txt") (Join-Path $stage "README.txt")
$zip = Join-Path $bin "re-startopia-$number-portable.zip"
Compress-Archive -Path $stage -DestinationPath $zip -Force
Write-Host "portable: $zip"

if (-not $NoTest) {
	$env:STARTOPIA_BACKGROUND = "1"
	& (Join-Path $bin "startopia_test.exe") $Game
	if ($LASTEXITCODE -ne 0) { throw "startopia_test fehlgeschlagen" }
}
