#include "MasterView.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
MasterView::MasterView (StuProcessor& p) : processor (p)
{
    tracks.reserve (2 * link::slotsPerChannel);
    addAndMakeVisible (trackList);

    integrated.setTooltip ("Loudness of the whole mix since the start (or since you clicked here). Click to reset.");
    integrated.onClick = [this] { processor.resetIntegratedLoudness(); };
    peak.setTooltip ("Highest sample level of the mix. Click to clear the CLIP mark.");
    peak.onClick = [this] { processor.resetPeaksAndClip(); };
    shortTerm.setTooltip ("Loudness of the last 3 seconds (EBU R128).");
    momentary.setTooltip ("Loudness of the last 0.4 seconds.");
    width.setTooltip ("Stereo width of the mix: 0% = mono, 100% = fully wide.");
    correlation.setTooltip ("+1 = left and right identical (mono), 0 = unrelated, -1 = opposite (phase problems).");

    for (auto* r : { &shortTerm, &momentary, &integrated, &peak, &width, &correlation })
        addAndMakeVisible (*r);

    refresh();
    startTimerHz (link::publishRateHz);
}

MasterView::~MasterView()
{
    stopTimer();
}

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
    trackList.setTracks (tracks, now);

    // Full-mix readouts (only when there is a new measurement).
    const auto& meters = processor.getMeters();

    if (meters.getSequence() != lastMeterSequence)
    {
        const auto m = meters.read();
        lastMeterSequence = m.sequence;
        shortTerm.setValue (format::loudness (m.displayShortTermLufs), "LUFS", Colours::text);
        momentary.setValue (format::loudness (m.displayMomentaryLufs), "LUFS", Colours::text);
        integrated.setValue (format::loudness (m.integratedLufs), "LUFS", Colours::text);
        peak.setValue (format::decibels (juce::jmax (m.peakHoldDb[0], m.peakHoldDb[1])), "dBFS",
                       m.clipped ? Colours::clip : Colours::text, m.clipped ? "CLIP" : "");
        width.setValue (format::percent (m.displayWidth), "%", Colours::text);
        correlation.setValue (juce::String (m.displayCorrelation, 2), {}, Colours::text);
    }

    // Connection summary.
    int sameProcess = 0, shared = 0, inactive = 0;

    for (const auto& t : tracks)
    {
        (t.route == link::Route::sameProcess ? sameProcess : shared)++;

        if (t.stale || (t.data.flags & (link::flagBypassed | link::flagNoAudio)) != 0)
            ++inactive;
    }

    juce::StringArray lines;
    lines.add ("Channel " + juce::String (ch));
    lines.add (juce::String ((int) tracks.size()) + " track" + (tracks.size() == 1 ? "" : "s") + " connected");
    lines.add ("  " + juce::String (sameProcess) + " in this DAW");
    lines.add ("  " + juce::String (shared) + " via shared memory");

    if (inactive > 0)
        lines.add ("  " + juce::String (inactive) + " greyed out (silent route or bypassed)");

    lines.add (reader.isSharedMemoryAvailable (ch) ? juce::String ("Shared memory: active")
                                                   : "Shared memory: unavailable (" + reader.getSharedMemoryProblem (ch) + ")");

    if (lines != linkLines)
    {
        linkLines = lines;
        repaint (linkArea);
    }
}

//==============================================================================
void MasterView::resized()
{
    auto area = getLocalBounds().reduced (ipx (12.0f));
    const int gap = ipx (12.0f);

    if (area.getWidth() >= area.getHeight() * 1.25f)
    {
        // Wide: track list on the left; full mix and connection on the right.
        auto side = area.removeFromRight (juce::jlimit (ipx (230.0f), ipx (380.0f), juce::roundToInt ((float) area.getWidth() * 0.3f)));
        area.removeFromRight (gap);
        listArea = area;
        mixArea = side.removeFromTop (juce::roundToInt ((float) side.getHeight() * 0.6f));
        side.removeFromTop (gap);
        linkArea = side;
    }
    else
    {
        // Tall: track list on top; full mix and connection side by side underneath.
        auto bottom = area.removeFromBottom (juce::roundToInt ((float) area.getHeight() * 0.36f));
        area.removeFromBottom (gap);
        listArea = area;
        mixArea = bottom.removeFromLeft (juce::roundToInt ((float) bottom.getWidth() * 0.6f));
        bottom.removeFromLeft (gap);
        linkArea = bottom;
    }

    const int titleH = ipx (30.0f);
    trackList.setUiScale (uiScale);
    trackList.setBounds (listArea.reduced (ipx (8.0f), 0).withTrimmedTop (titleH).withTrimmedBottom (ipx (8.0f)));

    // Full-mix readouts: 2 columns x 3 rows.
    auto grid = mixArea.reduced (ipx (10.0f)).withTrimmedTop (titleH - ipx (10.0f));
    Readout* readouts[] = { &shortTerm, &momentary, &integrated, &peak, &width, &correlation };
    const int cellGap = juce::jmax (3, ipx (6.0f));
    const int cellW = (grid.getWidth() - cellGap) / 2;
    const int cellH = juce::jmin (ipx (58.0f), (grid.getHeight() - 2 * cellGap) / 3);

    for (int i = 0; i < 6; ++i)
    {
        readouts[i]->setUiScale (uiScale);
        readouts[i]->setBounds (grid.getX() + (i % 2) * (cellW + cellGap), grid.getY() + (i / 2) * (cellH + cellGap), cellW, cellH);
    }
}

void MasterView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) const
{
    auto area = r.toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (area, px (10.0f));
    g.setColour (Colours::panelOutline);
    g.drawRoundedRectangle (area, px (10.0f), juce::jmax (1.0f, uiScale));

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f), true));
    g.drawText (title.toUpperCase(), area.reduced (px (12.0f), px (8.0f)).removeFromTop (px (16.0f)),
                juce::Justification::centredLeft);
}

void MasterView::paint (juce::Graphics& g)
{
    drawPanel (g, listArea, "Connected tracks   (3D view coming next)");
    drawPanel (g, mixArea, "Full mix");
    drawPanel (g, linkArea, "Connection");

    auto text = linkArea.reduced (ipx (12.0f)).withTrimmedTop (ipx (22.0f));
    const int lineH = juce::jmin (ipx (19.0f), text.getHeight() / juce::jmax (1, linkLines.size()));

    for (int i = 0; i < linkLines.size(); ++i)
    {
        g.setColour (i == 0 ? Colours::accent : Colours::text);
        g.setFont (Theme::font ((float) lineH * 0.7f, i == 0));
        g.drawFittedText (linkLines[i], text.removeFromTop (lineH), juce::Justification::centredLeft, 1, 0.8f);
    }
}
}
