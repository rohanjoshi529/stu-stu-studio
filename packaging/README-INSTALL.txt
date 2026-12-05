Stu-Stu-Studio  -  3D mix visualizer
Designed by R.J.
===================================

WHAT'S IN THIS ZIP
------------------
  Stu-Stu-Studio.vst3          The plug-in (a folder - copy the whole folder).
  Standalone\Stu-Stu-Studio.exe  A stand-alone app version, for quick testing.
  StuSim\StuSim.exe            Pretends to be 24 tracks (see "TRY IT WITHOUT A DAW").
  README-INSTALL.txt           This file.

The plug-in is 64-bit VST3 for Windows. Nothing else needs installing.


1. INSTALL
----------
  1. Close your DAW.
  2. Copy the whole "Stu-Stu-Studio.vst3" folder into:

         C:\Program Files\Common Files\VST3

     (Paste it in File Explorer: type that path into the address bar and press
     Enter. Windows will ask for administrator permission - click Continue.)
  3. Start your DAW and let it scan for new plug-ins (see below).

  To update to a newer build: close the DAW, delete the old
  "Stu-Stu-Studio.vst3" folder there, and copy in the new one.

  If Windows blocks the file: right-click the downloaded zip > Properties >
  tick "Unblock" > OK, then unzip it again.


2. RESCAN IN YOUR DAW
---------------------
  Tracktion Waveform 14
    Settings (cog icon) > Plugins > "Scan for new plugins".
    If it does not appear: in the same page make sure
    C:\Program Files\Common Files\VST3 is in the list of VST3 folders, and if
    Stu-Stu-Studio is listed as "blacklisted" / failed, remove it from that list
    and scan again.
    It is listed under the maker "R.J." and the category Analyzer.

  Ableton Live
    Options > Preferences > Plug-ins > turn on "Use VST3 Plug-in System Folders",
    then click "Rescan" (hold Alt while clicking for a full rescan).

  FL Studio
    Options > Manage plugins > "Find more plugins" (or "Find plugins" with
    "Verify plugins" ticked). Then star it to add it to the plugin database.

  Cubase / Nuendo
    Studio > VST Plug-in Manager > click the "Refresh" button (circular arrows).

  Studio One
    Studio One > Options > Locations > VST Plug-ins > "Reset Blacklist", then
    restart Studio One (it scans on startup).

  Reaper
    Options > Preferences > Plug-ins > VST > "Re-scan".

  Bitwig Studio
    Settings > Locations > Plug-in locations: make sure "VST3" system folder is
    enabled; Bitwig rescans automatically (or click "Rescan").


3. HOW TO USE IT
----------------
  Every Stu-Stu-Studio instance has a Mode switch (top-right of its window):

  * Track mode  - put one on EVERY track you want to see.
                  In Waveform, put it AFTER the track's "Volume & Pan" plug-in,
                  so it sees your fader and pan moves.
                  In DAWs where plug-ins come before the fader, use its own
                  Volume and Pan knobs instead of the DAW's fader.
                  With Volume at 0 dB and Pan at C, the audio is not changed at all.

  Track mode window:
    - Name and colour: taken from your DAW automatically (Waveform sends both).
      In DAWs that don't, click the name to type one and click the colour chip.
    - Short-term: loudness of the last 3 seconds, in LUFS.
    - Peak: highest level (dBFS). A red "CLIP" badge means the track hit 0 dBFS
      or more; click the Peak box to clear it.
    - Pan: where the track sits ("L 23", "C", "R 40").
    - Width: 0 % = mono, 100 % = fully wide.

  * Master mode - put ONE on the master bus. It collects every Track-mode
                  instance and shows the 3D view of your mix.
                  (This first version is a preview: the 3D view is coming next.)

  Channel (Ch 1-8, top right): Track and Master instances only see each other
  on the same channel. Use a different channel for each open project.
  Each Track shows whether it can see a Master ("Master (same DAW)",
  "Master (shared mem)" or "No Master on Ch 1").

  Bus button (Track mode, next to the name): turn it on for a bus - a
  submix or folder track that other tracks feed into. The Master then
  leaves it out of the coverage check, so nothing is counted twice.

  Master window: lists every connected track with its live numbers.
  Drag a track's Volume or Pan value up/down to change it on that track
  (hold Shift for fine steps, double-click to reset). Greyed-out rows have
  stopped updating, are bypassed, or get no audio. Tracks that are gone for
  10 seconds disappear from the list.

  FULL MIX panel (the whole mix, measured on the master bus):
    - Integrated: loudness since the start (or since Reset), in LUFS. This
      is the number streaming services compare with their target.
    - Short-term (last 3 s) and Momentary (last 0.4 s), in LUFS.
    - Loudness range (LRA): how much the loudness varies, in LU.
    - True peak (max): highest peak including peaks BETWEEN samples, in dBTP.
      "OVER" means it went above your ceiling.
    - Balance: how many dB louder one side is ("C" = even).
    - Correlation (+1 mono, 0 unrelated, -1 phase problem) and Width.
    - Reset: start measuring again (integrated, range, true peak).

  TARGET panel: pick Streaming (-14 LUFS), Apple Music (-16), Loud / Club (-9)
  or Custom (drag the Target value). Each has a true-peak Ceiling (default
  -1.0 dBTP). It tells you how far off you are, e.g. "3.7 LU too loud: turn
  down about 3.7 dB" and "True peak 0.4 dB over the -1.0 dBTP ceiling".

  TRACKS & COVERAGE panel: compares the mix with the sum of all tracks that
  have Stu-Stu-Studio. If a big part is missing it says "About X% of your mix
  comes from tracks without Stu-Stu-Studio" - you probably forgot one.
  This is an estimate: the same sound on two tracks, phase effects or
  effects on the master bus can shift it.

  Window size:
  * Drag the bottom-right corner to resize.
  * Or click "Size" for 50% ... 300%, or "Fit to screen".
  * Each instance remembers its own size, and new instances open at the last
    size you used.

  Click the "Stu-Stu-Studio" title to see the About box and version.


4. TRY IT WITHOUT A DAW
-----------------------
  1. Double-click StuSim\StuSim.exe. It publishes 24 pretend tracks
     (kick, snare, bass, vocals, pads, ...) on channel 1.
  2. Double-click Standalone\Stu-Stu-Studio.exe, set Mode to Master.
     The 24 tracks appear, marked "Shared" (they come from another program).
  3. Drag a Volume or Pan value in the Master: StuSim's track follows.
  StuSim also works next to a DAW: put a Master on channel 1 in your DAW.
