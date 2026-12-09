#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

class ChartchoticLookAndFeel : public juce::LookAndFeel_V4,
                               public ThemeMetricsHolder
{
public:
    ChartchoticLookAndFeel();

    // The app builds its own menus as panels, so the only PopupMenus left are the ones JUCE
    // raises itself, like a TextEditor's context menu. Palette and face are worth setting;
    // drawing them by hand would be a renderer nothing in the UI actually shows.
    juce::Font getPopupMenuFont() override;

    // ToggleButton (used by debug panels)
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    // Slider
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;

    // A slider's value while it is dragged (dB, speed, levels), and the hover tooltips. Both
    // drawn as the toolbar steppers draw theirs: a dark rounded card with dim text and no
    // arrow or shadow, so every transient readout in the app looks like the same thing.
    juce::Font getSliderPopupFont(juce::Slider&) override;
    int getSliderPopupPlacement(juce::Slider&) override;
    void drawBubble(juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip,
                    const juce::Rectangle<float>& body) override;
    void setComponentEffectForBubbleComponent(juce::BubbleComponent&) override;
    juce::Rectangle<int> getTooltipBounds(const juce::String& tipText, juce::Point<int> screenPos,
                                          juce::Rectangle<int> parentArea) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;

    // TextEditor
    void fillTextEditorBackground(juce::Graphics&, int width, int height,
                                  juce::TextEditor&) override;
    void drawTextEditorOutline(juce::Graphics&, int width, int height,
                               juce::TextEditor&) override;

    // TextButton
    void drawButtonBackground(juce::Graphics&, juce::Button&,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;

private:
    static constexpr float popupMenuPt = 13.0f;

    // Horizontal slider, as shares of its row with px floors (the old fixed sizes).
    static constexpr float sliderTrackShare = 0.2f;
    static constexpr float sliderThumbShare = 0.27f;
    static constexpr float sliderTrackMinH  = 3.0f;
    static constexpr float sliderThumbMinR  = 6.0f;
    static constexpr float sliderTickAlpha  = 0.6f;

public:
    // Set on a slider's properties to the value its track should mark.
    static inline const juce::Identifier sliderTickProperty { "tickAt" };
    // Set to fix the track's thickness and the thumb's diameter in px, instead of sizing off the row.
    static inline const juce::Identifier sliderTrackPxProperty { "trackPx" };
    static inline const juce::Identifier sliderThumbPxProperty { "thumbPx" };

    static void setSliderSizePx(juce::Slider& slider, float trackPx, float thumbPx)
    {
        slider.getProperties().set(sliderTrackPxProperty, trackPx);
        slider.getProperties().set(sliderThumbPxProperty, thumbPx);
    }

private:

    // The readout card, matching ValueStepper's TooltipLabel.
    static constexpr float readoutAlpha  = 0.92f;
    static constexpr float readoutCorner = 3.0f;
    static constexpr float readoutPt     = 10.0f;   // before Theme's UI font scale
    static constexpr int   readoutPadX   = 8;
    static constexpr int   readoutPadY   = 3;
    static constexpr int   tooltipOffset = 12;      // from the pointer
    juce::Font readoutFont() const;
};
