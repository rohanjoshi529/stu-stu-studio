#pragma once

#include "Shared/PluginProcessor.h"
#include "Shared/Readout.h"
#include "MixAnalysis.h"

namespace stu
{
    /** The Master panel along the bottom of the Master window: integrated and
        short-term loudness against the target, true peak against the ceiling,
        correlation, a left/right balance bar, coverage %, and the target controls. */
    class MasterStrip final : public juce::Component
    {
    public:
        explicit MasterStrip (StuProcessor&);
        ~MasterStrip() override;

        /** ~30x per second from the Master view. */
        void update (const MeterValues&, const mix::Coverage&, float smoothedUnaccounted);
        void setUiScale (float s);

        /** One row of boxes in wide windows, two in narrow ones. */
        static int heightFor (int width, float uiScale);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct BalanceBar;
        void refreshTargetControls();
        static void setUpBarSlider (juce::Slider&);
        static bool twoRows (int width, float uiScale)   { return (float) width / uiScale < 1060.0f; }

        StuProcessor& processor;
        float uiScale = 1.0f;

        Readout integrated { "Integrated" }, shortTerm { "Short-term" }, truePeak { "True peak (max)" },
                correlation { "Correlation" }, coverage { "Coverage" };
        std::unique_ptr<BalanceBar> balance;
        juce::ComboBox targetBox;
        juce::Slider targetSlider, ceilingSlider;
        juce::TextButton resetButton { "Reset" };
        juce::Rectangle<int> targetArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterStrip)
    };
}
