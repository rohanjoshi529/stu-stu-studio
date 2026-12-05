#pragma once

#include <juce_core/juce_core.h>

namespace stu::shot
{
    /** Puts a picture on the system clipboard, so it can be pasted into a message or a
        document. JUCE itself only puts text on the clipboard, so this is the one place
        with operating-system code: on Windows it offers the picture both as a bitmap
        (CF_DIB, understood by every program) and as PNG (preferred by browsers, Slack,
        Discord...). Other systems: not done yet (returns false).

        `dib` and `png` are prepared on a background thread (shot::makeClipboardDib /
        encodePng); this only copies them across, so it is quick. Message thread only.
        `nativeWindow` is the plug-in window's native handle (the clipboard's owner). */
    bool copyImageToClipboard (const juce::MemoryBlock& dib, const juce::MemoryBlock& png, void* nativeWindow);

    /** True where copyImageToClipboard is implemented. */
    bool canCopyImageToClipboard() noexcept;
}
