#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// Checkbox-style toggle: small square box with checkmark + label text.
// Coral fill when checked, outlined when unchecked. Matches theme.
class CheckboxToggle : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    CheckboxToggle(const juce::String& text) : label(text) {}
    CheckboxToggle(const juce::String& text, const juce::String& hover) : label(text), hoverLabel(hover) {}

    void setToggleState(bool shouldBeOn, juce::NotificationType notification = juce::dontSendNotification)
    {
        const bool wasMixed = mixed;
        mixed = false;
        if (on == shouldBeOn && !wasMixed) return;
        on = shouldBeOn;
        repaint();
        if (notification != juce::dontSendNotification && onClick)
            onClick();
    }

    bool getToggleState() const { return on; }

    /** Selected items disagree: show a dash instead of on or off. */
    void setMixed(bool isMixed)
    {
        if (mixed == isMixed) return;
        mixed = isMixed;
        repaint();
    }

    bool isMixed() const { return mixed; }

    /**
        Draw the label at this height instead of the theme's control font.

        For a checkbox sitting in a line of other things, where the shared
        control font is bigger than everything beside it and the row reads as
        though the checkbox were the important part of it.
    */
    void setLabelHeight(float height)
    {
        if (labelHeight == height) return;
        labelHeight = height;
        repaint();
    }

    std::function<void()> onClick;

    /**
        The box and its text, and nothing else.

        These are often given a whole row so the label has somewhere to run,
        and a component that claims every pixel of it swallows clicks meant
        for whatever sits further along that row.
    */
    bool hitTest(int x, int) override
    {
        return (float)x <= contentWidth();
    }

    /**
        The box and its longest label, so a caller can hand it exactly that.

        Given less, the label is truncated to "5-lane dr...", which is a
        checkbox that no longer says what it does.
    */
    int preferredWidth() const { return juce::roundToInt(contentWidth() + trailingPad); }

    void paint(juce::Graphics& g) override
    {
        float h = (float)getHeight();
        auto box = boxRect();
        float boxSize = box.getWidth();
        float corner = boxSize * 0.2f;
        bool hovering = isMouseOver() && isEnabled();

        // Per colour: setOpacity is undone by the next setColour.
        const float dim = isEnabled() ? 1.0f : Theme::disabledAlpha;

        if (mixed)
        {
            g.setColour((hovering ? juce::Colour(Theme::coral).withAlpha(0.7f)
                                  : juce::Colour(Theme::textDim).withAlpha(0.5f))
                            .withMultipliedAlpha(dim));
            g.drawRoundedRectangle(box, corner, 1.0f);

            g.setColour(juce::Colour(Theme::textDim).withMultipliedAlpha(dim));
            const float inset = boxSize * 0.26f;
            g.fillRect(box.getX() + inset, box.getCentreY() - boxSize * 0.06f,
                       boxSize - inset * 2.0f, boxSize * 0.12f);
        }
        else if (on)
        {
            g.setColour((hovering ? juce::Colour(Theme::coral).brighter(0.15f)
                                  : juce::Colour(Theme::coral)).withMultipliedAlpha(dim));
            g.fillRoundedRectangle(box, corner);

            // Checkmark
            g.setColour(juce::Colour(Theme::textWhite).withMultipliedAlpha(dim));
            float cx = box.getCentreX();
            float cy = box.getCentreY();
            float s = boxSize * 0.25f;
            juce::Path check;
            check.startNewSubPath(cx - s, cy);
            check.lineTo(cx - s * 0.3f, cy + s * 0.7f);
            check.lineTo(cx + s, cy - s * 0.6f);
            g.strokePath(check, juce::PathStrokeType(boxSize * 0.12f,
                juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour((hovering ? juce::Colour(Theme::coral).withAlpha(0.7f)
                                  : juce::Colour(Theme::textDim).withAlpha(0.5f))
                            .withMultipliedAlpha(dim));
            g.drawRoundedRectangle(box, corner, 1.0f);
        }

        // Label
        float labelX = labelLeft();
        g.setColour((hovering ? juce::Colour(Theme::textWhite)
                              : juce::Colour(Theme::textDim)).withMultipliedAlpha(dim));
        g.setFont(labelFont());
        auto& displayLabel = (hovering && hoverLabel.isNotEmpty()) ? hoverLabel : label;
        g.drawText(displayLabel, juce::Rectangle<float>(labelX, 0.0f, getWidth() - labelX, h),
                   juce::Justification::centredLeft);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!isEnabled()) return;
        if (getLocalBounds().contains(e.getPosition()))
        {
            // Mixed resolves upwards: one click turns the whole selection on.
            on = mixed ? true : !on;
            mixed = false;
            repaint();
            if (onClick) onClick();
        }
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::Font labelFont() const
    {
        return labelHeight > 0.0f ? Theme::getUIFont(labelHeight) : Theme::metrics(*this).controlFont;
    }

    static constexpr float boxShare = 0.7f;        // of the height
    static constexpr float boxLeft = 2.0f;
    static constexpr float labelGapShare = 0.4f;   // of the box
    static constexpr float trailingPad = 2.0f;

    juce::Rectangle<float> boxRect() const
    {
        const float h = (float)getHeight();
        const float size = h * boxShare;
        return { boxLeft, (h - size) * 0.5f, size, size };
    }

    float labelLeft() const
    {
        const float size = (float)getHeight() * boxShare;
        return boxLeft + size + size * labelGapShare;
    }

    /** Where the label ends: the box, the gap after it, and the longest text. */
    float contentWidth() const
    {
        const auto font = labelFont();
        const float textWidth = juce::jmax(font.getStringWidthFloat(label),
                                           font.getStringWidthFloat(hoverLabel));

        return labelLeft() + textWidth + trailingPad;
    }

    juce::String label;
    juce::String hoverLabel;
    float labelHeight = 0.0f;
    bool on = false;
    bool mixed = false;
};
