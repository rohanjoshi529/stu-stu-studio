#pragma once

#include "LinkHub.h"

namespace stu::link
{
    enum class Route { none, sameProcess, sharedMemory };

    /** The Track side of the link: claims a slot on its channel (in-process table AND
        shared memory), publishes TrackData, picks up Volume/Pan commands from the
        Master, and spots duplicated track IDs. Message thread only. */
    class TrackLink
    {
    public:
        explicit TrackLink (LinkHub&);
        ~TrackLink();

        void setChannel (int channel);
        int getChannel() const noexcept   { return channel; }

        /** Publishes to both routes (claiming slots if needed). */
        void publish (const TrackData& data, std::uint64_t now);

        /** Frees this instance's slots (it disappears from the Master at once). */
        void release();

        /** True if another live instance uses the same ID and this one should take a
            new ID (the one that took the ID later gives way). */
        bool shouldRegenerateId (const TrackData& mine, std::uint64_t now);

        /** Returns true if the Master sent a new command. NaN = leave that value alone. */
        bool takeCommand (float& volumeDb, float& pan);

        /** Where (if anywhere) a Master on this channel was seen recently. */
        Route findMaster (std::uint64_t now);

        bool hasSharedSlot() const noexcept    { return sharedSlot >= 0; }
        bool isSharedMemoryAvailable()         { return hub.getSharedTable (channel) != nullptr; }
        bool isTableFull() const noexcept      { return tableFull; }
        std::uint64_t getToken() const noexcept { return token; }

        /** Slot helpers (also used by StuSim and the tests). */
        static int claimSlot (ChannelTable&, std::uint64_t token, std::uint64_t now);
        static void releaseSlot (ChannelTable&, int slot, std::uint64_t token);

    private:
        bool publishTo (ChannelTable*, int& slotIndex, std::uint32_t& lastCommandSeq, const TrackData&, std::uint64_t now);
        bool takeCommandFrom (ChannelTable*, int slotIndex, std::uint32_t& lastCommandSeq, float& volumeDb, float& pan);

        LinkHub& hub;
        std::uint64_t token;
        int channel = 1;
        int localSlot = -1, sharedSlot = -1;
        std::uint32_t lastLocalCommand = 0, lastSharedCommand = 0;
        bool tableFull = false;

        JUCE_DECLARE_NON_COPYABLE (TrackLink)
    };
}
