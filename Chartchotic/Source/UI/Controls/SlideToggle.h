#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// A menu switch: rounded track with a sliding knob, coral when on, a dark ringed track when off.
// Supports label text + hover label swap. Sizes are the mock's CSS px, times setScale.
class SlideToggle : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    SlideToggle(const juce::String& text) : label(text) {}
    SlideToggle(const juce::String& text, const juce::String& hover) : label(text), hoverLabel(hover) {}

    // The switch at scale 1, shared with the Layers page so every menu switch matches.
    static constexpr float trackWRef = 30.0f;
    static constexpr float trackHRef = 16.0f;
    static constexpr float labelFontRef = 13.0f;

    // The knob sits inside the track at onT (0 off, 1 on).
    static void paintSwitch(juce::Graphics& g, juce::Rectangle<float> r, float onT, bool hot)
    {
        const bool on = onT > 0.5f;
        const float radius = r.getHeight() * 0.5f;
        const float inset = r.getHeight() * knobInsetShare;
        const float knob = r.getHeight() - inset * 2.0f;
        if (on)
        {
            const auto track = juce::Colour(Theme::coral);
            g.setColour(hot ? track.brighter(0.15f) : track);
            g.fillRoundedRectangle(r, radius);
        }
        else
        {
            g.setColour(juce::Colour(Theme::menuPicked));
            g.fillRoundedRectangle(r, radius);
            g.setColour(juce::Colour(hot ? Theme::menuCaption : Theme::menuSwitchRing));
            g.drawRoundedRectangle(r.reduced(0.5f), radius - 0.5f, 1.0f);
        }
        const float kx = r.getX() + inset + onT * (r.getWidth() - knob - inset * 2.0f);
        g.setColour(juce::Colour(on ? Theme::textWhite : Theme::menuCaption));
        g.fillEllipse(kx, r.getCentreY() - knob * 0.5f, knob, knob);
    }

    // A menu row: the label on the left, the switch at the row's right end.
    void setSwitchOnRight(bool right) { switchOnRight = right; repaint(); }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    void setToggleState(bool shouldBeOn, juce::NotificationType notification = juce::dontSendNotification)
    {
        if (on == shouldBeOn) return;
        on = shouldBeOn;
        knobT = on ? 1.0f : 0.0f;  // snap when set programmatically
        repaint();
        if (notification != juce::dontSendNotification && onClick)
            onClick();
    }

    bool getToggleState() const { return on; }

    std::function<void()> onClick;

    void paint(juce::Graphics& g) override
    {
        float h = (float)getHeight();
        bool hovering = isMouseOver();

        const float trackH = trackHRef * scale;
        const float trackW = trackWRef * scale;
        const float trackX = switchOnRight ? (float)getWidth() - trackW : 0.0f;
        const auto trackRect = juce::Rectangle<float>(trackX, (h - trackH) * 0.5f, trackW, trackH);

        // Animate knob position
        float targetKnobT = on ? 1.0f : 0.0f;
        knobT += (targetKnobT - knobT) * 0.3f;
        if (std::abs(knobT - targetKnobT) > 0.005f)
        {
            auto& self = const_cast<SlideToggle&>(*this);
            juce::MessageManager::callAsync([&self]() { self.repaint(); });
        }
        else
        {
            knobT = targetKnobT;
        }
        paintSwitch(g, trackRect, knobT, hovering);

        // Label: white while on, dim while off.
        const float labelGap = trackH * 0.6f;
        auto labelArea = switchOnRight
            ? juce::Rectangle<float>(0.0f, 0.0f, trackX - labelGap, h)
            : juce::Rectangle<float>(trackW + labelGap, 0.0f, (float)getWidth() - trackW - labelGap, h);
        g.setColour(juce::Colour(on || hovering ? Theme::textWhite : Theme::menuOffText));
        g.setFont(Theme::menuFont(labelFontRef, scale));
        auto& displayLabel = (hovering && hoverLabel.isNotEmpty()) ? hoverLabel : label;
        g.drawText(displayLabel, labelArea, juce::Justification::centredLeft);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains(e.getPosition()))
        {
            on = !on;
            repaint();
            if (onClick) onClick();
        }
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    static constexpr float knobInsetShare = 0.125f;   // 2px of a 16px track

    float scale = 1.0f;
    juce::String label;
    juce::String hoverLabel;
    bool on = false;
    bool switchOnRight = false;
    mutable float knobT = 0.0f;  // 0 = off position, 1 = on position
};
