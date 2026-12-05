// Unit tests for Track mode's mix controls and measurements, using generated signals.
#include <juce_audio_basics/juce_audio_basics.h>
#include "Track/TrackChain.h"

namespace stu
{
namespace
{
    constexpr double pi = 3.14159265358979323846;

    /** Fills a buffer with a sine (per-channel amplitudes; phase continues across calls). */
    struct SineGenerator
    {
        double frequency = 1000.0, sampleRate = 48000.0, phase = 0.0;

        void fill (juce::AudioBuffer<float>& buffer, float ampLeft, float ampRight, bool antiPhase = false)
        {
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const auto s = (float) std::sin (phase);
                buffer.setSample (0, i, s * ampLeft);

                if (buffer.getNumChannels() > 1)
                    buffer.setSample (1, i, (antiPhase ? -s : s) * ampRight);

                phase += 2.0 * pi * frequency / sampleRate;

                if (phase > 2.0 * pi)
                    phase -= 2.0 * pi;
            }
        }
    };

    float dbToGain (float db)   { return std::pow (10.0f, db / 20.0f); }

    /** Runs `seconds` of signal through a chain in blocks of `blockSize`; returns the last values. */
    template <typename FillFn>
    MeterValues run (TrackChain& chain, int numChannels, double seconds, int blockSize, double sampleRate,
                     bool trackMode, FillFn&& fill)
    {
        juce::AudioBuffer<float> buffer (numChannels, blockSize);
        const auto total = (juce::int64) (seconds * sampleRate);

        for (juce::int64 done = 0; done < total; done += blockSize)
        {
            const int n = (int) juce::jmin ((juce::int64) blockSize, total - done);
            buffer.setSize (numChannels, n, false, false, true);
            fill (buffer);
            chain.process (buffer, trackMode);
        }

        return chain.getAnalyzer().getLatest();
    }

    MeterValues runSine (float ampLeft, float ampRight, double seconds = 4.0, double sampleRate = 48000.0,
                         int blockSize = 512, float volumeDb = 0.0f, float pan = 0.0f, bool antiPhase = false)
    {
        TrackChain chain;
        chain.prepare (sampleRate, 2, 2, volumeDb, pan);
        chain.setParameters (volumeDb, pan);
        SineGenerator gen { 1000.0, sampleRate };
        return run (chain, 2, seconds, blockSize, sampleRate, true,
                    [&] (auto& b) { gen.fill (b, ampLeft, ampRight, antiPhase); });
    }
}

//==============================================================================
class TrackMeasurementTests final : public juce::UnitTest
{
public:
    TrackMeasurementTests() : juce::UnitTest ("Track measurements", "Stu-Stu-Studio") {}

    void runTest() override
    {
        juce::ScopedNoDenormals noDenormals;

        beginTest ("Centred sine -> pan 0, width 0");
        {
            const auto m = runSine (0.5f, 0.5f);
            expectWithinAbsoluteError (m.pan, 0.0f, 0.01f);
            expectWithinAbsoluteError (m.width, 0.0f, 0.01f);
            expectWithinAbsoluteError (m.correlation, 1.0f, 0.01f);
        }

        beginTest ("Hard-left sine -> pan -1");
        {
            const auto m = runSine (0.5f, 0.0f);
            expectWithinAbsoluteError (m.pan, -1.0f, 0.01f);
            expectWithinAbsoluteError (m.width, 0.0f, 0.01f);   // one-sided = mono source
        }

        beginTest ("Hard-right sine -> pan +1");
        expectWithinAbsoluteError (runSine (0.0f, 0.5f).pan, 1.0f, 0.01f);

        beginTest ("Sine peaking at -20 dBFS -> about -23 dBFS RMS, -20 dBFS peak");
        {
            const auto m = runSine (dbToGain (-20.0f), dbToGain (-20.0f));
            expectWithinAbsoluteError (m.rmsDb[0], -23.01f, 0.05f);
            expectWithinAbsoluteError (m.rmsDb[1], -23.01f, 0.05f);
            expectWithinAbsoluteError (m.peakDb[0], -20.0f, 0.05f);
            expectWithinAbsoluteError (m.peakHoldDb[0], -20.0f, 0.05f);
            expect (! m.clipped);
        }

        beginTest ("Stereo 1 kHz sine at -23 dBFS -> -23.0 LUFS +-0.1 (EBU Tech 3341), all sample rates");
        for (const double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            const auto m = runSine (dbToGain (-23.0f), dbToGain (-23.0f), 20.0, sr);
            logMessage ("  " + juce::String (sr) + " Hz: integrated " + juce::String (m.integratedLufs, 3)
                        + ", momentary " + juce::String (m.momentaryLufs, 3)
                        + ", short-term " + juce::String (m.shortTermLufs, 3));
            expectWithinAbsoluteError (m.integratedLufs, -23.0f, 0.1f);
            expectWithinAbsoluteError (m.momentaryLufs, -23.0f, 0.1f);
            expectWithinAbsoluteError (m.shortTermLufs, -23.0f, 0.1f);
        }

        beginTest ("Any block size gives the same loudness (1, odd sizes, large)");
        for (const int blockSize : { 1, 7, 333, 4096 })
        {
            const auto m = runSine (dbToGain (-23.0f), dbToGain (-23.0f), 5.0, 48000.0, blockSize);
            expectWithinAbsoluteError (m.integratedLufs, -23.0f, 0.1f, "block size " + juce::String (blockSize));
        }

        beginTest ("Integrated loudness gating (EBU Tech 3341 case 3 style: -36 / -23 / -36 dBFS)");
        {
            TrackChain chain;
            chain.prepare (48000.0, 2, 2);
            SineGenerator gen;
            float amp = dbToGain (-36.0f);
            const auto fill = [&] (auto& b) { gen.fill (b, amp, amp); };
            run (chain, 2, 10.0, 480, 48000.0, true, fill);
            amp = dbToGain (-23.0f);
            run (chain, 2, 60.0, 480, 48000.0, true, fill);
            amp = dbToGain (-36.0f);
            const auto m = run (chain, 2, 10.0, 480, 48000.0, true, fill);
            expectWithinAbsoluteError (m.integratedLufs, -23.0f, 0.1f);
        }

        beginTest ("Volume -6 dB -> level 6 dB lower");
        {
            const auto ref = runSine (0.5f, 0.5f);
            const auto low = runSine (0.5f, 0.5f, 4.0, 48000.0, 512, -6.0f);
            expectWithinAbsoluteError (low.rmsDb[0] - ref.rmsDb[0], -6.0f, 0.05f);
            expectWithinAbsoluteError (low.shortTermLufs - ref.shortTermLufs, -6.0f, 0.05f);
            expectWithinAbsoluteError (low.peakDb[0] - ref.peakDb[0], -6.0f, 0.05f);
        }

        beginTest ("Pan +100 on a stereo track -> pan reading near +1");
        expectWithinAbsoluteError (runSine (0.5f, 0.5f, 4.0, 48000.0, 512, 0.0f, 1.0f).pan, 1.0f, 0.01f);

        beginTest ("Mono track: constant-power pan, measured where it will sit");
        {
            for (const auto& [inCh, outCh] : { std::pair { 1, 2 }, std::pair { 1, 1 } })
            {
                for (const float panValue : { -1.0f, -0.5f, 0.0f, 0.4f, 1.0f })
                {
                    TrackChain chain;
                    chain.prepare (48000.0, inCh, outCh, 0.0f, panValue);
                    SineGenerator gen;
                    const auto m = run (chain, outCh, 2.0, 256, 48000.0, true,
                                        [&] (auto& b) { gen.fill (b, 0.5f, 0.5f); });
                    expectWithinAbsoluteError (m.pan, panValue, 0.01f,
                                               juce::String (inCh) + " in / " + juce::String (outCh) + " out");
                    expectWithinAbsoluteError (m.width, 0.0f, 0.01f);
                }
            }
        }

        beginTest ("Uncorrelated noise -> wide; anti-phase -> correlation -1");
        {
            TrackChain chain;
            chain.prepare (48000.0, 2, 2);
            juce::Random rng (42);
            const auto m = run (chain, 2, 2.0, 512, 48000.0, true, [&] (auto& b)
            {
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    b.setSample (0, i, rng.nextFloat() - 0.5f);
                    b.setSample (1, i, rng.nextFloat() - 0.5f);
                }
            });
            expectGreaterThan (m.width, 0.9f);
            expectWithinAbsoluteError (m.correlation, 0.0f, 0.1f);

            const auto anti = runSine (0.5f, 0.5f, 2.0, 48000.0, 512, 0.0f, 0.0f, true);
            expectWithinAbsoluteError (anti.correlation, -1.0f, 0.01f);
            expectWithinAbsoluteError (anti.width, 1.0f, 0.01f);
        }

        beginTest ("Quiet signal holds the last pan reading");
        {
            TrackChain chain;
            chain.prepare (48000.0, 2, 2);
            SineGenerator gen;
            float l = 0.5f, r = 0.1f;
            const auto fill = [&] (auto& b) { gen.fill (b, l, r); };
            const auto loud = run (chain, 2, 1.0, 512, 48000.0, true, fill);
            l = 0.0f; r = dbToGain (-80.0f);   // very quiet and on the other side
            const auto quiet = run (chain, 2, 1.0, 512, 48000.0, true, fill);
            // (The last loud audio takes 300 ms to leave the window, so allow a tiny drift.)
            expectWithinAbsoluteError (quiet.pan, loud.pan, 0.01f);
            expectLessThan (loud.pan, -0.5f);   // it did NOT jump to the quiet signal's side (+1)
        }

        beginTest ("Clip flag at 0 dBFS, and reset");
        {
            TrackChain chain;
            chain.prepare (48000.0, 2, 2);
            juce::AudioBuffer<float> b (2, 64);
            b.clear();
            b.setSample (1, 10, -1.0f);   // exactly 0 dBFS
            for (int i = 0; i < 20; ++i)
                chain.process (b, true);

            expect (chain.getAnalyzer().getLatest().clipped);

            b.clear();
            chain.getAnalyzer().requestPeakReset();
            for (int i = 0; i < 20; ++i)
                chain.process (b, true);

            expect (! chain.getAnalyzer().getLatest().clipped);

            b.setSample (0, 3, 0.999f);   // just under 0 dBFS: no clip
            for (int i = 0; i < 20; ++i)
                chain.process (b, true);

            expect (! chain.getAnalyzer().getLatest().clipped);
        }

        beginTest ("Audio is bit-identical at default Volume and Pan (stereo, mono, master mode)");
        {
            for (const auto& [inCh, outCh] : { std::pair { 2, 2 }, std::pair { 1, 1 }, std::pair { 1, 2 } })
            {
                for (const bool trackMode : { true, false })
                {
                    TrackChain chain;
                    chain.prepare (44100.0, inCh, outCh);
                    juce::Random rng (7);
                    juce::AudioBuffer<float> b (outCh, 333), original;
                    bool identical = true;

                    for (int block = 0; block < 50; ++block)
                    {
                        for (int ch = 0; ch < outCh; ++ch)
                            for (int i = 0; i < b.getNumSamples(); ++i)
                                b.setSample (ch, i, ch < inCh ? rng.nextFloat() * 2.0f - 1.0f : 0.0f);

                        original.makeCopyOf (b);
                        chain.process (b, trackMode);

                        for (int ch = 0; ch < outCh; ++ch)
                            identical = identical && std::memcmp (b.getReadPointer (ch), original.getReadPointer (juce::jmin (ch, inCh - 1)),
                                                                   sizeof (float) * (size_t) b.getNumSamples()) == 0;
                    }

                    expect (identical, juce::String (inCh) + " in / " + juce::String (outCh) + " out, "
                                       + (trackMode ? "Track" : "Master") + " mode");
                }
            }
        }

        beginTest ("Volume and Pan changes are smoothed (no jumps)");
        {
            TrackChain chain;
            chain.prepare (48000.0, 2, 2);
            juce::AudioBuffer<float> b (2, 2048);
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill (b.getWritePointer (ch), 1.0f, b.getNumSamples());

            chain.setParameters (-60.0f, 0.0f);   // jump to silence
            chain.process (b, true);

            float biggestStep = 0.0f;
            for (int i = 1; i < b.getNumSamples(); ++i)
                biggestStep = juce::jmax (biggestStep, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));

            expectLessThan (biggestStep, 0.01f);                   // ramped over ~20 ms
            expectWithinAbsoluteError (b.getSample (0, 2047), 0.0f, 1.0e-6f);
        }

        beginTest ("Silence reads as -inf and nothing breaks");
        {
            const auto m = runSine (0.0f, 0.0f, 1.0);
            expectEquals (m.integratedLufs, MeterValues::silenceDb);
            expectEquals (m.rmsDb[0], MeterValues::silenceDb);
            expect (std::isfinite (m.pan) && std::isfinite (m.width) && std::isfinite (m.correlation));
        }
    }
};

static TrackMeasurementTests trackMeasurementTests;
}
