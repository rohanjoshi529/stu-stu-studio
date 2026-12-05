#include "SharedMemory.h"
#include "LinkProtocol.h"

#if JUCE_WINDOWS
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
 #include <time.h>
#endif

namespace stu::link
{
std::uint64_t nowMs() noexcept
{
   #if JUCE_WINDOWS
    return (std::uint64_t) GetTickCount64();   // milliseconds since boot, same for all processes
   #else
    timespec t {};
    clock_gettime (CLOCK_MONOTONIC, &t);
    return (std::uint64_t) t.tv_sec * 1000u + (std::uint64_t) (t.tv_nsec / 1000000);
   #endif
}

SharedMemoryBlock::~SharedMemoryBlock()
{
    close();
}

#if JUCE_WINDOWS
bool SharedMemoryBlock::open (const juce::String& name, size_t sizeInBytes)
{
    close();
    const auto fullName = "Local\\" + name;
    const auto size64 = (unsigned long long) sizeInBytes;

    auto handle = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                      (DWORD) (size64 >> 32), (DWORD) (size64 & 0xffffffffu),
                                      fullName.toWideCharPointer());

    if (handle == nullptr)
    {
        error = "CreateFileMapping failed (error " + juce::String ((int) GetLastError()) + ")";
        return false;
    }

    auto* view = MapViewOfFile (handle, FILE_MAP_ALL_ACCESS, 0, 0, sizeInBytes);

    if (view == nullptr)
    {
        error = "MapViewOfFile failed (error " + juce::String ((int) GetLastError()) + ")";
        CloseHandle (handle);
        return false;
    }

    mappingHandle = handle;
    data = view;
    size = sizeInBytes;
    error = {};
    return true;
}

void SharedMemoryBlock::close()
{
    if (data != nullptr)
        UnmapViewOfFile (data);

    if (mappingHandle != nullptr)
        CloseHandle ((HANDLE) mappingHandle);

    data = nullptr;
    mappingHandle = nullptr;
    size = 0;
}

void SharedMemoryBlock::removeName (const juce::String&) {}

#else
bool SharedMemoryBlock::open (const juce::String& name, size_t sizeInBytes)
{
    close();
    const auto fullName = "/" + name;
    const int fd = shm_open (fullName.toRawUTF8(), O_RDWR | O_CREAT, 0600);

    if (fd < 0)
    {
        error = "shm_open failed (errno " + juce::String (errno) + ")";
        return false;
    }

    struct stat info {};

    if (fstat (fd, &info) != 0 || ((size_t) info.st_size < sizeInBytes && ftruncate (fd, (off_t) sizeInBytes) != 0))
    {
        error = "could not size shared memory (errno " + juce::String (errno) + ")";
        ::close (fd);
        return false;
    }

    void* view = mmap (nullptr, sizeInBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close (fd);

    if (view == MAP_FAILED)
    {
        error = "mmap failed (errno " + juce::String (errno) + ")";
        return false;
    }

    data = view;
    size = sizeInBytes;
    error = {};
    return true;
}

void SharedMemoryBlock::close()
{
    if (data != nullptr)
        munmap (data, size);

    data = nullptr;
    size = 0;
}

void SharedMemoryBlock::removeName (const juce::String& name)
{
    shm_unlink (("/" + name).toRawUTF8());
}
#endif
}
