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

## Track mode: mix controls and measurements
Signal order in every instance (`Source/Track/TrackChain.h`): mono→stereo up-mix (if the
track is mono in / stereo out) → Volume & Pan (Track mode only) → measure.
- **Volume** -60..+12 dB (default 0, -60 = silence), **Pan** -100..+100 (default centre).
  Automatable, smoothed over 20 ms, saved with the session. IDs `volume`, `pan`.
- Pan laws (`Source/Track/TrackGainPan.h`): **balance** for stereo tracks; **constant power**
  for mono sources, scaled so centre is exactly 0 dB (bit-identical default; hard pan = +3 dB).
  Mono in/mono out: Pan doesn't change the audio (the DAW pans later) but tells the meters
  where the track will sit.
- In Waveform these normally stay at default (the track's Volume & Pan plug-in comes first).
- Measurements (`Source/Shared/Meters/LevelAnalyzer.*`), updated every 20 ms:
  peak (+1.5 s hold, then 20 dB/s fall) and RMS (300 ms) per channel in dBFS; momentary
  (400 ms), short-term (3 s) and integrated LUFS per ITU-R BS.1770-4 / EBU R128 (K-weighting,
  -70 LUFS absolute gate, -10 LU relative gate, via a fixed-size histogram); pan -1..+1 from
  the L/R energy balance (constant-power-panned mono reads the knob position exactly);
  correlation -1..+1; width 0..1 = mid/side energy after level-matching L and R
  (= 1 - correlation, clamped), so a panned mono source has width 0; pan/width/correlation
  hold their last value below -60 dBFS; clip flag latches at any sample >= 0 dBFS (click
  the Peak readout to reset).
- Raw and smoothed values (levels: attack ~50 ms, release ~300 ms; pan/width/correlation
  ~150 ms both ways) are published through `MeterReadings` (one atomic per number,
  any number of readers).
- 44.1–192 kHz, any block size (including 1), stereo and mono tracks.
- Track name/colour: taken from the DAW via `updateTrackProperties` (VST3 channel context
  info). **Waveform 14 sends both** (Tracktion Engine's ExternalPlugin calls it when the
  plug-in is added, after a project loads, and on rename/recolour). Otherwise the user types
  a name / picks a colour; saved in the state (`trackName`, `trackColour`). The DAW's values win.
- Track UI reads the meters at 30 Hz only while its window is showing and repaints only
  readouts whose text changed; nothing runs when the window is closed.

## Track <-> Master link (`Source/Shared/Link/`)
- **Main route:** a process-wide `LinkHub` singleton (all instances in one DAW process share
  the plug-in binary): per channel (1–8) a fixed table of **128 slots** (`ChannelTable`).
- **Fallback route:** the same table mirrored into named shared memory
  (`Local\StuStuStudio-v1-chN` via CreateFileMapping on Windows; POSIX shm_open elsewhere —
  `SharedMemory.*`), with magic number + layout version; incompatible blocks are ignored.
  Tracks always write to both; the Master reads both and merges by track ID (in-process wins).
- Each slot is a **seqlock** (`LinkProtocol.h`): the single owner writes, readers retry, nobody
  blocks. All shared fields are accessed with `std::atomic_ref`. Slots are claimed by CAS with
  a random owner token; released on destruction; slots silent for 10 s can be taken over.
- Track publishes `TrackData` (ID, name, colour, measurements, Volume/Pan, flags, timestamp)
  **30x per second from a processor Timer** (message thread; also with the window closed),
  never from the audio thread. The audio thread only bumps lock-free counters (normal /
  bypassed blocks) so the Master can show "bypassed" / "no audio".
- Track ID: `juce::Uuid` saved in the state (`trackId`). If another live instance has the
  same ID, the one that took it later (`idSinceMs`, then token) makes a new ID.
- Commands Master -> Track: per-slot mailbox (two packed floats + counter; NaN = unchanged;
  newest wins). The Track applies them on its message thread via its parameters
  (begin/endChangeGesture + setValueNotifyingHost) so the DAW sees normal changes.
- Channel 1–8 in both modes (header "Ch" box), saved as `linkChannel`.
- Master: no update for 500 ms -> row greyed out; 10 s -> removed. Master writes a heartbeat
  per channel; Tracks show "Master (same DAW)" / "Master (shared mem)" / "No Master".
- Flags in `TrackData::flags`: clipped, bypassed, no audio, simulated (StuSim), **bus**.
  The layout is unchanged since v1 (new flags use spare bits).
- Master mode currently shows the live track list (`Source/Master/TrackList.*`) — Volume/Pan
  draggable, buses marked "[Bus]" — plus the full-mix panel, the target panel and the
  "Tracks & coverage" panel (`Source/Master/MasterView.*`).

## Master mode: full-mix measurements, targets, coverage
- Master mode measures the mix with the same `LevelAnalyzer`, with `setFullMixAnalysis (true)`
  (switched on by `TrackChain::process` when Volume/Pan are not applied, i.e. Master mode):
  - **True peak** (dBTP) per ITU-R BS.1770-4 Annex 2 (`Source/Shared/Meters/TruePeak.h`):
    4x oversampling at 44.1/48 kHz, 2x at 88.2/96, 1x at 176.4/192; Kaiser-windowed sinc,
    24 taps per phase. Maximum since Reset (`truePeakMaxDb`); the first 24 samples after a
    reset are ignored (the filter still holds older audio).
  - **Loudness range** (LRA, EBU Tech 3342): a short-term value every 100 ms into a fixed
    histogram; -70 LUFS absolute gate, -20 LU relative gate; LRA = 95th - 10th percentile.
    After Reset it waits 3 s so only new audio counts.
  - **Balance**: right minus left K-weighted energy over 3 s, in dB (held below ~-60 LUFS).
  - Reset (button, or click Integrated / True peak) clears integrated, LRA, true-peak max, clip.
- Pure logic in `Source/Master/MixAnalysis.h` (no JUCE, unit-tested):
  - **Targets**: Streaming -14 LUFS, Apple Music -16, Loud/Club -9, Custom (-30..-5); each preset
    has its own true-peak ceiling (default -1 dBTP, -6..0). "On target" = within ±0.5 LU of the
    integrated loudness. State: `targetPreset` (streaming/appleMusic/club/custom),
    `targetCustomLufs`, `ceilingStreaming`, `ceilingAppleMusic`, `ceilingClub`, `ceilingCustom`.
  - **Coverage**: master short-term energy vs the sum of the short-term energies of the
    reporting tracks (not buses, not stale/bypassed/no-audio). Judged only above -50 LUFS;
    warns ("About X% of your mix comes from tracks without Stu-Stu-Studio") at >= 25%
    unaccounted; smoothed ~1 s in the UI. The UI says it is approximate.
- Track mode has a **Bus** button (state `isBus`) for submix/folder tracks: published as
  `flagBus`, left out of the coverage sum so nothing is counted twice.
- **StuSim** (`Source/StuSim/`): a small app publishing 24 simulated tracks via the link
  (shared memory route), answering Volume/Pan commands. Shipped in the zip as `StuSim\StuSim.exe`.

## Tests
- `Tests/` — unit tests with generated signals (target `StuStuStudioTests`, juce_core +
  juce_audio_basics only). Run on every push in GitHub Actions before pluginval. Include:
  centred sine → pan 0 / width 0; hard-left → pan -1; -20 dBFS peak sine → -23 dBFS RMS;
  1 kHz -23 dBFS stereo → -23.0 LUFS ±0.1 (EBU Tech 3341) at 44.1–192 kHz; Volume -6 dB →
  6 dB lower; Pan +100 → pan ≈ +1; block sizes 1/odd; mono layouts; bit-identical defaults.
- `Tests/LinkTests.cpp`: seqlock stress (writer/reader threads), claim/release/128-slot limit,
  stale/remove timeouts, channels, duplicate IDs, commands, master detection, shared memory
  between two hubs, wrong magic/version, and a real **cross-process** test (the test program
  starts a copy of itself with `--link-child` that publishes through shared memory).
- `Tests/MixMeasurementTests.cpp`: EBU Tech 3341 cases 1–5 (also 44.1/96/192 kHz, odd block
  size), short-term (1.34 s / 1.66 s) and momentary (0.18 s / 0.22 s) cases; true peak (fs/4 at
  0/45°, fs/6 at 60°, fs/8 at 67.5° → -6.0 dBTP +0.2/-0.4; inter-sample +3 dBTP); EBU Tech
  3342 LRA cases 1–4 (±1 LU); balance; targets; coverage (pure and with 3 real noise
  tracks); the Bus flag over the link.
- Add a test for every new measurement or link feature.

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
- `Source/Shared/Link/` — the Track <-> Master link. `Source/StuSim/` — the simulator app.
- `packaging/README-INSTALL.txt` — shipped inside the download zip.
- JUCE version: `cmake/juce-version.txt` (JUCE 8, fetched with CMake FetchContent).
- Parameter IDs (`volume`, `pan`) and state property names must never change, or saved
  projects break. Add new ones instead.

## Building and testing
- **The owner (R.J.) has no local developer tools.** All building and testing happens in
  **GitHub Actions** (`.github/workflows/build-windows.yml`, on `windows-latest`) or in
  Claude's cloud environment. Never ask the owner to install or run build tools.
- Every push: Release build → **unit tests** → **pluginval strictness 10** on the VST3 → artifact
  **Stu-Stu-Studio-Windows** (downloads as `Stu-Stu-Studio-Windows.zip`) containing the
  `.vst3`, `Standalone/Stu-Stu-Studio.exe`, `StuSim/StuSim.exe` and `README-INSTALL.txt`.
- In a Linux cloud environment you can compile with CMake + Ninja (needs the usual JUCE
  Linux dev packages) and run the Linux pluginval under `xvfb-run` to catch errors before
  pushing.

## Rules
- **Audio thread:** no memory allocation, no locks, no logging, no file or network I/O.
  Use atomics / lock-free structures to share data.
- **Audio must be bit-identical** to the input when Volume is 0 dB and Pan is centre
  (Master mode always passes audio through untouched).
- **Plan first:** for bigger steps, show the owner the plan and wait for "go" before coding.
- **Explain things in plain language** — the owner is not a developer.
- **After every change, tell the owner which zip to download** (currently
  `Stu-Stu-Studio-Windows.zip` from the latest green "Build Windows" run on GitHub Actions).
