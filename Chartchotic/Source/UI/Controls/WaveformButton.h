#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "BarToggleButton.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Opens the waveform panel upward from the footer. Drawn as the waveform icon over a thin bar,
// as the metronome button is: the bar is lit while the waveform shows and turns it on or off in
// one click, the rest of the button opens the panel. Scrolling over it nudges the gain.
class WaveformButton : public BarToggleButton
{
public:
    WaveformButton()
    {
        setOpensUpward(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    // Whether the waveform shows. Not the toggle state, which says the panel is open.
    void setShowing(bool on) { setBarOn(on); }

    std::function<void(int steps)> onGainWheel;

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!onGainWheel) return;
        if (const int steps = wheelNotches.consume(wheel)) onGainWheel(steps);
    }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        paintGround(g, hovered, held);

        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        const auto iconArea = bounds.withTrimmedBottom(h * barZoneShare)
                                    .withSizeKeepingCentre(h * iconShare, h * iconShare)
                                    .withY(bounds.getY() + h * iconTopShare);
        icon.draw(g, iconArea, iconColour(hovered, held));

        paintBar(g);
    }

private:
    TintedIcon icon { BinaryData::icon_waveform_svg, BinaryData::icon_waveform_svgSize };
    WheelNotches wheelNotches;

    static constexpr float iconShare = 0.5f;
    static constexpr float iconTopShare = 0.12f;
};
