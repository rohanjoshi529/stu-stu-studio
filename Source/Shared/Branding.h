#pragma once

#include <juce_core/juce_core.h>

namespace stu::branding
{
    inline const char* const pluginName = "Stu-Stu-Studio";
    inline const char* const designedBy = "Designed by R.J.";
    inline const char* const maker      = "R.J.";
    inline const char* const sourceUrl  = "github.com/rohanjoshi529/stu-stu-studio";

    inline juce::String versionString()
    {
       #ifdef JucePlugin_VersionString
        return JucePlugin_VersionString;
       #else
        return "0.0.0";
       #endif
    }

    inline juce::String juceVersionString()
    {
       #ifdef STU_JUCE_VERSION_STRING
        return STU_JUCE_VERSION_STRING;
       #else
        return juce::SystemStats::getJUCEVersion();
       #endif
    }
}
