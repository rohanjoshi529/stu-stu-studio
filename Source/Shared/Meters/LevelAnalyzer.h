#pragma once

#include <array>
#include <atomic>
#include "KWeighting.h"
#include "MeterReadings.h"

namespace stu
{
    /** Measures a stereo signal: peak (+hold) and RMS per channel, momentary /
        short-term / integrated loudness (ITU-R BS.1770-4, EBU R128 gating), pan
        position, stereo width, L/R correlation and clipping.

        How it stays light on CPU:
          - Per sample it only does a few multiply-adds and the two K-weighting
            filters per channel.
          - Everything else happens once per 20 ms "segment", using running totals
            kept in a small ring of segments (enough for the 3 s short-term window).
          - Integrated loudness uses a fixed-size histogram of 400 ms block
            loudness values, so memory never grows, however long the session is.

        Real-time safe: all memory is part of the object (fixed-size arrays); no
        allocation, locks, logging or I/O. Results go to a MeterReadings (atomics).
    */
    class LevelAnalyzer
    {
    public:
        static constexpr double segmentSeconds = 0.020;  // update interval
        static constexpr int momentarySegments = 20;     // 400 ms
        static constexpr int shortTermSegments = 150;    // 3 s
        static constexpr int rmsSegments       = 15;     // 300 ms for RMS / pan / width / correlation
        static constexpr int gateStepSegments  = 5;      // a new 400 ms gating block every 100 ms (75% overlap)
        static constexpr float quietThresholdDb = -60.0f; // below this, pan/width/correlation hold their last value

        LevelAnalyzer();

        /** Call before processing (not on the audio thread while processing). */
        void prepare (double sampleRate) noexcept;

        /** Clears every measurement (and the integrated loudness history). */
        void reset() noexcept;

        /** Measures one block. left/right may point to the same data (mono).
            gainLeft/gainRight are applied for measurement only (used to show where
            a mono track will be panned). Any block size, including 1, is fine. */
        void process (const float* left, const float* right, int numSamples,
                      float gainLeft = 1.0f, float gainRight = 1.0f) noexcept;

        /** Thread-safe requests (handled at the start of the next processed block). */
        void requestIntegratedReset() noexcept   { integratedResetRequested.store (true); }
        void requestPeakReset() noexcept         { peakResetRequested.store (true); }   // clip flag + peak hold

        const MeterReadings& getReadings() const noexcept   { return readings; }

        /** Values from the most recent update (audio thread / tests only). */
        const MeterValues& getLatest() const noexcept       { return values; }

    private:
        struct Segment
        {
            double kSum = 0.0;   // K-weighted sum of squares, both channels
            double l2 = 0.0, r2 = 0.0, lr = 0.0;
        };

        static constexpr int ringSize = shortTermSegments;
        static constexpr float histogramMinLufs = -70.0f;
        static constexpr float histogramStepLu = 0.05f;
        static constexpr int histogramBins = 1600;       // -70 .. +10 LUFS

        void finishSegment() noexcept;
        void addGatingBlock (double meanSquare) noexcept;
        float computeIntegrated() const noexcept;
        void clearIntegrated() noexcept;
        void clearPeaks() noexcept;

        static float smooth (float current, float target, float up, float down) noexcept;

        double sampleRate = 48000.0;
        int segmentLength = 960;
        int segmentPosition = 0;
        float attackCoeff = 0.3f, releaseCoeff = 0.06f, panCoeff = 0.12f;
        int peakHoldSegments = 75;
        float peakFallPerSegment = 0.4f;

        KWeightingFilter kLeft, kRight;

        Segment current;
        float currentPeak[2] { 0.0f, 0.0f };
        bool clippedSinceReset = false;

        std::array<Segment, ringSize> ring {};
        int writeIndex = 0;
        int segmentsFilled = 0;
        std::uint64_t segmentCount = 0;

        std::array<double, histogramBins> histogramEnergy {};
        std::array<std::uint32_t, histogramBins> histogramCount {};
        double gatedEnergyTotal = 0.0;
        std::uint64_t gatedBlockTotal = 0;

        int peakHoldCountdown[2] { 0, 0 };

        MeterValues values;
        MeterReadings readings;

        std::atomic<bool> integratedResetRequested { false }, peakResetRequested { false };
    };
}
