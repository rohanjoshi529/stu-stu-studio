#include "MasterView.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
//==============================================================================
/** The thin bar between the 3D stage and the side panel: click to show / hide the track list. */
struct MasterView::PanelToggle final : public juce::Component, public juce::SettableTooltipClient
{
    std::function<void()> onClick;
    bool panelOpen = true;
    float uiScale = 1.0f;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (isMouseOver() ? Colours::panelOutline : Colours::header);
        g.fillRect (r);

        // Chevron pointing the way the panel will move.
        const float w = r.getWidth() * 0.3f, h = w * 1.6f;
        const auto c = r.getCentre();
        juce::Path chevron;
        const float dir = panelOpen ? 1.0f : -1.0f;
        chevron.startNewSubPath (c.x - dir * w * 0.5f, c.y - h * 0.5f);
        chevron.lineTo (c.x + dir * w * 0.5f, c.y);
        chevron.lineTo (c.x - dir * w * 0.5f, c.y + h * 0.5f);
        g.setColour (Colours::accent);
        g.strokePath (chevron, juce::PathStrokeType (juce::jmax (1.2f, 1.8f * uiScale), juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    }

    void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override    { if (e.mouseWasClicked() && onClick) onClick(); }
};

//==============================================================================
MasterView::MasterView (StuProcessor& p)
    : processor (p), strip (p), panelToggle (std::make_unique<PanelToggle>())
{
    tracks.reserve (2 * link::slotsPerChannel);
    shownTracks.reserve (2 * link::slotsPerChannel);
    liveTracks.reserve (2 * link::slotsPerChannel);
    liveShown.reserve (2 * link::slotsPerChannel);
    contributions.reserve (2 * link::slotsPerChannel);
    stageState = processor.getStageState();
    mixTools = processor.getMixTools();
    holdResetMs = link::nowMs();
    setWantsKeyboardFocus (true);

    addAndMakeVisible (stage);
    addAndMakeVisible (toolsBar);
    addAndMakeVisible (trackList);
    addAndMakeVisible (strip);
    addAndMakeVisible (*panelToggle);
    addChildComponent (replayBar);

    // Pause and slow motion (display only).
    toolsBar.onPauseToggled = [this] { togglePause(); };
    replayBar.onLive = [this] { goLive(); };
    replayBar.onSpeed = [this] (int speed) { playReplay (speed); };
    replayBar.onSeek = [this] (double ms) { seekReplay (ms); };
    replayBar.onPlayPause = [this]
    {
        if (clock.state == history::ReplayState::playing)
            togglePause();
        else
            playReplay (clock.speedIndex);
    };
    stage.setMotion (processor.getReplaySettings().motion);

    panelToggle->setTooltip ("Show or hide the track list");
    panelToggle->setMouseCursor (juce::MouseCursor::PointingHandCursor);
    panelToggle->onClick = [this] { toggleSidePanel(); };

    // 3D stage: camera presets and options.
    stage.setCameraPreset (stageState.camera, false);
    applyStageOptions();
    stage.onCameraPresetChosen = [this] (stage::CameraPreset preset) { stageState.camera = preset; saveStageState(); };
    stage.onTrailsToggled = [this] { stageState.trails = ! stageState.trails; saveStageState(); };
    stage.onDepthModeToggled = [this]
    {
        stageState.depth = stageState.depth == stage::DepthMode::relative ? stage::DepthMode::absolute : stage::DepthMode::relative;
        saveStageState();
    };
    stage.onFpsToggled = [this] { showFps = ! showFps; applyStageOptions(); };
    stage.onTrackClicked = [this] (const stage::TrackId* id)
    {
        if (id != nullptr)
            toggleHighlight (*id);
        else
            hasHighlight = false;
    };

    // Mixing tools.
    stage.onTrackMenu = [this] (const stage::TrackId* id) { showTrackMenu (id, nullptr); };
    stage.onTargetDragged = [this] (const stage::TrackId& id, tools::Target t)
    {
        mixTools.targets[id] = t;
        pendingApplies.erase (id);
        saveTools();
    };
    toolsBar.onHoldToggled  = [this] { toggleHold(); };
    toolsBar.onHoldMenu     = [this] { showHoldMenu(); };
    toolsBar.onSnapshotMenu = [this] { showSnapshotMenu(); };
    toolsBar.onMonoToggled  = [this] { toggleMono(); };
    toolsBar.onTargetsMenu  = [this] { showTargetsMenu(); };
    toolsBar.onApplyAll     = [this] { applyAllTargets(); };

    // Side panel: Tracks | Settings tabs.
    for (auto* tab : { &tracksTab, &settingsTab })
    {
        tab->setRadioGroupId (4711);
        tab->setClickingTogglesState (true);
        tab->setColour (juce::TextButton::buttonOnColourId, Colours::panelOutline);
        tab->setColour (juce::TextButton::textColourOnId, Colours::text);       // the open tab: bright
        tab->setColour (juce::TextButton::textColourOffId, Colours::textDim);   // the other one: dimmed
        tab->setWantsKeyboardFocus (false);
        addChildComponent (*tab);
    }

    tracksTab.setToggleState (true, juce::dontSendNotification);
    tracksTab.setTooltip ("Every connected track: click a row to highlight it, right-click for its target, "
                          "the eye hides it from the 3D view");
    settingsTab.setTooltip ("What the 3D view shows, the loudness target, target tolerances, Hold, low-power mode");
    tracksTab.onClick   = [this] { showSettings = false; resized(); repaint(); };
    settingsTab.onClick = [this] { showSettings = true;  resized(); repaint(); };
    settingsPanel.setVisible (true);
    settingsViewport.setViewedComponent (&settingsPanel, false);
    settingsViewport.setScrollBarsShown (true, false);
    addChildComponent (settingsViewport);
    settingsPanel.onChange = [this] (const SettingsPanel::Values& v)
    {
        stageState.depthSource = v.source;
        stageState.depth = v.depth;
        stageState.depthSpanDb = v.spanDb;
        stageState.trails = v.trails;
        stageState.lowPower = v.lowPower;
        saveStageState();

        mixTools.tolerance = v.tolerance;

        if (mixTools.holdWindow != v.holdWindow)
        {
            mixTools.holdWindow = v.holdWindow;

            if (v.holdWindow == tools::HoldWindow::sinceReset)
            {
                holds.clear();
                holdResetMs = link::nowMs();
            }
        }

        saveTools();
    };

    // Side panel.
    trackList.onRowClicked = [this] (const stage::TrackId& id) { toggleHighlight (id); };
    trackList.onRowMenu = [this] (const stage::TrackId& id) { showTrackMenu (&id, &trackList); };
    trackList.onToggleHidden = [this] (const stage::TrackId& id)
    {
        if (stageState.hidden.count (id) > 0)
            stageState.hidden.erase (id);
        else
            stageState.hidden.insert (id);

        if (hasHighlight && highlighted == id)
            hasHighlight = false;

        saveStageState();
    };

    refresh();
    startTimerHz (link::publishRateHz);
}

MasterView::~MasterView()
{
    stopTimer();
}

void MasterView::saveStageState()
{
    processor.setStageState (stageState);
    applyStageOptions();
}

SettingsPanel::Values MasterView::settingsValues() const
{
    SettingsPanel::Values v;
    v.source = stageState.depthSource;
    v.depth = stageState.depth;
    v.spanDb = stageState.depthSpanDb;
    v.tolerance = mixTools.tolerance;
    v.holdWindow = mixTools.holdWindow;
    v.trails = stageState.trails;
    v.lowPower = stageState.lowPower;
    return v;
}

void MasterView::applyStageOptions()
{
    stage::StageView::Options o;
    o.depth = stageState.depth;
    o.source = stageState.depthSource;
    o.trails = stageState.trails;
    o.showFps = showFps;
    o.lowPower = stageState.lowPower;
    stage.setOptions (o);
}

void MasterView::toggleHighlight (const stage::TrackId& id)
{
    if (hasHighlight && highlighted == id)
    {
        hasHighlight = false;
    }
    else
    {
        hasHighlight = true;
        highlighted = id;
    }
}

bool MasterView::isSidePanelOpen() const
{
    return getWidth() >= autoCollapseWidth ? stageState.sidePanelOpen : narrowPanelOpen;
}

void MasterView::toggleSidePanel()
{
    if (getWidth() >= autoCollapseWidth)
    {
        stageState.sidePanelOpen = ! stageState.sidePanelOpen;
        saveStageState();
    }
    else
    {
        narrowPanelOpen = ! narrowPanelOpen;
    }

    resized();
    repaint();
}

//==============================================================================
void MasterView::timerCallback()
{
    if (isShowing())   // hosts that hide the window instead of closing it: no work
        refresh();
}

void MasterView::refresh()
{
    const auto now = link::nowMs();
    const int ch = processor.getChannel();
    auto& reader = processor.getLinkReader();

    // Live: always measured, averaged (Hold) and recorded - also while the display is paused.
    reader.collect (ch, now, liveTracks);
    const auto liveMeters = processor.getMeters().read();
    updateHold (now);
    const auto playhead = processor.getPlayhead();
    auto& recording = processor.getHistory();

    if (recording.isAllocated())
    {
        recording.record (now, liveTracks, mixTools.holdOn ? &liveShown : nullptr, liveMeters, playhead);
        processor.noteFrameRecordedByView (now);
    }

    processPendingApplies (now);
    followTransport (playhead);

    // Shown: the live values, or the paused / replayed moment.
    if (! clock.isLive())
        updateReplay (now);

    if (clock.isLive())
    {
        tracks = liveTracks;
        shownTracks = liveShown;
        displayMeters = liveMeters;
        displayPlayhead = playhead;
        displayHeld = mixTools.holdOn;
        lastLiveMs = now;
    }

    lastRefreshMs = now;
    const auto& m = displayMeters;
    updateCoverage (m);
    stage.setMotion (processor.getReplaySettings().motion);

    // Side panel.
    trackList.setTracks (tracks, now);
    trackList.setHidden (stageState.hidden);
    trackList.setHighlight (hasHighlight, highlighted);

    // 3D stage.
    stage::StageSettings settings;
    settings.depthMode = stageState.depth;
    settings.trails = stageState.trails && ! stageState.lowPower;
    settings.depthSource = stageState.depthSource;
    settings.depthSpanDb = stageState.depthSpanDb;
    settings.hidden = stageState.hidden;
    settings.hasHighlight = hasHighlight;
    settings.highlighted = highlighted;
    settings.monoFold = mixTools.monoFold;
    settings.targets = mixTools.targets;
    settings.tolerance = mixTools.tolerance;
    settings.overlay = mixTools.findSnapshot (mixTools.overlay);

    for (const auto& [id, p] : pendingApplies)
        if (now - p.appliedMs < tools::applyingShownMs)
            settings.applying.insert (id);

    if (! clock.isLive())
        settings.replayBadge = replayText (true);

    if (mixTools.holdOn && displayHeld)
    {
        settings.holdTag = "HOLD " + juce::String (tools::holdWindowName (mixTools.holdWindow));

        if (mixTools.holdWindow == tools::HoldWindow::sinceReset)
        {
            const auto secs = (int) ((now - holdResetMs) / 1000);
            settings.holdTag << "  " << secs / 60 << ":" << juce::String (secs % 60).paddedLeft ('0', 2);
        }
    }

    // The paused / replayed moment has its own stage memory (clip rings, trails), so going
    // back in time never disturbs the live picture.
    auto& stageModel = clock.isLive() ? model : replayModel;
    stageModel.update (shownTracks, clock.isLive() ? now : (std::uint64_t) clock.positionMs, settings);

    mix::Coverage shown = coverage;
    shown.unaccounted = smoothedUnaccounted;
    stageModel.setBanner (mix::shouldWarnAboutCoverage (shown)
                       ? "About " + juce::String (juce::roundToInt (smoothedUnaccounted * 100.0f))
                           + "% of your mix comes from tracks without Stu-Stu-Studio (approximate)"
                       : juce::String());
    stage.setSnapshot (stageModel.getSnapshot());

    if (! clock.isLive())
        replayBar.update (recording, clock, replayText (false));

    // Master panel.
    strip.update (m, coverage, smoothedUnaccounted);
    updateToolsBar();

    // Side panel footer: connection status.
    int sameProcess = 0, shared = 0, buses = 0;

    for (const auto& t : tracks)
    {
        (t.route == link::Route::sameProcess ? sameProcess : shared)++;
        buses += (t.data.flags & link::flagBus) != 0 ? 1 : 0;
    }

    juce::StringArray lines;
    lines.add ("Channel " + juce::String (ch) + ":  " + juce::String (sameProcess) + " in this DAW, "
               + juce::String (shared) + " via shared memory" + (buses > 0 ? ", " + juce::String (buses) + " bus" + (buses > 1 ? "es" : "") : ""));
    lines.add (reader.isSharedMemoryAvailable (ch) ? juce::String ("Shared memory: active")
                                                   : "Shared memory: unavailable (" + reader.getSharedMemoryProblem (ch) + ")");

    const auto tabText = "Tracks (" + juce::String ((int) tracks.size()) + ")";

    if (tracksTab.getButtonText() != tabText)
        tracksTab.setButtonText (tabText);

    settingsPanel.setValues (settingsValues());

    if (lines != footerLines)
    {
        footerLines = lines;
        repaint (sideArea);
    }
}

void MasterView::updateCoverage (const MeterValues& m)
{
    contributions.clear();

    for (const auto& t : tracks)
    {
        mix::TrackContribution c;
        c.shortTermLufs = t.data.shortTermLufs;
        c.isBus = (t.data.flags & link::flagBus) != 0;
        c.active = ! t.stale && (t.data.flags & (link::flagBypassed | link::flagNoAudio)) == 0;
        contributions.push_back (c);
    }

    coverage = mix::computeCoverage (m.shortTermLufs, contributions.begin(), contributions.end());

    // Smooth over about a second so the number doesn't flicker.
    if (coverage.valid)
        smoothedUnaccounted = coverageWasValid ? smoothedUnaccounted + 0.04f * (coverage.unaccounted - smoothedUnaccounted)
                                               : coverage.unaccounted;

    coverageWasValid = coverage.valid;
}

//==============================================================================
void MasterView::resized()
{
    auto area = getLocalBounds();
    const float s = uiScale;

    strip.setUiScale (s);
    strip.setBounds (area.removeFromBottom (MasterStrip::heightFor (area.getWidth(), s)));

    const bool open = isSidePanelOpen();
    panelToggle->panelOpen = open;
    panelToggle->uiScale = s;

    if (open)
    {
        sideArea = area.removeFromRight (juce::jlimit (ipx (290.0f), ipx (440.0f), juce::roundToInt ((float) area.getWidth() * 0.3f)));
        auto inner = sideArea.reduced (ipx (8.0f), ipx (6.0f));
        auto tabs = inner.removeFromTop (ipx (26.0f));             // Tracks | Settings
        inner.removeFromTop (ipx (6.0f));
        tracksTab.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2).reduced (ipx (1.0f), 0));
        settingsTab.setBounds (tabs.reduced (ipx (1.0f), 0));
        tracksTab.setVisible (true);
        settingsTab.setVisible (true);

        footerArea = showSettings ? juce::Rectangle<int>() : inner.removeFromBottom (ipx (38.0f));
        trackList.setUiScale (s);
        trackList.setBounds (inner);
        trackList.setVisible (! showSettings);
        settingsPanel.setUiScale (s);
        settingsViewport.setScrollBarThickness (juce::jmax (8, ipx (10.0f)));
        settingsViewport.setBounds (inner);
        {
            const int needed = settingsPanel.getNeededHeight (inner.getWidth());
            const int w = needed > inner.getHeight() ? inner.getWidth() - settingsViewport.getScrollBarThickness() : inner.getWidth();
            settingsPanel.setBounds (0, 0, w, juce::jmax (inner.getHeight(), settingsPanel.getNeededHeight (w)));
        }
        settingsViewport.setVisible (showSettings);
    }
    else
    {
        sideArea = {};
        trackList.setVisible (false);
        settingsViewport.setVisible (false);
        tracksTab.setVisible (false);
        settingsTab.setVisible (false);
    }

    panelToggle->setBounds (area.removeFromRight (juce::jmax (10, ipx (14.0f))));
    panelToggle->repaint();

    toolsBar.setUiScale (s);
    toolsBar.setBounds (area.removeFromTop (ipx (30.0f)));

    // Paused / replaying: the timeline strip under the stage (never on top of it).
    replayBar.setVisible (! clock.isLive());

    if (! clock.isLive())
    {
        replayBar.setUiScale (s);
        replayBar.setBounds (area.removeFromBottom (juce::jmin (area.getHeight() / 3, ReplayBar::heightFor (s))));
    }

    stage.setUiScale (s);
    stage.setBounds (area);
}

void MasterView::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);

    if (sideArea.isEmpty())
        return;

    g.setColour (Colours::panel);
    g.fillRect (sideArea);

    if (showSettings)
        return;

    auto footer = footerArea;
    const int lineH = footer.getHeight() / juce::jmax (1, footerLines.size());

    for (int i = 0; i < footerLines.size(); ++i)
    {
        g.setColour (i == 0 ? Colours::text : Colours::textDim);
        g.setFont (Theme::font ((float) lineH * 0.62f, i == 0));
        g.drawFittedText (footerLines[i], footer.removeFromTop (lineH), juce::Justification::centredLeft, 1, 0.75f);
    }
}
}

//==============================================================================
// Mixing tools: targets, hold, snapshots, mono fold, shortcuts.
//==============================================================================
namespace stu
{
namespace
{
    bool isActive (const link::LinkedTrack& t)
    {
        return ! t.stale && (t.data.flags & (link::flagBypassed | link::flagNoAudio)) == 0;
    }

    juce::String nameOf (const link::LinkedTrack& t)
    {
        return t.data.name[0] != 0 ? juce::String::fromUTF8 (t.data.name, (int) strnlen (t.data.name, sizeof (t.data.name)))
                                   : juce::String ("(unnamed)");
    }
}

void MasterView::saveTools()
{
    processor.setMixTools (mixTools);
    updateToolsBar();
}

void MasterView::updateToolsBar()
{
    ToolsBar::State st;
    st.holdOn = mixTools.holdOn;
    st.holdWindowText = tools::holdWindowName (mixTools.holdWindow);
    st.monoOn = mixTools.monoFold;
    st.snapshots = (int) mixTools.snapshots.size();
    st.overlay = mixTools.overlay;
    st.paused = ! clock.isLive();

    for (const auto& t : tracks)
        st.targets += mixTools.targets.count (stage::toTrackId (t.data.id)) > 0 ? 1 : 0;

    toolsBar.setState (st);
}

const link::LinkedTrack* MasterView::findTrack (const stage::TrackId& id, bool shown) const
{
    for (const auto& t : shown ? shownTracks : tracks)
        if (std::memcmp (t.data.id, id.data(), id.size()) == 0)
            return &t;

    return nullptr;
}

const link::LinkedTrack* MasterView::findLive (const stage::TrackId& id) const
{
    for (const auto& t : liveTracks)
        if (std::memcmp (t.data.id, id.data(), id.size()) == 0)
            return &t;

    return nullptr;
}

juce::String MasterView::trackName (const stage::TrackId& id) const
{
    const auto* t = findTrack (id, false);
    return t != nullptr ? nameOf (*t) : juce::String ("This track");
}

//==============================================================================
// Hold: feed every track's averager, then show the averages instead of the live values.
void MasterView::updateHold (std::uint64_t now)
{
    for (const auto& t : liveTracks)
    {
        tools::HoldSample sample;
        sample.lufs = t.data.displayShortTermLufs;
        sample.levelDb = std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);
        sample.pan = t.data.displayPan;
        sample.width = t.data.displayWidth;

        if (isActive (t))
            holds[stage::toTrackId (t.data.id)].add (now, sample);
    }

    // Forget tracks that have gone.
    for (auto it = holds.begin(); it != holds.end();)
        it = findLive (it->first) == nullptr ? holds.erase (it) : std::next (it);

    liveShown = liveTracks;

    if (! mixTools.holdOn)
        return;

    for (auto& t : liveShown)
    {
        const auto it = holds.find (stage::toTrackId (t.data.id));

        if (it == holds.end())
            continue;

        const auto avg = it->second.average (mixTools.holdWindow);
        const float liveLevel = std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);

        // Keep the left / right balance of the level (used by the mono check), at the held level.
        if (liveLevel > tools::silentDb && avg.levelDb > tools::silentDb)
        {
            t.data.displayRmsDb[0] += avg.levelDb - liveLevel;
            t.data.displayRmsDb[1] += avg.levelDb - liveLevel;
        }
        else
        {
            t.data.displayRmsDb[0] = t.data.displayRmsDb[1] = avg.levelDb;
        }

        t.data.displayShortTermLufs = avg.lufs;
        t.data.displayPan = avg.pan;
        t.data.displayWidth = avg.width;
    }
}

void MasterView::toggleHold()
{
    mixTools.holdOn = ! mixTools.holdOn;

    if (mixTools.holdOn && mixTools.holdWindow == tools::HoldWindow::sinceReset)
    {
        for (auto& [id, h] : holds)
            h.resetSinceReset();

        holdResetMs = link::nowMs();
    }

    saveTools();
    toolsBar.showStatus (mixTools.holdOn ? "Hold on: averaging over " + juce::String (tools::holdWindowName (mixTools.holdWindow))
                                         : juce::String ("Hold off: live values"));
}

void MasterView::showHoldMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader ("Hold averages over");

    for (int i = 0; i < 3; ++i)
    {
        const auto w = (tools::HoldWindow) i;
        menu.addItem (juce::PopupMenu::Item (i == 0 ? "Last 5 seconds" : (i == 1 ? "Last 30 seconds" : "Since reset"))
                          .setID (i + 1).setTicked (mixTools.holdWindow == w));
    }

    menu.addSeparator();
    menu.addItem (juce::PopupMenu::Item ("Reset (start averaging again)").setID (10));
    menu.addItem (juce::PopupMenu::Item (mixTools.holdOn ? "Turn Hold off   (H)" : "Turn Hold on   (H)").setID (11));

    juce::Component::SafePointer<MasterView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsBar.getHoldMenuButton()), [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& v = *safe;

        if (result >= 1 && result <= 3)
        {
            v.mixTools.holdWindow = (tools::HoldWindow) (result - 1);
            v.mixTools.holdOn = true;
        }

        if (result == 10 || result == 3)
        {
            v.holds.clear();
            v.holdResetMs = link::nowMs();
            v.toolsBar.showStatus ("Hold: averaging again from now");
        }

        if (result == 11)
        {
            v.toggleHold();
            return;
        }

        v.saveTools();
    });
}

//==============================================================================
// Mono fold
void MasterView::toggleMono()
{
    mixTools.monoFold = ! mixTools.monoFold;
    saveTools();
    toolsBar.showStatus (mixTools.monoFold ? "Mono fold: spheres move back by what they lose in mono"
                                           : juce::String ("Mono fold off"));
}

//==============================================================================
// Targets
void MasterView::setTargetFromCurrent (const stage::TrackId& id)
{
    const auto* t = findTrack (id, true);

    if (t == nullptr)
        return;

    tools::Target target;
    target.lufs = t->data.displayShortTermLufs > tools::silentDb ? std::round (t->data.displayShortTermLufs * 10.0f) / 10.0f : -20.0f;
    target.pan = std::round (t->data.displayPan * 100.0f) / 100.0f;
    mixTools.targets[id] = target;
    pendingApplies.erase (id);
    saveTools();

    hasHighlight = true;
    highlighted = id;

    // Targets are set in the Top view (a flat pan-vs-level map).
    if (stage.getCameraPreset() != stage::CameraPreset::top)
        chooseCamera (stage::CameraPreset::top);

    toolsBar.showStatus ("Drag the ghost of " + nameOf (*t) + " to where you want it");
}

void MasterView::applyTarget (const stage::TrackId& id)
{
    if (! clock.isLive())
    {
        toolsBar.showStatus ("Go back to LIVE (L) to apply targets: the paused picture is from the past", true);
        return;
    }

    const auto target = mixTools.targets.find (id);
    const auto* live = findLive (id);
    const auto* shown = findTrack (id, true);

    if (target == mixTools.targets.end() || live == nullptr || shown == nullptr)
        return;

    if (live->stale)
    {
        toolsBar.showStatus (nameOf (*live) + " isn't updating, so its target can't be applied", true);
        return;
    }

    const auto check = tools::checkTarget (shown->data.displayShortTermLufs, shown->data.displayPan,
                                           target->second, mixTools.tolerance);

    if (! check.valid)
    {
        toolsBar.showStatus (nameOf (*live) + " has no signal: play the song, then Apply", true);
        return;
    }

    const auto plan = tools::planApply (live->data.volumeDb, live->data.panSetting, check);
    link::LinkReader::sendCommand (*live, plan.volumeDb, plan.panSetting);

    PendingApply p;
    p.appliedMs = link::nowMs();
    p.nextCheckMs = p.appliedMs + tools::nudgeDelayMs;
    pendingApplies[id] = p;

    // Old averages describe the old settings: start this track's Hold again.
    holds.erase (id);

    if (plan.outOfRange)
        toolsBar.showStatus (nameOf (*live) + " needs " + format::volume (plan.wantedVolumeDb)
                               + " dB but its Stu-Stu-Studio Volume stops at " + format::volume (plan.volumeDb) + " dB", true);
    else
        toolsBar.showStatus (nameOf (*live) + ": Volume " + format::volume (plan.volumeDb) + " dB, Pan "
                               + format::pan (plan.panSetting));
}

void MasterView::applyAllTargets()
{
    if (! clock.isLive())
    {
        toolsBar.showStatus ("Go back to LIVE (L) to apply targets: the paused picture is from the past", true);
        return;
    }

    int applied = 0;

    for (const auto& [id, target] : mixTools.targets)
    {
        const auto* t = findLive (id);

        if (t == nullptr || t->stale)
            continue;

        applyTarget (id);
        ++applied;
    }

    if (applied > 1)
        toolsBar.showStatus ("Applied " + juce::String (applied) + " targets (Stu-Stu-Studio Volume / Pan only)");
    else if (applied == 0)
        toolsBar.showStatus ("No connected track has a target yet", true);
}

void MasterView::processPendingApplies (std::uint64_t now)
{
    for (auto it = pendingApplies.begin(); it != pendingApplies.end();)
    {
        auto& p = it->second;
        const auto target = mixTools.targets.find (it->first);
        const auto* t = findLive (it->first);

        if (target == mixTools.targets.end() || t == nullptr)
        {
            it = pendingApplies.erase (it);
            continue;
        }

        // Pan: stereo tracks don't follow the knob one-for-one, so look again and nudge.
        if (now >= p.nextCheckMs && p.nudgesLeft > 0)
        {
            const float off = std::abs (target->second.pan - t->data.displayPan) * 100.0f;

            if (off > mixTools.tolerance.panPoints && ! t->stale)
            {
                link::LinkReader::sendCommand (*t, std::numeric_limits<float>::quiet_NaN(),
                                               tools::nudgePan (t->data.panSetting, t->data.displayPan, target->second.pan));
                --p.nudgesLeft;
                p.nextCheckMs = now + tools::nudgeDelayMs;
            }
            else
            {
                p.nudgesLeft = 0;
            }
        }

        const bool done = p.nudgesLeft == 0 && now - p.appliedMs >= tools::applyingShownMs;
        it = done ? pendingApplies.erase (it) : std::next (it);
    }
}

void MasterView::showTrackMenu (const stage::TrackId* idPtr, juce::Component* near)
{
    enum { setTarget = 1, applyOne, resetTarget, clearTarget, applyAll, clearAll };

    const bool hasTrack = idPtr != nullptr && findTrack (*idPtr, false) != nullptr;
    const stage::TrackId id = idPtr != nullptr ? *idPtr : stage::TrackId {};
    const bool hasTarget = hasTrack && mixTools.targets.count (id) > 0;

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());

    if (hasTrack)
    {
        menu.addSectionHeader (trackName (id));

        if (! hasTarget)
        {
            menu.addItem (setTarget, "Set target   (T)");
        }
        else
        {
            menu.addItem (applyOne, "Apply target");
            menu.addItem (resetTarget, "Move target to where it is now");
            menu.addItem (clearTarget, "Clear target");
        }

        menu.addSeparator();
    }

    menu.addItem (applyAll, "Apply all targets", ! mixTools.targets.empty());
    menu.addItem (clearAll, "Clear all targets", ! mixTools.targets.empty());

    auto options = juce::PopupMenu::Options();
    options = near != nullptr ? options.withTargetComponent (near)
                              : options.withTargetScreenArea (juce::Rectangle<int> (1, 1) + juce::Desktop::getMousePosition());

    juce::Component::SafePointer<MasterView> safe (this);
    menu.showMenuAsync (options, [safe, id] (int result)
    {
        if (safe == nullptr)
            return;

        auto& v = *safe;

        switch (result)
        {
            case setTarget:
            case resetTarget:  v.setTargetFromCurrent (id); break;
            case applyOne:     v.applyTarget (id); break;
            case clearTarget:  v.mixTools.targets.erase (id); v.pendingApplies.erase (id); v.saveTools(); break;
            case applyAll:     v.applyAllTargets(); break;
            case clearAll:     v.mixTools.targets.clear(); v.pendingApplies.clear(); v.saveTools(); break;
            default: break;
        }
    });
}

void MasterView::showTargetsMenu()
{
    enum { setForHighlighted = 1, applyAll, clearAll, levelBase = 100, panBase = 200 };

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addItem (setForHighlighted, "Set target for the highlighted track   (T)", hasHighlight);
    menu.addItem (applyAll, "Apply all targets", ! mixTools.targets.empty());
    menu.addItem (clearAll, "Clear all targets", ! mixTools.targets.empty());
    menu.addSeparator();

    juce::PopupMenu level, pan;

    for (size_t i = 0; i < tools::levelToleranceChoices.size(); ++i)
        level.addItem (juce::PopupMenu::Item (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (tools::levelToleranceChoices[i], 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " dB")
                           .setID (levelBase + (int) i)
                           .setTicked (juce::approximatelyEqual (mixTools.tolerance.db, tools::levelToleranceChoices[i])));

    for (size_t i = 0; i < tools::panToleranceChoices.size(); ++i)
        pan.addItem (juce::PopupMenu::Item (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (juce::roundToInt (tools::panToleranceChoices[i])))
                         .setID (panBase + (int) i)
                         .setTicked (juce::approximatelyEqual (mixTools.tolerance.panPoints, tools::panToleranceChoices[i])));

    menu.addSubMenu ("Level tolerance (green within)", level);
    menu.addSubMenu ("Pan tolerance (green within)", pan);
    menu.addSeparator();
    menu.addItem (juce::PopupMenu::Item ("Right-click a sphere (Top view) or a row in the list to set a target, "
                                         "then drag its ghost. Apply changes only Stu-Stu-Studio's own Volume / Pan.")
                      .setEnabled (false));

    juce::Component::SafePointer<MasterView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsBar.getTargetsButton()), [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& v = *safe;

        if (result == setForHighlighted && v.hasHighlight)  v.setTargetFromCurrent (v.highlighted);
        if (result == applyAll)                             v.applyAllTargets();
        if (result == clearAll)                             { v.mixTools.targets.clear(); v.pendingApplies.clear(); }

        if (result >= levelBase && result < levelBase + (int) tools::levelToleranceChoices.size())
            v.mixTools.tolerance.db = tools::levelToleranceChoices[(size_t) (result - levelBase)];

        if (result >= panBase && result < panBase + (int) tools::panToleranceChoices.size())
            v.mixTools.tolerance.panPoints = tools::panToleranceChoices[(size_t) (result - panBase)];

        v.saveTools();
    });
}

//==============================================================================
// Snapshots
void MasterView::askForSnapshotName()
{
    if ((int) mixTools.snapshots.size() >= tools::maxSnapshots)
    {
        toolsBar.showStatus ("You have " + juce::String (tools::maxSnapshots) + " snapshots: delete one first (Snapshots menu)", true);
        return;
    }

    juce::Component::SafePointer<MasterView> safe (this);
    toolsBar.askForName ("Snapshot name:", tools::uniqueSnapshotName (mixTools, {}), [safe] (const juce::String& name)
    {
        if (safe != nullptr)
            safe->saveSnapshot (name);
    });
}

void MasterView::saveSnapshot (const juce::String& wanted)
{
    if ((int) mixTools.snapshots.size() >= tools::maxSnapshots)
        return;

    tools::Snapshot snap;
    snap.name = tools::uniqueSnapshotName (mixTools, wanted);

    for (const auto& t : shownTracks)
    {
        if (! isActive (t))
            continue;

        tools::SnapshotTrack st;
        st.id = stage::toTrackId (t.data.id);
        st.name = nameOf (t);
        st.colourARGB = t.data.colourARGB;
        st.lufs = t.data.displayShortTermLufs;
        st.pan = t.data.displayPan;
        st.width = t.data.displayWidth;
        st.levelDb = std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);
        st.peakDb = std::max (t.data.peakHoldDb[0], t.data.peakHoldDb[1]);
        snap.tracks.push_back (st);
    }

    toolsBar.showStatus ("Saved snapshot \"" + snap.name + "\" (" + juce::String ((int) snap.tracks.size()) + " tracks)");
    mixTools.snapshots.push_back (std::move (snap));
    saveTools();
}

void MasterView::showSnapshotMenu()
{
    enum { saveNew = 1, hideGhosts = 2, showBase = 100, renameBase = 200, deleteBase = 300, overwriteBase = 400 };

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addItem (saveNew, "Save the current layout...   (S)", (int) mixTools.snapshots.size() < tools::maxSnapshots);
    menu.addItem (hideGhosts, "Hide ghosts", mixTools.overlay.isNotEmpty());

    if (! mixTools.snapshots.empty())
    {
        menu.addSectionHeader ("Show as ghost outlines");

        for (int i = 0; i < (int) mixTools.snapshots.size(); ++i)
        {
            const auto& snap = mixTools.snapshots[(size_t) i];
            menu.addItem (juce::PopupMenu::Item (snap.name).setID (showBase + i).setTicked (snap.name == mixTools.overlay));
        }

        menu.addSeparator();
        juce::PopupMenu rename, remove, overwrite;

        for (int i = 0; i < (int) mixTools.snapshots.size(); ++i)
        {
            rename.addItem (renameBase + i, mixTools.snapshots[(size_t) i].name);
            overwrite.addItem (overwriteBase + i, mixTools.snapshots[(size_t) i].name);
            remove.addItem (deleteBase + i, mixTools.snapshots[(size_t) i].name);
        }

        menu.addSubMenu ("Rename", rename);
        menu.addSubMenu ("Update with the current layout", overwrite);
        menu.addSubMenu ("Delete", remove);
    }

    juce::Component::SafePointer<MasterView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsBar.getSnapshotButton()), [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& v = *safe;
        auto& list = v.mixTools.snapshots;
        const auto indexFor = [&] (int base) { return result - base; };
        const auto valid = [&] (int i) { return i >= 0 && i < (int) list.size(); };

        if (result == saveNew)
        {
            v.askForSnapshotName();
            return;
        }

        if (result == hideGhosts)
            v.mixTools.overlay.clear();

        if (result >= showBase && result < renameBase && valid (indexFor (showBase)))
        {
            const auto& name = list[(size_t) indexFor (showBase)].name;
            v.mixTools.overlay = v.mixTools.overlay == name ? juce::String() : name;
        }

        if (result >= renameBase && result < deleteBase && valid (indexFor (renameBase)))
        {
            const auto oldName = list[(size_t) indexFor (renameBase)].name;
            juce::Component::SafePointer<MasterView> inner (&v);
            v.toolsBar.askForName ("Rename \"" + oldName + "\" to:", oldName, [inner, oldName] (const juce::String& wanted)
            {
                if (inner == nullptr)
                    return;

                auto& mt = inner->mixTools;
                const auto trimmed = wanted.trim().substring (0, tools::maxSnapshotNameLength).trim();

                if (trimmed.isEmpty() || trimmed == oldName)
                    return;

                const auto newName = tools::uniqueSnapshotName (mt, trimmed);

                for (auto& snap : mt.snapshots)
                    if (snap.name == oldName)
                        snap.name = newName;

                if (mt.overlay == oldName)
                    mt.overlay = newName;

                inner->saveTools();
            });
            return;
        }

        if (result >= deleteBase && result < overwriteBase && valid (indexFor (deleteBase)))
        {
            const auto name = list[(size_t) indexFor (deleteBase)].name;
            list.erase (list.begin() + indexFor (deleteBase));

            if (v.mixTools.overlay == name)
                v.mixTools.overlay.clear();

            v.toolsBar.showStatus ("Deleted snapshot \"" + name + "\"");
        }

        if (result >= overwriteBase && valid (indexFor (overwriteBase)))
        {
            const int index = indexFor (overwriteBase);
            const auto name = list[(size_t) index].name;
            list.erase (list.begin() + index);
            v.saveSnapshot (name);

            // Keep its place in the list.
            auto updated = std::move (list.back());
            list.pop_back();
            list.insert (list.begin() + index, std::move (updated));
        }

        v.saveTools();
    });
}

//==============================================================================
void MasterView::chooseCamera (stage::CameraPreset preset)
{
    stage.setCameraPreset (preset, true);
    stageState.camera = preset;
    saveStageState();
}

bool MasterView::handleShortcut (tools::Shortcut shortcut)
{
    using tools::Shortcut;

    switch (shortcut)
    {
        case Shortcut::cameraFront: chooseCamera (stage::CameraPreset::front); return true;
        case Shortcut::cameraTop:   chooseCamera (stage::CameraPreset::top);   return true;
        case Shortcut::cameraFree:  chooseCamera (stage::CameraPreset::free);  return true;
        case Shortcut::hold:        toggleHold(); return true;
        case Shortcut::monoFold:    toggleMono(); return true;
        case Shortcut::snapshot:    askForSnapshotName(); return true;

        case Shortcut::setTarget:
        {
            stage::TrackId id {};

            if (stage.getHoveredTrack (id) || (hasHighlight && findTrack (highlighted, false) != nullptr))
            {
                if (! stage.getHoveredTrack (id))
                    id = highlighted;

                setTargetFromCurrent (id);
            }
            else
            {
                toolsBar.showStatus ("Click a track (or point at it), then press T", true);
            }

            return true;
        }

        case Shortcut::pause:   togglePause(); return true;

        case Shortcut::live:
            if (clock.isLive())
                toolsBar.showStatus ("Already live");
            else
                goLive();
            return true;

        case Shortcut::slower:
            if (clock.isLive())
            {
                pauseDisplay();
                playReplay (1);
            }
            else
            {
                playReplay (clock.state == history::ReplayState::playing ? clock.speedIndex + 1 : clock.speedIndex);
            }
            return true;

        case Shortcut::faster:
            if (clock.isLive())
                toolsBar.showStatus ("Already live (real time)");
            else
                playReplay (clock.state == history::ReplayState::playing ? clock.speedIndex - 1 : clock.speedIndex);
            return true;

        case Shortcut::fitToScreen:   // fit, help and screenshot: handled by the editor
        case Shortcut::help:
        case Shortcut::screenshot:
        case Shortcut::none:
        default:
            return false;
    }
}

//==============================================================================
// Pause and slow motion. Only what is SHOWN goes back in time: the audio passes through
// untouched, measuring and recording carry on, and the DAW's transport is never touched.
//==============================================================================
void MasterView::pauseDisplay()
{
    if (! clock.isLive())
        return;

    // Freeze exactly the picture on screen: the values just shown, and the stage's own memory
    // (clip rings, trails) at that moment.
    clock.pause ((double) lastLiveMs);
    replayModel = model;
    replayNeedsRead = false;
    updateToolsBar();
    resized();
    toolsBar.showStatus ("Paused - the music keeps playing. Drag the timeline, or play it slowly; LIVE (L) returns");
}

void MasterView::goLive()
{
    if (clock.isLive())
        return;

    clock.goLive();
    replayNeedsRead = false;
    updateToolsBar();
    resized();
    toolsBar.showStatus ("Live");
}

void MasterView::togglePause()
{
    if (clock.isLive())
        pauseDisplay();
    else if (clock.state == history::ReplayState::playing)
        clock.state = history::ReplayState::paused;   // stop the replay on the moment shown
    else
        goLive();

    updateToolsBar();
}

void MasterView::playReplay (int speedIndex)
{
    if (clock.isLive())
        pauseDisplay();

    clock.play (speedIndex);
    replayNeedsRead = true;
    updateToolsBar();
    toolsBar.showStatus ("Replay at " + juce::String (clock.speed(), clock.speed() < 0.2f ? 1 : 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".")
                         + "x speed ([ slower, ] faster, L live)");
}

void MasterView::seekReplay (double timeMs)
{
    if (clock.isLive())
        pauseDisplay();

    const auto& recording = processor.getHistory();
    clock.seek (timeMs, (double) recording.getOldestTimeMs(), (double) recording.getNewestTimeMs());
    replayModel.reset();   // another moment: its clip rings and trails start afresh
    replayNeedsRead = true;
    updateToolsBar();
}

void MasterView::updateReplay (std::uint64_t now)
{
    const auto& recording = processor.getHistory();

    if (recording.isEmpty())
        return;

    const double realMs = lastRefreshMs > 0 ? (double) (now - lastRefreshMs) : 0.0;

    if (clock.advance (realMs, (double) recording.getOldestTimeMs(), (double) recording.getNewestTimeMs()))
    {
        // The replay caught up with the present.
        updateToolsBar();
        resized();
        toolsBar.showStatus ("The replay reached now: live again");
        return;
    }

    if (clock.state == history::ReplayState::playing || replayNeedsRead)
    {
        if (recording.readAt (clock.positionMs, tracks, shownTracks, displayMeters, displayPlayhead))
            displayHeld = recording.getFrame (recording.findFrame (clock.positionMs)).held;

        replayNeedsRead = false;
    }
}

void MasterView::followTransport (const history::Playhead& playhead)
{
    // "Freeze when the DAW stops": keep the last moment on screen, go live again on play.
    const bool playing = playhead.valid && playhead.playing;

    if (processor.getReplaySettings().freezeOnStop)
    {
        if (clock.isLive() && transportWasPlaying && ! playing)
        {
            pauseDisplay();
            clock.autoPaused = true;
            toolsBar.showStatus ("The DAW stopped: the last moment stays on screen (it goes live again when you play)");
        }
        else if (clock.autoPaused && clock.state == history::ReplayState::paused && playing)
        {
            goLive();
        }
    }

    transportWasPlaying = playing;
}

juce::String MasterView::replayText (bool forBadge) const
{
    if (clock.isLive())
        return {};

    const auto& recording = processor.getHistory();
    const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    juce::StringArray parts;

    if (forBadge)
        parts.add (clock.state == history::ReplayState::playing
                     ? "REPLAY " + juce::String (clock.speed(), 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "x"
                     : juce::String ("PAUSED"));

    if (displayPlayhead.valid && displayPlayhead.hasBars)
        parts.add ("Bar " + juce::String (displayPlayhead.bar) + " beat " + juce::String ((int) std::floor (displayPlayhead.beat)));

    if (! forBadge && displayPlayhead.valid)
    {
        const int tenths = juce::roundToInt (juce::jmax (0.0, displayPlayhead.seconds) * 10.0);
        parts.add ("DAW time " + juce::String (tenths / 600) + ":" + juce::String ((tenths / 10) % 60).paddedLeft ('0', 2)
                   + "." + juce::String (tenths % 10));
    }

    if (! recording.isEmpty())
        parts.add (history::describeAgo (juce::jmax (0.0, (double) recording.getNewestTimeMs() - clock.positionMs)));

    return parts.joinIntoString (dot);
}

bool MasterView::getShownMasterReadings (MeterValues& m, juce::String& note)
{
    m = displayMeters;
    note = replayText (true);
    return true;
}
}
