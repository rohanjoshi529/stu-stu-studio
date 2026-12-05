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

        // Smoothed for display (levels: attack ~50 ms, release ~300 ms)
        float displayPeakDb[2]     { silenceDb, silenceDb };
        float displayRmsDb[2]      { silenceDb, silenceDb };
        float displayMomentaryLufs = silenceDb;
        float displayShortTermLufs = silenceDb;
        float displayPan           = 0.0f;
        float displayWidth         = 0.0f;
        float displayCorrelation   = 1.0f;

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
        std::atomic<bool> clipped { false };
        std::atomic<std::uint32_t> sequence { 0 };

        static_assert (std::atomic<float>::is_always_lock_free, "meters need lock-free atomics");
    };
}
