#pragma once

#include <JuceHeader.h>

// userApplicationDataDirectory is ~/Library on macOS, so the settings folder needs the extra hop.
inline juce::File chartchoticSupportDir()
{
    auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    root = root.getChildFile("Application Support");
   #endif
    return root.getChildFile("Chartchotic");
}

inline juce::File chartchoticLogDir()
{
    return juce::FileLogger::getSystemLogFileFolder().getChildFile("Chartchotic");
}
