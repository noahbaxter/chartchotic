#pragma once

#include <JuceHeader.h>
#include "Theme.h"

// A dialog in its own window, so it stays a fixed pixel size whatever the plugin is scaled to.
class FloatingDialog : public juce::Component
{
public:
    ~FloatingDialog() override { removeFromDesktop(); }

protected:
    FloatingDialog(int width, int height) : dialogW(width), dialogH(height)
    {
        setVisible(false);
        setSize(dialogW, dialogH);
    }

    // `owner` is only there to centre on: the dialog is not its child.
    void showCentredOver(juce::Component* owner)
    {
        if (!isOnDesktop())
            addToDesktop(juce::ComponentPeer::windowIsTemporary
                         | juce::ComponentPeer::windowHasDropShadow);

        const auto over = owner != nullptr
                        ? owner->getScreenBounds()
                        : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        setBounds(juce::Rectangle<int>(dialogW, dialogH).withCentre(over.getCentre()));

        setAlwaysOnTop(true);
        setVisible(true);
        toFront(true);
    }

    void hideWindow()
    {
        setVisible(false);
        removeFromDesktop();
    }

    juce::Rectangle<int> panelBounds() const { return getLocalBounds().reduced(1); }

    void paintPanel(juce::Graphics& g) const
    {
        const auto panel = panelBounds().toFloat();
        g.setColour(juce::Colour(Theme::panelNeutralBg));
        g.fillRoundedRectangle(panel, corner);
        g.setColour(juce::Colour(Theme::textDim).withAlpha(outlineAlpha));
        g.drawRoundedRectangle(panel, corner, 1.0f);
    }

    // The quiet button: a dim fill with an edge, brighter under the pointer.
    static void paintSecondaryButton(juce::Graphics& g, juce::Rectangle<int> box, const juce::String& label,
                                     bool isHovered, float fontH)
    {
        g.setColour(juce::Colour(Theme::darkBgLighter).withAlpha(isHovered ? 1.0f : buttonRestAlpha));
        g.fillRoundedRectangle(box.toFloat(), corner);
        g.setColour(juce::Colour(Theme::textDim).withAlpha(buttonEdgeAlpha));
        g.drawRoundedRectangle(box.toFloat(), corner, 1.0f);

        g.setColour(juce::Colour(isHovered ? Theme::textWhite : Theme::textDim));
        g.setFont(juce::FontOptions().withHeight(fontH));
        g.drawText(label, box, juce::Justification::centred, false);
    }

    static constexpr float corner = 6.0f;
    static constexpr float outlineAlpha = 0.5f;
    static constexpr float buttonRestAlpha = 0.6f;
    static constexpr float buttonEdgeAlpha = 0.4f;

private:
    const int dialogW, dialogH;
};
