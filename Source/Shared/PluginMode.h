#pragma once

#include <juce_core/juce_core.h>

namespace stu
{
    /** The two jobs one Stu-Stu-Studio instance can do. Saved in the plugin state. */
    enum class PluginMode : int
    {
        track  = 0,  // goes on every track: measures that track and shares the data
        master = 1   // goes on the master bus: collects all tracks and shows the 3D view
    };

    inline juce::String toString (PluginMode m)       { return m == PluginMode::master ? "Master" : "Track"; }
    inline juce::String toStateString (PluginMode m)  { return m == PluginMode::master ? "master" : "track"; }

    inline PluginMode modeFromStateString (const juce::String& s)
    {
        return s.equalsIgnoreCase ("master") ? PluginMode::master : PluginMode::track;
    }
}
