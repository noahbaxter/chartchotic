#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "PopupMenuButton.h"
#include "TintedIcon.h"

// A panel button with a thin bar along its bottom: the bar turns its feature on or off in one
// click, the rest of the button opens the panel.
class BarToggleButton : public PopupMenuButton
{
public:
    BarToggleButton() : PopupMenuButton({}) {}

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

protected:
    void setBarOn(bool on)
    {
        if (barOn == on) return;
        barOn = on;
        repaint();
    }

    // The steppers' dark ground and the buttons' edge, or the open tab while the panel shows.
    void paintGround(juce::Graphics& g, bool hovered, bool held)
    {
        if (isPanelVisible())
            paintOpenTab(g, getLocalBounds().toFloat(), Theme::cornerRadius, getOpensUpward());
        else
            getLookAndFeel().drawButtonBackground(g, *this, juce::Colour(Theme::darkBg),
                                                  hovered && !barHot, held && !pressInBar);
    }

    // The icon stays plain; only the bar says on or off.
    juce::Colour iconColour(bool hovered, bool held) const
    {
        return TintedIcon::stateColour(false, (hovered || held) && !barHot);
    }

    // On: coral. Off: a dim track. Brighter under the pointer, since it is a control.
    void paintBar(juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat();
        const float h = bounds.getHeight();
        const auto bar = juce::Rectangle<float>(bounds.getWidth() * barInsetShare,
                                                h * (1.0f - barBottomShare) - h * barThickShare,
                                                bounds.getWidth() * (1.0f - barInsetShare * 2.0f),
                                                h * barThickShare);
        auto barColour = barOn ? juce::Colour(Theme::coral) : juce::Colour(Theme::textDim).withAlpha(barOffAlpha);
        if (barHot) barColour = barOn ? barColour.brighter(barHotBrighten) : juce::Colour(Theme::textDim);
        g.setColour(barColour);
        g.fillRoundedRectangle(bar, bar.getHeight() * 0.5f);
    }

    static constexpr float barZoneShare = 0.32f;    // of the height, from the bottom: the bar's hit area

private:
    bool barOn = false;
    bool pressInBar = false;
    bool barHot = false;

    static constexpr float barThickShare = 0.055f;
    static constexpr float barBottomShare = 0.11f;
    static constexpr float barInsetShare = 0.22f;
    static constexpr float barOffAlpha = 0.35f;
    static constexpr float barHotBrighten = 0.25f;

    bool inBar(juce::Point<float> p) const { return p.y >= (float)getHeight() * (1.0f - barZoneShare); }
    void setBarHot(bool hot) { if (hot != barHot) { barHot = hot; repaint(); } }
};
