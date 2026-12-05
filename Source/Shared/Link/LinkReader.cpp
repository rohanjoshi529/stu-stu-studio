#include "LinkReader.h"

namespace stu::link
{
void LinkReader::collect (int channel, std::uint64_t now, std::vector<LinkedTrack>& tracks)
{
    tracks.clear();

    const auto scan = [&] (ChannelTable* table, Route route)
    {
        if (table == nullptr)
            return;

        for (int i = 0; i < slotsPerChannel; ++i)
        {
            auto& slot = table->slots[i];

            if (load (slot.state) != 1)
                continue;

            const auto beat = load (slot.heartbeatMs);

            if (beat == 0)
                continue;

            const auto age = now > beat ? now - beat : 0;

            if (age > removeAfterMs)
                continue;

            LinkedTrack t;

            if (! readTrackData (slot, t.data))
                continue;

            // The same track seen through both routes: keep the first (in-process) one.
            const bool duplicate = std::any_of (tracks.begin(), tracks.end(), [&t] (const LinkedTrack& o)
            {
                return std::memcmp (o.data.id, t.data.id, sizeof (t.data.id)) == 0;
            });

            if (duplicate)
                continue;

            t.route = route;
            t.ageMs = age;
            t.stale = age > staleAfterMs;
            t.table = table;
            t.slot = i;
            tracks.push_back (t);
        }
    };

    scan (&hub.getLocalTable (channel), Route::sameProcess);
    scan (hub.getSharedTable (channel), Route::sharedMemory);
}

void LinkReader::writeMasterHeartbeat (int channel, std::uint64_t now)
{
    store (hub.getLocalTable (channel).masterHeartbeatMs, now);

    if (auto* shared = hub.getSharedTable (channel))
        store (shared->masterHeartbeatMs, now);
}

void LinkReader::sendCommand (const LinkedTrack& track, float volumeDb, float pan)
{
    if (track.table != nullptr && track.slot >= 0 && track.slot < slotsPerChannel)
        stu::link::sendCommand (track.table->slots[track.slot], volumeDb, pan);
}
}
