#include "LinkHub.h"

namespace stu::link
{
LinkHub::LinkHub (juce::String sharedMemoryPrefix, bool useSharedMemory)
    : prefix (std::move (sharedMemoryPrefix)), sharedEnabled (useSharedMemory)
{
    for (auto& table : localTables)
    {
        table = std::make_unique<ChannelTable>();
        std::memset (table.get(), 0, sizeof (ChannelTable));
        initialiseOrValidate (*table);
    }
}

LinkHub::~LinkHub() = default;

LinkHub& LinkHub::get()
{
    static LinkHub hub;   // one per process (every instance runs from the same plug-in file)
    return hub;
}

juce::String LinkHub::sharedMemoryName (const juce::String& prefix, int channel)
{
    return prefix + "-v" + juce::String ((int) layoutVersion) + "-ch" + juce::String (juce::jlimit (1, numChannels, channel));
}

ChannelTable& LinkHub::getLocalTable (int channel)
{
    return *localTables[(size_t) index (channel)];
}

ChannelTable* LinkHub::getSharedTable (int channel)
{
    const auto i = (size_t) index (channel);
    const juce::ScopedLock sl (lock);

    if (! sharedTried[i])
    {
        sharedTried[i] = true;

        if (! sharedEnabled)
        {
            sharedProblems[i] = "turned off";
        }
        else
        {
            auto block = std::make_unique<SharedMemoryBlock>();

            if (! block->open (sharedMemoryName (prefix, channel), sizeof (ChannelTable)))
                sharedProblems[i] = block->getError();
            else if (! initialiseOrValidate (*static_cast<ChannelTable*> (block->getData())))
                sharedProblems[i] = "in use by an incompatible version";
            else
                sharedBlocks[i] = std::move (block);
        }
    }

    return sharedBlocks[i] != nullptr ? static_cast<ChannelTable*> (sharedBlocks[i]->getData()) : nullptr;
}

juce::String LinkHub::getSharedMemoryProblem (int channel)
{
    getSharedTable (channel);
    const juce::ScopedLock sl (lock);
    return sharedProblems[(size_t) index (channel)];
}
}
