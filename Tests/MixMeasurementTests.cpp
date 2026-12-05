// Unit tests for Master mode's full-mix measurements: EBU Tech 3341 loudness cases,
// true peak, EBU Tech 3342 loudness range, balance, loudness targets and the coverage check.
#include <juce_audio_basics/juce_audio_basics.h>
#include "Shared/Meters/LevelAnalyzer.h"
#include "Shared/Link/LinkReader.h"
#include "Master/MixAnalysis.h"

namespace stu
{
namespace
{
    constexpr double twoPi = 6.28318530717958647692;

    float dbToGain (float db)   { return std::pow (10.0f, db / 20.0f); }

    /** One piece of a test signal: a stereo sine (same on both sides unless rightDb is set). */
    struct Part
    {
        double seconds;
        float leftDb;
        float rightDb = 1000.0f;   // 1000 = same as left
    };

    /** Feeds parts of a 1 kHz (or other) sine to an analyzer, calling `check` after every block. */
    struct SignalRunner
    {
        double sampleRate = 48000.0;
        double frequency = 1000.0;
        double phase = 0.0;
        int blockSize = 512;

        template <typename CheckFn>
        void run (LevelAnalyzer& analyzer, std::initializer_list<Part> parts, CheckFn&& check)
        {
            std::vector<float> left ((size_t) blockSize), right ((size_t) blockSize);
            double t = 0.0;

            for (const auto& part : parts)
            {
                const float gl = dbToGain (part.leftDb);
                const float gr = part.rightDb > 999.0f ? gl : dbToGain (part.rightDb);
                auto remaining = (juce::int64) std::llround (part.seconds * sampleRate);

                while (remaining > 0)
                {
                    const int n = (int) juce::jmin ((juce::int64) blockSize, remaining);

                    for (int i = 0; i < n; ++i)
                    {
                        const auto s = (float) std::sin (phase);
                        left[(size_t) i] = s * gl;
                        right[(size_t) i] = s * gr;
                        phase = std::fmod (phase + twoPi * frequency / sampleRate, twoPi);
                    }

                    analyzer.process (left.data(), right.data(), n);
                    remaining -= n;
                    t += n / sampleRate;
                    check (analyzer.getLatest(), t);
                }
            }
        }

        void run (LevelAnalyzer& analyzer, std::initializer_list<Part> parts)
        {
            run (analyzer, parts, [] (const MeterValues&, double) {});
        }
    };

    LevelAnalyzer& makeMasterAnalyzer (std::unique_ptr<LevelAnalyzer>& holder, double sampleRate)
    {
        holder = std::make_unique<LevelAnalyzer>();   // large object: keep it off the stack
        holder->prepare (sampleRate);
        holder->setFullMixAnalysis (true);
        return *holder;
    }
}

//==============================================================================
class MixMeasurementTests final : public juce::UnitTest
{
public:
    MixMeasurementTests() : juce::UnitTest ("Full-mix measurements (Master)", "Stu-Stu-Studio") {}

    /** Integrated loudness at the end of a Tech 3341 sequence. */
    float integratedOf (std::initializer_list<Part> parts, double sampleRate = 48000.0, int blockSize = 512)
    {
        std::unique_ptr<LevelAnalyzer> holder;
        auto& a = makeMasterAnalyzer (holder, sampleRate);
        SignalRunner gen { sampleRate };
        gen.blockSize = blockSize;
        gen.run (a, parts);
        return a.getLatest().integratedLufs;
    }

    float loudnessRangeOf (std::initializer_list<Part> parts)
    {
        std::unique_ptr<LevelAnalyzer> holder;
        auto& a = makeMasterAnalyzer (holder, 48000.0);
        SignalRunner gen;
        gen.run (a, parts);
        return a.getLatest().loudnessRange;
    }

    /** True peak of a sine at `frequency` with a start phase (degrees) and amplitude (dBFS). */
    MeterValues truePeakOf (double sampleRate, double frequency, double phaseDegrees, float amplitudeDb)
    {
        std::unique_ptr<LevelAnalyzer> holder;
        auto& a = makeMasterAnalyzer (holder, sampleRate);
        SignalRunner gen { sampleRate, frequency, phaseDegrees * twoPi / 360.0 };
        gen.run (a, { { 0.5, amplitudeDb } });
        // Measure the steady sine only: the abrupt start itself has a (real) overshoot.
        a.requestIntegratedReset();
        gen.run (a, { { 1.5, amplitudeDb } });
        return a.getLatest();
    }

    void runTest() override
    {
        juce::ScopedNoDenormals noDenormals;

        //== EBU Tech 3341 (stereo 1 kHz sine; expected values +-0.1 LU) ===========
        beginTest ("EBU Tech 3341 case 1: -23 dBFS for 20 s -> M, S, I = -23.0 LUFS");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            gen.run (a, { { 20.0, -23.0f } });
            const auto m = a.getLatest();
            expectWithinAbsoluteError (m.momentaryLufs, -23.0f, 0.1f);
            expectWithinAbsoluteError (m.shortTermLufs, -23.0f, 0.1f);
            expectWithinAbsoluteError (m.integratedLufs, -23.0f, 0.1f);
        }

        beginTest ("EBU Tech 3341 case 2: -33 dBFS for 20 s -> M, S, I = -33.0 LUFS");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            gen.run (a, { { 20.0, -33.0f } });
            const auto m = a.getLatest();
            expectWithinAbsoluteError (m.momentaryLufs, -33.0f, 0.1f);
            expectWithinAbsoluteError (m.shortTermLufs, -33.0f, 0.1f);
            expectWithinAbsoluteError (m.integratedLufs, -33.0f, 0.1f);
        }

        beginTest ("EBU Tech 3341 case 3: -36 / -23 / -36 dBFS (10/60/10 s) -> I = -23.0 (relative gate)");
        expectWithinAbsoluteError (integratedOf ({ { 10.0, -36.0f }, { 60.0, -23.0f }, { 10.0, -36.0f } }), -23.0f, 0.1f);

        beginTest ("EBU Tech 3341 case 4: -72 / -36 / -23 / -36 / -72 dBFS -> I = -23.0 (both gates)");
        expectWithinAbsoluteError (integratedOf ({ { 10.0, -72.0f }, { 10.0, -36.0f }, { 60.0, -23.0f },
                                                   { 10.0, -36.0f }, { 10.0, -72.0f } }), -23.0f, 0.1f);

        beginTest ("EBU Tech 3341 case 5: -26 / -20 / -26 dBFS (20/20.1/20 s) -> I = -23.0");
        expectWithinAbsoluteError (integratedOf ({ { 20.0, -26.0f }, { 20.1, -20.0f }, { 20.0, -26.0f } }), -23.0f, 0.1f);

        beginTest ("EBU Tech 3341 cases 1-5 at 44.1, 96 and 192 kHz, odd block size");
        for (const double sr : { 44100.0, 96000.0, 192000.0 })
        {
            expectWithinAbsoluteError (integratedOf ({ { 20.0, -23.0f } }, sr, 333), -23.0f, 0.1f);
            expectWithinAbsoluteError (integratedOf ({ { 10.0, -36.0f }, { 60.0, -23.0f }, { 10.0, -36.0f } }, sr, 333), -23.0f, 0.1f);
            expectWithinAbsoluteError (integratedOf ({ { 20.0, -26.0f }, { 20.1, -20.0f }, { 20.0, -26.0f } }, sr, 333), -23.0f, 0.1f);
        }

        beginTest ("EBU Tech 3341 short-term: 1.34 s at -20 / 1.66 s at -30 dBFS, repeated -> S = -23.0 throughout");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            float lowest = 0.0f, highest = -200.0f;
            gen.blockSize = 480;   // 10 ms: check after every 20 ms update
            gen.run (a, { { 1.34, -20.0f }, { 1.66, -30.0f }, { 1.34, -20.0f }, { 1.66, -30.0f },
                             { 1.34, -20.0f }, { 1.66, -30.0f }, { 1.34, -20.0f }, { 1.66, -30.0f },
                             { 1.34, -20.0f }, { 1.66, -30.0f } },
                        [&] (const MeterValues& m, double t)
                        {
                            if (t > 3.05)
                            {
                                lowest = juce::jmin (lowest, m.shortTermLufs);
                                highest = juce::jmax (highest, m.shortTermLufs);
                            }
                        });
            expectWithinAbsoluteError (lowest, -23.0f, 0.1f);
            expectWithinAbsoluteError (highest, -23.0f, 0.1f);
        }

        beginTest ("EBU Tech 3341 momentary: 0.18 s at -20 / 0.22 s at -30 dBFS, repeated -> M = -23.0 throughout");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            float lowest = 0.0f, highest = -200.0f;
            gen.blockSize = 480;

            for (int i = 0; i < 20; ++i)
            {
                gen.run (a, { { 0.18, -20.0f }, { 0.22, -30.0f } },
                            [&, i] (const MeterValues& m, double)
                            {
                                if (i > 0)
                                {
                                    lowest = juce::jmin (lowest, m.momentaryLufs);
                                    highest = juce::jmax (highest, m.momentaryLufs);
                                }
                            });
            }

            expectWithinAbsoluteError (lowest, -23.0f, 0.1f);
            expectWithinAbsoluteError (highest, -23.0f, 0.1f);
        }

        //== True peak (Tech 3341 cases 15-19 style; expected -6.0 dBTP +0.2 / -0.4) ==
        beginTest ("True peak: fs/4 at 0 and 45 degrees, fs/6 at 60, fs/8 at 67.5 (-6 dBFS) -> -6.0 dBTP");
        {
            struct Case { double divisor, phase; };

            for (const auto c : { Case { 4.0, 0.0 }, Case { 4.0, 45.0 }, Case { 6.0, 60.0 }, Case { 8.0, 67.5 } })
            {
                const auto m = truePeakOf (48000.0, 48000.0 / c.divisor, c.phase, -6.0f);
                expect (m.truePeakMaxDb <= -6.0f + 0.2f && m.truePeakMaxDb >= -6.0f - 0.4f,
                        "fs/" + juce::String (c.divisor) + " at " + juce::String (c.phase) + " deg: "
                          + juce::String (m.truePeakMaxDb, 2) + " dBTP");
            }
        }

        beginTest ("True peak: inter-sample peak above 0 dBFS is caught (+3 dBTP, samples at 0 dBFS)");
        {
            const auto m = truePeakOf (48000.0, 12000.0, 45.0, 3.0103f);
            expectWithinAbsoluteError (juce::jmax (m.peakHoldDb[0], m.peakHoldDb[1]), 0.0f, 0.05f);   // sample peak
            expect (m.truePeakMaxDb <= 3.0f + 0.2f && m.truePeakMaxDb >= 3.0f - 0.4f,
                    "got " + juce::String (m.truePeakMaxDb, 2) + " dBTP");
        }

        beginTest ("True peak at 44.1, 96 and 192 kHz: 997 Hz sine at -6 dBFS -> -6.0 dBTP");
        for (const double sr : { 44100.0, 96000.0, 192000.0 })
        {
            const auto m = truePeakOf (sr, 997.0, 30.0, -6.0f);
            expect (m.truePeakMaxDb <= -6.0f + 0.2f && m.truePeakMaxDb >= -6.0f - 0.4f,
                    juce::String (sr) + " Hz: " + juce::String (m.truePeakMaxDb, 2) + " dBTP");
        }

        beginTest ("True peak is not measured in Track mode, and Reset clears it");
        {
            auto a = std::make_unique<LevelAnalyzer>();
            a->prepare (48000.0);
            SignalRunner gen;
            gen.run (*a, { { 1.0, -6.0f } });
            expectEquals (a->getLatest().truePeakMaxDb, MeterValues::silenceDb);

            a->setFullMixAnalysis (true);
            gen.run (*a, { { 1.0, -6.0f } });
            expect (a->getLatest().truePeakMaxDb > -6.5f);

            a->requestIntegratedReset();
            gen.run (*a, { { 0.5, -40.0f } });
            expect (a->getLatest().truePeakMaxDb < -39.0f);
        }

        //== Loudness range (EBU Tech 3342; expected +-1 LU) ======================
        beginTest ("EBU Tech 3342 case 1: -20 then -30 dBFS (20 s each) -> LRA 10");
        expectWithinAbsoluteError (loudnessRangeOf ({ { 20.0, -20.0f }, { 20.0, -30.0f } }), 10.0f, 1.0f);

        beginTest ("EBU Tech 3342 case 2: -20 then -15 dBFS -> LRA 5");
        expectWithinAbsoluteError (loudnessRangeOf ({ { 20.0, -20.0f }, { 20.0, -15.0f } }), 5.0f, 1.0f);

        beginTest ("EBU Tech 3342 case 3: -40 then -20 dBFS -> LRA 20");
        expectWithinAbsoluteError (loudnessRangeOf ({ { 20.0, -40.0f }, { 20.0, -20.0f } }), 20.0f, 1.0f);

        beginTest ("EBU Tech 3342 case 4: -50 / -35 / -20 / -35 / -50 dBFS -> LRA 15");
        expectWithinAbsoluteError (loudnessRangeOf ({ { 20.0, -50.0f }, { 20.0, -35.0f }, { 20.0, -20.0f },
                                                      { 20.0, -35.0f }, { 20.0, -50.0f } }), 15.0f, 1.0f);

        beginTest ("Loudness range of a steady signal is 0; Reset clears it (only new audio counts)");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            gen.run (a, { { 20.0, -20.0f }, { 20.0, -30.0f } });
            expect (a.getLatest().loudnessRange > 9.0f);
            a.requestIntegratedReset();
            gen.run (a, { { 10.0, -25.0f } });
            expectWithinAbsoluteError (a.getLatest().loudnessRange, 0.0f, 0.2f);
        }

        //== Balance =============================================================
        beginTest ("Balance: equal sides -> 0 dB; left 6 dB louder -> -6 dB; holds in silence");
        {
            std::unique_ptr<LevelAnalyzer> holder;
            auto& a = makeMasterAnalyzer (holder, 48000.0);
            SignalRunner gen;
            gen.run (a, { { 4.0, -20.0f } });
            expectWithinAbsoluteError (a.getLatest().balanceDb, 0.0f, 0.05f);

            gen.run (a, { { 4.0, -20.0f, -26.0f } });
            expectWithinAbsoluteError (a.getLatest().balanceDb, -6.0f, 0.1f);

            gen.run (a, { { 4.0, -20.0f, -14.0f } });
            expectWithinAbsoluteError (a.getLatest().balanceDb, 6.0f, 0.1f);

            gen.run (a, { { 4.0, -120.0f } });
            expectWithinAbsoluteError (a.getLatest().balanceDb, 6.0f, 0.1f);
        }

        //== Loudness targets ====================================================
        beginTest ("Loudness targets: presets and distance from target / ceiling");
        {
            using namespace mix;
            expectEquals (presetLufs (TargetPreset::streaming, 0.0f), -14.0f);
            expectEquals (presetLufs (TargetPreset::appleMusic, 0.0f), -16.0f);
            expectEquals (presetLufs (TargetPreset::club, 0.0f), -9.0f);
            expectEquals (presetLufs (TargetPreset::custom, -18.5f), -18.5f);
            expectEquals (defaultCeilingDbtp, -1.0f);

            auto s = checkTarget (-12.0f, -0.5f, -14.0f, -1.0f);
            expect (s.hasLoudness && s.hasTruePeak);
            expectWithinAbsoluteError (s.loudnessOffLu, 2.0f, 1.0e-4f);
            expect (! s.onTarget);
            expect (s.overCeiling);
            expectWithinAbsoluteError (s.truePeakOverDb, 0.5f, 1.0e-4f);

            s = checkTarget (-16.3f, -3.0f, -16.0f, -1.0f);
            expect (s.onTarget && ! s.overCeiling);
            expectWithinAbsoluteError (s.truePeakOverDb, -2.0f, 1.0e-4f);

            s = checkTarget (MeterValues::silenceDb, MeterValues::silenceDb, -14.0f, -1.0f);
            expect (! s.hasLoudness && ! s.hasTruePeak);
        }

        //== Coverage check ======================================================
        beginTest ("Coverage: tracks explaining the whole mix, half of it, buses and silent tracks");
        {
            using namespace mix;
            std::vector<TrackContribution> t { { -23.0f }, { -23.0f } };   // two equal tracks = +3 dB
            auto c = computeCoverage (-19.99f, t.begin(), t.end());
            expect (c.valid);
            expectWithinAbsoluteError (c.unaccounted, 0.0f, 0.01f);
            expect (! shouldWarnAboutCoverage (c));

            t.pop_back();   // one track missing its Stu-Stu-Studio
            c = computeCoverage (-19.99f, t.begin(), t.end());
            expectWithinAbsoluteError (c.unaccounted, 0.5f, 0.01f);
            expect (shouldWarnAboutCoverage (c));

            t.push_back ({ -20.0f, true });   // a bus carrying everything: left out
            c = computeCoverage (-19.99f, t.begin(), t.end());
            expectWithinAbsoluteError (c.unaccounted, 0.5f, 0.01f);
            expectEquals (c.busesLeftOut, 1);
            expectEquals (c.tracksCounted, 1);

            t.push_back ({ -23.0f, false, false });   // greyed out (bypassed / stale): not counted
            c = computeCoverage (-19.99f, t.begin(), t.end());
            expectWithinAbsoluteError (c.unaccounted, 0.5f, 0.01f);

            c = computeCoverage (-80.0f, t.begin(), t.end());   // silent master: no verdict
            expect (! c.valid && ! shouldWarnAboutCoverage (c));
        }

        beginTest ("Coverage with real measurements: 3 noise tracks summed on a master");
        {
            constexpr int numTracks = 3;
            std::vector<std::unique_ptr<LevelAnalyzer>> trackMeters;

            for (int i = 0; i < numTracks; ++i)
            {
                trackMeters.push_back (std::make_unique<LevelAnalyzer>());
                trackMeters.back()->prepare (48000.0);
            }

            std::unique_ptr<LevelAnalyzer> holder;
            auto& master = makeMasterAnalyzer (holder, 48000.0);

            juce::Random random (1234);
            const int block = 480;
            std::vector<float> tl ((size_t) block), tr ((size_t) block), ml ((size_t) block), mr ((size_t) block);
            const float gains[numTracks] { 0.2f, 0.1f, 0.05f };

            for (int b = 0; b < 500; ++b)   // 5 s
            {
                std::fill (ml.begin(), ml.end(), 0.0f);
                std::fill (mr.begin(), mr.end(), 0.0f);

                for (int k = 0; k < numTracks; ++k)
                {
                    for (int i = 0; i < block; ++i)
                    {
                        tl[(size_t) i] = (random.nextFloat() * 2.0f - 1.0f) * gains[k];
                        tr[(size_t) i] = (random.nextFloat() * 2.0f - 1.0f) * gains[k];
                        ml[(size_t) i] += tl[(size_t) i];
                        mr[(size_t) i] += tr[(size_t) i];
                    }

                    trackMeters[(size_t) k]->process (tl.data(), tr.data(), block);
                }

                master.process (ml.data(), mr.data(), block);
            }

            std::vector<mix::TrackContribution> all;

            for (auto& m : trackMeters)
                all.push_back ({ m->getLatest().shortTermLufs });

            auto c = mix::computeCoverage (master.getLatest().shortTermLufs, all.begin(), all.end());
            expectWithinAbsoluteError (c.unaccounted, 0.0f, 0.05f);

            // Without the loudest track: 0.04 / (0.04 + 0.01 + 0.0025) = 76% missing.
            c = mix::computeCoverage (master.getLatest().shortTermLufs, all.begin() + 1, all.end());
            expectWithinAbsoluteError (c.unaccounted, 0.04f / 0.0525f, 0.05f);
            expect (mix::shouldWarnAboutCoverage (c));
        }

        //== Link: the Bus flag reaches the Master ================================
        beginTest ("Link: a Track marked as Bus is flagged in the Master's list");
        {
            link::LinkHub hub ("StuTestBus" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()).substring (0, 8), false);
            link::TrackLink busTrack (hub), normalTrack (hub);
            link::LinkReader reader (hub);
            const auto now = link::nowMs();

            link::TrackData d {};
            std::memset (d.id, 1, sizeof (d.id));
            d.flags = link::flagBus;
            d.timestampMs = d.idSinceMs = now;
            busTrack.publish (d, now);

            std::memset (d.id, 2, sizeof (d.id));
            d.flags = 0;
            normalTrack.publish (d, now);

            std::vector<link::LinkedTrack> tracks;
            reader.collect (1, now, tracks);
            expectEquals ((int) tracks.size(), 2);

            int buses = 0;
            for (const auto& t : tracks)
                buses += (t.data.flags & link::flagBus) != 0 ? 1 : 0;

            expectEquals (buses, 1);
        }
    }
};

static MixMeasurementTests mixMeasurementTests;
}
