#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
ART_DIR="${ROOT_DIR}/build/SolarChop_artefacts/Release"
STAGE_DIR="${ROOT_DIR}/installer/macos/stage"
DMG_DIR="${ROOT_DIR}/installer/macos/dmg_stage"
OUT_PKG="${ROOT_DIR}/installer/macos/SolarChop-1.0.0-macOS-Installer.pkg"
OUT_DMG="${ROOT_DIR}/installer/macos/SolarChop-1.0.0-macOS-Universal.dmg"

rm -rf "${STAGE_DIR}" "${DMG_DIR}" "${OUT_PKG}" "${OUT_DMG}"
mkdir -p "${STAGE_DIR}/Library/Audio/Plug-Ins/VST3"
mkdir -p "${STAGE_DIR}/Library/Audio/Plug-Ins/Components"
mkdir -p "${STAGE_DIR}/Applications"

cp -R "${ART_DIR}/VST3/SolarChop.vst3" "${STAGE_DIR}/Library/Audio/Plug-Ins/VST3/"
cp -R "${ART_DIR}/AU/SolarChop.component" "${STAGE_DIR}/Library/Audio/Plug-Ins/Components/"
cp -R "${ART_DIR}/Standalone/SolarChop.app" "${STAGE_DIR}/Applications/"

pkgbuild \
  --root "${STAGE_DIR}" \
  --identifier "com.pixydreams.solarchop.pkg" \
  --version "1.0.0" \
  --install-location "/" \
  "${OUT_PKG}"

mkdir -p "${DMG_DIR}"
cp "${OUT_PKG}" "${DMG_DIR}/"
cp -R "${ART_DIR}/Standalone/SolarChop.app" "${DMG_DIR}/"
hdiutil create -volname "SolarChop 1.0.0" -srcfolder "${DMG_DIR}" -ov -format UDZO "${OUT_DMG}"

echo "Created macOS Universal installers: ${OUT_PKG} and ${OUT_DMG}"
