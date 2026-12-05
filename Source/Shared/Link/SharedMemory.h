#pragma once

#include <juce_core/juce_core.h>

namespace stu::link
{
    /** A block of memory that several processes can open by name.
        Windows: CreateFileMapping in the "Local\" (per login session) namespace.
        macOS/Linux: POSIX shm_open. New blocks start zeroed. */
    class SharedMemoryBlock
    {
    public:
        SharedMemoryBlock() = default;
        ~SharedMemoryBlock();

        /** Opens (or creates) the named block. Returns false and sets getError() on failure. */
        bool open (const juce::String& name, size_t sizeInBytes);
        void close();

        void* getData() const noexcept               { return data; }
        bool isOpen() const noexcept                 { return data != nullptr; }
        const juce::String& getError() const noexcept { return error; }

        /** Deletes a block's name (POSIX only; on Windows it disappears with its last user). */
        static void removeName (const juce::String& name);

    private:
        void* data = nullptr;
        size_t size = 0;
        juce::String error;
       #if JUCE_WINDOWS
        void* mappingHandle = nullptr;
       #endif

        JUCE_DECLARE_NON_COPYABLE (SharedMemoryBlock)
    };
}
