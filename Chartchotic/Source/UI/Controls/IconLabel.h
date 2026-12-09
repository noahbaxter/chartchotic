#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "TintedIcon.h"

// A panel row's name with its icon in front, the icon centred in a fixed column so the rows'
// icons line up. White while what it names is on, dim while off.
class IconLabel : public juce::Component
{
public:
    IconLabel(const void* svgData, int svgSize, const juce::String& text)
        : icon(svgData, svgSize), name(text) { setInterceptsMouseClicks(false, false); }

    void setLit(bool on) { if (on != lit) { lit = on; repaint(); } }
    // The mock's CSS px, times scale: the icon column, the icon and the gap to the name.
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto ink = juce::Colour(lit ? Theme::textWhite : Theme::menuOffText);
        const auto column = bounds.withWidth(columnRef * scale);
        const float size = iconRef * scale;
        icon.draw(g, column.withSizeKeepingCentre(size, size), ink);
        g.setColour(ink);
        g.setFont(Theme::menuFont(fontRef, scale));
        g.drawText(name, bounds.withTrimmedLeft((columnRef + gapRef) * scale), juce::Justification::centredLeft, false);
    }

    static constexpr float columnRef = 30.0f;
    static constexpr float gapRef = 8.0f;

private:
    TintedIcon icon;
    juce::String name;
    bool lit = true;
    float scale = 1.0f;
    static constexpr float iconRef = 18.0f;
    static constexpr float fontRef = 13.0f;
};
