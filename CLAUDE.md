# CLAUDE.md — Stu-Stu-Studio

Guidance for Claude (and any developer) working on this repository.

## Vision and branding
- **Stu-Stu-Studio** is a free audio plug-in: a **3D mix visualizer** that shows every
  track's level (dB and LUFS) and panning, so the mix can be set precisely instead of by guesswork.
- Branding: every window's header shows **"Stu-Stu-Studio"** with **"Designed by R.J."**
  beneath it. Clicking the title opens an About box with the version.
  Manufacturer name in DAWs: **R.J.** Category: Analyzer.
- Current version: see `project(... VERSION ...)` in `CMakeLists.txt` (1.2.0). The release
  workflow checks that a pushed tag `vX.Y.Z` matches it.
- **Licence: GNU AGPLv3** (`LICENSE`), because JUCE is used under its AGPLv3 option. The repo
  must stay public and every release must have its source. Third-party notices: `CREDITS.txt`
  (JUCE, VST3 SDK (MIT), GLEW/Mesa/Khronos, HarfBuzz, SheenBidi, zlib, libpng, jpeglib, FLAC,
  Ogg Vorbis). The About box shows the licence and source link.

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
  (only JUCE APIs, no Windows-only calls - the one exception is the screenshot clipboard in
  `Source/Shared/ImageClipboard.cpp`, behind `JUCE_WINDOWS`) so a macOS build (VST3/AU) can be added later.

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
- Master mode's window (`Source/Master/MasterView.*`): the tools row (`ToolsBar.*`) and the 3D stage
  in the middle, the side panel (track list, `TrackList.*`) on the right, the Master panel
  (`MasterStrip.*`) at the bottom.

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
- `Tests/StageTests.cpp`: pan/loudness/level mapping, depth lines, camera projection and glides,
  picking, label non-overlap, model positions (relative/absolute), buses/stale/hidden/highlight,
  2 s clip ring, 3 s trails, forgetting tracks.
- `Tests/PluginTests.cpp` (`StuStuStudioPluginTests`, juce_audio_utils + juce_opengl): the whole
  plug-in driven like a DAW (see Building and testing). `StuProcessor::runLinkTickForTests`.
- `Tests/ScreenshotTests.cpp`: screenshots (names, folders, footer, compose, DIB, save, state, C key,
  editor end-to-end at several sizes, 1x/2x).
- `Tests/MixToolsTests.cpp`: target change/label/tolerance, apply plan + range limits, pan nudge
  convergence, hold averages (energy, weighted pan, windows, reset), crowding, L/R weight, mono
  loss (centred / wide / phase), shortcuts (plain keys only), saved state round trip + junk,
  snapshot names, and how the stage shows targets / mono / ghosts / crowds.
- Add a test for every new measurement or link feature.

## The 3D mapping
- Left / right = **pan** (floor marked L100, L50, C, R50, R100)
- Front / back = **loudness**: short-term LUFS relative to the loudest track (0 dB front,
  -30 dB back, labelled lines every 6 dB), or absolute LUFS (-6 front .. -36 back) — "Relative dB"
  / "Absolute LUFS" button. Buses and hidden / greyed tracks don't set the 0 dB reference.
- Sphere size = **loudness**; sphere sits on a **level column** (smoothed RMS dBFS, -60..0)
  with a **peak-hold mark**; horizontal stretch = **stereo width**.
- Clipping (sample >= 0 dBFS, or the Track's clip flag turning on) = red ring held 2 s.
  Stale / bypassed / no audio = grey, translucent. Buses = wireframe. Optional trails (3 s).

## Master mode: the 3D stage (`Source/Master/Stage/`)
- **Data vs drawing are separate** so the look is easy to change:
  - `StageMath.h` — pure maths (no JUCE): mapping, camera (`Camera`, `CameraRig` glides 0.6 s),
    projection, picking (ray/sphere), label placement (`placeLabels`: priority order, move up/down,
    hide if no room — never overlap). Unit-tested.
  - `StageModel.*` — message thread, 30 Hz: shared track table -> `StageSnapshot` (positions,
    sizes, clip-ring timers, trails, hidden/highlight). juce_core only. Unit-tested.
  - `StageStyle.h` — **every colour and size of the stage**. Restyle here.
  - `StageRenderer.*` — OpenGL 3.2 core (GLSL 150). One small shader program: every shape is a
    quad (camera-facing, upright or on the floor) and the fragment shader draws the line /
    sphere / wireframe / glow / ring / column / dot inside it. Premultiplied alpha, drawn back to
    front, no depth buffer. Labels, axis text and the overlay buttons are drawn afterwards with
    JUCE's OpenGL 2D context (vector text at the real pixel resolution).
  - `StageView.*` — the component: owns the `OpenGLContext` (`setComponentPaintingEnabled (false)`,
    continuous repainting only while showing, i.e. ~60 fps with vsync), the camera, mouse
    (drag = orbit, wheel = zoom, double-click sphere = focus, click = highlight) and the buttons
    drawn on top (Front / Top / Free 3D, Trails, Relative/Absolute, fps). Snapshot and camera are
    shared with the GL thread under a CriticalSection (never the audio thread).
- Renders at physical pixels (`getRenderingScale()`); text and line widths scale with the UI scale.
- **Nothing may overlap the stage component** (an OpenGL view can't be covered on Windows):
  panels sit around it; the About box pauses/hides it (`ModeView::setCoveredByOverlay`).
- Switching modes deletes the old body while it is still in the window (`body.reset()` first), so
  its OpenGL context shuts down while it can reach the window's peer (Linux kept a dangling
  repaint listener otherwise).
- **No OpenGL 3.2** (or shader failure, or no context within 5 s while showing): the stage
  detaches OpenGL and paints a message; everything else keeps working. On Windows JUCE falls back
  to a legacy context and the version check catches it. `StageView::simulateMissingOpenGL` is a
  test switch.
- Top view = straight down with a narrow lens (flat pan-vs-level map) + finer grid (3 dB / 10%)
  and exact numbers in the labels.
- Side panel: sortable (click titles: asc / desc / normal), eye icon hides a track (saved), click a
  row to highlight (dims the rest). Collapses below 900 px wide (the toggle bar reopens it).
- Saved state: `stageCamera` (front/top/free), `stageDepthMode` (relative/absolute), `stageTrails`,
  `stageSidePanel`, `stageHiddenTracks` (comma-separated hex track IDs).
- Screenshots in the cloud: Mesa llvmpipe under `xvfb-run` with `openbox` running (JUCE needs a
  window manager's atoms for `addToDesktop`); capture with `StageView::requestCapture`.

## Master mode: mixing tools (`Source/Master/MixTools.h`, `MixToolsState.h`, `ToolsBar.*`)
- Pure logic in `MixTools.h` (no JUCE, unit-tested); saved state in `MixToolsState.h` (juce_core):
  one `<MixTools>` child element in the plug-in state (attributes `targetToleranceDb`,
  `targetTolerancePan`, `holdOn`, `holdWindow` (5s/30s/sinceReset), `monoFold`, `snapshotOverlay`;
  children `<Target id lufs pan>` and `<Snapshot name><Track id name colour lufs pan width level>`).
- The tools row (`ToolsBar`) sits above the stage (never on it): Hold + window menu, Snapshots
  menu, Mono fold, Targets menu (tolerances), Apply all, status text; it turns into a name box
  for snapshots (Enter / Esc). Pop-up menus are separate windows (fine over OpenGL).
- **Targets**: absolute short-term LUFS + pan per track ID. Set from the right-click menu (stage
  sphere or list row) or T (hovered, else highlighted track) -> switches to Top view; drag the
  ghost (ray onto the plane at the ghost's height; pan in whole points, level in 0.1 dB). Line
  label e.g. "+2.5 dB, pan R15 → R30"; green within tolerance (default ±0.5 dB / ±3 pan; choices
  0.25/0.5/1/2 dB and 1/3/5/10). **Apply** sends Volume += delta (exact) and Pan += pan difference
  through the link command mailbox (only the Track's own parameters — never the DAW's faders);
  after 1 s it re-checks the measured pan and nudges up to 3 times; "applying…" for 3.5 s
  (short-term loudness lags 3 s). Out of the -60..+12 dB range -> clamped + status message.
  Applying restarts that track's Hold averages.
- **Hold** (MasterView, message thread): per track `HoldAverager` fed at 30 Hz; loudness/level as
  energy averages, pan/width loudness-weighted; windows 5 s / 30 s (running sums) / since reset.
  When on, the stage (and target lines) use the averages; tag "HOLD 5 s".
- **Snapshots**: per track ID: name, colour, LUFS, pan, width, level (what is shown, so held
  values if Hold is on). Up to 20, names ≤ 40 chars, made unique. Overlay = thin rings (relative
  mode: relative to the snapshot's own loudest track) + dotted line to the live sphere.
- **Pan crowding**: ≥3 non-bus, active tracks within 10 dB of the loudest and within 10 pan points
  -> orange floor glow + "4 loud tracks around C" (centre rounded to 5 points). **L/R weight**:
  each track's energy split by constant-power pan; shown bottom-left of the stage.
- **Mono fold**: loss = 10·log10((1 + 2ρ√(LR)/(L+R)) / 2) from per-channel RMS energy and
  correlation ρ (mono = (L+R)/2 on both speakers): centred mono 0 dB, wide uncorrelated or
  hard-panned -3 dB. Orange > 3.5 dB, red > 6 dB or ρ < -0.2 (phase). With Mono fold on, the
  depth value drops by the loss (reference stays the stereo one) + ring + label line.
- **Shortcuts** (`StuEditor::keyPressed` -> `tools::shortcutFor` -> `ModeView::handleShortcut`):
  1/2/3 cameras, T, H, S, M (Master), F fit to screen (both modes). Only plain keys: any
  Ctrl/Alt/Cmd/Shift or other key returns false, and JUCE then forwards it to the host window
  (Windows: `forwardMessageToParent`). The editor, the mode views and the stage want keyboard
  focus, so a click gives the plug-in the keyboard; nothing grabs it by itself.
- StuSim's "Synth Arp" has correlation -0.55 (a phase problem to see in Mono fold).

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
- `Source/Master/` — Master-mode UI; `Source/Master/Stage/` — the 3D stage.
- `Source/Shared/Link/` — the Track <-> Master link. `Source/StuSim/` — the simulator app.
- `packaging/README-INSTALL.txt` — shipped inside the download zip.
- JUCE version: `cmake/juce-version.txt` (JUCE 8, fetched with CMake FetchContent).
- Parameter IDs (`volume`, `pan`) and state property names must never change, or saved
  projects break. Add new ones instead.

## Settings, help, tooltips, low power (1.0)
- Master side panel has two tabs: **Tracks** and **Settings** (`Source/Master/SettingsPanel.*`):
  depth source (short-term LUFS / RMS / held peak — `stage::DepthSource`), relative/absolute,
  depth range 18/24/30/40/48 dB (`depthRangeFor (mode, span)`), loudness target, target
  tolerances, Hold window, trails, **Low power** (30 fps via a timer instead of continuous
  repainting, no glow, no trails). State: `stageDepthSource`, `stageDepthRangeDb`, `stageLowPower`.
  Snapshots also store `peak`.
- **Help overlay** (`Source/Shared/HelpOverlay.*`): `?` key (Shift allowed) / F1 / the header's
  `?` button; plain-language sections per mode (`HelpOverlay::sectionsFor`); hides the 3D stage
  while shown (`ModeView::setCoveredByOverlay`).
- **Tooltips on every control** (tested): the stage (`StageView::getTooltip`: overlay buttons,
  spheres, background) and the track list columns/titles (`TrackList::columnTooltip`) too.
- The header title never truncates: the Ch/Mode/Size boxes narrow (to 70%) first, then the
  text shrinks.

## Screenshots (1.1, Master mode)
- Camera button in the header (`HeaderBar::CameraButton`, Master mode only) or **C**
  (`tools::Shortcut::screenshot`; plain key only, so Ctrl+C still goes to the DAW).
- Flow (`StuEditor::takeScreenshot` / `finishScreenshot` / `screenshotSaved`):
  1. `StageView::requestScreenshot (factor, callback)`: the next GL frame is read back with
     glReadPixels on the GL thread (2x: drawn again into an `OpenGLFrameBuffer` at double
     render scale, falls back to 1x if too big) and posted to the message thread.
     1.5 s timeout / no OpenGL / stage hidden -> the window alone.
  2. Message thread: `createComponentSnapshot` at the real pixel scale
     (`getApproximateScaleFactorForComponent` x 1 or 2) - vector drawing, quick.
  3. Background `ThreadPool` (1 thread, shared): `shot::compose` (GL picture into the stage
     rectangle, footer), PNG encode, save, Windows DIB bytes (`Source/Shared/Screenshot.*`, testable).
  4. Message thread: clipboard (`ImageClipboard.cpp`: CF_DIB + "PNG" format; the ONE place with
     Windows API calls, under `JUCE_WINDOWS`; other systems: no-op) and the toast.
- Feedback (`ScreenshotFeedback.*`): white flash (2D part; the stage flashes itself via
  `FrameInfo::flashAlpha`), toast "Saved – click to open folder" in the header (never over the
  stage), click = `File::revealToUser`.
- Footer: "Stu-Stu-Studio · Designed by R.J.", date/time, integrated LUFS, true peak (max).
- File name `Stu-Stu-Studio YYYY-MM-DD HH-MM-SS.png` (+ " (2)"...), default folder
  Pictures\Stu-Stu-Studio.
- State: `screenshotScale` (1/2), `screenshotFooter` (bool, default true). The folder is per
  computer: key `screenshotFolder` in the LastSizeStore settings file ("" = default).
- Settings tab rows: Screenshot size, Save screenshots to (menu: choose / default / open), footer.
  The Settings panel scrolls (Viewport) when the window is small.
- Tests: `Tests/ScreenshotTests.cpp` (in the plug-in test program). `STU_TEST_ON_DESKTOP=1` puts
  the window on screen so the OpenGL readback is used; `STU_TEST_SCREENSHOT_DIR` keeps the PNGs.

## Pause and slow motion (1.2, Master mode - display only)
- **Never touches the audio or the DAW's transport.** Only what is drawn goes back in time.
- `Source/Master/History.*` (`stu::history`, juce_core only, unit-tested in `Tests/HistoryTests.cpp`):
  - `HistoryRecorder`: pre-allocated ring of 30 frames/s, 10..300 s (default 60). Per frame: time,
    `Playhead` (bar/beat/seconds, playing), master `MeterValues`, held flag, and up to 128 track
    samples (16-bit quantised: dB x100, others x10000; live and Hold values). Track ID/name/colour
    in an identity table (cleared with the history if it would overflow). 60 s ≈ 9.6 MB, 5 min ≈ 48 MB.
    `readAt (timeMs, ...)` blends the two nearest frames (no blending across gaps > 1 s).
  - `ReplayClock`: live / paused / playing, speeds 1, 0.5, 0.25, 0.1; reaching "now" goes live.
  - `motionTimeConstant (calm)` (0 = no smoothing, up to 0.8 s), `describeAgo`.
- Owned by the processor (`StuProcessor::getHistory`), so it keeps recording with the window closed:
  MasterView records with its shown values each refresh (`noteFrameRecordedByView`); the processor
  timer records only if the view didn't within 100 ms. Allocated in Master mode only, freed in Track mode.
- Playhead: the one audio-thread change - relaxed atomic stores in `processBlock` (Master mode) from
  `getPlayHead()->getPosition()`. `getPlayhead()` is invalid if no block came for 300 ms.
- MasterView: pausing copies the live `StageModel` into `replayModel` (exact frozen picture); seeking
  resets it. While not live, the stage, side panel, Master panel and screenshots
  (`ModeView::getShownMasterReadings`) show the replayed values. Apply / Apply all are blocked.
- UI: Pause button first in the tools row; `ReplayBar` (LIVE, Play/Pause, speeds, `Timeline` with the
  loudness curve, bar numbers, cursor) under the stage while not live - never on it. Badge
  "PAUSED · Bar 17 beat 3 · 12.4 s ago" / "REPLAY 0.25x · ..." (`StageSnapshot::replayBadge`, big amber tag).
- Shortcuts: P (live→paused, paused→live, replaying→paused), L live, `[` slower (from live: pause),
  `]` faster. Plain keys only, like the others.
- **Calm motion**: `StageView::setMotion`; the GL thread smooths positions/sizes of a copy of the
  snapshot (`calmed`). The numbers are never smoothed. Fast (0) = unchanged.
- **Freeze when the DAW stops**: pauses when the playhead goes playing → stopped; goes live on play
  (only if it paused itself).
- State: `historySeconds` (10..300), `stageMotion` (0..1), `freezeOnStop`. Settings tab rows after Low power.
- Tests: `Tests/HistoryTests.cpp` (ring buffer, interpolation, clock, motion maths, shortcuts),
  `Tests/ReplayTests.cpp` (plug-in level: recording with window closed, playhead, bit-identical audio,
  settings, pause/seek/replay/keys/LIVE/screenshot readings, freeze on stop, layouts/tooltips).

## Release
- `packaging/installer.iss` (Inno Setup 6): product "Stu-Stu-Studio", publisher "Stu-Stu-Studio,
  designed by R.J.", VST3 into `{commoncf64}\VST3`, stand-alone + StuSim + guide into
  Program Files, Start-menu shortcuts, uninstaller. Never change its `AppId`. Unsigned.
- Docs shipped: `packaging/How-to-mix-with-Stu-Stu-Studio.html` (one-page guide + per-DAW
  placement), `packaging/README-INSTALL.txt`, `LICENSE.txt`, `CREDITS.txt`.
  `TESTING-CHECKLIST.md` = manual checks per DAW (items marked "please confirm" are unverified).
- Pushing a tag `v*` (or publishing a release with a new tag on github.com — Claude's cloud
  session cannot push tags) makes the workflow build and attach to the GitHub Release
  `Stu-Stu-Studio-X.Y.Z-Setup.exe` and `Stu-Stu-Studio-X.Y.Z-Windows.zip`.

## Building and testing
- **The owner (R.J.) has no local developer tools.** All building and testing happens in
  **GitHub Actions** (`.github/workflows/build-windows.yml`, on `windows-latest`) or in
  Claude's cloud environment. Never ask the owner to install or run build tools.
- Every push: Release build → **unit tests** → **plug-in tests** (`StuStuStudioPluginTests`:
  CPU, sample-rate/block-size changes, offline render, state round trip, 140 tracks, deleting
  tracks mid-playback, window sizes/overlaps/tooltips/help) → **pluginval strictness 10**
  (in-process, then 3 random-order rounds) → installer → artifacts **Stu-Stu-Studio-Windows**
  (`.vst3`, `Standalone/`, `StuSim/`, guide, README-INSTALL, LICENSE, CREDITS) and
  **Stu-Stu-Studio-Installer**.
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
  `Stu-Stu-Studio-Windows.zip` or `Stu-Stu-Studio-Installer.zip` from the latest green
  "Build Windows" run on GitHub Actions; releases: the GitHub Releases page).
