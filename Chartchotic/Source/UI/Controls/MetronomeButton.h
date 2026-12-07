#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "PopupMenuButton.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Drops the monitor and playback speed panel. Drawn as a metronome, lit while the click or
// note audio is on. Off 1x the rate sits small under the icon, so the button never widens.
class MetronomeButton : public PopupMenuButton
{
public:
    MetronomeButton() : PopupMenuButton({}) {}

    void setMonitoring(bool on)
    {
        if (monitoring == on) return;
        monitoring = on;
        repaint();
    }

    // Empty at 1x, or when the host has no playrate.
    void setRateBadge(const juce::String& label)
    {
        if (rateBadge == label) return;
        rateBadge = label;
        repaint();
    }

    // Wheel over the button nudges the speed, one step per notch.
    std::function<void(int steps)> onSpeedWheel;

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!onSpeedWheel) return;
        if (const int steps = wheelNotches.consume(wheel)) onSpeedWheel(steps);
    }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        getLookAndFeel().drawButtonBackground(g, *this, findColour(juce::TextButton::buttonColourId),
                                              hovered, held);

        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        const auto colour = TintedIcon::stateColour(monitoring, hovered || held);
        // Off 1x the icon moves up to make a line for the rate beneath it, inside the same square.
        auto iconArea = bounds.reduced(h * inset);
        juce::Rectangle<float> rateArea;
        if (rateBadge.isNotEmpty())
        {
            iconArea = bounds.reduced(h * rateInset);
            rateArea = iconArea.removeFromBottom(h * rateLineShare);
        }

        icon.draw(g, iconArea, colour);

        if (rateBadge.isEmpty()) return;
        g.setColour(juce::Colour(Theme::controlSelected));
        g.setFont(Theme::getUIFont(h * rateFontShare));
        g.drawText(rateBadge, rateArea, juce::Justification::centred, false);
    }

private:
    TintedIcon icon { BinaryData::icon_metronome_svg, BinaryData::icon_metronome_svgSize };
    WheelNotches wheelNotches;

    bool monitoring = false;
    juce::String rateBadge;

    static constexpr float inset = 0.2f;
    static constexpr float rateInset = 0.1f;        // tighter, so the icon keeps its size
    static constexpr float rateLineShare = 0.28f;   // of the button height, under the icon
    static constexpr float rateFontShare = 0.27f;
};
