#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "TintedIcon.h"

// Read, Write, Mark: the header's pick-one for what the editor is doing. Three equal segments
// in one outlined track, each an icon over its name; the picked one fills with the selection
// colour, like every other pick-one in the toolbar.
class ModeSwitch : public juce::Component
{
public:
    enum class Mode { Read, Write, Mark };

    std::function<void(Mode)> onModeChosen;

    void setMode(Mode m) { if (m != mode) { mode = m; repaint(); } }
    Mode getMode() const { return mode; }

    // Width for a given height: the three segments side by side.
    static int widthFor(int h) { return juce::roundToInt((float)h * segmentWidthShare * (float)segmentCount); }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        const float corner = Theme::metrics(*this).cornerRadius;

        juce::Path track;
        track.addRoundedRectangle(bounds, corner);
        g.saveState();
        g.reduceClipRegion(track);
        g.setColour(juce::Colour(Theme::darkBg));
        g.fillRect(bounds);

        for (int i = 0; i < segmentCount; ++i)
        {
            const auto seg = segmentBounds(i);
            const bool on = (int)mode == i;
            const bool hot = hovered == i;

            if (on)
            {
                g.setColour(juce::Colour(Theme::controlSelected));
                g.fillRect(seg);
            }
            else if (hot)
            {
                g.setColour(juce::Colour(Theme::darkBgHover));
                g.fillRect(seg);
            }

            const auto ink = on || hot ? juce::Colour(Theme::textWhite) : juce::Colour(Theme::textDim);
            auto iconArea = seg.withHeight(h * iconShare).withY(seg.getY() + h * iconTopShare)
                               .withSizeKeepingCentre(h * iconShare, h * iconShare);
            icons[(size_t)i].draw(g, iconArea, ink);

            g.setColour(ink);
            g.setFont(Theme::getUIFont(h * labelFontShare));
            g.drawText(labels[(size_t)i], seg.withTop(seg.getY() + h * labelTopShare).withHeight(h * labelHeightShare),
                       juce::Justification::centred, false);
        }
        g.restoreState();

        g.setColour(juce::Colour(Theme::textDim).withAlpha(outlineAlpha));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(segmentAt(e.position.x)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered(-1); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const int i = segmentAt(e.position.x);
        if (i < 0 || !getLocalBounds().contains(e.getPosition())) return;
        setMode((Mode)i);
        if (onModeChosen) onModeChosen(mode);
    }

private:
    static constexpr int segmentCount = 3;
    static constexpr float segmentWidthShare = 1.14f;   // of the height, per segment
    static constexpr float iconShare = 0.36f;
    static constexpr float iconTopShare = 0.12f;
    static constexpr float labelTopShare = 0.56f;
    static constexpr float labelHeightShare = 0.3f;
    static constexpr float labelFontShare = 0.21f;
    static constexpr float outlineAlpha = 0.3f;

    Mode mode = Mode::Read;
    int hovered = -1;

    std::array<TintedIcon, segmentCount> icons {{
        { BinaryData::icon_mode_read_svg,  BinaryData::icon_mode_read_svgSize },
        { BinaryData::icon_mode_write_svg, BinaryData::icon_mode_write_svgSize },
        { BinaryData::icon_mode_mark_svg,  BinaryData::icon_mode_mark_svgSize },
    }};
    std::array<juce::String, segmentCount> labels { "Read", "Write", "Mark" };

    juce::Rectangle<float> segmentBounds(int i) const
    {
        const float w = (float)getWidth() / (float)segmentCount;
        return { w * (float)i, 0.0f, w, (float)getHeight() };
    }

    int segmentAt(float x) const
    {
        if (getWidth() <= 0) return -1;
        return juce::jlimit(0, segmentCount - 1, (int)(x * (float)segmentCount / (float)getWidth()));
    }

    void setHovered(int i) { if (i != hovered) { hovered = i; repaint(); } }
};
