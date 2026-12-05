#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginMode.h"

namespace stu
{
    /** The help page (? key or the ? button): what everything means, in plain language.
        Drawn inside the plug-in window like the About box; Master mode pauses its 3D view
        meanwhile. Scroll with the mouse wheel; Escape, ? or the Close button closes it. */
    class HelpOverlay final : public juce::Component
    {
    public:
        HelpOverlay();
        ~HelpOverlay() override;

        void show (PluginMode);
        void hide();
        void setUiScale (float s);

        std::function<void (bool)> onVisibilityChanged;   // true = shown

        /** The help text for a mode: pairs of heading and paragraph (also used by the tests). */
        static std::vector<std::pair<juce::String, juce::String>> sectionsFor (PluginMode);

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        struct Content;
        std::unique_ptr<Content> content;
        juce::Viewport viewport;
        juce::TextButton closeButton { "Close" };
        PluginMode mode = PluginMode::track;
        float uiScale = 1.0f;
        juce::Rectangle<int> card;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpOverlay)
    };
}
