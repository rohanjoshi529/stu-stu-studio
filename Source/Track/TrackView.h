#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"
#include "TrackWidgets.h"

namespace stu
{
    /** Track mode's window: track name and colour, Volume and Pan knobs, and readouts
        for short-term loudness, peak, pan and width. Rearranges itself for wide or
        tall windows, from the minimum size up to 300%.

        It reads the meters 30 times a second, but only while the window is showing,
        and only repaints the parts whose numbers changed. */
    class TrackView final : public ModeView, private juce::Timer
    {
    public:
        explicit TrackView (StuProcessor&);
        ~TrackView() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Knob
        {
            juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
            juce::Label name;
            std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        };

        void timerCallback() override;
        void refreshIdentity();
        void refreshMeters (bool force);
        void refreshLinkStatus();
        void refreshBus();
        void showColourMenu();

        void setUpKnob (Knob&, const juce::String& name, const juce::ParameterID&, double defaultValue);
        void layOutKnob (Knob&, juce::Rectangle<int> area);
        void layOutReadouts (juce::Rectangle<int> area, int columns);

        StuProcessor& processor;

        ColourSwatch swatch;
        juce::Label nameLabel;
        LinkBadge linkBadge;
        juce::TextButton busButton { "Bus" };
        Knob volume, pan;
        Readout loudness { "Short-term" }, peak { "Peak" }, panReadout { "Pan" }, width { "Width" };

        std::uint32_t lastMeterSequence = 0, lastIdentityVersion = 0;
        bool hasName = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackView)
    };
}
