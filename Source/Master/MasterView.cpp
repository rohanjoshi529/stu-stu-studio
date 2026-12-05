#include "MasterView.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
namespace
{
    juce::String signedDb (float v)
    {
        return (v >= 0.05f ? "+" : "") + juce::String (v, 1);
    }

    /** "C" / "L 1.2" / "R 0.8" from a right-minus-left balance in dB. */
    juce::String balanceText (float balanceDb)
    {
        if (std::abs (balanceDb) < 0.05f)
            return "C";

        return (balanceDb < 0.0f ? "L " : "R ") + juce::String (std::abs (balanceDb), 1);
    }
}

//==============================================================================
MasterView::MasterView (StuProcessor& p) : processor (p)
{
    tracks.reserve (2 * link::slotsPerChannel);
    contributions.reserve (2 * link::slotsPerChannel);
    addAndMakeVisible (trackList);

    integrated.setTooltip ("Loudness of the whole mix since the start (or since Reset), in LUFS (EBU R128). "
                           "This is the number streaming services compare with their target.");
    shortTerm.setTooltip ("Loudness of the last 3 seconds.");
    momentary.setTooltip ("Loudness of the last 0.4 seconds.");
    range.setTooltip ("Loudness range (LRA, EBU Tech 3342) since Reset: how much the loudness varies "
                      "between quiet and loud parts. Small = compressed / even, large = dynamic.");
    truePeak.setTooltip ("Highest true peak since Reset, in dBTP (4x oversampled per ITU-R BS.1770). "
                         "Catches peaks between samples that a normal peak meter misses.");
    balance.setTooltip ("Overall left/right balance of the last 3 seconds: how many dB louder one side is. "
                        "C = even.");
    correlation.setTooltip ("+1 = left and right identical (mono), 0 = unrelated, -1 = opposite (phase problems).");
    width.setTooltip ("Stereo width of the mix: 0% = mono, 100% = fully wide.");

    // Clicking the integrated or true-peak readout resets too (like the Reset button).
    const auto resetAll = [this]
    {
        processor.resetIntegratedLoudness();   // integrated, loudness range, true-peak max
        processor.resetPeaksAndClip();
    };

    integrated.onClick = resetAll;
    truePeak.onClick = resetAll;

    for (auto* r : { &integrated, &shortTerm, &momentary, &range, &truePeak, &balance, &correlation, &width })
        addAndMakeVisible (*r);

    resetButton.setTooltip ("Start measuring again: integrated loudness, loudness range and true-peak maximum.");
    resetButton.onClick = resetAll;
    addAndMakeVisible (resetButton);

    // Target controls.
    for (int i = 0; i < mix::numTargetPresets; ++i)
    {
        const auto preset = mix::presetFromIndex (i);
        juce::String text = mix::presetName (preset);

        if (preset != mix::TargetPreset::custom)
            text << "  (" << juce::String (mix::presetLufs (preset, 0.0f), 0) << " LUFS)";

        targetBox.addItem (text, i + 1);
    }

    targetBox.setTooltip ("Loudness target: Streaming -14 LUFS (Spotify, YouTube, Tidal...), Apple Music -16, "
                          "Loud / Club -9, or your own (Custom). Each has its own true-peak ceiling.");
    targetBox.onChange = [this]
    {
        if (const int id = targetBox.getSelectedId(); id > 0)
            processor.setTargetPreset (mix::presetFromIndex (id - 1));

        refreshTargetControls();
    };
    addAndMakeVisible (targetBox);

    setUpBarSlider (targetSlider);
    targetSlider.setRange (mix::minTargetLufs, mix::maxTargetLufs, 0.5);
    targetSlider.textFromValueFunction = [] (double v) { return "Target " + juce::String (v, 1) + " LUFS"; };
    targetSlider.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-.0123456789").getDoubleValue(); };
    targetSlider.setDoubleClickReturnValue (true, mix::defaultCustomLufs);
    targetSlider.setTooltip ("Target loudness in LUFS. Drag to change (Custom target only). Double-click to reset.");
    targetSlider.onValueChange = [this] { processor.setCustomTargetLufs ((float) targetSlider.getValue()); };
    addAndMakeVisible (targetSlider);

    setUpBarSlider (ceilingSlider);
    ceilingSlider.setRange (mix::minCeilingDbtp, mix::maxCeilingDbtp, 0.1);
    ceilingSlider.textFromValueFunction = [] (double v) { return "Ceiling " + juce::String (v, 1) + " dBTP"; };
    ceilingSlider.valueFromTextFunction = targetSlider.valueFromTextFunction;
    ceilingSlider.setDoubleClickReturnValue (true, mix::defaultCeilingDbtp);
    ceilingSlider.setTooltip ("Highest true peak allowed for this target, in dBTP (default -1.0). "
                              "Drag to change. Double-click to reset.");
    ceilingSlider.onValueChange = [this] { processor.setCeilingDbtp ((float) ceilingSlider.getValue()); };
    addAndMakeVisible (ceilingSlider);

    refreshTargetControls();
    refresh();
    startTimerHz (link::publishRateHz);
}

MasterView::~MasterView()
{
    stopTimer();
}

void MasterView::setUpBarSlider (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setTextBoxStyle (juce::Slider::TextBoxAbove, false, 0, 0);
    s.setColour (juce::Slider::trackColourId, Colours::accent.withAlpha (0.28f));
    s.setColour (juce::Slider::backgroundColourId, Colours::background);
    s.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    s.setColour (juce::Slider::textBoxOutlineColourId, Colours::panelOutline);
    s.setVelocityBasedMode (false);
}

void MasterView::timerCallback()
{
    if (isShowing())   // hosts that hide the window instead of closing it: no work
        refresh();
}

//==============================================================================
void MasterView::refreshTargetControls()
{
    // Follow the processor (e.g. after the DAW restored a saved project), unless the
    // user is in the middle of changing something.
    const auto preset = processor.getTargetPreset();
    const bool custom = preset == mix::TargetPreset::custom;

    if (targetBox.getSelectedId() != (int) preset + 1 && ! targetBox.isPopupActive())
        targetBox.setSelectedId ((int) preset + 1, juce::dontSendNotification);

    if (! targetSlider.isMouseButtonDown())
        targetSlider.setValue (processor.getTargetLufs(), juce::dontSendNotification);

    if (targetSlider.isEnabled() != custom)
        targetSlider.setEnabled (custom);

    targetSlider.setAlpha (custom ? 1.0f : 0.6f);

    if (! ceilingSlider.isMouseButtonDown())
        ceilingSlider.setValue (processor.getCeilingDbtp(), juce::dontSendNotification);
}

void MasterView::refresh()
{
    const auto now = link::nowMs();
    const int ch = processor.getChannel();
    auto& reader = processor.getLinkReader();

    reader.collect (ch, now, tracks);
    trackList.setTracks (tracks, now);
    refreshTargetControls();

    const auto m = processor.getMeters().read();

    refreshMeters (m);   // readouts only repaint when their text changes
    updateTargetLines (m);
    updateCoverage (m);
}

void MasterView::refreshMeters (const MeterValues& m)
{    const auto target = mix::checkTarget (m.integratedLufs, m.truePeakMaxDb,
                                          processor.getTargetLufs(), processor.getCeilingDbtp());

    integrated.setValue (format::loudness (m.integratedLufs), "LUFS",
                         ! target.hasLoudness ? Colours::text : (target.onTarget ? Colours::accent : Colours::accent2));
    shortTerm.setValue (format::loudness (m.displayShortTermLufs), "LUFS", Colours::text);
    momentary.setValue (format::loudness (m.displayMomentaryLufs), "LUFS", Colours::text);
    range.setValue (juce::String (m.loudnessRange, 1), "LU", Colours::text);
    truePeak.setValue (format::decibels (m.truePeakMaxDb), "dBTP",
                       target.overCeiling ? Colours::clip : Colours::text, target.overCeiling ? "OVER" : "");
    balance.setValue (balanceText (m.displayBalanceDb), std::abs (m.displayBalanceDb) < 0.05f ? juce::String() : juce::String ("dB"),
                      Colours::text);
    correlation.setValue (juce::String (m.displayCorrelation, 2), {}, Colours::text);
    width.setValue (format::percent (m.displayWidth), "%", Colours::text);
}

void MasterView::updateTargetLines (const MeterValues& m)
{
    const float targetLufs = processor.getTargetLufs();
    const float ceiling = processor.getCeilingDbtp();
    const auto s = mix::checkTarget (m.integratedLufs, m.truePeakMaxDb, targetLufs, ceiling);

    std::vector<Line> lines;

    if (! s.hasLoudness)
        lines.push_back ({ "Loudness: waiting for audio", Colours::textDim });
    else if (s.onTarget)
        lines.push_back ({ "Loudness on target (" + signedDb (s.loudnessOffLu) + " LU)", Colours::accent, true });
    else if (s.loudnessOffLu > 0.0f)
        lines.push_back ({ juce::String (s.loudnessOffLu, 1) + " LU too loud: turn down about "
                             + juce::String (s.loudnessOffLu, 1) + " dB", Colours::accent2, true });
    else
        lines.push_back ({ juce::String (-s.loudnessOffLu, 1) + " LU too quiet: turn up about "
                             + juce::String (-s.loudnessOffLu, 1) + " dB", Colours::accent2, true });

    if (! s.hasTruePeak)
        lines.push_back ({ "True peak: waiting for audio", Colours::textDim });
    else if (s.overCeiling)
        lines.push_back ({ "True peak " + juce::String (s.truePeakOverDb, 1) + " dB over the "
                             + juce::String (ceiling, 1) + " dBTP ceiling", Colours::clip, true });
    else
        lines.push_back ({ "True peak " + juce::String (-s.truePeakOverDb, 1) + " dB below the ceiling", Colours::accent });

    lines.push_back ({ "Measured since Reset. Integrated vs " + juce::String (targetLufs, 1) + " LUFS.", Colours::textDim });

    if (lines != targetLines)
    {
        targetLines = std::move (lines);
        repaint (targetArea);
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

    const auto coverage = mix::computeCoverage (m.shortTermLufs, contributions.begin(), contributions.end());

    // Smooth over about a second so the number doesn't flicker.
    if (coverage.valid)
    {
        smoothedUnaccounted = coverageWasValid ? smoothedUnaccounted + 0.04f * (coverage.unaccounted - smoothedUnaccounted)
                                               : coverage.unaccounted;
    }

    coverageWasValid = coverage.valid;

    std::vector<Line> lines;

    if (! coverage.valid)
    {
        lines.push_back ({ "Coverage check: waiting for audio on the master", Colours::textDim });
    }
    else
    {
        mix::Coverage shown = coverage;
        shown.unaccounted = smoothedUnaccounted;
        const int percent = juce::roundToInt (smoothedUnaccounted * 100.0f);

        if (mix::shouldWarnAboutCoverage (shown))
            lines.push_back ({ "About " + juce::String (percent) + "% of your mix comes from tracks without Stu-Stu-Studio",
                               Colours::accent2, true });
        else
            lines.push_back ({ "Coverage OK: the connected tracks explain about "
                                 + juce::String (100 - percent) + "% of the mix", Colours::accent, true });
    }

    lines.push_back ({ "Approximate: shared sounds, phase and master effects shift it. Buses are left out.",
                       Colours::textDim });

    // Connection summary.
    int sameProcess = 0, shared = 0, inactive = 0, buses = 0;

    for (const auto& t : tracks)
    {
        (t.route == link::Route::sameProcess ? sameProcess : shared)++;

        if (t.stale || (t.data.flags & (link::flagBypassed | link::flagNoAudio)) != 0)
            ++inactive;

        if ((t.data.flags & link::flagBus) != 0)
            ++buses;
    }

    const int ch = processor.getChannel();
    auto& reader = processor.getLinkReader();
    juce::String summary;
    summary << "Channel " << ch << ": " << (int) tracks.size() << " track" << (tracks.size() == 1 ? "" : "s");

    if (buses > 0)
        summary << " (" << buses << " bus" << (buses == 1 ? "" : "es") << ")";

    lines.push_back ({ summary, Colours::text, true });
    lines.push_back ({ juce::String (sameProcess) + " in this DAW, " + juce::String (shared) + " via shared memory"
                         + (inactive > 0 ? ", " + juce::String (inactive) + " greyed out" : juce::String()),
                       Colours::text });
    lines.push_back ({ reader.isSharedMemoryAvailable (ch) ? juce::String ("Shared memory: active")
                                                           : "Shared memory: unavailable (" + reader.getSharedMemoryProblem (ch) + ")",
                       Colours::textDim });

    if (lines != linkLines)
    {
        linkLines = std::move (lines);
        repaint (linkArea);
    }
}

//==============================================================================
void MasterView::resized()
{
    auto area = getLocalBounds().reduced (ipx (12.0f));
    const int gap = ipx (10.0f);
    const int titleH = ipx (28.0f);

    // How tall each side panel needs to be for its content (at the current UI scale).
    const auto mixHeight = [&] (int rows, float cellH) { return titleH + rows * ipx (cellH) + (rows - 1) * ipx (5.0f) + ipx (14.0f); };
    const int targetNeeded = titleH + 2 * ipx (28.0f) + ipx (10.0f) + 3 * ipx (20.0f) + ipx (14.0f);
    const int linkNeeded   = titleH + 5 * ipx (19.0f) + ipx (14.0f);

    if (area.getWidth() >= area.getHeight() * 1.25f)
    {
        // Wide: track list on the left; full mix, target (and coverage, if there's room) on the right.
        auto side = area.removeFromRight (juce::jlimit (ipx (270.0f), ipx (460.0f), juce::roundToInt ((float) area.getWidth() * 0.4f)));
        area.removeFromRight (gap);

        if (side.getHeight() >= mixHeight (4, 62.0f) + targetNeeded + linkNeeded + 2 * gap)
        {
            const int spare = side.getHeight() - (targetNeeded + linkNeeded + 2 * gap);
            mixArea = side.removeFromTop (juce::jmin (spare, mixHeight (4, 76.0f)));
            side.removeFromTop (gap);
            linkArea = side.removeFromBottom (linkNeeded);
            side.removeFromBottom (gap);
            targetArea = side;
            listArea = area;
        }
        else
        {
            linkArea = area.removeFromBottom (juce::jlimit (ipx (96.0f), linkNeeded, area.getHeight() / 3));
            area.removeFromBottom (gap);
            listArea = area;
            mixArea = side.removeFromTop (juce::jmax (juce::roundToInt ((float) side.getHeight() * 0.56f),
                                                      side.getHeight() - targetNeeded - gap));
            side.removeFromTop (gap);
            targetArea = side;
        }
    }
    else
    {
        // Tall: track list on top; full mix on the left underneath, target and coverage on the right.
        const int bottomNeeded = juce::jmax (mixHeight (4, 62.0f), targetNeeded + gap + linkNeeded);
        auto bottom = area.removeFromBottom (juce::jmin (bottomNeeded, juce::roundToInt ((float) area.getHeight() * 0.6f)));
        area.removeFromBottom (gap);
        listArea = area;
        mixArea = bottom.removeFromLeft ((bottom.getWidth() - gap) / 2);
        bottom.removeFromLeft (gap);
        linkArea = bottom.removeFromBottom (juce::jmin (linkNeeded, bottom.getHeight() / 2));
        bottom.removeFromBottom (gap);
        targetArea = bottom;
    }

    trackList.setUiScale (uiScale);
    trackList.setBounds (listArea.reduced (ipx (8.0f), 0).withTrimmedTop (titleH).withTrimmedBottom (ipx (8.0f)));

    // Reset button in the Full mix title row.
    const auto titleRow = mixArea.reduced (ipx (8.0f), ipx (5.0f)).removeFromTop (titleH - ipx (8.0f));
    resetButton.setBounds (titleRow.withLeft (titleRow.getRight() - ipx (64.0f)));

    layOutReadouts (mixArea.reduced (ipx (8.0f)).withTrimmedTop (titleH - ipx (6.0f)));
    layOutTarget (targetArea.reduced (ipx (10.0f), ipx (8.0f)).withTrimmedTop (titleH - ipx (8.0f)));
    linkTextArea = linkArea.reduced (ipx (12.0f), ipx (8.0f)).withTrimmedTop (titleH - ipx (8.0f));
}

void MasterView::layOutReadouts (juce::Rectangle<int> grid)
{
    Readout* readouts[] = { &integrated, &shortTerm, &momentary, &range, &truePeak, &balance, &correlation, &width };
    const int cellGap = juce::jmax (3, ipx (5.0f));

    // 2 columns x 4 rows or 4 x 2, whichever gives cells closest to a pleasant shape.
    const auto shapeError = [&] (int columns)
    {
        const int rows = 8 / columns;
        const float w = (float) (grid.getWidth() - cellGap * (columns - 1)) / (float) columns;
        const float h = (float) (grid.getHeight() - cellGap * (rows - 1)) / (float) rows;
        return std::abs (std::log ((w / juce::jmax (1.0f, h)) / 2.6f));
    };

    const int columns = shapeError (4) < shapeError (2) ? 4 : 2;
    const int rows = 8 / columns;
    const int cellW = (grid.getWidth() - cellGap * (columns - 1)) / columns;
    const int cellH = juce::jmin (ipx (76.0f), (grid.getHeight() - cellGap * (rows - 1)) / rows);

    for (int i = 0; i < 8; ++i)
    {
        readouts[i]->setUiScale (uiScale);
        readouts[i]->setBounds (grid.getX() + (i % columns) * (cellW + cellGap),
                                grid.getY() + (i / columns) * (cellH + cellGap), cellW, cellH);
    }
}

void MasterView::layOutTarget (juce::Rectangle<int> area)
{
    const int rowH = juce::jlimit (18, ipx (28.0f), area.getHeight() / 4);
    const int gap = juce::jmax (3, ipx (5.0f));

    targetBox.setBounds (area.removeFromTop (rowH));
    area.removeFromTop (gap);

    auto sliders = area.removeFromTop (rowH);
    targetSlider.setBounds (sliders.removeFromLeft ((sliders.getWidth() - gap) / 2));
    sliders.removeFromLeft (gap);
    ceilingSlider.setBounds (sliders);
    area.removeFromTop (gap);

    targetTextArea = area;
}

//==============================================================================
void MasterView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) const
{
    auto area = r.toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (area, px (10.0f));
    g.setColour (Colours::panelOutline);
    g.drawRoundedRectangle (area, px (10.0f), juce::jmax (1.0f, uiScale));

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f), true));
    g.drawText (title.toUpperCase(), area.reduced (px (12.0f), px (7.0f)).removeFromTop (px (16.0f)),
                juce::Justification::centredLeft);
}

void MasterView::drawLines (juce::Graphics& g, juce::Rectangle<int> area, const std::vector<Line>& lines,
                            float maxLineHeight) const
{
    if (lines.empty() || area.isEmpty())
        return;

    const int lineH = juce::jmin (juce::roundToInt (maxLineHeight), area.getHeight() / (int) lines.size());

    for (const auto& line : lines)
    {
        g.setColour (line.colour);
        g.setFont (Theme::font ((float) lineH * 0.68f, line.bold));
        g.drawFittedText (line.text, area.removeFromTop (lineH), juce::Justification::centredLeft, 1, 0.75f);
    }
}

void MasterView::paint (juce::Graphics& g)
{
    drawPanel (g, listArea, "Connected tracks   (3D view coming later)");
    drawPanel (g, mixArea, "Full mix");
    drawPanel (g, targetArea, "Target");
    drawPanel (g, linkArea, "Tracks & coverage");

    drawLines (g, targetTextArea, targetLines, px (20.0f));
    drawLines (g, linkTextArea, linkLines, px (19.0f));
}
}
