#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"
#include "MixAnalysis.h"
#include "MasterStrip.h"
#include "TrackList.h"
#include "Stage/StageView.h"

namespace stu
{
    /** Master mode's window:
          - the 3D stage (Stage/StageView) in the middle,
          - the side panel on the right: the sortable track list (collapsible; it
            collapses by itself in windows narrower than 900 px),
          - the Master panel along the bottom (MasterStrip): loudness against the
            target, true peak, correlation, balance, coverage, target controls.
        Collects the shared track table ~30x per second (only while showing) and hands
        the result to all three. Never touches the audio thread. */
    class MasterView final : public ModeView, private juce::Timer
    {
    public:
        explicit MasterView (StuProcessor&);
        ~MasterView() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void setCoveredByOverlay (bool covered) override   { stage.setPaused (covered); }

        static constexpr int autoCollapseWidth = 900;

        // For tests / screenshots.
        stage::StageView& getStage() noexcept   { return stage; }

    private:
        struct PanelToggle;

        void timerCallback() override;
        void refresh();
        void updateCoverage (const MeterValues&);
        void saveStageState();
        void toggleSidePanel();
        void toggleHighlight (const stage::TrackId&);
        bool isSidePanelOpen() const;

        StuProcessor& processor;
        stage::StageView stage;
        stage::StageModel model;
        TrackList trackList;
        MasterStrip strip;
        std::unique_ptr<PanelToggle> panelToggle;

        StageState stageState;
        bool narrowPanelOpen = false, showFps = false;
        bool hasHighlight = false;
        stage::TrackId highlighted {};

        std::vector<link::LinkedTrack> tracks;
        std::vector<mix::TrackContribution> contributions;
        mix::Coverage coverage;
        float smoothedUnaccounted = 0.0f;
        bool coverageWasValid = false;

        juce::Rectangle<int> sideArea, footerArea;
        juce::StringArray footerLines;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterView)
    };
}
