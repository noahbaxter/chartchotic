#pragma once

#include <JuceHeader.h>
#include "Theme.h"

class StatusBarComponent : public juce::Component
{
public:
    // Clicking the track readout opens the parts menu. Set to make it clickable at all: with
    // no handler the label stays inert and does not light up, so it never offers a click that
    // goes nowhere.
    std::function<void()> onTrackLabelClicked;

    StatusBarComponent()
    {
        trackLabel.setColour(juce::Label::textColourId, restingColour());
        trackLabel.setJustificationType(juce::Justification::centredRight);
        trackLabel.setBorderSize({});
        trackLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(trackLabel);
    }

    void setTrackInfo(int trackNumber, const juce::String& trackName)
    {
        juce::String text = juce::String(trackNumber) + ": " + trackName;
        if (trackLabel.getText() == text) return;
        trackLabel.setText(text, juce::dontSendNotification);
        resized();
        repaint();
        if (onTextChanged) onTextChanged();
    }

    void clearTrackInfo()
    {
        if (trackLabel.getText().isEmpty()) return;
        trackLabel.setText("", juce::dontSendNotification);
        repaint();
        if (onTextChanged) onTextChanged();
    }

    // The readout's own width, so the footer can sit things right up against the text.
    int getTextWidth() const
    {
        return juce::roundToInt(std::ceil(Theme::getUIFont(Theme::fontSize)
                                              .getStringWidthFloat(trackLabel.getText())));
    }

    // The text's width changes with it, and the footer lays out around that width.
    std::function<void()> onTextChanged;

    void resized() override
    {
        trackLabel.setFont(Theme::getUIFont(Theme::fontSize));
        trackLabel.setBounds(getLocalBounds());
    }

    void mouseEnter(const juce::MouseEvent&) override { setHovered(true); }
    void mouseExit (const juce::MouseEvent&) override { setHovered(false); }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (onTrackLabelClicked) onTrackLabelClicked();
    }

    juce::MouseCursor getMouseCursor() override
    {
        return onTrackLabelClicked ? juce::MouseCursor::PointingHandCursor
                                   : juce::MouseCursor::NormalCursor;
    }

    // Full white while the menu it opens is up, the way an open toolbar button stays lit.
    void setActive(bool nowActive)
    {
        if (active == nowActive) return;
        active = nowActive;
        refreshColour();
    }

private:
    // Half-lit at rest so it reads as status, full white on hover so it reads as a control.
    static constexpr juce::uint32 LIT_TEXT = 0xFFFFFFFF;
    static constexpr float RESTING_ALPHA = 0.5f;
    static juce::Colour restingColour() { return juce::Colour(LIT_TEXT).withAlpha(RESTING_ALPHA); }

    void setHovered(bool nowHovered)
    {
        if (!onTrackLabelClicked || hovered == nowHovered) return;
        hovered = nowHovered;
        refreshColour();
    }

    void refreshColour()
    {
        trackLabel.setColour(juce::Label::textColourId,
                             hovered || active ? juce::Colour(LIT_TEXT) : restingColour());
        repaint();
    }

    juce::Label trackLabel;
    bool hovered = false;
    bool active = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StatusBarComponent)
};
