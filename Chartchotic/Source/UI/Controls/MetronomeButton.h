#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "PopupMenuButton.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Drops the monitor and playback speed panel. Drawn as a metronome over a thin bar that is lit
// while the monitor is sounding and turns it on or off in one click. Off 1x the rate sits small
// under the icon, so the button never widens.
class MetronomeButton : public PopupMenuButton
{
public:
    MetronomeButton() : PopupMenuButton({}) {}

    void setMonitoring(bool on)
    {
        if (monitoring == on) return;
        monitoring = on;
        repaint();
    }

    // Empty at 1x, or when the host has no playrate.
    void setRateBadge(const juce::String& label)
    {
        if (rateBadge == label) return;
        rateBadge = label;
        repaint();
    }

    // Wheel over the button nudges the speed, one step per notch.
    std::function<void(int steps)> onSpeedWheel;

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!onSpeedWheel) return;
        if (const int steps = wheelNotches.consume(wheel)) onSpeedWheel(steps);
    }

    // The bar along the bottom turns the monitor on or off without opening the panel; the rest
    // of the button opens it.
    std::function<void()> onBarClicked;

    void mouseDown(const juce::MouseEvent& e) override
    {
        pressInBar = inBar(e.position);
        PopupMenuButton::mouseDown(e);
    }

    void mouseMove(const juce::MouseEvent& e) override { setBarHot(inBar(e.position)); }
    void mouseExit(const juce::MouseEvent& e) override { setBarHot(false); PopupMenuButton::mouseExit(e); }

    void clicked() override
    {
        if (pressInBar) { if (onBarClicked) onBarClicked(); return; }
        PopupMenuButton::clicked();
    }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        if (isPanelVisible())
            paintOpenTab(g, getLocalBounds().toFloat(), Theme::cornerRadius, getOpensUpward());
        else
            getLookAndFeel().drawButtonBackground(g, *this, juce::Colour(Theme::darkBg),
                                                  hovered && !barHot, held && !pressInBar);

        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        const auto colour = TintedIcon::stateColour(false, (hovered || held) && !barHot);
        // The icon is centred over the bar; off 1x it shrinks and the rate sits under it, the two
        // centred together.
        const bool rate = rateBadge.isNotEmpty();
        const float iconSize = h * (rate ? iconRateShare : iconShare);
        const float stackH = iconSize + (rate ? h * (rateGapShare + rateLineShare) : 0.0f);
        const auto content = bounds.withTrimmedBottom(h * bottomPadShare);
        const float top = content.getCentreY() - stackH * 0.5f;
        icon.draw(g, juce::Rectangle<float>(iconSize, iconSize).withCentre({ content.getCentreX(), top + iconSize * 0.5f }), colour);
        const auto rateArea = juce::Rectangle<float>(content.getX(), top + iconSize + h * rateGapShare,
                                                     content.getWidth(), h * rateLineShare);

        if (rateBadge.isNotEmpty())
        {
            g.setColour(juce::Colour(Theme::controlSelected));
            g.setFont(Theme::menuFont(rateFontRef, h / buttonRef));
            g.drawText(rateBadge, rateArea, juce::Justification::centred, false);
        }

        // On: coral. Off: a dim track. Brighter under the pointer, since it is a control.
        const auto bar = juce::Rectangle<float>(bounds.getWidth() * barInsetShare,
                                                h * (1.0f - barBottomShare) - h * barThickShare,
                                                bounds.getWidth() * (1.0f - barInsetShare * 2.0f),
                                                h * barThickShare);
        auto barColour = monitoring ? juce::Colour(Theme::coral) : juce::Colour(Theme::textDim).withAlpha(barOffAlpha);
        if (barHot) barColour = monitoring ? barColour.brighter(0.25f) : juce::Colour(Theme::textDim);
        g.setColour(barColour);
        g.fillRoundedRectangle(bar, bar.getHeight() * 0.5f);
    }

private:
    TintedIcon icon { BinaryData::icon_metronome_svg, BinaryData::icon_metronome_svgSize };
    WheelNotches wheelNotches;

    bool monitoring = false;
    bool pressInBar = false;
    bool barHot = false;
    juce::String rateBadge;

    static constexpr float barZoneShare = 0.32f;    // of the height, from the bottom: the bar's hit area
    static constexpr float barThickShare = 0.055f;
    static constexpr float barBottomShare = 0.11f;
    static constexpr float barInsetShare = 0.22f;
    static constexpr float barOffAlpha = 0.35f;
    // The mock's 56px button: a 24px icon (20px with the rate), a 10px rate line 1px under it,
    // the pair centred over a 6px bottom pad.
    static constexpr float iconShare = 24.0f / 56.0f;
    static constexpr float iconRateShare = 20.0f / 56.0f;
    static constexpr float rateGapShare = 1.0f / 56.0f;
    static constexpr float rateLineShare = 10.0f / 56.0f;
    static constexpr float bottomPadShare = 6.0f / 56.0f;
    static constexpr float buttonRef = 56.0f;
    static constexpr float rateFontRef = 10.0f;

    bool inBar(juce::Point<float> p) const { return p.y >= (float)getHeight() * (1.0f - barZoneShare); }
    void setBarHot(bool hot) { if (hot != barHot) { barHot = hot; repaint(); } }
};
