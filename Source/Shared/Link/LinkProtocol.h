#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

/** The data layout Track and Master instances use to talk to each other.

    The same layout is used for both routes:
      - the in-process table (instances inside one DAW process), and
      - named shared memory (instances in different processes, e.g. sandboxed
        plug-ins, and the StuSim test program).

    Everything here is plain fixed-size data (no pointers), so it can live in shared
    memory. All access to shared fields goes through std::atomic_ref.
    If the layout ever changes, bump layoutVersion (and the shared-memory name). */
namespace stu::link
{
    constexpr std::uint32_t magic         = 0x31555453;   // "STU1"
    constexpr std::uint32_t layoutVersion = 1;
    constexpr int numChannels     = 8;     // channel 1..8
    constexpr int slotsPerChannel = 128;

    constexpr std::uint64_t staleAfterMs   = 500;      // Master greys the track out
    constexpr std::uint64_t removeAfterMs  = 10000;    // Master hides it; the slot can be reused
    constexpr std::uint64_t masterAliveMs  = 1000;     // a Track considers the Master present
    constexpr int publishRateHz = 30;

    /** TrackData::flags */
    enum Flags : std::uint32_t
    {
        flagClipped    = 1u << 0,
        flagBypassed   = 1u << 1,   // the DAW is bypassing the plug-in
        flagNoAudio    = 1u << 2,   // the DAW isn't processing the plug-in at all
        flagSimulated  = 1u << 3,   // published by StuSim
        flagBus        = 1u << 4,   // the user marked this Track as a bus (submix / folder track)
    };

    /** Everything one Track publishes. Plain data, fixed size. */
    struct TrackData
    {
        std::uint8_t  id[16];               // unique track ID (saved with the session)
        char          name[64];             // UTF-8, zero-terminated
        std::uint32_t colourARGB;           // 0 = no colour
        std::uint32_t flags;

        float shortTermLufs, momentaryLufs, integratedLufs;
        float peakDb[2], peakHoldDb[2], rmsDb[2];
        float pan, width, correlation;

        float displayShortTermLufs, displayMomentaryLufs;
        float displayPeakDb[2], displayRmsDb[2];
        float displayPan, displayWidth, displayCorrelation;

        float volumeDb;                     // the Track's Volume setting
        float panSetting;                   // the Track's Pan setting, -1..+1

        std::uint32_t publishCounter;
        std::uint32_t reserved;
        std::uint64_t timestampMs;          // when this was published
        std::uint64_t idSinceMs;            // when this instance took this ID (for duplicate detection)
    };

    static_assert (std::is_trivially_copyable_v<TrackData>);
    static_assert (sizeof (TrackData) % 8 == 0);

    /** One track's slot. A seqlock protects the payload: the owner bumps `sequence` to
        an odd number, writes, then bumps it to even again. Readers retry if they see
        it change, so the writer never waits for anyone. */
    struct alignas (64) Slot
    {
        std::uint32_t state;          // 0 = free, 1 = claimed
        std::uint32_t sequence;       // seqlock counter
        std::uint64_t ownerToken;     // random number of the owning instance
        std::uint64_t heartbeatMs;    // last publish time; 0 = not published yet / released

        // Mailbox for Master -> Track commands. `command` holds two floats
        // (Volume dB, Pan -1..+1; NaN = leave unchanged). `commandSeq` goes up by one per command.
        std::uint64_t command;
        std::uint32_t commandSeq;
        std::uint32_t padding;

        std::uint32_t payload[sizeof (TrackData) / 4];
    };

    /** All slots of one channel, plus a small header. */
    struct alignas (64) ChannelTable
    {
        std::uint32_t magicNumber;
        std::uint32_t version;
        std::uint32_t slotCount;
        std::uint32_t slotSize;
        std::uint64_t masterHeartbeatMs;   // a Master on this channel writes this 30x per second
        std::uint64_t reserved[5];

        Slot slots[slotsPerChannel];
    };

    static_assert (std::is_trivially_copyable_v<ChannelTable>);

    //==============================================================================
    // Atomic access to plain fields (works the same in normal and shared memory).
    template <typename T>
    inline T load (const T& field, std::memory_order order = std::memory_order_acquire) noexcept
    {
        return std::atomic_ref<T> (const_cast<T&> (field)).load (order);
    }

    template <typename T>
    inline void store (T& field, T value, std::memory_order order = std::memory_order_release) noexcept
    {
        std::atomic_ref<T> (field).store (value, order);
    }

    template <typename T>
    inline bool compareExchange (T& field, T& expected, T desired) noexcept
    {
        return std::atomic_ref<T> (field).compare_exchange_strong (expected, desired, std::memory_order_acq_rel);
    }

    /** Sets up a table's header if it is brand new; returns false if it holds another layout. */
    inline bool initialiseOrValidate (ChannelTable& table) noexcept
    {
        if (load (table.magicNumber) == 0)
        {
            // Two processes may do this at the same time; they write identical values.
            store (table.version, layoutVersion);
            store (table.slotCount, (std::uint32_t) slotsPerChannel);
            store (table.slotSize, (std::uint32_t) sizeof (Slot));
            store (table.magicNumber, magic);
        }

        return load (table.magicNumber) == magic
            && load (table.version) == layoutVersion
            && load (table.slotCount) == (std::uint32_t) slotsPerChannel
            && load (table.slotSize) == (std::uint32_t) sizeof (Slot);
    }

    //==============================================================================
    /** Seqlock write. Only the slot's owner may call this. Never blocks. */
    inline void writeTrackData (Slot& slot, const TrackData& data) noexcept
    {
        std::uint32_t words[sizeof (TrackData) / 4];
        std::memcpy (words, &data, sizeof (TrackData));

        const auto seq = load (slot.sequence, std::memory_order_relaxed);
        store (slot.sequence, seq + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        for (size_t i = 0; i < std::size (words); ++i)
            store (slot.payload[i], words[i], std::memory_order_relaxed);

        store (slot.sequence, seq + 2, std::memory_order_release);
        store (slot.heartbeatMs, data.timestampMs, std::memory_order_release);
    }

    /** Seqlock read. Returns false if the slot was being written every time we tried. */
    inline bool readTrackData (const Slot& slot, TrackData& out, int attempts = 4) noexcept
    {
        std::uint32_t words[sizeof (TrackData) / 4];

        for (int attempt = 0; attempt < attempts; ++attempt)
        {
            const auto before = load (slot.sequence, std::memory_order_acquire);

            if ((before & 1u) != 0)
                continue;   // a write is in progress

            for (size_t i = 0; i < std::size (words); ++i)
                words[i] = load (slot.payload[i], std::memory_order_relaxed);

            std::atomic_thread_fence (std::memory_order_acquire);

            if (load (slot.sequence, std::memory_order_relaxed) == before)
            {
                std::memcpy (&out, words, sizeof (TrackData));
                out.name[sizeof (out.name) - 1] = 0;
                return true;
            }
        }

        return false;
    }

    //==============================================================================
    inline std::uint64_t packCommand (float volumeDb, float pan) noexcept
    {
        std::uint32_t a, b;
        std::memcpy (&a, &volumeDb, 4);
        std::memcpy (&b, &pan, 4);
        return (std::uint64_t) a | ((std::uint64_t) b << 32);
    }

    inline void unpackCommand (std::uint64_t packed, float& volumeDb, float& pan) noexcept
    {
        const auto a = (std::uint32_t) (packed & 0xffffffffu);
        const auto b = (std::uint32_t) (packed >> 32);
        std::memcpy (&volumeDb, &a, 4);
        std::memcpy (&pan, &b, 4);
    }

    /** Master side: ask the slot's owner to change Volume and/or Pan (NaN = leave unchanged). */
    inline void sendCommand (Slot& slot, float volumeDb, float pan) noexcept
    {
        store (slot.command, packCommand (volumeDb, pan), std::memory_order_release);
        std::atomic_ref<std::uint32_t> (slot.commandSeq).fetch_add (1, std::memory_order_acq_rel);
    }

    /** A system-wide clock in milliseconds (the same in every process). */
    std::uint64_t nowMs() noexcept;
}
