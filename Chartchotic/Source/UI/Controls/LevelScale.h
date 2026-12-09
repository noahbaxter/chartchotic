#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "../DbText.h"

// The range over a column of level sliders: its low end, 0, its high end, and the unit over the
// value column. Laid out to the sliders' own x-range, so the numbers sit over the track.
class LevelScale : public juce::Component
{
public:
    LevelScale() { setInterceptsMouseClicks(false, false); }

    void setRange(double lowDb, double highDb) { low = lowDb; high = highDb; repaint(); }
    // The track's span and the value column's, in this component's coordinates.
    void setColumns(juce::Range<int> track, juce::Range<int> value) { trackX = track; valueX = value; repaint(); }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(Theme::menuHint));
        const auto font = Theme::menuFont(fontRef, scale);
        g.setFont(font);
        const auto h = getHeight();
        const int labelW = juce::roundToInt(font.getStringWidthFloat(formatDb(high)) + labelSlackPx);
        auto at = [&](double db) { return trackX.getStart() + juce::roundToInt(trackX.getLength() * (db - low) / (high - low)); };
        g.drawText(formatDb(low), trackX.getStart(), 0, labelW, h, juce::Justification::centredLeft, false);
        g.drawText(formatDb(0.0), at(0.0) - labelW / 2, 0, labelW, h, juce::Justification::centred, false);
        g.drawText(formatDb(high), trackX.getEnd() - labelW, 0, labelW, h, juce::Justification::centredRight, false);
        g.drawText("dB", valueX.getStart(), 0, valueX.getLength(), h, juce::Justification::centredRight, false);
    }

private:
    double low = 0.0, high = 0.0;   // set by setRange
    juce::Range<int> trackX, valueX;
    float scale = 1.0f;
    static constexpr float fontRef = 10.0f;
    static constexpr float labelSlackPx = 2.0f;
};
