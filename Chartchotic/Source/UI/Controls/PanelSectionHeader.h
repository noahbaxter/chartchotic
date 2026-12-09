#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// A section's name in small spaced capitals, sitting just above the rows it heads.
class PanelSectionHeader : public juce::Component
{
public:
    PanelSectionHeader(const juce::String& text) : title(text) {}

    // The mock's CSS px, times this.
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(Theme::menuCaption));
        g.setFont(Theme::menuFont(fontRef, scale).withExtraKerningFactor(kerning));
        g.drawText(title.toUpperCase(), getLocalBounds().toFloat(), juce::Justification::centredLeft, false);
    }

    static constexpr float fontRef = 10.0f;

private:
    juce::String title;
    float scale = 1.0f;
    static constexpr float kerning = 0.15f;   // 1.5px tracking on 10px
};

// A hairline across a menu, between sections.
class MenuDivider : public juce::Component
{
public:
    MenuDivider() { setInterceptsMouseClicks(false, false); }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(Theme::panelNeutralLine));
        g.fillRect(getLocalBounds().toFloat().withHeight(1.0f));
    }
};
