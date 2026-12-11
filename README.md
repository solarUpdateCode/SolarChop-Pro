# SolarChop (VST3 / AU / Standalone)

**SolarChop** is a native JUCE 8.0.4 C++17 audio plugin by **PixyDreams Audio** designed for rapid beat-detected sample chopping, 1-click DAW project tempo synchronization, musical scale/key retuning, and instant drag-and-drop export straight into your DAW timeline.

## Features

### Tab 1: Beat Chopper
- **Drag & Drop Any Audio File**: Drop WAV, MP3, AIFF, FLAC, or OGG files directly onto the recessed OLED waveform display.
- **Automatic Beat & Transient Detection**: Spectral-flux onset detection with adjustable **Sensitivity**, **Min Slice (ms)**, **Zero-Crossing Snap**, and **Beat Grid Modes** (`Auto Beats`, `Transients`, `1/4`, `1/8`, `1/16`).
- **Interactive Chop Editing**: Click any slice to audition, drag slice lines left/right to fine-tune boundaries, double-click to insert manual chops, or right-click a marker to delete it.
- **16-Pad MIDI / Mouse Trigger Matrix**: Play chops via mouse or MIDI notes `C1–D#2` (MIDI 36–51) with optional **Choke Group**.
- **Drag Chops to DAW**: Drag the selected chop or all chops at once as 24-bit WAV files directly into FL Studio, Ableton Live, Logic Pro, or Reaper.

### Tab 2: Tempo Sync & Scale
- **Drag & Drop Audio (or Import from Tab 1)**: Drop any loop or melodic sample—or click `USE TAB 1 AUDIO`—for automatic BPM and musical key detection (Chromagram + Krumhansl-Schmuckler).
- **1-Click Project Tempo Sync**: Lock any audio sample to your DAW's live project BPM in one click using **Pitch-Lock (WSOLA)** time-stretching or **Tape Resample**, with `0.5x`, `1x`, and `2x` speed multipliers.
- **Scale & Key Changer Dropdown**: Choose any Root Note (`C–B`), Target Scale (`Major`, `Natural Minor`, `Harmonic Minor`, `Melodic Minor`, `Dorian`, `Phrygian`, `Lydian`, `Mixolydian`, `Major Pentatonic`, `Minor Pentatonic`, `Blues`, `Chromatic`), Octave (`-1 / 0 / +1`), and `Scale Snap` amount to retune the audio sample via the built-in scale-aware phase vocoder.
- **Drag & Drop to DAW**: Grab the **DRAG SYNCED & RETUNED SAMPLE TO DAW** handle to drop the processed 24-bit WAV straight onto your DAW playlist/arrangement, or click `SAVE WAV...`.

### Controls & Shortcuts
- **Spacebar**: Play / Pause auditioning (disabled while typing in BPM boxes).
- **Project BPM & DAW Sync**: Toggle `DAW` to follow host tempo automatically, or click the BPM readout to type a custom tempo (`40–300 BPM`).

## Building Locally

### Windows (Visual Studio 2022)
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```
Outputs:
- `build/SolarChop_artefacts/Release/VST3/SolarChop.vst3`
- `build/SolarChop_artefacts/Release/Standalone/SolarChop.exe`

### macOS (Xcode / Universal arm64 + x86_64)
```bash
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --parallel
```
Outputs:
- `build/SolarChop_artefacts/Release/VST3/SolarChop.vst3`
- `build/SolarChop_artefacts/Release/AU/SolarChop.component`
- `build/SolarChop_artefacts/Release/Standalone/SolarChop.app`

### GitHub Actions CI
Push this folder to a GitHub repository (`github.com/solarUpdateCode/SolarChop`) and the included `.github/workflows/build_vst3.yml` workflow will automatically build Windows x64 (`SolarChop-Setup-1.0.0-Win64.exe`) and macOS Universal (`SolarChop-1.0.0-macOS-Installer.pkg`) releases.
