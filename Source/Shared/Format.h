#pragma once

#include <juce_core/juce_core.h>

/** How numbers are shown everywhere (plain text, no units). */
namespace stu::format
{
    inline juce::String loudness (float lufs)   { return lufs <= -69.95f ? juce::String ("-inf") : juce::String (lufs, 1); }
    inline juce::String decibels (float db)     { return db <= -99.5f ? juce::String ("-inf") : juce::String (db, 1); }

    /** "L 23" / "C" / "R 40" from -1..+1. */
    inline juce::String pan (float pan)
    {
        const int amount = juce::roundToInt (pan * 100.0f);

        if (amount == 0)
            return "C";

        return (amount < 0 ? "L " : "R ") + juce::String (std::abs (amount));
    }

    inline juce::String percent (float zeroToOne)   { return juce::String (juce::roundToInt (zeroToOne * 100.0f)); }

    inline juce::String volume (float db)
    {
        if (db <= -59.95f) return "-inf";
        return (db > 0.04f ? "+" : "") + juce::String (db, 1);
    }
}
