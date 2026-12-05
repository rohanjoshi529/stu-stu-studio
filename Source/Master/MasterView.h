#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"
#include "Shared/Readout.h"
#include "TrackList.h"

namespace stu
{
    /** Master mode's window. For now: the live list of connected tracks, the full
        mix's own measurements, and the connection status. (The 3D view comes next.)
        Panels rearrange for wide or tall windows. Updates 30x per second, only while shown. */
    class MasterView final : public ModeView, private juce::Timer
    {
    public:
        explicit MasterView (StuProcessor&);
        ~MasterView() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void timerCallback() override;
        void refresh();
        void drawPanel (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title) const;

        StuProcessor& processor;
        TrackList trackList;
        Readout shortTerm { "Short-term" }, momentary { "Momentary" }, integrated { "Integrated" },
                peak { "Peak" }, width { "Width" }, correlation { "Correlation" };

        std::vector<link::LinkedTrack> tracks;
        juce::Rectangle<int> listArea, mixArea, linkArea;
        juce::StringArray linkLines;
        std::uint32_t lastMeterSequence = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterView)
    };
}
