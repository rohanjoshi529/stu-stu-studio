#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"

namespace stu
{
    /** Track mode's small window: the current mode, a placement tip, and the
        instance's own Volume and Pan knobs. Rearranges itself for wide or tall windows. */
    class TrackView final : public ModeView
    {
    public:
        explicit TrackView (StuProcessor&);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Knob
        {
            juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
            juce::Label name;
            std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        };

        void setUpKnob (Knob&, const juce::String& name, const juce::ParameterID&, double defaultValue);
        void layOutKnob (Knob&, juce::Rectangle<int> area);

        StuProcessor& processor;
        Knob volume, pan;
        juce::Rectangle<int> infoArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackView)
    };
}
