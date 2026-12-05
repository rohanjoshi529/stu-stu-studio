#include "ReplayBar.h"
#include "Shared/Theme.h"

namespace stu
{
//==============================================================================
/** The timeline itself: drawn with vectors (a filled loudness curve, bar lines, the cursor). */
struct ReplayBar::Timeline final : public juce::Component, public juce::SettableTooltipClient
{
    std::function<void (double)> onSeek;
    float uiScale = 1.0f;

    // What to draw (prepared in update(); the vectors keep their memory between updates).
    std::vector<float> columns;          // per pixel column: the loudest short-term LUFS (-100 = nothing)
    struct BarMark { float x; int bar; };
    std::vector<BarMark> bars;
    double oldestMs = 0.0, newestMs = 0.0, cursorMs = 0.0;
    bool hasData = false;
    juce::String info;

    Timeline()
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        setTooltip ("The last minutes of your mix (its loudness over time; bar numbers when the DAW sends them). "
                    "Click or drag to show any moment in the 3D view and the numbers. The music keeps playing.");
    }

    juce::Rectangle<float> plotArea() const
    {
        return getLocalBounds().toFloat().reduced (6.0f * uiScale, 3.0f * uiScale);
    }

    double timeAtX (float x) const
    {
        const auto r = plotArea();

        if (! hasData || r.getWidth() <= 1.0f)
            return newestMs;

        const double t = juce::jlimit (0.0, 1.0, (double) ((x - r.getX()) / r.getWidth()));
        return oldestMs + t * (newestMs - oldestMs);
    }

    float xAtTime (double ms) const
    {
        const auto r = plotArea();

        if (newestMs <= oldestMs)
            return r.getRight();

        return r.getX() + r.getWidth() * (float) juce::jlimit (0.0, 1.0, (ms - oldestMs) / (newestMs - oldestMs));
    }

    void prepare (const history::HistoryRecorder& h, double cursorTimeMs)
    {
        const auto r = plotArea();
        const int numColumns = juce::jmax (1, (int) r.getWidth());
        columns.assign ((size_t) numColumns, -100.0f);
        bars.clear();
        hasData = ! h.isEmpty();
        cursorMs = cursorTimeMs;

        if (! hasData)
            return;

        oldestMs = (double) h.getOldestTimeMs();
        newestMs = juce::jmax (oldestMs + 1.0, (double) h.getNewestTimeMs());
        int lastBar = -1;

        for (int i = 0; i < h.getNumFrames(); ++i)
        {
            const auto& f = h.getFrame (i);
            const float x = xAtTime ((double) f.timeMs);
            const int column = juce::jlimit (0, numColumns - 1, (int) (x - r.getX()));
            columns[(size_t) column] = juce::jmax (columns[(size_t) column], f.master.displayShortTermLufs);

            // A new bar starts (only while the DAW plays: bar numbers don't mean much when stopped).
            const bool counting = f.playhead.valid && f.playhead.playing && f.playhead.hasBars;

            if (counting && f.playhead.bar != lastBar)
            {
                if (lastBar >= 0)
                    bars.push_back ({ x, f.playhead.bar });

                lastBar = f.playhead.bar;
            }
            else if (! counting)
            {
                lastBar = -1;
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (Colours::background);
        g.fillRoundedRectangle (bounds, 5.0f * uiScale);
        g.setColour (Colours::panelOutline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f * uiScale, 1.0f);

        const auto r = plotArea();

        if (! hasData)
        {
            g.setColour (Colours::textDim);
            g.setFont (Theme::font (11.0f * uiScale));
            g.drawText ("Nothing recorded yet", r, juce::Justification::centred, false);
            return;
        }

        // Loudness over time: -60 LUFS at the bottom, 0 at the top.
        const float bottom = r.getBottom(), top = r.getY() + r.getHeight() * 0.25f;
        const auto yFor = [&] (float lufs) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, lufs), -60.0f, 0.0f, bottom, top); };

        juce::Path curve;
        curve.startNewSubPath (r.getX(), bottom);

        for (size_t i = 0; i < columns.size(); ++i)
            curve.lineTo (r.getX() + (float) i, columns[i] > -99.0f ? yFor (columns[i]) : bottom);

        curve.lineTo (r.getX() + (float) columns.size(), bottom);
        curve.closeSubPath();
        g.setColour (Colours::accent.withAlpha (0.28f));
        g.fillPath (curve);

        // Bars.
        const auto barFont = Theme::font (10.0f * uiScale);
        g.setFont (barFont);
        float lastLabelRight = -1.0e9f;

        for (const auto& b : bars)
        {
            g.setColour (Colours::textDim.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (b.x, r.getY() + r.getHeight() * 0.3f, juce::jmax (1.0f, uiScale), r.getHeight() * 0.7f));

            const auto text = juce::String (b.bar);
            const float w = juce::GlyphArrangement::getStringWidth (barFont, text) + 4.0f * uiScale;

            if (b.x + 2.0f > lastLabelRight + 4.0f * uiScale && b.x + w < r.getRight())
            {
                g.setColour (Colours::textDim);
                g.drawText (text, juce::Rectangle<float> (b.x + 2.0f * uiScale, bottom - barFont.getHeight(), w, barFont.getHeight()),
                            juce::Justification::centredLeft, false);
                lastLabelRight = b.x + 2.0f * uiScale + w;
            }
        }

        // The moment shown.
        const float cx = xAtTime (cursorMs);
        g.setColour (Colours::accent2);
        g.fillRect (juce::Rectangle<float> (cx - 1.0f * uiScale, r.getY(), 2.0f * uiScale, r.getHeight()));
        juce::Path marker;
        const float m = 5.0f * uiScale;
        marker.addTriangle (cx - m, r.getY(), cx + m, r.getY(), cx, r.getY() + m * 1.2f);
        g.fillPath (marker);

        // What is shown, top left (or top right if the cursor is on the left).
        if (info.isNotEmpty())
        {
            const auto font = Theme::font (11.0f * uiScale, true);
            const float w = juce::jmin (r.getWidth() * 0.6f, juce::GlyphArrangement::getStringWidth (font, info) + 10.0f * uiScale);
            const bool right = cx < r.getX() + r.getWidth() * 0.5f;
            const juce::Rectangle<float> box (right ? r.getRight() - w : r.getX(), r.getY(), w, font.getHeight() + 2.0f * uiScale);
            g.setColour (Colours::background.withAlpha (0.8f));
            g.fillRect (box);
            g.setColour (Colours::text);
            g.setFont (font);
            g.drawFittedText (info, box.toNearestInt(), right ? juce::Justification::centredRight : juce::Justification::centredLeft, 1, 0.7f);
        }

        g.setColour (Colours::textDim);
        g.setFont (Theme::font (10.0f * uiScale));
        g.drawText ("now", juce::Rectangle<float> (r.getRight() - 40.0f * uiScale, bottom - 12.0f * uiScale, 40.0f * uiScale, 12.0f * uiScale),
                    juce::Justification::centredRight, false);
    }

    void mouseDown (const juce::MouseEvent& e) override   { seek (e); }
    void mouseDrag (const juce::MouseEvent& e) override   { seek (e); }

    void seek (const juce::MouseEvent& e)
    {
        if (hasData && onSeek)
            onSeek (timeAtX ((float) e.position.x));
    }
};

//==============================================================================
ReplayBar::ReplayBar() : timeline (std::make_unique<Timeline>())
{
    liveButton.setTooltip ("Back to real time (L)");
    playButton.setTooltip ("Play the recording from the moment shown, or pause it (P pauses / goes back to live)");
    liveButton.onClick = [this] { if (onLive) onLive(); };
    playButton.onClick = [this] { if (onPlayPause) onPlayPause(); };

    static const char* const names[] = { "1x", "0.5x", "0.25x", "0.1x" };
    static const char* const tips[] = { "Play the recording at normal speed",
                                        "Play the recording at half speed ([ slower, ] faster)",
                                        "Play the recording at quarter speed ([ slower, ] faster)",
                                        "Play the recording ten times slower: follow a single hit ([ slower, ] faster)" };

    for (size_t i = 0; i < speedButtons.size(); ++i)
    {
        auto& b = speedButtons[i];
        b.setButtonText (names[i]);
        b.setTooltip (tips[i]);
        b.onClick = [this, i] { if (onSpeed) onSpeed ((int) i); };
    }

    for (auto* b : { &liveButton, &playButton })
    {
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        b->setColour (juce::TextButton::textColourOnId, Colours::background);
    }

    for (auto& b : speedButtons)
    {
        b.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        b.setColour (juce::TextButton::textColourOnId, Colours::background);
    }

    for (auto* b : { &liveButton, &playButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }

    for (auto& b : speedButtons)
    {
        b.setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    timeline->onSeek = [this] (double ms) { if (onSeek) onSeek (ms); };
    addAndMakeVisible (*timeline);
    playButton.setButtonText ("Play");
}

ReplayBar::~ReplayBar() = default;

void ReplayBar::update (const history::HistoryRecorder& h, const history::ReplayClock& clock, const juce::String& infoText)
{
    const bool playing = clock.state == history::ReplayState::playing;
    const auto playText = playing ? juce::String ("Pause") : juce::String ("Play");

    if (playButton.getButtonText() != playText)
        playButton.setButtonText (playText);

    for (size_t i = 0; i < speedButtons.size(); ++i)
        speedButtons[i].setToggleState (playing && (int) i == clock.speedIndex, juce::dontSendNotification);

    info = infoText;
    timeline->info = infoText;
    timeline->uiScale = uiScale;
    timeline->prepare (h, clock.positionMs);
    timeline->repaint();
}

void ReplayBar::setUiScale (float s)
{
    uiScale = s;
    timeline->uiScale = s;
    resized();
}

double ReplayBar::timeAtX (int x) const
{
    return timeline->timeAtX ((float) (x - timeline->getX()));
}

juce::Rectangle<int> ReplayBar::getTimelineArea() const
{
    return timeline->getBounds();
}

void ReplayBar::resized()
{
    auto area = getLocalBounds().reduced (juce::roundToInt (6.0f * uiScale), juce::roundToInt (5.0f * uiScale));
    const int gap = juce::roundToInt (4.0f * uiScale);
    const int buttonH = juce::jmin (area.getHeight(), juce::roundToInt (26.0f * uiScale));
    const auto font = Theme::font ((float) buttonH * 0.48f);
    auto buttons = area.removeFromLeft (juce::jmin (area.getWidth() / 2, juce::roundToInt (300.0f * uiScale)))
                       .withSizeKeepingCentre (juce::jmin (area.getWidth() / 2, juce::roundToInt (300.0f * uiScale)), buttonH);

    const auto place = [&] (juce::TextButton& b, const juce::String& widest)
    {
        const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, widest) + 16.0f * uiScale);
        b.setBounds (buttons.removeFromLeft (juce::jmin (buttons.getWidth(), w)));
        buttons.removeFromLeft (gap);
    };

    place (liveButton, "LIVE");
    place (playButton, "Pause");
    buttons.removeFromLeft (gap);

    for (auto& b : speedButtons)
        place (b, b.getButtonText());

    area.removeFromLeft (gap * 2);
    timeline->setBounds (area);
    timeline->repaint();
}

void ReplayBar::paint (juce::Graphics& g)
{
    g.fillAll (Colours::header);
    g.setColour (Colours::panelOutline);
    g.fillRect (getLocalBounds().removeFromTop (1));
}
}
