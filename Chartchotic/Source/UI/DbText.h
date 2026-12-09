#pragma once

#include <JuceHeader.h>

// A level as the menus print it, signed, no unit: whole dB where the value is whole, one place
// where it sits on a half.
inline juce::String formatDb(double db)
{
    constexpr double wholeTolerance = 0.01;
    const bool whole = std::abs(db - std::round(db)) < wholeTolerance;
    return (db > 0.0 ? "+" : "") + juce::String(db, whole ? 0 : 1);
}
