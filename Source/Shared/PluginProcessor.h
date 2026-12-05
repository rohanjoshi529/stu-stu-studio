#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginMode.h"
#include "Track/TrackChain.h"
#include "Link/LinkReader.h"
#include "Master/MixAnalysis.h"
#include "Master/Stage/StageModel.h"
#include "Master/MixToolsState.h"
#include "Master/History.h"

namespace stu
{
    namespace ParamIDs
    {
        inline const juce::ParameterID volume { "volume", 1 };
        inline const juce::ParameterID pan    { "pan",    1 };
    }

    /** The track's name and colour: from the DAW when it sends them, otherwise typed / picked by the user. */
    struct TrackIdentity
    {
        juce::String name;                       // empty = not named yet
        juce::Colour colour;                     // transparent = not chosen yet
        bool nameFromHost = false;
        bool colourFromHost = false;
    };

    /** The one Stu-Stu-Studio processor. Audio passes through unchanged; in Track
        mode the optional Volume/Pan are applied (bit-identical when at default).
        Every instance measures its output (see LevelAnalyzer). */
    /** How this instance is connected (shown in the UI). */
    struct LinkStatus
    {
        link::Route masterRoute = link::Route::none;   // Track mode: where the Master was found
        bool sharedMemoryOk = false;
        bool tableFull = false;
    };

    /** Master mode's 3D stage choices (saved in the state). */
    struct StageState
    {
        stage::CameraPreset camera = stage::CameraPreset::front;
        stage::DepthMode depth = stage::DepthMode::relative;
        bool trails = false;
        bool sidePanelOpen = true;           // in windows 900 px wide or more
        std::set<stage::TrackId> hidden;     // tracks hidden with the eye icon
        stage::DepthSource depthSource = stage::DepthSource::shortTermLufs;
        float depthSpanDb = stage::defaultDepthSpanDb;
        bool lowPower = false;               // 30 fps, no glow, no trails

        bool operator== (const StageState& o) const
        {
            return camera == o.camera && depth == o.depth && trails == o.trails && sidePanelOpen == o.sidePanelOpen
                && hidden == o.hidden && depthSource == o.depthSource && juce::exactlyEqual (depthSpanDb, o.depthSpanDb)
                && lowPower == o.lowPower;
        }
    };

    /** Master mode's screenshot choices (saved in the state; the folder is saved per computer
        instead, in the app settings file, see sizing::LastSizeStore). */
    struct ScreenshotSettings
    {
        bool doubleSize = false;   // 2x the window's real pixel resolution, for sharp sharing
        bool footer = true;        // stamp "Stu-Stu-Studio · Designed by R.J.", date/time, loudness below the picture

        bool operator== (const ScreenshotSettings& o) const noexcept { return doubleSize == o.doubleSize && footer == o.footer; }
    };

    /** Master mode's pause / slow-motion choices (added in 1.2; saved in the state).
        They only change what is SHOWN: the audio and the DAW's transport are never touched. */
    struct ReplaySettings
    {
        int historySeconds = history::HistoryRecorder::defaultSeconds;   // how much is recorded (10..300)
        float motion = 0.0f;          // 0 = Fast (as before) .. 1 = Calm (extra smoothing of sphere movement)
        bool freezeOnStop = false;    // pause the display when the DAW stops playing

        bool operator== (const ReplaySettings& o) const noexcept
        {
            return historySeconds == o.historySeconds && juce::exactlyEqual (motion, o.motion) && freezeOnStop == o.freezeOnStop;
        }
    };

    class StuProcessor final : public juce::AudioProcessor,
                               public juce::ChangeBroadcaster,   // tells the editor about mode / state changes
                               private juce::Timer                // publishes to / listens for the link, 30x per second
    {
    public:
        StuProcessor();
        ~StuProcessor() override;

        //== Audio ==================================================================
        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;
        using AudioProcessor::processBlockBypassed;

        //== Editor =================================================================
        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override                  { return true; }

        //== Info ===================================================================
        const juce::String getName() const override      { return JucePlugin_Name; }
        bool acceptsMidi() const override                { return false; }
        bool producesMidi() const override               { return false; }
        bool isMidiEffect() const override               { return false; }
        double getTailLengthSeconds() const override     { return 0.0; }

        //== Programs (not used) ====================================================
        int getNumPrograms() override                    { return 1; }
        int getCurrentProgram() override                 { return 0; }
        void setCurrentProgram (int) override            {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}

        //== State ==================================================================
        void getStateInformation (juce::MemoryBlock& destData) override;
        void setStateInformation (const void* data, int sizeInBytes) override;

        //== Mode ===================================================================
        PluginMode getMode() const noexcept              { return static_cast<PluginMode> (mode.load()); }
        void setMode (PluginMode newMode);               // message thread

        //== Per-instance window size (saved in the state; 0 = not set yet) =========
        juce::Point<int> getSavedEditorSize (PluginMode m) const noexcept;
        void setSavedEditorSize (PluginMode m, juce::Point<int> size) noexcept;

        juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }

        //== Measurements (read from any thread) ====================================
        const MeterReadings& getMeters() const noexcept  { return chain.getAnalyzer().getReadings(); }
        void resetPeaksAndClip() noexcept                { chain.getAnalyzer().requestPeakReset(); }
        void resetIntegratedLoudness() noexcept          { chain.getAnalyzer().requestIntegratedReset(); }

        //== Track mode: is this a bus (submix / folder track)? Saved in the state.
        //   Buses are left out of the Master's coverage sum (no double counting).
        bool isBus() const noexcept                      { return bus.load(); }
        void setBus (bool shouldBeBus);                  // message thread

        //== Master mode: loudness target (saved in the state) =======================
        mix::TargetPreset getTargetPreset() const noexcept   { return mix::presetFromIndex (targetPreset.load()); }
        void setTargetPreset (mix::TargetPreset);
        float getCustomTargetLufs() const noexcept       { return customTargetLufs.load(); }
        void setCustomTargetLufs (float lufs);
        float getTargetLufs() const noexcept             { return mix::presetLufs (getTargetPreset(), getCustomTargetLufs()); }
        /** True-peak ceiling (dBTP) of the current preset (each preset has its own). */
        float getCeilingDbtp() const noexcept            { return ceilings[(size_t) targetPreset.load()].load(); }
        void setCeilingDbtp (float dbtp);

        //== Master mode: 3D stage settings (message thread) ==========================
        StageState getStageState() const;
        void setStageState (const StageState&);

        //== Master mode: screenshots (any thread) ====================================
        ScreenshotSettings getScreenshotSettings() const noexcept   { return { screenshotDouble.load(), screenshotFooter.load() }; }
        void setScreenshotSettings (const ScreenshotSettings&);

        //== Master mode: pause and slow motion (message thread) ======================
        ReplaySettings getReplaySettings() const noexcept;
        void setReplaySettings (const ReplaySettings&);
        /** Every track and the Master's readings, 30 frames a second, for the last N seconds.
            Recorded on the message thread (by the open Master window, or by this processor's
            timer when the window is closed). Allocated only in Master mode. */
        history::HistoryRecorder& getHistory() noexcept   { return history; }
        /** The Master window recorded a frame (with its Hold values): the timer then doesn't. */
        void noteFrameRecordedByView (std::uint64_t nowMs) noexcept   { lastViewRecordMs = nowMs; }
        /** Where the DAW's playhead is (Master mode; copied from the audio thread with atomics).
            Not valid if the DAW sent no position or stopped processing audio. */
        history::Playhead getPlayhead() const noexcept;

        //== Master mode: mixing tools (targets, hold, snapshots, mono fold) ===========
        tools::MixToolsState getMixTools() const;
        void setMixTools (const tools::MixToolsState&);   // message thread

        //== Track name and colour ==================================================
        void updateTrackProperties (const TrackProperties&) override;   // from the DAW
        TrackIdentity getTrackIdentity() const;
        void setUserTrackName (const juce::String&);                     // message thread
        void setUserTrackColour (juce::Colour);                          // message thread
        std::uint32_t getTrackIdentityVersion() const noexcept { return identityVersion.load(); }

        //== Link between instances =================================================
        int getChannel() const noexcept                  { return channel.load(); }
        void setChannel (int newChannel);                // 1..8, message thread
        LinkStatus getLinkStatus() const noexcept;
        link::LinkReader& getLinkReader() noexcept       { return linkReader; }
        juce::Uuid getTrackId() const;

        /** Tests only: one link tick (normally the 30 Hz timer runs this on the message thread). */
        void runLinkTickForTests()                       { timerCallback(); }

    private:
        static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

        juce::AudioProcessorValueTreeState parameters;
        std::atomic<float>* volumeParam = nullptr;
        std::atomic<float>* panParam    = nullptr;

        std::atomic<int> mode { static_cast<int> (PluginMode::track) };

        std::atomic<int> trackWidth { 0 }, trackHeight { 0 };
        std::atomic<int> masterWidth { 0 }, masterHeight { 0 };

        void timerCallback() override;
        std::uint32_t computeActivityFlags (std::uint64_t now);
        void publishTrack (std::uint64_t now);
        void applyCommand (float volumeDb, float pan);
        void regenerateTrackId (std::uint64_t now);

        TrackChain chain;

        std::atomic<int> channel { 1 };
        std::atomic<bool> bus { false };
        std::atomic<bool> screenshotDouble { false }, screenshotFooter { true };
        std::atomic<int> targetPreset { 0 };
        std::atomic<float> customTargetLufs { mix::defaultCustomLufs };
        std::array<std::atomic<float>, mix::numTargetPresets> ceilings { mix::defaultCeilingDbtp, mix::defaultCeilingDbtp,
                                                                         mix::defaultCeilingDbtp, mix::defaultCeilingDbtp };
        void stateChanged();
        mutable juce::CriticalSection stageLock;   // never taken on the audio thread
        StageState stageState;
        tools::MixToolsState mixTools;       // guarded by stageLock
        link::TrackLink trackLink { link::LinkHub::get() };
        link::LinkReader linkReader { link::LinkHub::get() };
        juce::Uuid trackId;                 // guarded by identityLock
        std::uint64_t trackIdSinceMs = 0;   // guarded by identityLock
        int ticksSinceStart = 0;
        std::uint32_t publishCounter = 0;

        std::atomic<std::uint32_t> audioBlocks { 0 }, bypassedBlocks { 0 };
        std::uint32_t lastAudioBlocks = 0, lastBypassedBlocks = 0;
        std::uint64_t lastAudioMs = 0, lastBypassedMs = 0;

        // Master mode: the DAW's playhead, written by the audio thread (plain atomic stores, no locks).
        std::atomic<bool> phValid { false }, phPlaying { false }, phHasBars { false };
        std::atomic<double> phSeconds { 0.0 }, phPpq { 0.0 }, phBarStartPpq { 0.0 };
        std::atomic<int> phNumerator { 4 }, phDenominator { 4 };
        std::atomic<std::uint32_t> phBlocks { 0 };
        mutable std::uint32_t phLastBlocks = 0;
        mutable std::uint64_t phLastBlockMs = 0;

        // Master mode: the history (message thread only).
        void recordHistory (std::uint64_t now);
        history::HistoryRecorder history;
        std::vector<link::LinkedTrack> historyTracks;
        std::uint64_t lastViewRecordMs = 0;
        std::atomic<int> historySeconds { history::HistoryRecorder::defaultSeconds };
        std::atomic<float> motion { 0.0f };
        std::atomic<bool> freezeOnStop { false };

        std::atomic<int> linkMasterRoute { 0 };
        std::atomic<bool> linkSharedOk { false }, linkTableFull { false };

        mutable juce::CriticalSection identityLock;   // never taken on the audio thread
        TrackIdentity identity;
        std::atomic<std::uint32_t> identityVersion { 0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StuProcessor)
    };
}
