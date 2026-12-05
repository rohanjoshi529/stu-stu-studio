#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stu
{
    /** The About box: drawn inside the plug-in window (separate pop-up windows are
        unreliable in some hosts). Click anywhere or press Escape to close it. */
    class AboutOverlay final : public juce::Component
    {
    public:
        explicit AboutOverlay (juce::String formatName);

        void setUiScale (float s)    { uiScale = s; repaint(); }
        void show();
        void hide();

        std::function<void (bool)> onVisibilityChanged;   // true = shown
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override   { hide(); }
        bool keyPressed (const juce::KeyPress&) override;

    private:
        juce::String format;
        float uiScale = 1.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutOverlay)
    };
}
