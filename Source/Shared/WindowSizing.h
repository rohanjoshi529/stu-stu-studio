#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include "PluginMode.h"

/** Everything about window sizes: defaults, minimums, the Size menu presets,
    keeping the window on screen, and remembering the last size used. */
namespace stu::sizing
{
    juce::Point<int> defaultSize (PluginMode);   // Master 1200x800, Track 380x240
    juce::Point<int> minimumSize (PluginMode);   // Master  640x400, Track 300x180

    /** The Size menu presets (fractions of the default size). */
    inline constexpr float scalePresets[] = { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f };

    /** How much of the screen "Fit to screen" uses (leaves room for the host's window frame). */
    inline constexpr float fitWidthFraction  = 0.92f;
    inline constexpr float fitHeightFraction = 0.86f;

    /** The usable area (screen minus taskbar) of the monitor the component is on,
        converted into the component's own coordinate units. */
    juce::Rectangle<int> usableScreenArea (const juce::Component&);

    /** Keeps a size between the mode's minimum and the screen's usable area. */
    juce::Point<int> clampSize (juce::Point<int> size, PluginMode, juce::Rectangle<int> screenArea);

    /** Size of text and controls relative to the default window (1.0 = default). */
    float uiScaleFor (PluginMode, juce::Point<int> size);

    //==============================================================================
    /** Remembers the last window size used for each mode, shared by all instances
        and saved to a small settings file in the user's app-data folder, so new
        instances open at that size. Message thread only. Use it through
        juce::SharedResourcePointer so all open editors share one copy. */
    class LastSizeStore
    {
    public:
        LastSizeStore();
        ~LastSizeStore();

        /** Returns the remembered size, or the default if nothing was saved yet. */
        juce::Point<int> get (PluginMode) const;
        void set (PluginMode, juce::Point<int>);

        /** The same settings file also keeps the screenshot folder ("" = Pictures\Stu-Stu-Studio),
            because a folder belongs to the computer, not to a project. */
        juce::String getScreenshotFolder() const;
        void setScreenshotFolder (const juce::String&);

    private:
        std::unique_ptr<juce::PropertiesFile> file;

        JUCE_DECLARE_NON_COPYABLE (LastSizeStore)
    };
}
