#include "SettingsPanel.h"
#include "Shared/Theme.h"

namespace stu
{
namespace
{
    const juce::String plusMinus = juce::String::fromUTF8 ("\xc2\xb1");

    juce::String trimNumber (float v)
    {
        return juce::String (v, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    }
}

SettingsPanel::SettingsPanel (StuProcessor& p) : processor (p)
{
    sourceBox.addItem ("Short-term loudness (LUFS, 3 s)", 1);
    sourceBox.addItem ("RMS level (dBFS, 300 ms)", 2);
    sourceBox.addItem ("Peak level (dBFS)", 3);
    sourceBox.setTooltip ("What moves a sphere forward or back. Loudness (LUFS) matches what you hear best; "
                          "RMS follows the level more quickly; Peak shows the highest levels (good for drums).");

    depthModeBox.addItem ("Relative to the loudest track", 1);
    depthModeBox.addItem ("Absolute (LUFS / dBFS)", 2);
    depthModeBox.setTooltip ("Relative: the loudest track is at the front (0 dB) and the others are measured "
                             "against it. Absolute: real values (-6 at the front).");

    for (int i = 0; i < (int) std::size (stage::depthSpanChoices); ++i)
        spanBox.addItem (juce::String (juce::roundToInt (stage::depthSpanChoices[i])) + " dB from front to back", i + 1);
    spanBox.setTooltip ("How quiet a track can be and still be inside the stage. Smaller = more detail "
                        "between loud tracks; larger = quiet tracks stay visible.");

    for (int i = 0; i < mix::numTargetPresets; ++i)
    {
        const auto preset = mix::presetFromIndex (i);
        juce::String text = mix::presetName (preset);

        if (preset != mix::TargetPreset::custom)
            text << "  (" << juce::String (mix::presetLufs (preset, 0.0f), 0) << " LUFS)";

        targetBox.addItem (text, i + 1);
    }
    targetBox.setTooltip ("The loudness your whole mix should reach (also in the Master panel at the bottom, "
                          "where you set the Custom value and the true-peak ceiling).");

    for (int i = 0; i < (int) tools::levelToleranceChoices.size(); ++i)
        levelTolBox.addItem (plusMinus + trimNumber (tools::levelToleranceChoices[(size_t) i]) + " dB", i + 1);
    levelTolBox.setTooltip ("A target line turns green when the track's level is this close to the target.");

    for (int i = 0; i < (int) tools::panToleranceChoices.size(); ++i)
        panTolBox.addItem (plusMinus + trimNumber (tools::panToleranceChoices[(size_t) i]) + " pan points", i + 1);
    panTolBox.setTooltip ("A target line turns green when the track's pan is this close to the target "
                          "(100 points = from the centre to fully left or right).");

    holdBox.addItem ("Last 5 seconds", 1);
    holdBox.addItem ("Last 30 seconds", 2);
    holdBox.addItem ("Since reset", 3);
    holdBox.setTooltip ("What Hold (H) averages over, so the picture stays still long enough to decide.");

    trailsButton.setTooltip ("Show where each sphere has been over the last 3 seconds.");
    lowPowerButton.setTooltip ("Draws 30 times per second instead of 60, without glow and trails: "
                               "for slower computers or laptops on battery.");

    rows = { { "Front / back shows", &sourceBox }, { "Measured", &depthModeBox }, { "Depth range", &spanBox },
             { "Loudness target", &targetBox }, { "Target: level within", &levelTolBox },
             { "Target: pan within", &panTolBox }, { "Hold averages over", &holdBox },
             { {}, &trailsButton }, { {}, &lowPowerButton } };

    for (auto* box : { &sourceBox, &depthModeBox, &spanBox, &levelTolBox, &panTolBox, &holdBox })
        box->onChange = [this] { changed(); };

    trailsButton.onClick = [this] { changed(); };
    lowPowerButton.onClick = [this] { changed(); };
    targetBox.onChange = [this]
    {
        if (const int id = targetBox.getSelectedId(); id > 0)
            processor.setTargetPreset (mix::presetFromIndex (id - 1));
    };

    for (auto& r : rows)
        addAndMakeVisible (r.control);

    setValues (values);
}

SettingsPanel::~SettingsPanel() = default;

void SettingsPanel::setValues (const Values& v)
{
    values = v;
    const auto select = [] (juce::ComboBox& box, int id)
    {
        if (box.getSelectedId() != id && ! box.isPopupActive())
            box.setSelectedId (id, juce::dontSendNotification);
    };

    select (sourceBox, (int) v.source + 1);
    select (depthModeBox, (int) v.depth + 1);

    int span = 3;
    for (int i = 0; i < (int) std::size (stage::depthSpanChoices); ++i)
        if (juce::approximatelyEqual (stage::depthSpanChoices[i], v.spanDb))
            span = i + 1;
    select (spanBox, span);

    int level = 2, pan = 2;
    for (int i = 0; i < (int) tools::levelToleranceChoices.size(); ++i)
        if (juce::approximatelyEqual (tools::levelToleranceChoices[(size_t) i], v.tolerance.db))
            level = i + 1;
    for (int i = 0; i < (int) tools::panToleranceChoices.size(); ++i)
        if (juce::approximatelyEqual (tools::panToleranceChoices[(size_t) i], v.tolerance.panPoints))
            pan = i + 1;
    select (levelTolBox, level);
    select (panTolBox, pan);
    select (holdBox, (int) v.holdWindow + 1);

    trailsButton.setToggleState (v.trails, juce::dontSendNotification);
    trailsButton.setEnabled (! v.lowPower);
    lowPowerButton.setToggleState (v.lowPower, juce::dontSendNotification);
    syncTarget();
}

void SettingsPanel::syncTarget()
{
    const int id = (int) processor.getTargetPreset() + 1;

    if (targetBox.getSelectedId() != id && ! targetBox.isPopupActive())
        targetBox.setSelectedId (id, juce::dontSendNotification);
}

void SettingsPanel::changed()
{
    Values v = values;
    v.source = (stage::DepthSource) juce::jlimit (0, 2, sourceBox.getSelectedId() - 1);
    v.depth = (stage::DepthMode) juce::jlimit (0, 1, depthModeBox.getSelectedId() - 1);
    v.spanDb = stage::depthSpanChoices[juce::jlimit (0, (int) std::size (stage::depthSpanChoices) - 1, spanBox.getSelectedId() - 1)];
    v.tolerance.db = tools::levelToleranceChoices[(size_t) juce::jlimit (0, (int) tools::levelToleranceChoices.size() - 1, levelTolBox.getSelectedId() - 1)];
    v.tolerance.panPoints = tools::panToleranceChoices[(size_t) juce::jlimit (0, (int) tools::panToleranceChoices.size() - 1, panTolBox.getSelectedId() - 1)];
    v.holdWindow = (tools::HoldWindow) juce::jlimit (0, 2, holdBox.getSelectedId() - 1);
    v.trails = trailsButton.getToggleState();
    v.lowPower = lowPowerButton.getToggleState();
    values = v;
    trailsButton.setEnabled (! v.lowPower);

    if (onChange)
        onChange (v);
}

void SettingsPanel::setUiScale (float s)
{
    uiScale = s;
    resized();
}

void SettingsPanel::resized()
{
    auto area = getLocalBounds().reduced (juce::roundToInt (4.0f * uiScale), 0);
    const int rowH = juce::roundToInt (26.0f * uiScale), gap = juce::roundToInt (6.0f * uiScale);
    const bool stacked = (float) area.getWidth() / uiScale < 330.0f;   // label above the control when narrow
    const int labelW = juce::roundToInt ((float) area.getWidth() * 0.42f);
    labelAreas.clear();

    for (auto& r : rows)
    {
        if (r.label.isEmpty())
        {
            r.control->setBounds (area.removeFromTop (rowH));
            labelAreas.push_back ({});
        }
        else if (stacked)
        {
            labelAreas.push_back (area.removeFromTop (juce::roundToInt (18.0f * uiScale)));
            r.control->setBounds (area.removeFromTop (rowH));
        }
        else
        {
            auto row = area.removeFromTop (rowH);
            labelAreas.push_back (row.removeFromLeft (labelW));
            r.control->setBounds (row);
        }

        area.removeFromTop (gap);
    }

    noteArea = area.removeFromTop (juce::roundToInt (60.0f * uiScale));
}

void SettingsPanel::paint (juce::Graphics& g)
{
    g.setFont (Theme::font (12.0f * uiScale));

    for (size_t i = 0; i < rows.size() && i < labelAreas.size(); ++i)
    {
        g.setColour (Colours::textDim);
        g.drawFittedText (rows[i].label, labelAreas[i], juce::Justification::centredLeft, 1, 0.8f);
    }

    g.setColour (Colours::textDim.withAlpha (0.8f));
    g.setFont (Theme::font (11.0f * uiScale));
    g.drawFittedText ("Settings are saved with your project. Press ? for help.", noteArea,
                      juce::Justification::topLeft, 3);
}
}
