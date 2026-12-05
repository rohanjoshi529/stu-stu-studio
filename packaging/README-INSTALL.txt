Stu-Stu-Studio 1.2  -  3D mix visualizer
Designed by R.J.
========================================

Free software (GNU AGPL v3, see LICENSE.txt). Source code:
https://github.com/rohanjoshi529/stu-stu-studio

WHAT'S IN THIS ZIP
------------------
  Stu-Stu-Studio.vst3          The plug-in (a folder - copy the whole folder).
  Standalone\Stu-Stu-Studio.exe  A stand-alone app version, for quick testing.
  StuSim\StuSim.exe            Pretends to be 24 tracks (see "TRY IT WITHOUT A DAW").
  How-to-mix-with-Stu-Stu-Studio.html   The one-page user guide (open it in
                               your web browser) - includes where to put the
                               plug-in in each DAW.
  README-INSTALL.txt           This file.
  LICENSE.txt, CREDITS.txt     The licence and third-party notices.

  There is also an installer, Stu-Stu-Studio-1.2.0-Setup.exe, on the
  download page. It does step 1 below for you and adds an uninstaller
  (Windows Settings > Apps > Stu-Stu-Studio > Uninstall).

The plug-in is 64-bit VST3 for Windows. Nothing else needs installing.


1. INSTALL
----------
  Easiest: run Stu-Stu-Studio-1.2.0-Setup.exe and click Next. Windows may
  say "Windows protected your PC" because the installer is not code-signed:
  click "More info" > "Run anyway". Then go to step 3.

  By hand:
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

  * Track mode  - put one on EVERY track you want to see, LAST on the track.
                  With Volume at 0 dB and Pan at C, the audio is not changed at all.

  WHERE TO PUT IT IN YOUR DAW (a plug-in only sees what comes before it):
    Waveform 14  After the track's "Volume & Pan" plug-in. Mix with Waveform's
                 faders and pan - Stu-Stu-Studio sees them.
    Cubase       A post-fader insert slot (below the divider). Cubase's fader
                 is seen. If the Pan reading doesn't follow Cubase's panner,
                 keep that centred and use Stu-Stu-Studio's Pan.
    Ableton Live, FL Studio (last slot of the Mixer track), Reaper (last in
    the FX chain), Studio One (last insert), Bitwig (last device):
                 the DAW's fader and pan come AFTER the plug-ins, so leave them
                 at 0 dB / centre and mix with Stu-Stu-Studio's own Volume and
                 Pan (or the Master's targets, which set them for you).
    Master mode: the last plug-in on the master / main output (after the
                 limiter). Details: How-to-mix-with-Stu-Stu-Studio.html.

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

  Channel (Ch 1-8, top right): Track and Master instances only see each other
  on the same channel. Use a different channel for each open project.
  Each Track shows whether it can see a Master ("Master (same DAW)",
  "Master (shared mem)" or "No Master on Ch 1").

  Bus button (Track mode, next to the name): turn it on for a bus - a
  submix or folder track that other tracks feed into. The Master then
  leaves it out of the coverage check, so nothing is counted twice.

  MASTER WINDOW
  -------------
  The 3D stage (middle) shows your mix as if you were standing in front of it:
    - Left/right = pan (marked L100, L50, C, R50, R100 on the floor).
    - Front/back = loudness: louder tracks come forward. By default it is
      relative to the loudest track (0 dB at the front, -30 dB at the back,
      a line every 6 dB). Click "Relative dB" to switch to absolute LUFS.
    - Each track is a glowing sphere in its colour, on a column showing its
      level (with a small peak-hold mark). Bigger sphere = louder; wider
      sphere = wider stereo. Above each: name, LUFS, peak and pan.
    - Red ring = the track clipped (shown for 2 seconds). Grey and see-through
      = not responding / bypassed / no audio. Wireframe = a bus.
    - "Trails" shows where each sphere moved in the last 3 seconds.
  Mouse: drag to turn the view, scroll to zoom, double-click a sphere to fly
  to it, click a sphere to highlight it.
  Buttons: "Front" (the listener's view), "Top" (a flat map of pan vs level
  with exact numbers - best for balancing), "Free 3D". "fps" shows the
  frame rate.
  If the 3D view can't start (old graphics driver without OpenGL 3.2) it
  says so; everything else still works. Updating the graphics driver
  usually fixes it.

  TRACKS (side panel, right): every connected track with LUFS, peak, pan
  and width. Click a column title to sort. Click a row to highlight that
  sphere. The eye icon hides a track from the 3D view. Drag a Volume or Pan
  value up/down to change it on that track (Shift = fine, double-click =
  reset) - shown when the panel is wide enough. Click the thin bar with
  the arrow to hide/show the panel; it hides itself in narrow windows.

  MASTER PANEL (bottom): Integrated and Short-term loudness with how far
  they are from your target (e.g. "+3.7 LU"), True peak against your
  ceiling, Correlation, an L/R balance bar, Coverage %, the target menu
  (Streaming -14, Apple Music -16, Loud / Club -9, Custom), the true-peak
  Ceiling (default -1.0 dBTP), and Reset.
    Coverage compares the mix with the sum of all tracks that have
    Stu-Stu-Studio. If a big part is missing, the 3D view says "About X%
    of your mix comes from tracks without Stu-Stu-Studio" - you probably
    forgot one. This is an estimate (shared sounds, phase effects and
    effects on the master bus can shift it).

  MIXING TOOLS (the row above the 3D view)
  ------------------------------------------
  TARGETS - where you want a track to sit:
    - Right-click a sphere (or a row in the track list) > "Set target", or
      point at a sphere / click it and press T. The view switches to Top.
    - Drag the see-through "ghost" to where you want the track: left/right
      = pan, front/back = level. A dotted line joins the track to its ghost,
      labelled with the exact change, e.g. "+2.5 dB, pan R15 -> R30".
    - It turns GREEN when the track is within tolerance (start: +/-0.5 dB and
      +/-3 pan). Change the tolerance in Targets > Level / Pan tolerance.
    - "Apply" (right-click menu) sends the change to THAT track's
      Stu-Stu-Studio Volume and Pan. "Apply all" does every track with a
      target. The level is set in one step; for pan it looks again after a
      second and corrects it (up to 3 times). Loudness needs about 3 seconds
      to catch up, so the line says "applying..." meanwhile.
    - It never touches your DAW's own faders. In Waveform you can also just
      move your track's fader / pan until the line turns green.
    - If a change needs more than the plug-in's Volume range (-60..+12 dB)
      it tells you.
    - Targets are saved with your project.
  HOLD (H) - averages each track's level and pan over the last 5 s, the last
    30 s, or since you reset it (choose with the button next to Hold), so the
    picture stands still long enough to decide. "HOLD 5 s" shows in the view.
  SNAPSHOTS (S) - type a name ("Verse", "Chorus", "Before vocal fix") and
    press Enter to save where every track is. In the Snapshots menu, tick
    one to show it as thin ghost outlines over the live view, joined to
    where each track is now. Rename, update or delete them there too
    (up to 20, saved with your project).
  PAN CROWDING - when 3 or more loud tracks (within 10 dB of the loudest)
    sit within about 10 pan points of each other, an orange glow marks the
    spot, e.g. "4 loud tracks around C". Bottom left: how the tracks'
    loudness splits between left and right, e.g. "L 46%  R 54%".
  MONO FOLD (M) - each sphere moves back by what it loses when the mix is
    played in mono, and its label says e.g. "-3.1 dB in mono". About 3 dB is
    normal for wide or hard-panned sounds; orange = more than 3.5 dB, red =
    more than 6 dB or a phase problem (left and right cancel each other).

  SETTINGS (the Settings tab at the top of the side panel): what drives
  front/back (short-term LUFS, RMS or peak), relative or absolute, the depth
  range (18 to 48 dB), the loudness target, target tolerances, Hold time,
  trails, LOW POWER (30 frames per second, no glow or trails - for
  laptops), how far Pause can go back, Motion and Freeze-on-stop.
  All saved with the project.

  SCREENSHOTS (Master window, new in 1.1): click the camera button at the
  top (or press C). The picture - the 3D view and all the panels, exactly as
  you see them - is saved as a PNG in Pictures\Stu-Stu-Studio, named like
  "Stu-Stu-Studio 2026-12-05 14-32-10.png", AND copied, so you can paste it
  straight into a message or e-mail with Ctrl+V. Click "Saved - click to
  open folder" to see the file. The Settings tab has the size (window
  resolution, or 2x for sharp sharing), a footer with the date, integrated
  loudness and true peak (on by default), and the folder.

  PAUSE AND SLOW MOTION (Master window, new in 1.2): the spheres can move
  too fast to read. Press P (or click Pause above the 3D view) and the
  picture and all numbers freeze on that moment - the music keeps playing;
  only the display stops (Stu-Stu-Studio never touches your audio or your
  DAW's transport). A strip appears under the 3D view showing the last
  minute (up to 5 minutes, see Settings) with bar numbers while the DAW
  plays: drag it to any moment. Play it back at 1x, 0.5x, 0.25x or 0.1x
  ([ slower, ] faster). LIVE (or L) goes back to real time.
  In Settings: MOTION (Fast .. Calm) makes the spheres glide more calmly in
  the live view too (the numbers stay exact), and "Freeze the display when
  the DAW stops" keeps the last moment on screen when you press Stop.

  HELP: press ? (or click the ? button) for a plain-language explanation of
  everything. Hover over any button or number for a short tip.

  KEYBOARD SHORTCUTS (Master window)
    1 / 2 / 3  Front / Top / Free 3D view     T  set a target
    H          Hold on / off                   S  save a snapshot
    M          Mono fold on / off              F  fit the window to the screen
    C          screenshot                      ?  help
    P          pause / back to live            L  live (real time)
    [ / ]      slower / faster replay
  They only work after you click inside the plug-in window. All other keys
  (Space, Ctrl+S, Ctrl+C, ...) and these letters with Ctrl / Alt / Shift go to your
  DAW as usual. F also works in Track mode.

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
     Targets and "Apply" work with StuSim too. Its "Synth Arp" track is
     partly out of phase on purpose: turn on Mono fold (M) to see it.
  StuSim also works next to a DAW: put a Master on channel 1 in your DAW.
