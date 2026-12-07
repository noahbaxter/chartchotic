#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "PopupMenuButton.h"
#include "TintedIcon.h"

// A menu button drawn as an SVG icon instead of a word, brightened while hovered or open.
class IconMenuButton : public PopupMenuButton
{
public:
    IconMenuButton(const void* svgData, int svgSize) : PopupMenuButton({}), icon(svgData, svgSize) {}

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        getLookAndFeel().drawButtonBackground(g, *this, findColour(juce::TextButton::buttonColourId),
                                              hovered, held);
        const auto bounds = getLocalBounds().toFloat();
        icon.draw(g, bounds.reduced(bounds.getHeight() * inset),
                  juce::Colour(hovered || held || getToggleState() ? Theme::textWhite : Theme::textDim));
    }

private:
    TintedIcon icon;
    static constexpr float inset = 0.24f;
};
