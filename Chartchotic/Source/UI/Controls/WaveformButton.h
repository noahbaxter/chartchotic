#pragma once

#include <JuceHeader.h>

#include "../Theme.h"
#include "PopupMenuButton.h"
#include "TintedIcon.h"
#include "WheelNotches.h"

// Opens the waveform panel upward from the footer. Drawn as the waveform icon over a thin bar,
// as the metronome button is: the bar is lit while the waveform shows and turns it on or off in
// one click, the rest of the button opens the panel. Scrolling over it nudges the gain.
class WaveformButton : public PopupMenuButton
{
public:
    WaveformButton() : PopupMenuButton({})
    {
        setOpensUpward(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    // Whether the waveform shows. Not the toggle state, which says the panel is open.
    void setShowing(bool on)
    {
        if (showing == on) return;
        showing = on;
        repaint();
    }

    std::function<void(int steps)> onGainWheel;
    std::function<void()> onBarClicked;

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (!onGainWheel) return;
        if (const int steps = wheelNotches.consume(wheel)) onGainWheel(steps);
    }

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
        const auto bounds = getLocalBounds().toFloat();
        // The steppers' dark ground and the buttons' edge, as the metronome beside it has.
        if (isPanelVisible())
            paintOpenTab(g, bounds, Theme::cornerRadius, true);
        else
            getLookAndFeel().drawButtonBackground(g, *this, juce::Colour(Theme::darkBg),
                                                  hovered && !barHot, held && !pressInBar);

        const float h = bounds.getHeight();
        const auto iconArea = bounds.withTrimmedBottom(h * barZoneShare)
                                    .withSizeKeepingCentre(h * iconShare, h * iconShare)
                                    .withY(bounds.getY() + h * iconTopShare);
        // The bar says on or off; the icon stays plain, as the metronome's does.
        icon.draw(g, iconArea, TintedIcon::stateColour(false, (hovered || held) && !barHot));

        // On: coral. Off: a dim track. Brighter under the pointer, since it is a control.
        const auto bar = juce::Rectangle<float>(bounds.getWidth() * barInsetShare,
                                                h * (1.0f - barBottomShare) - h * barThickShare,
                                                bounds.getWidth() * (1.0f - barInsetShare * 2.0f),
                                                h * barThickShare);
        auto barColour = showing ? juce::Colour(Theme::coral) : juce::Colour(Theme::textDim).withAlpha(barOffAlpha);
        if (barHot) barColour = showing ? barColour.brighter(0.25f) : juce::Colour(Theme::textDim);
        g.setColour(barColour);
        g.fillRoundedRectangle(bar, bar.getHeight() * 0.5f);
    }

private:
    TintedIcon icon { BinaryData::icon_waveform_svg, BinaryData::icon_waveform_svgSize };
    WheelNotches wheelNotches;

    bool showing = false;
    bool pressInBar = false;
    bool barHot = false;

    // The metronome button's proportions, so the two read as one kind of control.
    static constexpr float barZoneShare = 0.32f;    // of the height, from the bottom: the bar's hit area
    static constexpr float barThickShare = 0.055f;
    static constexpr float barBottomShare = 0.11f;
    static constexpr float barInsetShare = 0.22f;
    static constexpr float barOffAlpha = 0.35f;
    static constexpr float iconShare = 0.5f;
    static constexpr float iconTopShare = 0.12f;

    bool inBar(juce::Point<float> p) const { return p.y >= (float)getHeight() * (1.0f - barZoneShare); }
    void setBarHot(bool hot) { if (hot != barHot) { barHot = hot; repaint(); } }
};
