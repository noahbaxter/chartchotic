#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "TintedIcon.h"

// The utility strip's pull tab: a ridge on the editor's left edge while the strip is closed,
// riding the strip's right edge while it is open. Click to flip it, or drag it the way a
// drawer goes, right to open and left to close.
class StripTab : public juce::Component
{
public:
    StripTab()
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setRepaintsOnMouseActivity(true);
    }

    void setOpen(bool shouldBeOpen)
    {
        if (open == shouldBeOpen) return;
        open = shouldBeOpen;
        repaint();
    }

    std::function<void(bool open)> onOpenChanged;

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float corner = r.getWidth() * cornerShare;
        const bool lit = isMouseOver() || isMouseButtonDown();

        // Flat on the side it hangs from, rounded on the side you pull.
        juce::Path tab;
        tab.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), corner, corner,
                                false, true, false, true);
        g.setColour(juce::Colour(lit ? Theme::darkBgHover : Theme::darkBg));
        g.fillPath(tab);
        g.setColour(juce::Colour(Theme::textDim).withAlpha(edgeAlpha));
        g.strokePath(tab, juce::PathStrokeType(edgeStrokePx));

        // A chevron pointing the way it will move: right to pull out, mirrored to push back.
        const float chevSize = r.getWidth() * chevronShare;
        const auto chevArea = r.withSizeKeepingCentre(chevSize, chevSize);
        const auto flip = open ? juce::AffineTransform::scale(-1.0f, 1.0f, chevArea.getCentreX(),
                                                              chevArea.getCentreY())
                               : juce::AffineTransform();
        chevron.draw(g, chevArea, juce::Colour(lit ? Theme::textWhite : Theme::textDim), flip);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!onOpenChanged) return;
        const int dx = e.getDistanceFromDragStartX();
        if (std::abs(dx) >= dragThreshold)
        {
            // A drag only ever moves the drawer the way it was pulled.
            if ((dx > 0) != open) onOpenChanged(dx > 0);
        }
        else if (getLocalBounds().contains(e.getPosition()))
        {
            onOpenChanged(!open);
        }
    }

private:
    bool open = true;
    TintedIcon chevron { BinaryData::icon_chevron_right_svg, BinaryData::icon_chevron_right_svgSize };

    static constexpr int   dragThreshold = 6;     // px before a press counts as a pull
    static constexpr float cornerShare = 0.5f;    // of the tab's width
    static constexpr float chevronShare = 1.8f;   // of the tab's width: the ink is half the icon's frame
    static constexpr float edgeAlpha = 0.35f;
    static constexpr float edgeStrokePx = 1.0f;
};
