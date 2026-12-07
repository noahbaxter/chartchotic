#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Turns the waveform layer on and off, lit while the layer shows. Scrolling over it nudges the
// waveform's gain.
class WaveformButton : public juce::Button
{
public:
    WaveformButton() : juce::Button("waveform")
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    std::function<void(int steps)> onGainWheel;

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!onGainWheel) return;
        if (const int steps = wheelNotches.consume(wheel)) onGainWheel(steps);
    }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        icon.draw(g, getLocalBounds().toFloat().reduced((float)getWidth() * inset),
                  TintedIcon::stateColour(getToggleState(), hovered || held));
    }

private:
    TintedIcon icon { BinaryData::icon_waveform_svg, BinaryData::icon_waveform_svgSize };
    WheelNotches wheelNotches;
    static constexpr float inset = 0.08f;
};
