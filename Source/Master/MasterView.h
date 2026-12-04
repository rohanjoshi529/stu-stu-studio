#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"

namespace stu
{
    /** Master mode's big window. For now: placeholder panels where the 3D mix view,
        the track list and the full-mix meter will go. The panels rearrange for wide
        or tall windows. */
    class MasterView final : public ModeView
    {
    public:
        explicit MasterView (StuProcessor&);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void drawPanel (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title) const;
        void drawStagePlaceholder (juce::Graphics&, juce::Rectangle<float> area) const;

        StuProcessor& processor;
        juce::Rectangle<int> stageArea, tracksArea, mixArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterView)
    };
}
