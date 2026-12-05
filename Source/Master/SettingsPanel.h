#pragma once

#include "Shared/PluginProcessor.h"
#include "Shared/WindowSizing.h"

namespace stu
{
    /** The "Settings" tab of the Master window's side panel: what decides front / back
        and how far it reaches, the loudness target, the target tolerances, Hold's
        window, trails and low-power mode. Plain-language labels; every control has a
        tooltip. Changes are saved with the project. */
    class SettingsPanel final : public juce::Component
    {
    public:
        struct Values
        {
            stage::DepthSource source = stage::DepthSource::shortTermLufs;
            stage::DepthMode depth = stage::DepthMode::relative;
            float spanDb = stage::defaultDepthSpanDb;
            tools::Tolerance tolerance;
            tools::HoldWindow holdWindow = tools::HoldWindow::seconds5;
            bool trails = false;
            bool lowPower = false;
        };

        explicit SettingsPanel (StuProcessor&);
        ~SettingsPanel() override;

        /** Shows the current values (called by the Master view when anything changes). */
        void setValues (const Values&);
        std::function<void (const Values&)> onChange;

        void setUiScale (float s);
        /** The height everything needs at this width (the panel scrolls when it's taller than the space). */
        int getNeededHeight (int width) const;
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Row
        {
            juce::String label;
            juce::Component* control = nullptr;
        };

        void changed();
        void syncTarget();
        void syncScreenshot();
        void syncReplay();
        void replayChanged();
        void screenshotChanged();
        void showFolderMenu();
        void setFolder (const juce::String&);
        int layOut (int width, bool apply);   // returns the height used

        StuProcessor& processor;
        Values values;
        float uiScale = 1.0f;

        juce::ComboBox sourceBox, depthModeBox, spanBox, targetBox, levelTolBox, panTolBox, holdBox;
        juce::ToggleButton trailsButton { "Trails (where spheres moved, 3 s)" },
                           lowPowerButton { "Low-power mode (30 fps, no glow or trails)" },
                           shotFooterButton { "Screenshot footer (name, date, loudness)" };
        juce::ComboBox shotSizeBox, historyBox;
        juce::Slider motionSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::ToggleButton freezeButton { "Freeze the display when the DAW stops" };
        juce::TextButton shotFolderButton;
        juce::SharedResourcePointer<sizing::LastSizeStore> lastSizes;
        std::unique_ptr<juce::FileChooser> folderChooser;
        std::vector<Row> rows;
        std::vector<juce::Rectangle<int>> labelAreas;
        juce::Rectangle<int> noteArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
    };
}
