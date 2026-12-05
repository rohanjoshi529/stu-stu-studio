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
                       juce::Colour colour, const juce::String& badgeText = {});
        void setUiScale (float s);

        std::function<void()> onClick;

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::String title, value { "-" }, unit, badge;
        juce::Colour valueColour;
        float uiScale = 1.0f;
    };

    /** The track colour chip. Click it to pick a colour (unless the DAW provides one). */
    class ColourSwatch final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ColourSwatch();

        void setColour (juce::Colour c, bool fromHost);
        std::function<void()> onClick;

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::Colour colour;
        bool hostColour = false;
    };

    /** The colours offered when the DAW doesn't send a track colour. */
    struct TrackPalette
    {
        struct Entry { const char* name; juce::uint32 argb; };
        static const Entry* entries (int& count);
    };
}
