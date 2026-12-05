#pragma once

#include "TrackGainPan.h"
#include "Shared/Meters/LevelAnalyzer.h"

namespace stu
{
    /** Everything that happens to the audio in one instance, in order:
          1. mono-to-stereo up-mix (if the track is mono in, stereo out)
          2. Volume and Pan (Track mode only)
          3. measuring the result
        Kept separate from the plug-in class so the unit tests can drive it directly. */
    class TrackChain
    {
    public:
        void prepare (double sampleRate, int numInputChannels, int numOutputChannels,
                      float volumeDb = 0.0f, float pan = 0.0f)
        {
            numIn  = juce::jlimit (1, 2, numInputChannels);
            numOut = juce::jlimit (1, 2, numOutputChannels);

            const auto layout = numOut == 1 ? TrackGainPan::Layout::mono
                              : numIn == 1  ? TrackGainPan::Layout::monoToStereo
                                            : TrackGainPan::Layout::stereo;
            gainPan.prepare (sampleRate, layout);
            gainPan.setTargets (volumeDb, pan);
            gainPan.snapToTargets();
            analyzer.prepare (sampleRate);
        }

        /** volumeDb -60..+12, pan -1..+1 (call every block; cheap). */
        void setParameters (float volumeDb, float pan) noexcept   { gainPan.setTargets (volumeDb, pan); }

        /** applyMix = true in Track mode (Volume/Pan active), false in Master mode
            (which also switches on the full-mix measurements: true peak, LRA). */
        void process (juce::AudioBuffer<float>& buffer, bool applyMix) noexcept
        {
            const int numSamples = buffer.getNumSamples();
            const int numChannels = buffer.getNumChannels();

            if (numSamples <= 0 || numChannels <= 0)
                return;

            if (numIn == 1 && numOut == 2 && numChannels >= 2)
                buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);   // mono source on both sides

            if (applyMix)
            {
                if (! mixWasApplied)
                    gainPan.snapToTargets();

                gainPan.process (buffer);
            }

            mixWasApplied = applyMix;
            analyzer.setFullMixAnalysis (! applyMix);   // Master mode: true peak + loudness range

            const float* left  = buffer.getReadPointer (0);
            const float* right = numChannels > 1 && numOut > 1 ? buffer.getReadPointer (1) : left;

            analyzer.process (left, right, numSamples,
                              applyMix ? gainPan.getMeasureGainLeft()  : 1.0f,
                              applyMix ? gainPan.getMeasureGainRight() : 1.0f);
        }

        LevelAnalyzer& getAnalyzer() noexcept               { return analyzer; }
        const LevelAnalyzer& getAnalyzer() const noexcept   { return analyzer; }

    private:
        TrackGainPan gainPan;
        LevelAnalyzer analyzer;
        int numIn = 2, numOut = 2;
        bool mixWasApplied = true;
    };
}
