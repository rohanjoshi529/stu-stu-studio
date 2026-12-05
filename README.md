# Stu-Stu-Studio

**3D mix visualizer — Designed by R.J.**

A free VST3 plug-in that shows each track's level (dB and LUFS) and panning in 3D, so you
can set your mix precisely instead of by guesswork.

- Put one instance on every track in **Track** mode (in Tracktion Waveform: after the
  track's Volume & Pan plug-in).
- Put one instance on the master bus in **Master** mode to see the whole mix.

## Download
**[Latest release](https://github.com/rohanjoshi529/stu-stu-studio/releases/latest)** —
`Stu-Stu-Studio-<version>-Setup.exe` (installer, recommended) or the `-Windows.zip`.
Windows 10/11, 64-bit VST3. The installer is not code-signed, so Windows may show
"Windows protected your PC": click *More info* → *Run anyway*.

Guide: [How to mix with Stu-Stu-Studio](packaging/How-to-mix-with-Stu-Stu-Studio.html)
(also inside the download). Test builds of every change: **Actions** tab → latest green
**Build Windows** run → **Artifacts**.

## Status
Version 1.0: Track and Master modes, loudness/peak/pan/width measurements (EBU R128,
true peak, LRA), the 3D stage, targets, Hold, snapshots, mono fold, pan crowding,
settings, help, Windows installer. Version 1.1.0 adds screenshots in Master mode
(camera button or C: PNG in Pictures\\Stu-Stu-Studio, copied to the clipboard, optional 2x and footer). Version 1.2.0 adds pause, a timeline of the last minutes and slow-motion replay of the display (P, [ ], L) plus a calmer "Motion" setting - the audio and the DAW are never touched. Manual test list per DAW: [TESTING-CHECKLIST.md](TESTING-CHECKLIST.md).

## Licence
Free software under the **GNU Affero General Public License v3** ([LICENSE](LICENSE)).
Built with [JUCE](https://juce.com) (used under the AGPLv3) and the Steinberg VST3 SDK (MIT);
third-party notices in [CREDITS.txt](CREDITS.txt). VST is a registered trademark of
Steinberg Media Technologies GmbH. See `CLAUDE.md` for the design notes.
