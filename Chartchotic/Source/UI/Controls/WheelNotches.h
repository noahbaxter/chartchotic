#pragma once

#include <JuceHeader.h>

/*
    Turns wheel movement into whole steps.

    A mouse wheel click is exactly one step. macOS reports a click as a small delta that grows
    with acceleration, so summing it took several clicks to move and then jumped several steps
    a click. A trackpad sends a stream of small deltas, which are summed until they add up to a
    step, and its momentum after the fingers lift is ignored so a flick does not overshoot.
*/
class WheelNotches
{
public:
    // Steps taken by this event, positive for up. Zero until enough movement has built up.
    int consume(const juce::MouseWheelDetails& wheel)
    {
        float delta = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? -wheel.deltaX : wheel.deltaY;
        if (wheel.isReversed) delta = -delta;

        if (!wheel.isSmooth)
            return delta > 0.0f ? 1 : (delta < 0.0f ? -1 : 0);

        if (wheel.isInertial) return 0;

        accum += delta;
        const int steps = (int)(accum / notch);
        accum -= (float)steps * notch;
        return steps;
    }

private:
    float accum = 0.0f;
    static constexpr float notch = 0.1f;   // trackpad delta per step
};
