#pragma once

#include <JuceHeader.h>

#include "../Theme.h"

// An SVG drawn in black, recoloured to whatever a control's state asks for. The copy is
// rebuilt only when the colour changes, not on every paint.
class TintedIcon
{
public:
    // The colour the icon SVGs are drawn in: what gets replaced, so it must match the assets.
    static constexpr juce::uint32 SOURCE_INK = 0xFF000000;

    // An icon control's colour: the selection colour while on, white under the pointer, dim at rest.
    static juce::Colour stateColour(bool on, bool hot)
    {
        return juce::Colour(on ? Theme::controlSelected : hot ? Theme::textWhite : Theme::textDim);
    }

    TintedIcon(const void* svgData, int svgSize)
        : source(juce::Drawable::createFromImageData(svgData, (size_t)svgSize)) {}

    void draw(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour,
              const juce::AffineTransform& transform = {})
    {
        if (source == nullptr) return;
        if (tinted == nullptr || tintColour != colour)
        {
            tinted = source->createCopy();
            tinted->replaceColour(juce::Colour(SOURCE_INK), colour);
            tintColour = colour;
        }
        const auto placement = juce::RectanglePlacement(juce::RectanglePlacement::centred)
                                   .getTransformToFit(tinted->getDrawableBounds(), area);
        tinted->draw(g, 1.0f, placement.followedBy(transform));
    }

private:
    std::unique_ptr<juce::Drawable> source;
    std::unique_ptr<juce::Drawable> tinted;
    juce::Colour tintColour;
};
