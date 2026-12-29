# Starts the game to play it. usage: play.ps1 [-Rom FOLDER]   FOLDER holds the files of your own copy of the game.
param([string]$Rom = $env:PCE_ROM)
if (-not $Rom) { Write-Host 'Give the folder with your game files: play.ps1 -Rom FOLDER'; exit 2 }
$root = Split-Path $PSScriptRoot
$env:PCE_ROM = $Rom
$env:PCE_SAVE = "$root\local\play-save"
$env:PCE_SHADERS = "$root\local\shaders"
$env:PCE_LOG = "$root\local\play.log"
$env:PCE_DUMP = "$root\local\play-crash.dmp"
New-Item -ItemType Directory -Force $env:PCE_SAVE | Out-Null
# A copy, so that a new build can be linked while the game runs.
Copy-Item "$root\build-win\paper-cut-encore.exe" "$root\local\play.exe" -Force
& "$root\local\play.exe"
