# CLAUDE.md — Stu-Stu-Studio

Guidance for Claude (and any developer) working on this repository.

## Vision and branding
- **Stu-Stu-Studio** is a free audio plug-in: a **3D mix visualizer** that shows every
  track's level (dB and LUFS) and panning, so the mix can be set precisely instead of by guesswork.
- Branding: every window's header shows **"Stu-Stu-Studio"** with **"Designed by R.J."**
  beneath it. Clicking the title opens an About box with the version.
  Manufacturer name in DAWs: **R.J.** Category: Analyzer.
- Current version: see `project(... VERSION ...)` in `CMakeLists.txt` (0.1.0).

## One plug-in, two modes (and why)
A plug-in on the master bus only receives the summed stereo mix, and VST3 plug-ins cannot
read the DAW's mixer. So per-track data must come from an instance **on each track**.
There is ONE plug-in with a **Mode** switch, saved in its state:
- **Track mode** — on each track. Measures the track and shares the data. Tiny UI.
  Has its own **Volume** and **Pan** (for DAWs where inserts come before the fader).
- **Master mode** — on the master bus. Collects data from every Track-mode instance,
  measures the full mix, and shows the 3D view.

**Waveform placement:** in Tracktion Waveform, Track mode goes **after the track's
"Volume & Pan" plug-in**, so it sees fader and pan moves.

## Compatibility goal
1. **Tracktion Waveform 14 on Windows** first.
2. Then the other popular Windows DAWs: Ableton Live, FL Studio, Cubase, Studio One,
   Reaper, Bitwig.
- Windows 64-bit VST3 (+ Standalone for testing) for now. Keep all code cross-platform
  (only JUCE APIs, no Windows-only calls) so a macOS build (VST3/AU) can be added later.

## The 3D mapping
- Left / right = **pan**
- Front / back = **loudness** (louder = closer to the viewer)
- Sphere size = **loudness**
- Level column = **dB**
- Sphere width = **stereo width**

## Window resizing requirements (very important)
- Both modes resize by dragging the bottom-right corner, using the host's VST3 resize
  support so the DAW's window follows (`setResizable (true, true)`).
- **Size** menu: 50%, 75%, 100%, 125%, 150%, 200%, 300% (of the default size) and
  **Fit to screen** (most of the current monitor's usable area).
- Respect Windows display scaling (100–250%) and stay sharp when moving between monitors
  with different scaling: **draw only with vectors** (paths, text) — no bitmaps, no
  `setBufferedToImage`, no cached images.
- The layout **reflows** (panels resize and rearrange for wide vs tall windows); it does
  not just stretch.
- Minimum sizes: **Master 640x400, Track 300x180**. Never larger than the screen.
- Defaults: **Master 1200x800, Track 380x240**.
- Each instance remembers its size (per mode) in its saved state; the last size the user
  chose is remembered (settings file in the user's app-data folder) as the default for
  new instances.
- Code: `Source/Shared/WindowSizing.*` and `Source/Shared/PluginEditor.*`.

## Code layout
- `Source/Shared/` — processor, editor shell, header/branding, About box, theme, sizing.
- `Source/Track/`  — Track-mode UI and Volume/Pan DSP.
- `Source/Master/` — Master-mode UI (3D view goes here).
- `packaging/README-INSTALL.txt` — shipped inside the download zip.
- JUCE version: `cmake/juce-version.txt` (JUCE 8, fetched with CMake FetchContent).
- Parameter IDs (`volume`, `pan`) and state property names must never change, or saved
  projects break. Add new ones instead.

## Building and testing
- **The owner (R.J.) has no local developer tools.** All building and testing happens in
  **GitHub Actions** (`.github/workflows/build-windows.yml`, on `windows-latest`) or in
  Claude's cloud environment. Never ask the owner to install or run build tools.
- Every push: Release build → **pluginval strictness 10** on the VST3 → artifact
  **Stu-Stu-Studio-Windows** (downloads as `Stu-Stu-Studio-Windows.zip`) containing the
  `.vst3`, `Standalone/Stu-Stu-Studio.exe` and `README-INSTALL.txt`.
- In a Linux cloud environment you can compile with CMake + Ninja (needs the usual JUCE
  Linux dev packages) and run the Linux pluginval under `xvfb-run` to catch errors before
  pushing.

## Rules
- **Audio thread:** no memory allocation, no locks, no logging, no file or network I/O.
  Use atomics / lock-free structures to share data.
- **Audio must be bit-identical** to the input when Volume is 0 dB and Pan is centre
  (Master mode always passes audio through untouched).
- **Explain things in plain language** — the owner is not a developer.
- **After every change, tell the owner which zip to download** (currently
  `Stu-Stu-Studio-Windows.zip` from the latest green "Build Windows" run on GitHub Actions).
