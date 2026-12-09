#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "BarToggleButton.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Drops the monitor and playback speed panel. Drawn as a metronome over a thin bar that is lit
// while the monitor is sounding and turns it on or off in one click. Off 1x the rate sits small
// under the icon, so the button never widens.
class MetronomeButton : public BarToggleButton
{
public:
    void setMonitoring(bool on) { setBarOn(on); }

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
        paintGround(g, hovered, held);

        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        // The icon is centred over the bar; off 1x it shrinks and the rate sits under it, the two
        // centred together.
        const bool rate = rateBadge.isNotEmpty();
        const float iconSize = h * (rate ? iconRateShare : iconShare);
        const float stackH = iconSize + (rate ? h * (rateGapShare + rateLineShare) : 0.0f);
        const auto content = bounds.withTrimmedBottom(h * bottomPadShare);
        const float top = content.getCentreY() - stackH * 0.5f;
        icon.draw(g, juce::Rectangle<float>(iconSize, iconSize).withCentre({ content.getCentreX(), top + iconSize * 0.5f }),
                  iconColour(hovered, held));

        if (rate)
        {
            const auto rateArea = juce::Rectangle<float>(content.getX(), top + iconSize + h * rateGapShare,
                                                         content.getWidth(), h * rateLineShare);
            g.setColour(juce::Colour(Theme::controlSelected));
            g.setFont(Theme::menuFont(rateFontRef, h / buttonRef));
            g.drawText(rateBadge, rateArea, juce::Justification::centred, false);
        }

        paintBar(g);
    }

private:
    TintedIcon icon { BinaryData::icon_metronome_svg, BinaryData::icon_metronome_svgSize };
    WheelNotches wheelNotches;

    juce::String rateBadge;

    // The mock's 56px button: a 24px icon (20px with the rate), a 10px rate line 1px under it,
    // the pair centred over a 6px bottom pad.
    static constexpr float iconShare = 24.0f / 56.0f;
    static constexpr float iconRateShare = 20.0f / 56.0f;
    static constexpr float rateGapShare = 1.0f / 56.0f;
    static constexpr float rateLineShare = 10.0f / 56.0f;
    static constexpr float bottomPadShare = 6.0f / 56.0f;
    static constexpr float buttonRef = 56.0f;
    static constexpr float rateFontRef = 10.0f;
};
