#pragma once

#include <atomic>
#include <cstdint>

namespace stu
{
    /** Everything a level analyzer measures, as plain numbers.
        Levels are in dB (dBFS / LUFS); silence is reported as MeterValues::silenceDb. */
    struct MeterValues
    {
        static constexpr float silenceDb = -100.0f;

        // Raw values (updated every 20 ms)
        float peakDb[2]      { silenceDb, silenceDb };   // highest sample in the last 20 ms, per channel
        float peakHoldDb[2]  { silenceDb, silenceDb };   // held for 1.5 s, then falls 20 dB/s
        float rmsDb[2]       { silenceDb, silenceDb };   // RMS over the last 300 ms, per channel
        float momentaryLufs  = silenceDb;                // 400 ms window (BS.1770)
        float shortTermLufs  = silenceDb;                // 3 s window
        float integratedLufs = silenceDb;                // whole programme, gated (EBU R128)
        float pan            = 0.0f;                     // -1 hard left .. 0 centre .. +1 hard right
        float width          = 0.0f;                     // 0 mono .. 1 fully wide
        float correlation    = 1.0f;                     // -1 .. +1

        // Full-mix extras (only measured when true peak is enabled, i.e. Master mode)
        float truePeakDb[2]  { silenceDb, silenceDb };   // highest true peak in the last 20 ms (dBTP)
        float truePeakMaxDb  = silenceDb;                // highest true peak since reset, both channels
        float loudnessRange  = 0.0f;                     // LRA in LU (EBU Tech 3342), since reset
        float balanceDb      = 0.0f;                     // right minus left loudness over 3 s (K-weighted), dB

        // Smoothed for display (levels: attack ~50 ms, release ~300 ms)
        float displayPeakDb[2]     { silenceDb, silenceDb };
        float displayRmsDb[2]      { silenceDb, silenceDb };
        float displayMomentaryLufs = silenceDb;
        float displayShortTermLufs = silenceDb;
        float displayPan           = 0.0f;
        float displayWidth         = 0.0f;
        float displayCorrelation   = 1.0f;
        float displayBalanceDb     = 0.0f;

        bool clipped = false;          // a sample reached 0 dBFS or more (stays on until reset)
        std::uint32_t sequence = 0;    // goes up by one with every update
    };

    /** Hands MeterValues from the audio thread to any number of readers without
        locks: every number is its own atomic. (A reader can see a mix of two
        consecutive updates, which is harmless for meters.) */
    class MeterReadings
    {
    public:
        void publish (const MeterValues& v) noexcept
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                store (peakDb[ch], v.peakDb[ch]);
                store (peakHoldDb[ch], v.peakHoldDb[ch]);
                store (rmsDb[ch], v.rmsDb[ch]);
                store (displayPeakDb[ch], v.displayPeakDb[ch]);
                store (displayRmsDb[ch], v.displayRmsDb[ch]);
            }

            store (momentaryLufs, v.momentaryLufs);
            store (shortTermLufs, v.shortTermLufs);
            store (integratedLufs, v.integratedLufs);
            store (pan, v.pan);
            store (width, v.width);
            store (correlation, v.correlation);
            store (displayMomentaryLufs, v.displayMomentaryLufs);
            store (displayShortTermLufs, v.displayShortTermLufs);
            store (displayPan, v.displayPan);
            store (displayWidth, v.displayWidth);
            store (displayCorrelation, v.displayCorrelation);
            store (truePeakDb[0], v.truePeakDb[0]);
            store (truePeakDb[1], v.truePeakDb[1]);
            store (truePeakMaxDb, v.truePeakMaxDb);
            store (loudnessRange, v.loudnessRange);
            store (balanceDb, v.balanceDb);
            store (displayBalanceDb, v.displayBalanceDb);
            clipped.store (v.clipped, std::memory_order_relaxed);
            sequence.store (v.sequence, std::memory_order_release);
        }

        MeterValues read() const noexcept
        {
            MeterValues v;
            v.sequence = sequence.load (std::memory_order_acquire);

            for (int ch = 0; ch < 2; ++ch)
            {
                v.peakDb[ch]        = load (peakDb[ch]);
                v.peakHoldDb[ch]    = load (peakHoldDb[ch]);
                v.rmsDb[ch]         = load (rmsDb[ch]);
                v.displayPeakDb[ch] = load (displayPeakDb[ch]);
                v.displayRmsDb[ch]  = load (displayRmsDb[ch]);
            }

            v.momentaryLufs        = load (momentaryLufs);
            v.shortTermLufs        = load (shortTermLufs);
            v.integratedLufs       = load (integratedLufs);
            v.pan                  = load (pan);
            v.width                = load (width);
            v.correlation          = load (correlation);
            v.displayMomentaryLufs = load (displayMomentaryLufs);
            v.displayShortTermLufs = load (displayShortTermLufs);
            v.displayPan           = load (displayPan);
            v.displayWidth         = load (displayWidth);
            v.displayCorrelation   = load (displayCorrelation);
            v.truePeakDb[0]        = load (truePeakDb[0]);
            v.truePeakDb[1]        = load (truePeakDb[1]);
            v.truePeakMaxDb        = load (truePeakMaxDb);
            v.loudnessRange        = load (loudnessRange);
            v.balanceDb            = load (balanceDb);
            v.displayBalanceDb     = load (displayBalanceDb);
            v.clipped              = clipped.load (std::memory_order_relaxed);
            return v;
        }

        std::uint32_t getSequence() const noexcept   { return sequence.load (std::memory_order_acquire); }

    private:
        using AF = std::atomic<float>;
        static void store (AF& a, float v) noexcept       { a.store (v, std::memory_order_relaxed); }
        static float load (const AF& a) noexcept          { return a.load (std::memory_order_relaxed); }

        AF peakDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF peakHoldDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF rmsDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF displayPeakDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF displayRmsDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF momentaryLufs { MeterValues::silenceDb }, shortTermLufs { MeterValues::silenceDb },
           integratedLufs { MeterValues::silenceDb };
        AF pan { 0.0f }, width { 0.0f }, correlation { 1.0f };
        AF displayMomentaryLufs { MeterValues::silenceDb }, displayShortTermLufs { MeterValues::silenceDb };
        AF displayPan { 0.0f }, displayWidth { 0.0f }, displayCorrelation { 1.0f };
        AF truePeakDb[2] { MeterValues::silenceDb, MeterValues::silenceDb };
        AF truePeakMaxDb { MeterValues::silenceDb }, loudnessRange { 0.0f };
        AF balanceDb { 0.0f }, displayBalanceDb { 0.0f };
        std::atomic<bool> clipped { false };
        std::atomic<std::uint32_t> sequence { 0 };

        static_assert (std::atomic<float>::is_always_lock_free, "meters need lock-free atomics");
    };
}
