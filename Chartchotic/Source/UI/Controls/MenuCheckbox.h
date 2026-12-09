#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// The menus' checkbox, in the mock's px: coral with a white tick when on, a ring when off. A
// hollow tick is a ring with a dim tick, for a state that holds but nobody chose.
namespace MenuCheckbox
{
    inline constexpr float boxRef = 14.0f;
    inline constexpr float cornerRef = 3.0f;

    inline void paint(juce::Graphics& g, juce::Rectangle<float> area, float scale, bool on, bool hollowTick = false)
    {
        const float size = boxRef * scale;
        const auto box = juce::Rectangle<float>(size, size).withCentre(area.getCentre());
        const float corner = cornerRef * scale;
        if (on)
        {
            g.setColour(juce::Colour(Theme::controlSelected));
            g.fillRoundedRectangle(box, corner);
        }
        else
        {
            g.setColour(juce::Colour(Theme::menuSwitchRing));
            g.drawRoundedRectangle(box.reduced(0.5f), corner, 1.0f);
        }
        if (!on && !hollowTick) return;

        // The mock's tick, drawn on a 14px box: M3.5 7.2 l2.4 2.4 l4.6 -5.
        juce::Path tick;
        tick.startNewSubPath(box.getX() + 3.5f * scale, box.getY() + 7.2f * scale);
        tick.lineTo(box.getX() + 5.9f * scale, box.getY() + 9.6f * scale);
        tick.lineTo(box.getX() + 10.5f * scale, box.getY() + 4.6f * scale);
        g.setColour(juce::Colour(on ? Theme::textWhite : Theme::menuCaption));
        g.strokePath(tick, juce::PathStrokeType(2.0f * scale));
    }
}
