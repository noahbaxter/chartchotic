#pragma once

#include <JuceHeader.h>

// A stroked down chevron in the current colour, `reach` either side of its centre. A line rather
// than a triangle: at these sizes a filled arrow is a blob.
inline void paintDownChevron(juce::Graphics& g, juce::Point<float> centre, float reach, float thickness)
{
    juce::Path chevron;
    chevron.startNewSubPath(centre.x - reach, centre.y - reach * 0.5f);
    chevron.lineTo(centre.x, centre.y + reach * 0.5f);
    chevron.lineTo(centre.x + reach, centre.y - reach * 0.5f);
    g.strokePath(chevron, juce::PathStrokeType(thickness, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}
