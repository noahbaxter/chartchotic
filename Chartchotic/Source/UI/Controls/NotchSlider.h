#pragma once

#include <JuceHeader.h>
#include "WheelNotches.h"

// A slider the wheel moves one fixed step per notch. JUCE's own wheel moves a share of the
// range per event, so how far it went depended on the device rather than on the notches.
class NotchSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void setWheelStep(double step) { wheelStep = step; }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!isEnabled()) return;
        if (const int steps = wheelNotches.consume(wheel))
            setValue(getValue() + steps * wheelStep, juce::sendNotificationSync);
    }

private:
    WheelNotches wheelNotches;
    double wheelStep = 1.0;
};
