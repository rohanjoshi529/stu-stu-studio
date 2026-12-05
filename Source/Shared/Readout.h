#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stu
{
    /** A small labelled number box ("Peak  -3.2 dB"). Repaints only when its text changes. */
    class Readout final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Readout (juce::String titleText);

        /** value e.g. "-12.3", unit e.g. "LUFS" (drawn smaller), badge e.g. "CLIP" (next to the title). */
        void setValue (const juce::String& valueText, const juce::String& unitText,
                       juce::Colour colour, const juce::String& badgeText = {},
                       juce::Colour badgeColour = juce::Colour (0xffff4d5e));
        void setUiScale (float s);

        std::function<void()> onClick;

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::String title, value { "-" }, unit, badge;
        juce::Colour valueColour, badgeColour { 0xffff4d5e };
        float uiScale = 1.0f;
    };

}
