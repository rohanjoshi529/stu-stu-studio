#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginMode.h"

namespace stu
{
    /** The header shown in every window: logo, "Stu-Stu-Studio", "Designed by R.J."
        beneath it (click either to open the About box), the link Channel (1-8),
        the Mode switch and the Size menu button. */
    class HeaderBar final : public juce::Component
    {
    public:
        HeaderBar();

        std::function<void()> onTitleClicked;
        std::function<void()> onSizeButtonClicked;
        std::function<void()> onHelpClicked;
        std::function<void()> onScreenshotClicked;   // the camera button (Master mode only)
        std::function<void (PluginMode)> onModeChosen;
        std::function<void (int)> onChannelChosen;

        void setMode (PluginMode);
        void setChannel (int channel);
        void setUiScale (float);
        juce::Component& getSizeButton() noexcept   { return sizeButton; }
        juce::Button& getScreenshotButton() noexcept { return cameraButton; }

        /** Header height for a mode at a given UI scale. */
        static int heightFor (PluginMode, float uiScale);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class Title final : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            Title();
            void paint (juce::Graphics&) override;
            void mouseUp (const juce::MouseEvent&) override;
            std::function<void()> onClick;
        };

        /** A camera drawn with paths (sharp at any size). */
        class CameraButton final : public juce::Button
        {
        public:
            CameraButton() : juce::Button ("Screenshot") {}
            void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
        };

        Title title;
        CameraButton cameraButton;
        PluginMode mode = PluginMode::track;
        juce::ComboBox modeBox, channelBox;
        juce::TextButton sizeButton { "Size" }, helpButton { "?" };
        float uiScale = 1.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeaderBar)
    };
}
