#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace stu
{
    /** Track mode's own Volume and Pan, for DAWs where inserts sit before the fader.

        Real-time safe: no allocation, no locks. When Volume is 0 dB and Pan is centre
        (and no ramp is running) the buffer is not touched at all, so the audio stays
        bit-identical to the input.

        Pan is a stereo *balance*: centre leaves both sides untouched, turning it left
        gradually turns the right side down (and vice versa). This keeps centre at
        exactly 0 dB instead of the -3 dB dip some pan laws have.
    */
    class TrackGainPan
    {
    public:
        static constexpr float minVolumeDb = -60.0f;   // treated as silence (-inf)
        static constexpr float maxVolumeDb =  12.0f;

        void prepare (double sampleRate)
        {
            left.reset  (sampleRate, rampSeconds);
            right.reset (sampleRate, rampSeconds);
            left.setCurrentAndTargetValue  (targetLeft);
            right.setCurrentAndTargetValue (targetRight);
        }

        /** volumeDb: -60..+12 (-60 = silence). pan: -1 (left) .. +1 (right). */
        void setTargets (float volumeDb, float pan) noexcept
        {
            const float gain = volumeDb <= minVolumeDb ? 0.0f
                                                       : juce::Decibels::decibelsToGain (volumeDb);
            pan = juce::jlimit (-1.0f, 1.0f, pan);

            targetLeft  = gain * (pan > 0.0f ? 1.0f - pan : 1.0f);
            targetRight = gain * (pan < 0.0f ? 1.0f + pan : 1.0f);

            left.setTargetValue  (targetLeft);
            right.setTargetValue (targetRight);
        }

        /** Jump straight to the targets (used when the mode changes). */
        void snapToTargets() noexcept
        {
            left.setCurrentAndTargetValue  (targetLeft);
            right.setCurrentAndTargetValue (targetRight);
        }

        void process (juce::AudioBuffer<float>& buffer) noexcept
        {
            const int numSamples = buffer.getNumSamples();
            const int numChannels = buffer.getNumChannels();

            if (numSamples == 0 || numChannels == 0)
                return;

            applyTo (buffer, 0, left, numSamples);

            if (numChannels > 1)
                applyTo (buffer, 1, right, numSamples);
            else
                right.skip (numSamples);
        }

    private:
        static void applyTo (juce::AudioBuffer<float>& buffer, int channel,
                             juce::SmoothedValue<float>& g, int numSamples) noexcept
        {
            if (! g.isSmoothing())
            {
                const float value = g.getTargetValue();

                if (! juce::exactlyEqual (value, 1.0f))   // exactly unity -> leave samples untouched
                    buffer.applyGain (channel, 0, numSamples, value);

                return;
            }

            auto* data = buffer.getWritePointer (channel);

            for (int i = 0; i < numSamples; ++i)
                data[i] *= g.getNextValue();
        }

        static constexpr double rampSeconds = 0.02;   // 20 ms: smooth, no zipper noise

        juce::SmoothedValue<float> left, right;
        float targetLeft = 1.0f, targetRight = 1.0f;
    };
}
