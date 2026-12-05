#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"
#include "Shared/Readout.h"
#include "MixAnalysis.h"
#include "TrackList.h"

namespace stu
{
    /** Master mode's window (the 3D view comes later):
          - the live list of connected tracks,
          - "Full mix": loudness (integrated / short-term / momentary, LRA), true peak,
            balance, correlation and width of the whole mix, with a Reset button,
          - "Target": a loudness target + true-peak ceiling and how far off you are,
          - "Tracks & coverage": the coverage check (how much of the mix comes from
            tracks without Stu-Stu-Studio) and the connection status.
        Panels rearrange for wide or tall windows. Updates 30x per second, only while shown. */
    class MasterView final : public ModeView, private juce::Timer
    {
    public:
        explicit MasterView (StuProcessor&);
        ~MasterView() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Line
        {
            juce::String text;
            juce::Colour colour;
            bool bold = false;
            bool operator== (const Line& o) const   { return text == o.text && colour == o.colour && bold == o.bold; }
        };

        void timerCallback() override;
        void refresh();
        void refreshMeters (const MeterValues&);
        void refreshTargetControls();
        void updateTargetLines (const MeterValues&);
        void updateCoverage (const MeterValues&);
        void drawPanel (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title) const;
        void drawLines (juce::Graphics&, juce::Rectangle<int> area, const std::vector<Line>&, float maxLineHeight) const;
        void layOutReadouts (juce::Rectangle<int> area);
        void layOutTarget (juce::Rectangle<int> area);
        static void setUpBarSlider (juce::Slider&);

        StuProcessor& processor;
        TrackList trackList;

        Readout integrated { "Integrated" }, shortTerm { "Short-term" }, momentary { "Momentary" },
                range { "Loudness range" }, truePeak { "True peak (max)" }, balance { "Balance" },
                correlation { "Correlation" }, width { "Width" };
        juce::TextButton resetButton { "Reset" };

        juce::ComboBox targetBox;
        juce::Slider targetSlider, ceilingSlider;

        std::vector<link::LinkedTrack> tracks;
        std::vector<mix::TrackContribution> contributions;
        juce::Rectangle<int> listArea, mixArea, targetArea, linkArea, targetTextArea, linkTextArea;
        std::vector<Line> targetLines, linkLines;
        float smoothedUnaccounted = 0.0f;
        bool coverageWasValid = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterView)
    };
}
