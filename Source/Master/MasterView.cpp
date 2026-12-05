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
    contributions.reserve (2 * link::slotsPerChannel);
    stageState = processor.getStageState();

    addAndMakeVisible (stage);
    addAndMakeVisible (trackList);
    addAndMakeVisible (strip);
    addAndMakeVisible (*panelToggle);

    panelToggle->setTooltip ("Show or hide the track list");
    panelToggle->setMouseCursor (juce::MouseCursor::PointingHandCursor);
    panelToggle->onClick = [this] { toggleSidePanel(); };

    // 3D stage: camera presets and options.
    stage.setCameraPreset (stageState.camera, false);
    stage.setOptions (stageState.depth, stageState.trails, showFps);
    stage.onCameraPresetChosen = [this] (stage::CameraPreset preset) { stageState.camera = preset; saveStageState(); };
    stage.onTrailsToggled = [this] { stageState.trails = ! stageState.trails; saveStageState(); };
    stage.onDepthModeToggled = [this]
    {
        stageState.depth = stageState.depth == stage::DepthMode::relative ? stage::DepthMode::absolute : stage::DepthMode::relative;
        saveStageState();
    };
    stage.onFpsToggled = [this] { showFps = ! showFps; stage.setOptions (stageState.depth, stageState.trails, showFps); };
    stage.onTrackClicked = [this] (const stage::TrackId* id)
    {
        if (id != nullptr)
            toggleHighlight (*id);
        else
            hasHighlight = false;
    };

    // Side panel.
    trackList.onRowClicked = [this] (const stage::TrackId& id) { toggleHighlight (id); };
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
    stage.setOptions (stageState.depth, stageState.trails, showFps);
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

    reader.collect (ch, now, tracks);
    const auto m = processor.getMeters().read();
    updateCoverage (m);

    // Side panel.
    trackList.setTracks (tracks, now);
    trackList.setHidden (stageState.hidden);
    trackList.setHighlight (hasHighlight, highlighted);

    // 3D stage.
    stage::StageSettings settings;
    settings.depthMode = stageState.depth;
    settings.trails = stageState.trails;
    settings.hidden = stageState.hidden;
    settings.hasHighlight = hasHighlight;
    settings.highlighted = highlighted;
    model.update (tracks, now, settings);

    mix::Coverage shown = coverage;
    shown.unaccounted = smoothedUnaccounted;
    model.setBanner (mix::shouldWarnAboutCoverage (shown)
                       ? "About " + juce::String (juce::roundToInt (smoothedUnaccounted * 100.0f))
                           + "% of your mix comes from tracks without Stu-Stu-Studio (approximate)"
                       : juce::String());
    stage.setSnapshot (model.getSnapshot());

    // Master panel.
    strip.update (m, coverage, smoothedUnaccounted);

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
        inner.removeFromTop (ipx (24.0f));                       // title
        footerArea = inner.removeFromBottom (ipx (38.0f));
        trackList.setUiScale (s);
        trackList.setBounds (inner);
        trackList.setVisible (true);
    }
    else
    {
        sideArea = {};
        trackList.setVisible (false);
    }

    panelToggle->setBounds (area.removeFromRight (juce::jmax (10, ipx (14.0f))));
    panelToggle->repaint();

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

    auto title = sideArea.reduced (ipx (10.0f), ipx (6.0f)).removeFromTop (ipx (22.0f));
    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f), true));
    g.drawText ("TRACKS  (" + juce::String ((int) tracks.size()) + ")", title, juce::Justification::centredLeft, false);
    g.setFont (Theme::font (px (10.5f)));
    g.drawText ("click a row to highlight", title, juce::Justification::centredRight, false);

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
