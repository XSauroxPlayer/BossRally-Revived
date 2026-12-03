# Builds the playable release: the game folder from the original disc image plus our ddraw.dll, launcher, settings
# and readme.
# Usage: powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Cue "path\to\Boss Rally.cue"]
# Writes dist\Boss Rally\ and dist\BossRally-Revived.zip. Needs Python 3, ffmpeg, 7-Zip and Visual Studio 2022 (C++).
param([string]$Cue = "")
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Boss Rally"
$zip = Join-Path $dist "BossRally-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$cueArgs = @()
if ($Cue) { $cueArgs += "--cue", $Cue }
python (Join-Path $root "tools\build.py") @cueArgs --out $game
if ($LASTEXITCODE) { throw "tools\build.py failed" }

Copy-Item (Join-Path $root "wrapper\build\ddraw\Release\ddraw.dll") $game
Copy-Item (Join-Path $root "wrapper\build\launcher\Release\BossRally.exe") $game
Copy-Item (Join-Path $root "wrapper\BossRallyRevived.ini") $game
Copy-Item (Join-Path $root "docs\README-Revived.txt") $game

& $sevenZip a -tzip -mx=7 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
Write-Output "$zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
