# Release: puts the tag v<version> on the current master and pushes it to both push addresses. The rest is done by
# .github/workflows/build.yml: it builds setup and portable zip from exactly this state and creates the GitHub release
# with the text of tools/release-notes.md.
#   pwsh -File tools/release.ps1 -Version 0.1.0 [-DryRun]
# From re-playbook/templates/tools/release.ps1.
param([Parameter(Mandatory)][string]$Version, [switch]$DryRun)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$tag = "v$Version"
Push-Location $repo
try {
	if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "give a version like 0.1.0" }
	if (git status --porcelain --untracked-files=no) { throw "working tree not clean: commit first" }
	git fetch -q origin
	if ((git rev-parse HEAD) -ne (git rev-parse origin/master)) { throw "HEAD is not origin/master: push or pull first" }
	if (git tag -l $tag) { throw "tag $tag exists" }
	if ($DryRun) { Write-Host "dry run: would put $tag on $(git rev-parse --short HEAD) and push it to origin"; return }
	git tag -a $tag -m "re-startopia $Version"
	git push origin $tag
	if ($LASTEXITCODE -ne 0) { throw "tag $tag not pushed" }
	Write-Host "tag $tag pushed, GitHub builds the release now:"
	Write-Host "  gh run list -R maluramichael/re-startopia --workflow build.yml --limit 1"
}
finally { Pop-Location }
