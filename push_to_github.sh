#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

if [ ! -d ".git" ]; then
  git init -b main
fi
git add .
git commit -m "Release v1.0.0: SolarChop VST3/AU/Standalone + Windows/macOS installers"
git remote remove origin 2>/dev/null || true
git remote add origin https://github.com/solarUpdateCode/SolarChop-Pro.git
git push -u origin main
git tag -f v1.0.0
git push -f origin v1.0.0

echo "Pushed main + v1.0.0! Watch your installers build & publish at https://github.com/solarUpdateCode/SolarChop-Pro/releases"
