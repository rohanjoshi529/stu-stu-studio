#pragma once

#include <array>
#include <memory>
#include "LinkProtocol.h"
#include "SharedMemory.h"

namespace stu::link
{
    /** The process-wide "noticeboard": one in-process table per channel (the main
        route) and, opened on demand, one named shared-memory table per channel
        (the fallback route for plug-ins running in other processes).

        Use LinkHub::get() in the plug-in. Tests make their own hubs with a unique
        shared-memory prefix. Message thread only (never the audio thread). */
    class LinkHub
    {
    public:
        explicit LinkHub (juce::String sharedMemoryPrefix = "StuStuStudio", bool useSharedMemory = true);
        ~LinkHub();

        /** The hub shared by every Stu-Stu-Studio instance in this process. */
        static LinkHub& get();

        /** channel: 1..8 */
        ChannelTable& getLocalTable (int channel);

        /** nullptr if shared memory isn't available (see getSharedMemoryProblem). */
        ChannelTable* getSharedTable (int channel);
        juce::String getSharedMemoryProblem (int channel);

        static juce::String sharedMemoryName (const juce::String& prefix, int channel);

    private:
        static int index (int channel) noexcept   { return juce::jlimit (1, numChannels, channel) - 1; }

        const juce::String prefix;
        const bool sharedEnabled;
        std::array<std::unique_ptr<ChannelTable>, numChannels> localTables;
        std::array<std::unique_ptr<SharedMemoryBlock>, numChannels> sharedBlocks;
        std::array<bool, numChannels> sharedTried {};
        std::array<juce::String, numChannels> sharedProblems;
        juce::CriticalSection lock;

        JUCE_DECLARE_NON_COPYABLE (LinkHub)
    };
}
