#pragma once

#include "Shared/ModeView.h"
#include "Shared/PluginProcessor.h"
#include "MixAnalysis.h"
#include "MasterStrip.h"
#include "TrackList.h"
#include "ToolsBar.h"
#include "SettingsPanel.h"
#include "MixTools.h"
#include "History.h"
#include "ReplayBar.h"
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
        /** An OpenGL view can't be drawn over, so it is hidden while the About box or the help is open. */
        void setCoveredByOverlay (bool covered) override   { stage.setPaused (covered); stage.setVisible (! covered); }
        bool handleShortcut (tools::Shortcut) override;
        stage::StageView* getStageForScreenshot() override   { return &stage; }
        bool getShownMasterReadings (MeterValues&, juce::String& note) override;

        static constexpr int autoCollapseWidth = 900;

        // For tests / screenshots.
        stage::StageView& getStage() noexcept   { return stage; }
        ToolsBar& getToolsBar() noexcept        { return toolsBar; }
        ReplayBar& getReplayBar() noexcept      { return replayBar; }
        const history::ReplayClock& getReplayClock() const noexcept   { return clock; }
        const std::vector<link::LinkedTrack>& getShownTracks() const noexcept   { return shownTracks; }
        const MeterValues& getShownMeters() const noexcept   { return displayMeters; }
        void refreshForTests()                   { refresh(); }

        // Pause and slow motion (display only; the audio and the DAW are never touched).
        void pauseDisplay();
        void goLive();
        void playReplay (int speedIndex);
        void seekReplay (double timeMs);
        void setTargetForTesting (const stage::TrackId& id, tools::Target t)   { mixTools.targets[id] = t; saveTools(); }
        void saveSnapshotForTesting (const juce::String& name)                 { saveSnapshot (name); }
        void applyTarget (const stage::TrackId&);
        void applyAllTargets();

    private:
        struct PanelToggle;

        void timerCallback() override;
        void refresh();
        void updateCoverage (const MeterValues&);
        void saveStageState();
        void applyStageOptions();
        SettingsPanel::Values settingsValues() const;
        void toggleSidePanel();
        void toggleHighlight (const stage::TrackId&);
        bool isSidePanelOpen() const;

        // Mixing tools
        void saveTools();
        void updateHold (std::uint64_t now);
        void processPendingApplies (std::uint64_t now);
        void setTargetFromCurrent (const stage::TrackId&);
        void showTrackMenu (const stage::TrackId*, juce::Component* near);
        void showHoldMenu();
        void showSnapshotMenu();
        void showTargetsMenu();
        void askForSnapshotName();
        void saveSnapshot (const juce::String& name);
        void toggleHold();
        void toggleMono();
        void chooseCamera (stage::CameraPreset);
        const link::LinkedTrack* findTrack (const stage::TrackId&, bool shown) const;
        juce::String trackName (const stage::TrackId&) const;
        void updateToolsBar();

        // Pause and slow motion
        void togglePause();
        void updateReplay (std::uint64_t now);
        void followTransport (const history::Playhead&);
        juce::String replayText (bool forBadge) const;
        const link::LinkedTrack* findLive (const stage::TrackId&) const;

        StuProcessor& processor;
        stage::StageView stage;
        stage::StageModel model;
        TrackList trackList;
        MasterStrip strip;
        ToolsBar toolsBar;
        SettingsPanel settingsPanel { processor };
        juce::Viewport settingsViewport;   // the settings scroll when the window is small
        juce::TextButton tracksTab { "Tracks" }, settingsTab { "Settings" };
        bool showSettings = false;
        std::unique_ptr<PanelToggle> panelToggle;

        StageState stageState;
        bool narrowPanelOpen = false, showFps = false;
        bool hasHighlight = false;
        stage::TrackId highlighted {};

        // What is SHOWN (live, or the paused / replayed moment) ...
        std::vector<link::LinkedTrack> tracks;
        std::vector<link::LinkedTrack> shownTracks;   // `tracks` with Hold's averages (when Hold is on)
        MeterValues displayMeters;
        history::Playhead displayPlayhead;
        bool displayHeld = false;
        // ... and what is live (always measured and recorded, also while paused).
        std::vector<link::LinkedTrack> liveTracks, liveShown;

        ReplayBar replayBar;
        history::ReplayClock clock;
        stage::StageModel replayModel;      // the stage while not live (its own clip rings / trails)
        bool replayNeedsRead = false;       // read the history again (after a jump / while playing)
        std::uint64_t lastRefreshMs = 0, lastLiveMs = 0;
        bool transportWasPlaying = false;

        tools::MixToolsState mixTools;
        std::map<stage::TrackId, tools::HoldAverager> holds;
        std::uint64_t holdResetMs = 0;

        struct PendingApply
        {
            int nudgesLeft = tools::maxPanNudges;
            std::uint64_t nextCheckMs = 0;
            std::uint64_t appliedMs = 0;
        };
        std::map<stage::TrackId, PendingApply> pendingApplies;
        std::vector<mix::TrackContribution> contributions;
        mix::Coverage coverage;
        float smoothedUnaccounted = 0.0f;
        bool coverageWasValid = false;

        juce::Rectangle<int> sideArea, footerArea;
        juce::StringArray footerLines;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterView)
    };
}
