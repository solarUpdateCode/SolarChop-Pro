# One-click push & GitHub Release v1.0.0 trigger for https://github.com/solarUpdateCode/SolarChop-Pro
$ErrorActionPreference = "Stop"
$RepoDir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $RepoDir

if (-not (Test-Path ".git")) {
    git init -b main
}
git add .
git commit -m "Release v1.0.0: SolarChop VST3/AU/Standalone + Windows/macOS installers"
git remote remove origin 2>$null
git remote add origin https://github.com/solarUpdateCode/SolarChop-Pro.git
git push -u origin main
git tag -f v1.0.0
git push -f origin v1.0.0

Write-Host "Pushed main + v1.0.0! Watch your installers build & publish at https://github.com/solarUpdateCode/SolarChop-Pro/releases" -ForegroundColor Green
