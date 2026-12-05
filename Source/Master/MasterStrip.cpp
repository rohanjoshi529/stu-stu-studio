#include "MasterStrip.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
namespace
{
    juce::String signedValue (float v)   { return (v >= 0.05f ? "+" : "") + juce::String (v, 1); }

    juce::String balanceText (float balanceDb)
    {
        if (std::abs (balanceDb) < 0.05f)
            return "C";

        return (balanceDb < 0.0f ? "L " : "R ") + juce::String (std::abs (balanceDb), 1) + " dB";
    }
}

//==============================================================================
/** A bar from L to R with a marker showing which side of the mix is louder. */
struct MasterStrip::BalanceBar final : public juce::Component, public juce::SettableTooltipClient
{
    void setBalance (float db)
    {
        if (std::abs (db - balanceDb) > 0.01f)
        {
            balanceDb = db;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        const float corner = juce::jmin (6.0f * uiScale, area.getHeight() * 0.2f);
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (area, corner);
        g.setColour (Colours::panelOutline);
        g.drawRoundedRectangle (area.reduced (0.5f), corner, juce::jmax (1.0f, uiScale * 0.8f));

        area = area.reduced (juce::jmin (8.0f * uiScale, area.getWidth() * 0.06f), area.getHeight() * 0.1f);
        auto titleRow = area.removeFromTop (area.getHeight() * 0.38f);
        const auto font = Theme::font (juce::jmin (titleRow.getHeight() * 0.9f, 12.0f * uiScale));
        g.setFont (font);
        g.setColour (Colours::textDim);
        g.drawText ("L/R balance", titleRow, juce::Justification::centredLeft, false);
        g.setColour (Colours::text);
        g.setFont (Theme::font (font.getHeight(), true));
        g.drawText (balanceText (balanceDb), titleRow, juce::Justification::centredRight, false);

        // The bar: +-12 dB across its width; the marker shows the louder side.
        auto bar = area.withSizeKeepingCentre (area.getWidth(), juce::jmax (4.0f, area.getHeight() * 0.36f));
        g.setColour (Colours::background);
        g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);

        const float pos = juce::jlimit (-1.0f, 1.0f, balanceDb / 12.0f);
        const float cx = bar.getCentreX(), x = cx + pos * bar.getWidth() * 0.5f;
        g.setColour (Colours::accent.withAlpha (0.45f));
        g.fillRect (juce::Rectangle<float> (juce::jmin (cx, x), bar.getY(), std::abs (x - cx), bar.getHeight()));

        g.setColour (Colours::textDim);
        g.fillRect (juce::Rectangle<float> (juce::jmax (1.0f, uiScale), bar.getHeight() * 1.6f).withCentre (bar.getCentre()));
        g.setColour (Colours::accent);
        g.fillEllipse (juce::Rectangle<float> (bar.getHeight() * 1.5f, bar.getHeight() * 1.5f).withCentre ({ x, bar.getCentreY() }));

        g.setColour (Colours::textDim);
        g.setFont (Theme::font (font.getHeight() * 0.85f));
        const auto under = bar.withY (bar.getBottom()).withHeight (area.getBottom() - bar.getBottom());
        g.drawText ("L", under, juce::Justification::centredLeft, false);
        g.drawText ("R", under, juce::Justification::centredRight, false);
    }

    float balanceDb = 0.0f, uiScale = 1.0f;
};

//==============================================================================
MasterStrip::MasterStrip (StuProcessor& p) : processor (p), balance (std::make_unique<BalanceBar>())
{
    integrated.setTooltip ("Loudness of the whole mix since the start (or since Reset), in LUFS (EBU R128). "
                           "The badge shows how far it is from your target. Click to reset.");
    shortTerm.setTooltip ("Loudness of the last 3 seconds; the badge shows how far it is from your target.");
    truePeak.setTooltip ("Highest true peak since Reset, in dBTP (4x oversampled, ITU-R BS.1770). "
                         "The badge shows how far it is from your ceiling. Click to reset.");
    correlation.setTooltip ("+1 = left and right identical (mono), 0 = unrelated, -1 = opposite (phase problems).");
    balance->setTooltip ("Overall left/right balance of the last 3 seconds: how many dB louder one side is.");

    const auto resetAll = [this]
    {
        processor.resetIntegratedLoudness();   // integrated, loudness range, true-peak max
        processor.resetPeaksAndClip();
    };

    integrated.onClick = resetAll;
    truePeak.onClick = resetAll;
    resetButton.onClick = resetAll;
    resetButton.setTooltip ("Start measuring again: integrated loudness, loudness range and true-peak maximum.");

    for (auto* c : std::initializer_list<juce::Component*> { &integrated, &shortTerm, &truePeak, &correlation, &coverage,
                                                             balance.get(), &resetButton })
        addAndMakeVisible (c);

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
    ceilingSlider.setTooltip ("Highest true peak allowed for this target, in dBTP (default -1.0). Drag to change. "
                              "Double-click to reset.");
    ceilingSlider.onValueChange = [this] { processor.setCeilingDbtp ((float) ceilingSlider.getValue()); };
    addAndMakeVisible (ceilingSlider);

    refreshTargetControls();
}

MasterStrip::~MasterStrip() = default;

void MasterStrip::setUpBarSlider (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setTextBoxStyle (juce::Slider::TextBoxAbove, false, 0, 0);
    s.setColour (juce::Slider::trackColourId, Colours::accent.withAlpha (0.28f));
    s.setColour (juce::Slider::backgroundColourId, Colours::background);
    s.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    s.setColour (juce::Slider::textBoxOutlineColourId, Colours::panelOutline);
    s.setVelocityBasedMode (false);
}

void MasterStrip::refreshTargetControls()
{
    // Follow the processor (e.g. after the DAW restored a project), unless the user is changing something.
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

void MasterStrip::update (const MeterValues& m, const mix::Coverage& cov, float smoothedUnaccounted)
{
    refreshTargetControls();

    const float target = processor.getTargetLufs();
    const auto status = mix::checkTarget (m.integratedLufs, m.truePeakMaxDb, target, processor.getCeilingDbtp());

    // Badges: how far from the target / ceiling. Teal = fine, orange = off target, red = over the ceiling.
    const auto offBadge = [] (float off) { return signedValue (off) + " LU"; };

    integrated.setValue (format::loudness (m.integratedLufs), "LUFS", Colours::text,
                         status.hasLoudness ? offBadge (status.loudnessOffLu) : juce::String(),
                         status.onTarget ? Colours::accent : Colours::accent2);

    const bool hasShortTerm = m.shortTermLufs > -69.95f;
    const float shortOff = m.displayShortTermLufs - target;
    shortTerm.setValue (format::loudness (m.displayShortTermLufs), "LUFS", Colours::text,
                        hasShortTerm ? offBadge (shortOff) : juce::String(),
                        std::abs (shortOff) <= mix::onTargetToleranceLu ? Colours::accent : Colours::accent2);

    truePeak.setValue (format::decibels (m.truePeakMaxDb), "dBTP", status.overCeiling ? Colours::clip : Colours::text,
                       status.hasTruePeak ? (status.overCeiling ? "OVER " : "") + signedValue (status.truePeakOverDb) : juce::String(),
                       status.overCeiling ? Colours::clip : Colours::accent);

    correlation.setValue (juce::String (m.displayCorrelation, 2), {},
                          m.displayCorrelation < 0.0f ? Colours::accent2 : Colours::text);
    balance->setBalance (m.displayBalanceDb);

    // Coverage: the share of the mix the connected tracks explain.
    if (! cov.valid)
    {
        coverage.setValue ("-", {}, Colours::textDim);
        coverage.setTooltip ("Coverage check: waiting for audio on the master.");
    }
    else
    {
        const int explained = juce::roundToInt ((1.0f - smoothedUnaccounted) * 100.0f);
        mix::Coverage shown = cov;
        shown.unaccounted = smoothedUnaccounted;
        const bool warn = mix::shouldWarnAboutCoverage (shown);
        coverage.setValue (juce::String (explained), "%", warn ? Colours::accent2 : Colours::text,
                           warn ? "MISSING" : "", Colours::accent2);
        coverage.setTooltip ((warn ? "About " + juce::String (100 - explained) + "% of your mix comes from tracks without Stu-Stu-Studio. "
                                   : "The connected tracks explain about " + juce::String (explained) + "% of the mix. ")
                             + "Approximate: shared sounds, phase and effects on the master shift it. Buses are left out.");
    }
}

//==============================================================================
void MasterStrip::setUiScale (float s)
{
    uiScale = s;
    balance->uiScale = s;
    resized();
    repaint();
}

int MasterStrip::heightFor (int width, float s)
{
    const int rows = twoRows (width, s) ? 2 : 1;
    return juce::roundToInt ((rows * 54.0f + (rows - 1) * 6.0f + 16.0f) * s);
}

void MasterStrip::resized()
{
    const float s = uiScale;
    auto area = getLocalBounds().reduced (juce::roundToInt (8.0f * s));
    const int gap = juce::jmax (3, juce::roundToInt (6.0f * s));

    for (auto* r : { &integrated, &shortTerm, &truePeak, &correlation, &coverage })
        r->setUiScale (s);

    // Lays out boxes in a row; weights decide their share of the width.
    const auto row = [gap] (juce::Rectangle<int> r, std::initializer_list<std::pair<juce::Component*, float>> items)
    {
        float total = 0.0f;
        for (const auto& item : items) total += item.second;

        const float unit = (float) (r.getWidth() - gap * ((int) items.size() - 1)) / total;
        float x = (float) r.getX();

        for (const auto& item : items)
        {
            const float w = unit * item.second;
            if (item.first != nullptr)
                item.first->setBounds (juce::roundToInt (x), r.getY(), juce::roundToInt (w), r.getHeight());
            x += w + (float) gap;
        }
    };

    juce::Component targetPlaceholder;

    if (twoRows (getWidth(), s))
    {
        auto top = area.removeFromTop ((area.getHeight() - gap) / 2);
        area.removeFromTop (gap);
        row (top, { { &integrated, 1.0f }, { &shortTerm, 1.0f }, { &truePeak, 1.0f }, { &correlation, 0.8f }, { &coverage, 0.9f } });
        row (area, { { balance.get(), 1.5f }, { &targetPlaceholder, 2.4f }, { &resetButton, 0.45f } });
    }
    else
    {
        row (area, { { &integrated, 1.0f }, { &shortTerm, 1.0f }, { &truePeak, 1.0f }, { &correlation, 0.75f },
                     { balance.get(), 1.4f }, { &coverage, 0.8f }, { &targetPlaceholder, 2.3f }, { &resetButton, 0.42f } });
    }

    // Target block: preset menu on top, target value and ceiling side by side underneath.
    targetArea = targetPlaceholder.getBounds();
    auto block = targetArea;
    const int half = (block.getHeight() - gap / 2) / 2;
    targetBox.setBounds (block.removeFromTop (half));
    block.removeFromTop (block.getHeight() - half);
    targetSlider.setBounds (block.removeFromLeft ((block.getWidth() - gap) / 2));
    block.removeFromLeft (gap);
    ceilingSlider.setBounds (block);

    resetButton.setBounds (resetButton.getBounds().withSizeKeepingCentre (resetButton.getWidth(),
                                                                          juce::jmin (resetButton.getHeight(), juce::roundToInt (30.0f * s))));
}

void MasterStrip::paint (juce::Graphics& g)
{
    g.setColour (Colours::header);
    g.fillRect (getLocalBounds());
    g.setColour (Colours::panelOutline);
    g.fillRect (0, 0, getWidth(), juce::jmax (1, juce::roundToInt (uiScale)));
}
}
