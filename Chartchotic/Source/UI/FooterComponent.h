#pragma once

#include <JuceHeader.h>
#include "../DebugTools/Perf.h"
#include "Theme.h"
#include "ControlConstants.h"
#include "HelpTypes.h"
#include "StatusBarComponent.h"
#include "UpdateBannerComponent.h"
#include "Controls/WaveformButton.h"
#include "Controls/IconToggle.h"
#include "Controls/NotchSlider.h"
#include "../Visual/Utils/DrawingConstants.h"

class FooterComponent : public juce::Component
{
public:
    static constexpr float footerRatio = FOOTER_RATIO;
    static constexpr int maxFooterHeight = FOOTER_MAX_HEIGHT;
    static constexpr float paddingRatio = 0.15f;

    FooterComponent(UpdateBannerComponent& b) : banner(b)
    {
        addAndMakeVisible(banner);
        addAndMakeVisible(statusBar);
        statusBar.onTextChanged = [this]() { resized(); };

        versionLabel.setColour(juce::Label::textColourId,
                               juce::Colour(Theme::textWhite).withAlpha(versionTextAlpha));
        versionLabel.setJustificationType(juce::Justification::centredRight);
        versionLabel.setBorderSize({});
        versionLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(versionLabel);

        waveformButton.setTooltip("Waveform (Shift+V, scroll to change its gain)");
        waveformButton.onClick = [this]() { if (onWaveformClicked) onWaveformClicked(); };
        waveformButton.onGainWheel = [this](int steps)
        {
            waveformGain.setValue(waveformGain.getValue() + steps * WAVEFORM_GAIN_DB_PER_NOTCH,
                                  juce::sendNotificationSync);
        };
        waveformFocus.setTooltip("Focus: kick red, snare orange, cymbals yellow");
        waveformFocus.onClick = [this]()
        {
            if (onWaveformFocusChanged) onWaveformFocusChanged(waveformFocus.getToggleState());
        };
        waveformGain.setWheelStep(WAVEFORM_GAIN_DB_PER_NOTCH);
        addChildComponent(waveformButton);
        addChildComponent(waveformFocus);
        addChildComponent(waveformGain);
    }

    // REAPER only: the audio comes from its accessor, so elsewhere there is nothing to show.
    void setWaveformAvailable(bool available)
    {
        waveformButton.setVisible(available);
        resized();
    }
    // Mirrors the View menu's Waveform layer. Focus and gain sit beside the button only while
    // the waveform shows, since they change nothing otherwise.
    void setWaveformOn(bool on)
    {
        waveformButton.setToggleState(on, juce::dontSendNotification);
        resized();
    }
    bool isWaveformAvailable() const { return waveformButton.isVisible(); }
    std::function<void()> onWaveformClicked;

    // The editor sets its range and state and reacts to it. In dB.
    juce::Slider& getWaveformGain() { return waveformGain; }

    void setWaveformFocus(bool on) { waveformFocus.setToggleState(on, juce::dontSendNotification); }
    std::function<void(bool on)> onWaveformFocusChanged;

    void init(const juce::String& versionText)
    {
        versionLabel.setText(versionText, juce::dontSendNotification);
        resized();
    }

    void setUpdateAvailable()
    {
        banner.setVisible(true);
        resized();
    }


    StatusBarComponent& getStatusBar() { return statusBar; }

    void setHelpText(const HelpText& segs)
    {
        helpOverride = segs;
        repaint();
    }

    void clearHelpText()
    {
        helpOverride.clear();
        repaint();
    }

    void setDefaultHelpText(const HelpText& segs)
    {
        helpDefault = segs;
        if (helpOverride.empty())
            repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds();
        int pad = juce::roundToInt(area.getHeight() * paddingRatio);
        int h = area.getHeight();

        // As wide as its longer line of text, so whatever sits left of it is pressed up against
        // the words rather than against an empty box. Capped so a long track name cannot take
        // the whole footer.
        float versionFontSize = juce::jmax(versionFontMin, h * versionFontRatio);
        const auto versionFont = Theme::getUIFont(versionFontSize);
        const int textW = juce::jmax(statusBar.getTextWidth(),
                                     juce::roundToInt(std::ceil(versionFont.getStringWidthFloat(versionLabel.getText()))));
        int rightW = juce::jmin(textW + statusTextSlackPx,
                                juce::jmax(juce::roundToInt(area.getWidth() * statusMaxShare), statusMinW));

        // Right to left: the status block, the update banner, the waveform button, then focus
        // right up against it while the waveform shows.
        int rightX = area.getWidth() - pad - rightW;
        int x = rightX;
        if (banner.hasUpdate())
            x -= pad + juce::roundToInt(h * bannerWidthRatio);

        const bool extrasShown = waveformButton.isVisible() && waveformButton.getToggleState();
        waveformFocus.setVisible(extrasShown);
        waveformGain.setVisible(extrasShown);
        if (waveformButton.isVisible())
        {
            const int waveSize = juce::roundToInt(h * waveformButtonRatio);
            x -= pad + waveSize;
            waveformButton.setBounds(x, (h - waveSize) / 2, waveSize, waveSize);

            if (extrasShown)
            {
                const int focusSize = juce::roundToInt(h * focusButtonRatio);
                x -= juce::roundToInt(h * focusGapRatio) + focusSize;
                waveformFocus.setBounds(x, (h - focusSize) / 2, focusSize, focusSize);

                const int gainW = juce::roundToInt(h * gainWidthRatio);
                const int gainH = juce::roundToInt(h * gainHeightRatio);
                x -= pad + gainW;
                waveformGain.setBounds(x, (h - gainH) / 2, gainW, gainH);
            }
        }

        helpArea = { pad, 0, x - pad * 2, h };
        helpFontSize = juce::jmax(11.0f, h * 0.45f);

        int topH = h / 2;
        statusBar.setBounds(rightX, 0, rightW, topH);

        versionLabel.setFont(versionFont);
        versionLabel.setBounds(rightX, topH, rightW, h - topH);

        if (banner.hasUpdate())
        {
            int bs = juce::roundToInt(h * 0.4f);
            banner.setBounds(rightX - bs - pad, (h - bs) / 2, bs, bs);
            banner.setVisible(true);
        }
        else
        {
            banner.setVisible(false);
        }
    }

    void paint(juce::Graphics& g) override
    {
        PERF_SCOPE("paint/footer");
        g.fillAll(juce::Colour(Theme::sceneBg));

        const auto& segs = helpOverride.empty() ? helpDefault : helpOverride;
        if (!segs.empty() && helpArea.getWidth() > 0)
            paintHelpText(g, segs);
    }

    juce::Label label;
    juce::Colour normalColour, hoverColour;

private:
    void paintHelpText(juce::Graphics& g, const HelpText& segs)
    {
        juce::Font normalFont = Theme::getUIFont(helpFontSize);
        juce::Colour dimColour = juce::Colours::white.withAlpha(0.35f);
        juce::Colour keyColour = juce::Colour(Theme::controlSelected);

        float spaceW = normalFont.getStringWidthFloat(" ");
        float keyPadX  = spaceW * HELP_KEY_PAD_X;
        float keyGap   = spaceW;
        float groupGap = spaceW * 2.5f;

        auto gapBefore = [&](int i) -> float {
            if (i == 0) return 0.0f;
            bool prevKey = segs[(size_t)i - 1].isKey;
            bool curKey  = segs[(size_t)i].isKey;
            if (prevKey && curKey)   return spaceW * 0.5f;
            if (!prevKey && curKey)  return groupGap;
            return keyGap;
        };

        float totalW = 0.0f;
        for (int i = 0; i < (int)segs.size(); ++i)
        {
            float sw = normalFont.getStringWidthFloat(segs[(size_t)i].text);
            totalW += gapBefore(i) + (segs[(size_t)i].isKey ? sw + keyPadX * 2.0f : sw + 1.0f);
        }

        bool wraps = totalW > (float)helpArea.getWidth();
        float x = (float)helpArea.getX();
        float y = wraps ? (float)helpArea.getY()
                        : (float)(helpArea.getY() + helpArea.getHeight()) - normalFont.getHeight();
        float maxX = (float)(helpArea.getX() + helpArea.getWidth());
        float lineH = normalFont.getHeight();

        g.setFont(normalFont);
        for (int i = 0; i < (int)segs.size(); ++i)
        {
            float gap = gapBefore(i);
            float segW = normalFont.getStringWidthFloat(segs[(size_t)i].text);

            if (x + gap + segW > maxX && wraps)
            {
                x = (float)helpArea.getX();
                y += lineH;
                gap = 0.0f;
            }

            x += gap;
            bool isKey = segs[(size_t)i].isKey;
            float drawW = isKey ? segW + keyPadX * 2.0f : segW + 1.0f;

            if (isKey)
            {
                float keyPadY = lineH * HELP_KEY_PAD_Y;
                auto keyRect = juce::Rectangle<float>(x, y + keyPadY, drawW, lineH - keyPadY * 2.0f);
                g.setColour(juce::Colour(Theme::toolbarBg));
                g.fillRoundedRectangle(keyRect, keyRect.getHeight() * 0.3f);
            }

            g.setColour(isKey ? keyColour : dimColour);
            g.drawText(segs[(size_t)i].text, juce::Rectangle<float>(x, y, drawW, lineH),
                       juce::Justification::centred, false);
            x += drawW;
        }
    }

    UpdateBannerComponent& banner;
    StatusBarComponent statusBar;
    juce::Label versionLabel;
    IconToggle waveformFocus { BinaryData::icon_palette_svg, BinaryData::icon_palette_svgSize };
    NotchSlider waveformGain { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    WaveformButton waveformButton;
    // Of the footer's height. The waveform button fills nearly all of it, as the footer's one
    // control; focus is a step smaller so it reads as belonging to it.
    static constexpr float waveformButtonRatio = 0.92f;
    static constexpr float focusButtonRatio    = 0.62f;
    static constexpr float focusGapRatio       = 0.08f;
    static constexpr float gainWidthRatio      = 3.5f;
    static constexpr float gainHeightRatio     = 0.6f;
    static constexpr float versionFontRatio    = 0.25f;
    static constexpr float versionFontMin      = 8.0f;
    static constexpr float versionTextAlpha    = 0.3f;
    // The status block is as wide as its text, but never more than this share of the footer
    // unless that share is under statusMinW.
    static constexpr float statusMaxShare      = 1.0f / 3.0f;
    static constexpr int   statusMinW          = 120;
    static constexpr int   statusTextSlackPx   = 2;
    static constexpr float bannerWidthRatio    = 0.4f;
    HelpText helpDefault;
    HelpText helpOverride;
    juce::Rectangle<int> helpArea;
    float helpFontSize = 12.0f;
};
