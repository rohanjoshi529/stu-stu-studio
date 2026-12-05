#pragma once

// Master mode's screenshot feature: the parts that don't need a window, so they are
// unit-tested. File names and folders, turning the 3D view's OpenGL pixels into an
// image, putting the window and the 3D view together, the footer, the PNG and the data
// for the clipboard. Everything here may run on a background thread (never the audio
// thread): it only touches the images and files it is given.

#include <juce_graphics/juce_graphics.h>

namespace stu::shot
{
    /** Pixels read back from OpenGL (glReadPixels): RGBA, rows from the BOTTOM up. */
    struct GLPixels
    {
        std::vector<juce::uint8> rgba;
        int width = 0, height = 0;

        bool isValid() const noexcept
        {
            return width > 0 && height > 0 && rgba.size() == (size_t) width * (size_t) height * 4;
        }
    };

    /** The OpenGL pixels as a normal (top-down, opaque) software image. */
    juce::Image imageFromGLPixels (const GLPixels&);

    /** What the footer says. */
    struct FooterInfo
    {
        juce::Time time;
        juce::String note;                // e.g. "PAUSED · Bar 17 beat 3 · 12.4 s ago" (1.2; "" = live)
        float integratedLufs = -100.0f;   // the Master's integrated loudness (below -70 = not measured yet)
        float truePeakDb = -100.0f;       // the Master's highest true peak since Reset
    };

    /** e.g. "Stu-Stu-Studio · Designed by R.J." */
    juce::String footerBrand();
    /** e.g. "2026-12-05 14:32:10   Integrated -14.2 LUFS   True peak -1.3 dBTP" */
    juce::String footerDetails (const FooterInfo&);

    /** Puts a screenshot together:
          window      the whole plug-in window drawn by JUCE (the 3D view comes out empty there),
          stage       the 3D view read back from OpenGL (may be invalid: then the window is used as is),
          stageArea   where the 3D view sits in `window`, in the window image's pixels,
          footer      adds a strip below the picture with footerBrand() and footerDetails(),
          footerScale text size of the footer (1 = the default window at 100% display scaling).
        The 3D view is stretched to fill stageArea if their sizes differ. */
    juce::Image compose (const juce::Image& window, const juce::Image& stage, juce::Rectangle<int> stageArea,
                         bool footer, const FooterInfo&, float footerScale);

    /** Height of the footer strip, in pixels, for a footerScale. */
    int footerHeightFor (float footerScale);

    //==============================================================================
    /** "Stu-Stu-Studio 2026-12-05 14-32-10.png" */
    juce::String fileNameFor (juce::Time);

    /** A file in `folder` named by fileNameFor (time), with " (2)", " (3)"... added if it exists. */
    juce::File uniqueFileFor (const juce::File& folder, juce::Time);

    /** Pictures\Stu-Stu-Studio (in the user's Pictures folder). */
    juce::File defaultFolder();

    /** The folder to use: the chosen one, or the default if none was chosen. */
    juce::File folderFor (const juce::String& chosenFolder);

    //==============================================================================
    /** The image as PNG bytes. */
    juce::MemoryBlock encodePng (const juce::Image&);

    /** The image as a Windows "device-independent bitmap" (what CF_DIB on the clipboard holds):
        a 40-byte BITMAPINFOHEADER, then 32-bit BGRA rows from the bottom up. Built without any
        Windows calls, so it can be prepared on a background thread (and tested anywhere). */
    juce::MemoryBlock makeClipboardDib (const juce::Image&);

    /** The result of saving (on the background thread). */
    struct SaveResult
    {
        bool saved = false;
        juce::File file;
        juce::String error;            // why it wasn't saved
        juce::MemoryBlock png, dib;    // for the clipboard
        int width = 0, height = 0;
    };

    /** Encodes and writes the PNG into `folder` (made if needed) and prepares the clipboard data. */
    SaveResult save (const juce::Image&, const juce::File& folder, juce::Time);
}
