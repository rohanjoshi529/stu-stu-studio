#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace stu
{
    /** Track mode's own Volume and Pan, for DAWs where inserts sit before the fader.

        Pan laws:
          - Stereo track: *balance*. Centre leaves both sides untouched; turning left
            gradually turns the right side down (and vice versa).
          - Mono source (mono in, stereo out): *constant power* - the sound keeps the
            same loudness as it moves. Centre is 0 dB on both sides (so the default
            is bit-identical) and a hard pan is +3 dB on that side.
          - Mono in and mono out: only Volume changes the audio (the DAW pans
            after the plug-in). Pan still tells the meters where the track will sit.

        Changes are smoothed over 20 ms (no zipper noise). Real-time safe. When
        Volume is 0 dB and Pan is centre, and no ramp is running, the buffer is
        not touched at all, so the audio stays bit-identical.
    */
    class TrackGainPan
    {
    public:
        static constexpr float minVolumeDb = -60.0f;   // treated as silence (-inf)
        static constexpr float maxVolumeDb =  12.0f;

        enum class Layout { stereo, monoToStereo, mono };

        static float volumeToGain (float volumeDb) noexcept
        {
            return volumeDb <= minVolumeDb ? 0.0f : juce::Decibels::decibelsToGain (volumeDb);
        }

        /** pan: -1 (left) .. +1 (right) */
        static void balanceGains (float pan, float& left, float& right) noexcept
        {
            pan = juce::jlimit (-1.0f, 1.0f, pan);
            left  = pan > 0.0f ? 1.0f - pan : 1.0f;
            right = pan < 0.0f ? 1.0f + pan : 1.0f;
        }

        /** Constant-power (sin/cos) law, scaled so that centre is exactly 1.0 on both sides. */
        static void constantPowerGains (float pan, float& left, float& right) noexcept
        {
            pan = juce::jlimit (-1.0f, 1.0f, pan);

            if (juce::exactlyEqual (pan, 0.0f))
            {
                left = right = 1.0f;
                return;
            }

            const double angle = (pan + 1.0) * juce::MathConstants<double>::pi * 0.25;   // 0 .. pi/2
            left  = (float) juce::jmax (0.0, juce::MathConstants<double>::sqrt2 * std::cos (angle));
            right = (float) juce::jmax (0.0, juce::MathConstants<double>::sqrt2 * std::sin (angle));
        }

        void prepare (double sampleRate, Layout newLayout)
        {
            layout = newLayout;
            left.reset  (sampleRate, rampSeconds);
            right.reset (sampleRate, rampSeconds);
            snapToTargets();
        }

        Layout getLayout() const noexcept   { return layout; }

        /** volumeDb: -60..+12 (-60 = silence). pan: -1 (left) .. +1 (right). */
        void setTargets (float volumeDb, float pan) noexcept
        {
            const float gain = volumeToGain (volumeDb);
            float l = 1.0f, r = 1.0f;

            switch (layout)
            {
                case Layout::stereo:       balanceGains (pan, l, r); break;
                case Layout::monoToStereo: constantPowerGains (pan, l, r); break;
                case Layout::mono:         constantPowerGains (pan, measureLeft, measureRight); break;
            }

            targetLeft  = gain * l;
            targetRight = gain * r;
            left.setTargetValue  (targetLeft);
            right.setTargetValue (targetRight);
        }

        /** Jump straight to the targets (used when the mode changes). */
        void snapToTargets() noexcept
        {
            left.setCurrentAndTargetValue  (targetLeft);
            right.setCurrentAndTargetValue (targetRight);
        }

        /** Applies the gains. For monoToStereo, channel 1 must already hold a copy of channel 0. */
        void process (juce::AudioBuffer<float>& buffer) noexcept
        {
            const int numSamples = buffer.getNumSamples();
            const int numChannels = buffer.getNumChannels();

            if (numSamples <= 0 || numChannels <= 0)
                return;

            applyTo (buffer, 0, left, numSamples);

            if (numChannels > 1 && layout != Layout::mono)
                applyTo (buffer, 1, right, numSamples);
            else
                right.skip (numSamples);
        }

        /** For a mono-in/mono-out track: where Pan would place it (measurement only). */
        float getMeasureGainLeft() const noexcept    { return layout == Layout::mono ? measureLeft  : 1.0f; }
        float getMeasureGainRight() const noexcept   { return layout == Layout::mono ? measureRight : 1.0f; }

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

        static constexpr double rampSeconds = 0.02;   // 20 ms

        Layout layout = Layout::stereo;
        juce::SmoothedValue<float> left, right;
        float targetLeft = 1.0f, targetRight = 1.0f;
        float measureLeft = 1.0f, measureRight = 1.0f;
    };
}
