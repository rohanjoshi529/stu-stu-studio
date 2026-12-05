#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginMode.h"
#include "Track/TrackChain.h"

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
    class StuProcessor final : public juce::AudioProcessor,
                               public juce::ChangeBroadcaster   // tells the editor about mode / state changes
    {
    public:
        StuProcessor();
        ~StuProcessor() override = default;

        //== Audio ==================================================================
        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;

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

        //== Track name and colour ==================================================
        void updateTrackProperties (const TrackProperties&) override;   // from the DAW
        TrackIdentity getTrackIdentity() const;
        void setUserTrackName (const juce::String&);                     // message thread
        void setUserTrackColour (juce::Colour);                          // message thread
        std::uint32_t getTrackIdentityVersion() const noexcept { return identityVersion.load(); }

    private:
        static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

        juce::AudioProcessorValueTreeState parameters;
        std::atomic<float>* volumeParam = nullptr;
        std::atomic<float>* panParam    = nullptr;

        std::atomic<int> mode { static_cast<int> (PluginMode::track) };

        std::atomic<int> trackWidth { 0 }, trackHeight { 0 };
        std::atomic<int> masterWidth { 0 }, masterHeight { 0 };

        TrackChain chain;

        mutable juce::CriticalSection identityLock;   // never taken on the audio thread
        TrackIdentity identity;
        std::atomic<std::uint32_t> identityVersion { 0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StuProcessor)
    };
}
