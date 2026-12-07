#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "TintedIcon.h"

// A bare icon that flips on click, lit in the selection colour while on.
class IconToggle : public juce::Button
{
public:
    IconToggle(const void* svgData, int svgSize) : juce::Button({}), icon(svgData, svgSize)
    {
        setClickingTogglesState(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        icon.draw(g, getLocalBounds().toFloat().reduced((float)getHeight() * inset),
                  TintedIcon::stateColour(getToggleState(), hovered || held));
    }

private:
    TintedIcon icon;
    static constexpr float inset = 0.06f;
};
