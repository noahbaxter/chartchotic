#include "ChartchoticLookAndFeel.h"

ChartchoticLookAndFeel::ChartchoticLookAndFeel()
{
    setColour(juce::TextEditor::backgroundColourId, juce::Colour(Theme::darkBg));
    setColour(juce::TextEditor::textColourId, juce::Colour(Theme::textWhite));
    setColour(juce::TextEditor::outlineColourId, juce::Colour(Theme::coral));
    setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(Theme::coral));
    setColour(juce::TextEditor::highlightColourId, juce::Colour(Theme::coral).withAlpha(0.4f));

    setColour(juce::Label::textColourId, juce::Colour(Theme::textWhite));

    setColour(juce::Slider::thumbColourId, juce::Colour(Theme::coral));
    setColour(juce::Slider::trackColourId, juce::Colour(Theme::darkBgLighter));
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(Theme::textWhite));
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(Theme::darkBg));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);

    setColour(juce::TextButton::buttonColourId, juce::Colour(Theme::darkBgLighter));
    setColour(juce::TextButton::textColourOffId, juce::Colour(Theme::textWhite));
    setColour(juce::TextButton::textColourOnId, juce::Colour(Theme::textWhite));

    // The slider value bubble draws its text in the tooltip colour; the card is drawBubble's.
    // The window behind a tooltip is see-through so only the rounded card shows.
    setColour(juce::TooltipWindow::textColourId, juce::Colour(Theme::textDim));
    setColour(juce::TooltipWindow::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);

    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(Theme::darkBg));
    setColour(juce::PopupMenu::textColourId, juce::Colour(Theme::textWhite));
    setColour(juce::PopupMenu::headerTextColourId, juce::Colour(Theme::textDim));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(Theme::coral));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(Theme::textWhite));
}

juce::Font ChartchoticLookAndFeel::getPopupMenuFont()
{
    return Theme::getUIFont(popupMenuPt);
}


//==============================================================================
// ToggleButton (used by debug panels)

void ChartchoticLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                                 bool shouldDrawButtonAsHighlighted,
                                                 bool /*shouldDrawButtonAsDown*/)
{
    auto bounds = button.getLocalBounds().toFloat();
    auto boxSize = juce::jmin(14.0f, bounds.getHeight() - 2.0f);
    auto boxBounds = juce::Rectangle<float>(bounds.getX() + 2.0f,
                                             bounds.getCentreY() - boxSize * 0.5f,
                                             boxSize, boxSize);

    if (button.getToggleState())
    {
        g.setColour(juce::Colour(Theme::coral));
        g.fillRoundedRectangle(boxBounds, 2.0f);

        g.setColour(juce::Colour(Theme::textWhite));
        juce::Path tick;
        auto b = boxBounds.reduced(3.0f);
        tick.startNewSubPath(b.getX(), b.getCentreY());
        tick.lineTo(b.getCentreX() - 1.0f, b.getBottom());
        tick.lineTo(b.getRight(), b.getY());
        g.strokePath(tick, juce::PathStrokeType(1.5f));
    }
    else
    {
        g.setColour(shouldDrawButtonAsHighlighted ? juce::Colour(Theme::coral)
                                                   : juce::Colour(Theme::textDim));
        g.drawRoundedRectangle(boxBounds, 2.0f, 1.0f);
    }

    g.setColour(juce::Colour(Theme::textWhite));
    auto textBounds = bounds.withLeft(boxBounds.getRight() + 6.0f);
    g.drawFittedText(button.getButtonText(), textBounds.toNearestInt(),
                     juce::Justification::centredLeft, 1);
}

//==============================================================================
// Slider

void ChartchoticLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y,
                                                int width, int height,
                                                float sliderPos,
                                                float /*minSliderPos*/, float /*maxSliderPos*/,
                                                juce::Slider::SliderStyle style,
                                                juce::Slider& slider)
{
    if (style == juce::Slider::LinearVertical)
    {
        auto trackWidth = 4.0f;
        auto trackX = (float)x + (float)width * 0.5f - trackWidth * 0.5f;

        g.setColour(slider.findColour(juce::Slider::trackColourId));
        g.fillRoundedRectangle(trackX, (float)y, trackWidth, (float)height, 2.0f);

        auto thumbRadius = 8.0f;
        g.setColour(slider.findColour(juce::Slider::thumbColourId));
        g.fillEllipse((float)x + (float)width * 0.5f - thumbRadius,
                      sliderPos - thumbRadius,
                      thumbRadius * 2.0f, thumbRadius * 2.0f);
    }
    else if (style == juce::Slider::LinearHorizontal)
    {
        // Sized off the row so the track scales with the panel it sits in.
        const auto& props = slider.getProperties();
        auto trackH = props.contains(sliderTrackPxProperty) ? (float)props[sliderTrackPxProperty]
                                                            : juce::jmax(sliderTrackMinH, (float)height * sliderTrackShare);
        auto trackY = (float)y + (float)height * 0.5f - trackH * 0.5f;
        auto trackR = trackH * 0.5f;

        // Track background
        g.setColour(slider.findColour(juce::Slider::trackColourId));
        g.fillRoundedRectangle((float)x, trackY, (float)width, trackH, trackR);

        // Filled portion
        g.setColour(slider.findColour(juce::Slider::thumbColourId));
        g.fillRoundedRectangle((float)x, trackY, sliderPos - (float)x, trackH, trackR);

        // A slider can mark one value on its track (1x on speed, 0 dB on a level), behind the thumb.
        auto thumbR = props.contains(sliderThumbPxProperty) ? (float)props[sliderThumbPxProperty] * 0.5f
                                                            : juce::jmax(sliderThumbMinR, (float)height * sliderThumbShare);
        if (const auto* tick = slider.getProperties().getVarPointer(sliderTickProperty))
        {
            const float tx = (float)x + (float)width * (float)slider.valueToProportionOfLength((double)*tick);
            g.setColour(juce::Colour(Theme::textDim).withAlpha(sliderTickAlpha));
            g.fillRect(juce::Rectangle<float>(1.0f, thumbR * 2.0f).withCentre({ tx, (float)y + (float)height * 0.5f }));
        }

        // Thumb
        g.setColour(juce::Colour(Theme::textWhite));
        g.fillEllipse(sliderPos - thumbR,
                      (float)y + (float)height * 0.5f - thumbR,
                      thumbR * 2.0f, thumbR * 2.0f);
    }
    else
    {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                          0.0f, 0.0f, style, slider);
    }
}

juce::Label* ChartchoticLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox(slider);
    label->setColour(juce::Label::textColourId, juce::Colour(Theme::textWhite));
    label->setColour(juce::Label::backgroundColourId, juce::Colour(Theme::darkBg));
    label->setColour(juce::Label::outlineColourId, juce::Colour(Theme::coral).withAlpha(0.3f));
    label->setColour(juce::TextEditor::backgroundColourId, juce::Colour(Theme::darkBg));
    label->setColour(juce::TextEditor::textColourId, juce::Colour(Theme::textWhite));
    label->setColour(juce::TextEditor::outlineColourId, juce::Colour(Theme::coral).withAlpha(0.5f));
    label->setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(Theme::coral));
    label->setFont(Theme::getUIFont(getThemeMetrics().fontSize));
    label->setJustificationType(juce::Justification::centred);
    return label;
}

//==============================================================================
// Readouts: slider value bubbles and hover tooltips

juce::Font ChartchoticLookAndFeel::readoutFont() const
{
    return Theme::getUIFont(readoutPt);
}

juce::Font ChartchoticLookAndFeel::getSliderPopupFont(juce::Slider&)
{
    return readoutFont();
}

// Whichever side has room: below in a toolbar panel, above along the footer.
int ChartchoticLookAndFeel::getSliderPopupPlacement(juce::Slider&)
{
    return juce::BubbleComponent::below | juce::BubbleComponent::above;
}

void ChartchoticLookAndFeel::drawBubble(juce::Graphics& g, juce::BubbleComponent&,
                                        const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour(juce::Colour(Theme::darkBg).withAlpha(readoutAlpha));
    g.fillRoundedRectangle(body, readoutCorner);
}

void ChartchoticLookAndFeel::setComponentEffectForBubbleComponent(juce::BubbleComponent& bubble)
{
    bubble.setComponentEffect(nullptr);
}

juce::Rectangle<int> ChartchoticLookAndFeel::getTooltipBounds(const juce::String& tipText,
                                                              juce::Point<int> screenPos,
                                                              juce::Rectangle<int> parentArea)
{
    const auto font = readoutFont();
    const int w = juce::roundToInt(std::ceil(font.getStringWidthFloat(tipText))) + readoutPadX * 2;
    const int h = juce::roundToInt(std::ceil(font.getHeight())) + readoutPadY * 2;

    // Away from whichever edge the pointer is nearer, so the card never lands under it.
    return juce::Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + tooltipOffset)
                                                                      : screenPos.x + tooltipOffset,
                                screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + tooltipOffset)
                                                                      : screenPos.y + tooltipOffset,
                                w, h)
               .constrainedWithin(parentArea);
}

void ChartchoticLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto bounds = juce::Rectangle<int>(width, height).toFloat();
    g.setColour(juce::Colour(Theme::darkBg).withAlpha(readoutAlpha));
    g.fillRoundedRectangle(bounds, readoutCorner);
    g.setColour(juce::Colour(Theme::textDim));
    g.setFont(readoutFont());
    g.drawText(text, bounds, juce::Justification::centred, false);
}

//==============================================================================
// TextEditor

void ChartchoticLookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                                        juce::TextEditor& editor)
{
    g.setColour(editor.findColour(juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle(0.0f, 0.0f, (float)width, (float)height, getThemeMetrics().cornerRadius);
}

void ChartchoticLookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height,
                                                     juce::TextEditor& editor)
{
    auto colour = editor.hasKeyboardFocus(true)
        ? editor.findColour(juce::TextEditor::focusedOutlineColourId)
        : editor.findColour(juce::TextEditor::outlineColourId);
    g.setColour(colour);
    g.drawRoundedRectangle(0.5f, 0.5f, (float)width - 1.0f, (float)height - 1.0f,
                           getThemeMetrics().cornerRadius, 1.0f);
}

//==============================================================================
// TextButton

void ChartchoticLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                                     const juce::Colour& backgroundColour,
                                                     bool shouldDrawButtonAsHighlighted,
                                                     bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    bool toggled = button.getToggleState();
    const float corner = getThemeMetrics().cornerRadius;

    // The steppers' grey edge, so the toolbar's buttons and steppers read as one set.
    if (toggled || shouldDrawButtonAsHighlighted)
    {
        g.setColour(juce::Colour(Theme::darkBgHover));
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colour(Theme::textDim).withAlpha(0.6f));
        g.drawRoundedRectangle(bounds, corner, 1.0f);
    }
    else
    {
        g.setColour(backgroundColour);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colour(Theme::textDim).withAlpha(0.3f));
        g.drawRoundedRectangle(bounds, corner, 1.0f);
    }
}

juce::Font ChartchoticLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    const auto& m = getThemeMetrics();
    if (buttonHeight > 0 && (float)buttonHeight < m.buttonFont.getHeight())
        return m.smallFont;
    return m.buttonFont;
}
