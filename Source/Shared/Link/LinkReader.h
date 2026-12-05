#pragma once

#include <algorithm>
#include <vector>
#include "TrackLink.h"

namespace stu::link
{
    /** One connected track, as the Master sees it. */
    struct LinkedTrack
    {
        TrackData data;
        Route route = Route::none;
        std::uint64_t ageMs = 0;          // since its last update
        bool stale = false;               // no update for 500 ms (shown greyed out)
        ChannelTable* table = nullptr;    // where to send commands
        int slot = -1;
    };

    /** The Master side of the link. Message thread only. */
    class LinkReader
    {
    public:
        explicit LinkReader (LinkHub& h) : hub (h) {}

        /** Fills `tracks` with every track on the channel updated in the last 10 s.
            In-process entries win over shared-memory copies of the same track. */
        void collect (int channel, std::uint64_t now, std::vector<LinkedTrack>& tracks);

        /** Tells Tracks a Master is listening on this channel. */
        void writeMasterHeartbeat (int channel, std::uint64_t now);

        /** Sends "set Volume / Pan" to a track (NaN = leave unchanged). */
        static void sendCommand (const LinkedTrack& track, float volumeDb, float pan);

        bool isSharedMemoryAvailable (int channel)        { return hub.getSharedTable (channel) != nullptr; }
        juce::String getSharedMemoryProblem (int channel) { return hub.getSharedMemoryProblem (channel); }

    private:
        LinkHub& hub;
    };
}
