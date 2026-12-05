#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Shared/Readout.h"

namespace stu
{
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

    /** A coloured dot plus short text showing whether the Master can see this track. */
    class LinkBadge final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        void setStatus (const juce::String& text, juce::Colour dotColour, const juce::String& tooltip);
        void paint (juce::Graphics&) override;

    private:
        juce::String text;
        juce::Colour dot;
    };

    /** The colours offered when the DAW doesn't send a track colour. */
    struct TrackPalette
    {
        struct Entry { const char* name; juce::uint32 argb; };
        static const Entry* entries (int& count);
    };
}
