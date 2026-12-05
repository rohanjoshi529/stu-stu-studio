// The only operating-system-specific code in Stu-Stu-Studio (JUCE has no picture clipboard).
// Kept in this one file and behind JUCE_WINDOWS, so every other system still builds.
#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

#include "ImageClipboard.h"

namespace stu::shot
{
#if JUCE_WINDOWS
namespace
{
    HGLOBAL copyToGlobal (const juce::MemoryBlock& data)
    {
        if (data.isEmpty())
            return nullptr;

        auto handle = GlobalAlloc (GMEM_MOVEABLE, data.getSize());

        if (handle == nullptr)
            return nullptr;

        if (auto* dest = GlobalLock (handle))
        {
            std::memcpy (dest, data.getData(), data.getSize());
            GlobalUnlock (handle);
            return handle;
        }

        GlobalFree (handle);
        return nullptr;
    }
}

bool canCopyImageToClipboard() noexcept   { return true; }

bool copyImageToClipboard (const juce::MemoryBlock& dib, const juce::MemoryBlock& png, void* nativeWindow)
{
    if (dib.isEmpty())
        return false;

    // Another program may hold the clipboard for a moment: try a few times.
    bool opened = false;

    for (int attempt = 0; attempt < 5 && ! opened; ++attempt)
    {
        opened = OpenClipboard (static_cast<HWND> (nativeWindow)) != 0;

        if (! opened)
            Sleep (10);
    }

    if (! opened)
        return false;

    EmptyClipboard();
    bool ok = false;

    if (auto handle = copyToGlobal (dib))
    {
        if (SetClipboardData (CF_DIB, handle) != nullptr)
            ok = true;
        else
            GlobalFree (handle);   // only freed by us if the clipboard didn't take it
    }

    if (const auto pngFormat = RegisterClipboardFormatW (L"PNG"); pngFormat != 0)
        if (auto handle = copyToGlobal (png))
            if (SetClipboardData (pngFormat, handle) == nullptr)
                GlobalFree (handle);

    CloseClipboard();
    return ok;
}
#else
bool canCopyImageToClipboard() noexcept   { return false; }

bool copyImageToClipboard (const juce::MemoryBlock&, const juce::MemoryBlock&, void*)
{
    return false;   // macOS / Linux: not done yet
}
#endif
}
