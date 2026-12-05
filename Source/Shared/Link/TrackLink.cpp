#include "TrackLink.h"

namespace stu::link
{
namespace
{
    std::uint64_t makeToken()
    {
        std::uint64_t t = 0;

        while (t == 0)
            t = (std::uint64_t) juce::Random::getSystemRandom().nextInt64()
              ^ ((std::uint64_t) juce::Time::getHighResolutionTicks() << 17);

        return t;
    }
}

TrackLink::TrackLink (LinkHub& h) : hub (h), token (makeToken()) {}

TrackLink::~TrackLink()
{
    release();
}

void TrackLink::setChannel (int newChannel)
{
    newChannel = juce::jlimit (1, numChannels, newChannel);

    if (newChannel == channel)
        return;

    release();
    channel = newChannel;
}

//==============================================================================
int TrackLink::claimSlot (ChannelTable& table, std::uint64_t owner, std::uint64_t now)
{
    // 1) A slot we already own.
    for (int i = 0; i < slotsPerChannel; ++i)
        if (load (table.slots[i].state) == 1 && load (table.slots[i].ownerToken) == owner)
            return i;

    // 2) A free slot.
    for (int i = 0; i < slotsPerChannel; ++i)
    {
        auto& slot = table.slots[i];
        std::uint32_t expected = 0;

        if (load (slot.state, std::memory_order_relaxed) == 0 && compareExchange (slot.state, expected, 1u))
        {
            store (slot.ownerToken, owner);
            store (slot.heartbeatMs, (std::uint64_t) 0);
            return i;
        }
    }

    // 3) A slot whose owner stopped updating more than 10 s ago (crashed / gone).
    for (int i = 0; i < slotsPerChannel; ++i)
    {
        auto& slot = table.slots[i];
        auto oldOwner = load (slot.ownerToken);
        const auto beat = load (slot.heartbeatMs);

        if (now > beat && now - beat > removeAfterMs && compareExchange (slot.ownerToken, oldOwner, owner))
        {
            store (slot.heartbeatMs, (std::uint64_t) 0);
            store (slot.state, 1u);
            return i;
        }
    }

    return -1;   // full
}

void TrackLink::releaseSlot (ChannelTable& table, int index, std::uint64_t owner)
{
    if (index < 0 || index >= slotsPerChannel)
        return;

    auto& slot = table.slots[index];

    if (load (slot.ownerToken) != owner)
        return;   // someone else took it over

    store (slot.heartbeatMs, (std::uint64_t) 0);
    store (slot.ownerToken, (std::uint64_t) 0);
    store (slot.state, 0u);
}

void TrackLink::release()
{
    if (localSlot >= 0)
        releaseSlot (hub.getLocalTable (channel), localSlot, token);

    if (sharedSlot >= 0)
        if (auto* shared = hub.getSharedTable (channel))
            releaseSlot (*shared, sharedSlot, token);

    localSlot = sharedSlot = -1;
}

//==============================================================================
bool TrackLink::publishTo (ChannelTable* table, int& slotIndex, std::uint32_t& lastCommandSeq,
                           const TrackData& data, std::uint64_t now)
{
    if (table == nullptr)
        return true;

    // Still ours? (Another process may have taken it over after we stalled for 10 s.)
    if (slotIndex >= 0 && load (table->slots[slotIndex].ownerToken) != token)
        slotIndex = -1;

    if (slotIndex < 0)
    {
        slotIndex = claimSlot (*table, token, now);

        if (slotIndex < 0)
            return false;

        lastCommandSeq = load (table->slots[slotIndex].commandSeq);   // ignore old commands
    }

    writeTrackData (table->slots[slotIndex], data);
    return true;
}

void TrackLink::publish (const TrackData& data, std::uint64_t now)
{
    const bool localOk  = publishTo (&hub.getLocalTable (channel), localSlot, lastLocalCommand, data, now);
    const bool sharedOk = publishTo (hub.getSharedTable (channel), sharedSlot, lastSharedCommand, data, now);
    tableFull = ! localOk || ! sharedOk;
}

//==============================================================================
bool TrackLink::takeCommandFrom (ChannelTable* table, int slotIndex, std::uint32_t& lastCommandSeq,
                                 float& volumeDb, float& pan)
{
    if (table == nullptr || slotIndex < 0)
        return false;

    auto& slot = table->slots[slotIndex];
    const auto seq = load (slot.commandSeq);

    if (seq == lastCommandSeq)
        return false;

    lastCommandSeq = seq;
    unpackCommand (load (slot.command), volumeDb, pan);   // only the newest command counts
    return true;
}

bool TrackLink::takeCommand (float& volumeDb, float& pan)
{
    float v1 = std::numeric_limits<float>::quiet_NaN(), p1 = v1, v2 = v1, p2 = v1;
    const bool a = takeCommandFrom (&hub.getLocalTable (channel), localSlot, lastLocalCommand, v1, p1);
    const bool b = takeCommandFrom (hub.getSharedTable (channel), sharedSlot, lastSharedCommand, v2, p2);

    if (! a && ! b)
        return false;

    volumeDb = a ? v1 : v2;
    pan      = a ? p1 : p2;

    if (a && b)   // both routes got one: take any value the in-process one didn't set
    {
        if (std::isnan (volumeDb)) volumeDb = v2;
        if (std::isnan (pan))      pan = p2;
    }

    return true;
}

//==============================================================================
bool TrackLink::shouldRegenerateId (const TrackData& mine, std::uint64_t now)
{
    const auto check = [&] (ChannelTable* table) -> bool
    {
        if (table == nullptr)
            return false;

        TrackData other;

        for (int i = 0; i < slotsPerChannel; ++i)
        {
            const auto& slot = table->slots[i];

            if (load (slot.state) != 1)
                continue;

            const auto owner = load (slot.ownerToken);
            const auto beat = load (slot.heartbeatMs);

            if (owner == token || beat == 0 || now < beat || now - beat > 2000)
                continue;

            if (! readTrackData (slot, other) || std::memcmp (other.id, mine.id, sizeof (mine.id)) != 0)
                continue;

            // Same ID in a different instance: whoever took the ID later gives way.
            if (mine.idSinceMs > other.idSinceMs || (mine.idSinceMs == other.idSinceMs && token > owner))
                return true;
        }

        return false;
    };

    return check (&hub.getLocalTable (channel)) || check (hub.getSharedTable (channel));
}

Route TrackLink::findMaster (std::uint64_t now)
{
    const auto alive = [now] (const ChannelTable* table)
    {
        if (table == nullptr)
            return false;

        const auto beat = load (table->masterHeartbeatMs);
        return beat != 0 && now >= beat && now - beat <= masterAliveMs;
    };

    if (alive (&hub.getLocalTable (channel)))  return Route::sameProcess;
    if (alive (hub.getSharedTable (channel)))  return Route::sharedMemory;
    return Route::none;
}
}
