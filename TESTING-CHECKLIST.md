# Stu-Stu-Studio 1.2 — manual test checklist (Windows)

Use this when trying a new build in a DAW. It takes about 15 minutes per DAW.
Tick each box; if something fails, write down what you did and what you saw (a screenshot helps).

**Before you start:** install with `Stu-Stu-Studio-1.2.0-Setup.exe` (or copy the `.vst3` folder into
`C:\Program Files\Common Files\VST3`), then rescan plug-ins (how: `README-INSTALL.txt`, section 2).
Make a test project with **4 tracks**: drums (stereo), bass (mono), vocal (mono), synth pad (stereo), plus one
**bus / group** that two of them feed into. Play a loop.

The things that are automated (the computer checks them on every build) are listed at the end, so you don't
need to test them by hand.

---

## A. The same checks in every DAW

### A1. Loading
- [ ] Stu-Stu-Studio appears under **R.J.**, category **Analyzer** (or "Fx / Analyzer").
- [ ] It loads on a stereo track and on a mono track without errors; the sound is unchanged.
- [ ] Loading 10+ copies at once is quick (no long freeze).

### A2. Placement (Volume / Pan) — see that DAW's section below
- [ ] Put Track mode where that DAW's section says.
- [ ] Move the track's level the way that section says: the Track window's **Short-term** and **Peak** follow.
- [ ] Pan the track the way that section says: the Track window's **Pan** follows (e.g. "L 50").
- [ ] With the plug-in's own Volume 0 dB / Pan C, bypassing it changes nothing you can hear.

### A3. Mode switching and the link
- [ ] Put one more on the master bus, set **Mode = Master**: the 3D stage shows every track with its name.
- [ ] Each Track window shows **"Master (same DAW)"**.
- [ ] Switch one Track to Master and back to Track: no crash, it reappears in the Master within a second.
- [ ] Set the bus track's **Bus** button: it turns into a wireframe in the 3D view.
- [ ] Delete a track while playing: its sphere disappears, nothing freezes.
- [ ] Mute / bypass a track: its sphere turns grey (bypassed / no audio).

### A4. Resizing and scaling
- [ ] Drag the bottom-right corner of both windows (Track and Master): the DAW's window follows; the layout rearranges (no stretched text).
- [ ] **Size** menu: 50%, 100%, 200% and **Fit to screen** all work; nothing is cut off; text stays sharp.
- [ ] Windows display scaling 150% (Settings → System → Display): still sharp, still the right size. If you have two monitors with different scaling, drag the window across: it stays sharp.
- [ ] Close and reopen the window: same size as before. A new instance opens at the last size you chose.
- [ ] Press **?**: the help page opens over the window (the 3D view hides meanwhile); **Esc** closes it.
- [ ] Hover over buttons and numbers: a tooltip appears.

### A5. Track names and colours
- [ ] The Track window shows the DAW's track name (and colour, if the DAW sends it — see below).
- [ ] Rename the track in the DAW: the name updates (Track window and Master).
- [ ] If the DAW doesn't send a name: click the name, type one, press Enter; it shows in the Master.

### A6. Save and reload
- [ ] Change: a Track's Volume/Pan, Channel, Bus, name, window size; in the Master: camera (Top), Relative/Absolute, a target, a snapshot, Hold on, Mono fold on, hidden track (eye), Settings tab (e.g. depth range 24 dB, Low power on).
- [ ] Save, close the DAW, reopen the project: **all of it** is back, and the tracks reconnect to the Master.
- [ ] Render / export the song (offline bounce): the export sounds the same as playback; no crash.

### A7. Keyboard
- [ ] Click inside the Master window, press **2**: Top view. **H**: Hold. **Space**: the DAW plays/stops (the key went to the DAW). **Ctrl+S**: the DAW saves.

### A7b. Screenshots (Master mode, new in 1.1)
- [ ] Click the **camera** button (header, left of Master): the window flashes, "Saved – click to open folder · copied" appears at the top.
- [ ] Click the message: File Explorer opens `Pictures\Stu-Stu-Studio` with the new file selected, named like `Stu-Stu-Studio 2026-12-05 14-32-10.png`.
- [ ] Open the PNG: the 3D view **is in the picture** (not black) along with the panels; the footer shows the date, Integrated and True peak.
- [ ] Paste (**Ctrl+V**) into WhatsApp / Discord / an e-mail / Paint: the same picture appears.
- [ ] Click in the Master window, press **C**: another picture. In a Track window, **C** does nothing in the plug-in (it goes to the DAW).
- [ ] Size **50%**, **200%** and **Fit to screen**: each picture has the window's size in pixels (e.g. 1200x800 at 100% with Windows scaling 100% → 1200 x 826 with the footer; at 150% Windows scaling → 1800 x 1239). Please confirm.
- [ ] Settings tab → Screenshot size **2x**: the picture is twice as wide and sharp (not blurry). Footer off: no strip at the bottom.
- [ ] Settings tab → Save screenshots to → Choose another folder: the next picture goes there; "Use the default" goes back. A new project remembers the folder.
- [ ] While taking screenshots during playback: no audio clicks, the window doesn't freeze.

### A7c. Pause and slow motion (Master mode, new in 1.2)
- [ ] Play the song in Waveform. Click in the Master window, press **P**: the spheres and all numbers freeze, an amber **PAUSED** badge appears, a strip appears under the 3D view. The music keeps playing and the DAW's playhead keeps moving.
- [ ] Drag along the strip: the 3D view and the numbers jump to that moment; the strip shows bar numbers (e.g. 17, 18, 19) while Waveform is playing. The badge says e.g. "PAUSED · Bar 17 beat 3 · 12.4 s ago".
- [ ] Click **0.25x**: the recording plays slowly and smoothly (no jumps). **[** goes slower, **]** faster (on some keyboards these need AltGr - the buttons do the same).
- [ ] When the replay reaches "now" it goes back to live by itself. **L** or **LIVE** goes back to real time at once.
- [ ] While paused, **Apply all** does nothing and explains why; the DAW's Space / Ctrl+S still work.
- [ ] Settings → **Motion** towards Calm: the live spheres glide more slowly; the numbers in the track list still change right away.
- [ ] Settings → **Freeze the display when the DAW stops** on: press Stop in Waveform → the last moment stays on screen with the PAUSED badge; press Play → live again.
- [ ] Settings → Pause can go back **5 minutes**: after a few minutes you can drag back that far. Close and reopen the Master window: the history is still there.
- [ ] While paused at an older moment, press **C**: the screenshot shows exactly the paused picture, and its footer numbers and note match it.
- [ ] Pause and replay for a while during playback: no audio clicks, the audio is unchanged.

### A8. Performance (do this once, in your main DAW)
- [ ] 64 tracks with Track mode + 1 Master, Master window open, **fps** button on: about 60 fps (Low power: about 30).
- [ ] The DAW's CPU meter barely moves when adding Track instances.
- [ ] Close the Master window: CPU use drops (the 3D view stops drawing).

---

## B. Per-DAW notes (what to check where)

### B1. Tracktion Waveform 14 — first priority
- **Placement:** in the track's plug-in chain, drag Stu-Stu-Studio **to the right of "Volume & Pan"** (new plug-ins usually land before it). Mix with Waveform's own fader and pan; leave Stu-Stu-Studio's Volume/Pan at default.
- [ ] Moving Waveform's fader changes the Track's Short-term; moving Waveform's pan changes its Pan reading.
- [ ] Track **name and colour** come from Waveform (also after renaming / recolouring, and after reloading the project).
- [ ] Targets: move Waveform's fader until a target line turns green.
- [ ] Rescan path: Settings → Plugins → "Scan for new plugins".
- [ ] Screenshot (camera / **C**) with the Master window docked and floating; the C key isn't taken by Waveform when the plug-in window has the keyboard (click inside it first). Please confirm.

### B2. Ableton Live 11 / 12
- **Placement:** last device on the track. Live's mixer Volume and Pan come **after** the devices, so keep them at 0 dB / C and mix with Stu-Stu-Studio's Volume/Pan (or put a **Utility** device before it).
- [ ] Turning Stu-Stu-Studio's Volume knob changes the sound and the reading; **Apply** from the Master moves the knob (and shows in Live's automation lane if armed).
- [ ] Track name: _please confirm whether Live sends the name; if not, type it._
- [ ] Rescan: Settings → Plug-ins → "Use VST3 Plug-in System Folders" on → Rescan.

### B3. FL Studio 21 / 2024
- **Placement:** last effect slot of each instrument's **own Mixer track**. The Mixer track fader and pan come after the effects: keep them at default; mix with Stu-Stu-Studio's Volume/Pan.
- [ ] _Please confirm:_ the Channel Rack volume/pan knobs (before the Mixer) change the Track's readings.
- [ ] Track name: _please confirm whether FL sends the Mixer track name; if not, type it._
- [ ] Bus test: route two Mixer tracks into a third, put Stu-Stu-Studio (Bus on) on the third.
- [ ] Rescan: Options → Manage plugins → Find plugins.

### B4. Reaper 7
- **Placement:** last plug-in in the track's FX chain. Reaper's fader and pan come after the FX: keep them at 0 dB / centre; mix with Stu-Stu-Studio's Volume/Pan.
- [ ] _Please confirm:_ the "Volume (Pre-FX)" / "Pan (Pre-FX)" envelopes change the Track's readings.
- [ ] Track name comes across (_please confirm_).
- [ ] Rescan: Options → Preferences → Plug-ins → VST → Re-scan.

### B5. Cubase 13 / 14
- **Placement:** a **post-fader** insert slot (below the divider in the Inserts section; drag the divider if needed). Then Cubase's fader is seen.
- [ ] Moving Cubase's fader changes the Track's readings.
- [ ] _Please confirm:_ does Cubase's **panner** act before post-fader inserts? Pan the track hard left and look at the Track's Pan reading. If it doesn't move, keep the panner centred and use Stu-Stu-Studio's Pan.
- [ ] Track name and colour come across (_please confirm colour_).
- [ ] Master mode: post-fader slot of the Stereo Out.
- [ ] Rescan: Studio → VST Plug-in Manager → Refresh.

### B6. Studio One 6 / 7
- **Placement:** last slot of the channel's **Inserts** (they are before the fader). Keep the channel fader at 0 dB and pan centred; mix with Stu-Stu-Studio's Volume/Pan.
- [ ] Track name and colour come across (_please confirm colour_).
- [ ] Master mode: on the Main output (its "Post" area, after the limiter).
- [ ] Rescan: Options → Locations → VST Plug-ins → Reset Blacklist, restart.

### B7. Bitwig Studio 5
- **Placement:** last device in the track's device chain. Bitwig's mixer volume/pan come after the devices: mix with Stu-Stu-Studio's Volume/Pan (or a **Tool** device placed before it).
- [ ] Track name comes across (_please confirm_; colour too).
- [ ] Bitwig runs plug-ins in a separate process ("plug-in hosting mode"): make sure every Track still shows **"Master (same DAW)"** or **"Master (shared mem)"** — both work.
- [ ] Rescan: Settings → Locations → VST3 system folder on (rescans automatically).

---

## C. Checked automatically on every build (no need to test by hand)
- pluginval at strictness level 10, several rounds in random order (loading, parameters, state, threads, sample rates, block sizes, bus layouts).
- CPU: Track mode under 0.5% of one core at 48 kHz / 128 samples (measured about 0.04%).
- Sample-rate changes (22.05–192 kHz) and block sizes 1 to 4096 while running: audio bit-identical at default.
- Offline render gives exactly the same audio and meters as real time.
- Save/reload of every setting (mode, channel, bus, Volume/Pan, name/colour, window size and scale per mode, 3D view settings, hidden tracks, targets, snapshots); old 0.x projects load.
- Deleting tracks while audio is running; 120 tracks reach the Master; above 128 per channel the extra ones are told "table full".
- The 3D view's data for 64 and 128 tracks takes well under a millisecond per frame.
- Both windows at 50%–300% and fit-to-screen (wide and tall): nothing sticks out or covers the 3D view; every button has a tooltip; **?** opens and closes the help.
- Loudness, true peak and loudness range against the EBU test cases.
- Screenshots: file names, " (2)" for two in one second, the default folder, the footer text, OpenGL picture placement, the clipboard bitmap, saving into a new folder, a clear message when the folder can't be made, settings saved with the project, the C key (Master only, Ctrl+C left to the DAW), and real screenshots from the window at 50%/100%/200%/fit at 1x and 2x (size checked).
