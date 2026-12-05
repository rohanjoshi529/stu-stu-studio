#include "SettingsPanel.h"
#include "Shared/Theme.h"
#include "Shared/Screenshot.h"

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

    historyBox.addItem ("Last 30 seconds", 30);
    historyBox.addItem ("Last minute", 60);
    historyBox.addItem ("Last 2 minutes", 120);
    historyBox.addItem ("Last 5 minutes", 300);
    historyBox.setTooltip ("How much Pause (P) can go back: the 3D view and the numbers are recorded continuously "
                           "(only the display, never the audio). Longer uses more memory (5 minutes: about 50 MB). "
                           "Changing it starts the recording again.");
    motionSlider.setRange (0.0, 1.0, 0.01);
    motionSlider.setColour (juce::Slider::trackColourId, Colours::accent);
    motionSlider.setColour (juce::Slider::backgroundColourId, Colours::panelOutline);
    motionSlider.setColour (juce::Slider::thumbColourId, Colours::text);
    motionSlider.setTooltip ("Fast (left): spheres follow the sound exactly. Calm (right): their movement is smoothed, "
                             "so the live view is easier to follow. The numbers always stay exact.");
    freezeButton.setTooltip ("When you stop playback in your DAW, the last moment stays on screen (like pressing Pause). "
                             "It goes live again when you play. Stu-Stu-Studio never starts or stops your DAW.");
    historyBox.onChange = [this] { replayChanged(); };
    motionSlider.onValueChange = [this] { replayChanged(); };
    freezeButton.onClick = [this] { replayChanged(); };

    shotSizeBox.addItem ("Window resolution", 1);
    shotSizeBox.addItem ("2x (sharper for sharing)", 2);
    shotSizeBox.setTooltip ("Screenshot size. Window resolution = exactly the pixels you see (Windows display "
                            "scaling included). 2x = twice as wide and tall, sharp when shared or zoomed.");
    shotFooterButton.setTooltip ("Adds a small strip under each screenshot: \"Stu-Stu-Studio \xc2\xb7 Designed by R.J.\", "
                                 "the date and time, and the mix's integrated loudness and true peak.");
    shotFolderButton.setTooltip ("Where screenshots are saved (for all projects on this computer). Click to choose "
                                 "another folder, go back to the default (Pictures\\Stu-Stu-Studio) or open it.");
    shotFolderButton.onClick = [this] { showFolderMenu(); };
    shotSizeBox.onChange = [this] { screenshotChanged(); };
    shotFooterButton.onClick = [this] { screenshotChanged(); };

    rows = { { "Front / back shows", &sourceBox }, { "Measured", &depthModeBox }, { "Depth range", &spanBox },
             { "Loudness target", &targetBox }, { "Target: level within", &levelTolBox },
             { "Target: pan within", &panTolBox }, { "Hold averages over", &holdBox },
             { {}, &trailsButton }, { {}, &lowPowerButton },
             { "Pause can go back", &historyBox }, { "Motion:  Fast  /  Calm", &motionSlider }, { {}, &freezeButton },
             { "Screenshot size", &shotSizeBox }, { "Save screenshots to", &shotFolderButton }, { {}, &shotFooterButton } };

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
    syncScreenshot();
    syncReplay();
}

void SettingsPanel::syncReplay()
{
    const auto r = processor.getReplaySettings();

    if (historyBox.getSelectedId() != r.historySeconds && ! historyBox.isPopupActive())
    {
        // A value from an old or edited project that isn't in the list: the nearest choice.
        int best = 60;
        for (int choice : { 30, 60, 120, 300 })
            if (std::abs (choice - r.historySeconds) < std::abs (best - r.historySeconds))
                best = choice;

        historyBox.setSelectedId (best, juce::dontSendNotification);
    }

    if (! motionSlider.isMouseButtonDown())
        motionSlider.setValue (r.motion, juce::dontSendNotification);

    freezeButton.setToggleState (r.freezeOnStop, juce::dontSendNotification);
}

void SettingsPanel::replayChanged()
{
    auto r = processor.getReplaySettings();
    r.historySeconds = historyBox.getSelectedId() > 0 ? historyBox.getSelectedId() : r.historySeconds;
    r.motion = (float) motionSlider.getValue();
    r.freezeOnStop = freezeButton.getToggleState();
    processor.setReplaySettings (r);
}

//==============================================================================
void SettingsPanel::syncScreenshot()
{
    const auto shot = processor.getScreenshotSettings();
    const int id = shot.doubleSize ? 2 : 1;

    if (shotSizeBox.getSelectedId() != id && ! shotSizeBox.isPopupActive())
        shotSizeBox.setSelectedId (id, juce::dontSendNotification);

    shotFooterButton.setToggleState (shot.footer, juce::dontSendNotification);

    const auto folder = shot::folderFor (lastSizes->getScreenshotFolder());
    const auto text = folder.getFullPathName();

    if (shotFolderButton.getButtonText() != text)
        shotFolderButton.setButtonText (text);
}

void SettingsPanel::screenshotChanged()
{
    ScreenshotSettings s;
    s.doubleSize = shotSizeBox.getSelectedId() == 2;
    s.footer = shotFooterButton.getToggleState();
    processor.setScreenshotSettings (s);
}

void SettingsPanel::setFolder (const juce::String& path)
{
    lastSizes->setScreenshotFolder (path);
    syncScreenshot();
}

void SettingsPanel::showFolderMenu()
{
    const auto current = shot::folderFor (lastSizes->getScreenshotFolder());
    juce::PopupMenu menu;
    menu.addItem ("Choose another folder...", [this, current]
    {
        folderChooser = std::make_unique<juce::FileChooser> ("Save Stu-Stu-Studio screenshots in this folder",
                                                             current.isDirectory() ? current : current.getParentDirectory());
        juce::Component::SafePointer<SettingsPanel> safeThis (this);
        folderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                    [safeThis] (const juce::FileChooser& fc)
                                    {
                                        if (safeThis == nullptr)
                                            return;

                                        if (const auto dir = fc.getResult(); dir != juce::File() && dir.isDirectory())
                                            safeThis->setFolder (dir.getFullPathName());
                                    });
    });
    menu.addItem ("Use the default (" + shot::defaultFolder().getFullPathName() + ")",
                  lastSizes->getScreenshotFolder().isNotEmpty(), false, [this] { setFolder ({}); });
    menu.addItem ("Open this folder", current.isDirectory(), false, [current] { current.startAsProcess(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&shotFolderButton));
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
    layOut (getWidth(), true);
}

int SettingsPanel::getNeededHeight (int width) const
{
    return const_cast<SettingsPanel*> (this)->layOut (width, false);
}

int SettingsPanel::layOut (int width, bool apply)
{
    auto area = juce::Rectangle<int> (width, 100000).reduced (juce::roundToInt (4.0f * uiScale), 0);
    const int top = area.getY();
    const int rowH = juce::roundToInt (26.0f * uiScale), gap = juce::roundToInt (6.0f * uiScale);
    const bool stacked = (float) area.getWidth() / uiScale < 330.0f;   // label above the control when narrow
    const int labelW = juce::roundToInt ((float) area.getWidth() * 0.42f);

    if (apply)
        labelAreas.clear();

    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto& r = rows[i];
        juce::Rectangle<int> label, control;

        if (i == 9 || i == 12)   // the pause rows, then the screenshot rows: a little space before them
            area.removeFromTop (gap * 2);

        if (r.label.isEmpty())
        {
            control = area.removeFromTop (rowH);
        }
        else if (stacked)
        {
            label = area.removeFromTop (juce::roundToInt (18.0f * uiScale));
            control = area.removeFromTop (rowH);
        }
        else
        {
            auto row = area.removeFromTop (rowH);
            label = row.removeFromLeft (labelW);
            control = row;
        }

        if (apply)
        {
            labelAreas.push_back (label);
            r.control->setBounds (control);
        }

        area.removeFromTop (gap);
    }

    const auto note = area.removeFromTop (juce::roundToInt (60.0f * uiScale));

    if (apply)
        noteArea = note;

    return note.getBottom() - top;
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
