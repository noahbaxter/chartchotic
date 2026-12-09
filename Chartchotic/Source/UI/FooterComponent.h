#pragma once

#include <JuceHeader.h>
#include "../DebugTools/Perf.h"
#include "Theme.h"
#include "ControlConstants.h"
#include "HelpTypes.h"
#include "HelpText.h"
#include "Controls/HoverHelp.h"
#include "DbText.h"
#include "UpdateBannerComponent.h"
#include "Controls/WaveformButton.h"
#include "Controls/NotchSlider.h"
#include "Controls/SlideToggle.h"
#include "LookAndFeel/ChartchoticLookAndFeel.h"
#include "../Visual/Utils/DrawingConstants.h"

class FooterComponent : public juce::Component,
                        private juce::Slider::Listener
{
public:
    static constexpr float paddingRatio = 0.15f;

    FooterComponent(UpdateBannerComponent& b) : banner(b)
    {
        addAndMakeVisible(banner);

        versionLabel.setColour(juce::Label::textColourId,
                               juce::Colour(Theme::textWhite).withAlpha(versionTextAlpha));
        versionLabel.setJustificationType(juce::Justification::centredRight);
        versionLabel.setBorderSize({});
        versionLabel.setInterceptsMouseClicks(false, false);

        waveformButton.setTooltip(Help::waveform);
        waveformButton.onBarClicked = [this]() { if (onWaveformClicked) onWaveformClicked(); };
        waveformButton.onGainWheel = [this](int steps)
        {
            waveformGain.setValue(waveformGain.getValue() + steps * WAVEFORM_GAIN_DB_PER_NOTCH,
                                  juce::sendNotificationSync);
        };
        waveformButton.setPanelSize((int)waveformPanelWPx, waveformPanelInitialH);
        waveformButton.onLayoutPanel = [this](juce::Component* panel) { layoutWaveformPanel(panel); };
        waveformButton.onPanelShown = [this](bool) { updateVersionVisibility(); };
        for (auto* c : std::initializer_list<juce::Component*>{ &gainLabel, &waveformGain, &gainReadout,
                                                                &opacityLabel, &waveformOpacity, &opacityReadout,
                                                                &focusToggle })
            waveformButton.addPanelChild(c);

        focusToggle.setSwitchOnRight(true);
        focusToggle.onClick = [this]()
        {
            if (onWaveformFocusChanged) onWaveformFocusChanged(focusToggle.getToggleState());
        };
        waveformGain.setWheelStep(WAVEFORM_GAIN_DB_PER_NOTCH);
        waveformGain.addListener(this);
        waveformOpacity.setWheelStep(WAVEFORM_OPACITY_STEP_PCT);
        waveformOpacity.addListener(this);
        for (auto* l : { &gainLabel, &gainReadout, &opacityLabel, &opacityReadout })
        {
            l->setBorderSize({});
            l->setInterceptsMouseClicks(false, false);
        }
        for (auto* l : { &gainLabel, &opacityLabel })
            l->setColour(juce::Label::textColourId, juce::Colour(Theme::menuText));
        for (auto* l : { &gainReadout, &opacityReadout })
        {
            l->setColour(juce::Label::textColourId, juce::Colour(Theme::menuValue));
            l->setJustificationType(juce::Justification::centredRight);
        }
        addChildComponent(waveformButton);

        auto help = [this](juce::Component& c, std::function<HelpText()> make) {
            hoverHelp.push_back(std::make_unique<HoverHelp>(c, ownHelp, std::move(make)));
        };
        help(waveformButton, Help::waveformButton);
        help(focusToggle, []() { return HelpText{ dim(Help::waveformFocus) }; });
        help(waveformGain, []() { return Help::resetTo(formatDb(WAVEFORM_GAIN_DEFAULT_DB) + " dB"); });
        help(waveformOpacity, []() { return Help::resetTo(juce::String(juce::roundToInt(WAVEFORM_OPACITY * 100.0f)) + "%"); });
    }

    // The metronome outlives the footer (the editor builds the toolbar first), so it is
    // unhooked here rather than left calling back into a footer that is gone.
    ~FooterComponent() override
    {
        waveformGain.removeListener(this);
        waveformOpacity.removeListener(this);
        if (metronome != nullptr) metronome->onPanelShown = nullptr;
    }

    // REAPER only: the audio comes from its accessor, so elsewhere there is nothing to show.
    void setWaveformAvailable(bool available)
    {
        waveformButton.setVisible(available);
        resized();
    }
    // Mirrors the View menu's Waveform layer, as the button's bar.
    void setWaveformOn(bool on) { waveformButton.setShowing(on); }
    bool isWaveformAvailable() const { return waveformButton.isVisible(); }
    std::function<void()> onWaveformClicked;

    // The editor sets its range and state and reacts to it. In dB.
    juce::Slider& getWaveformGain() { return waveformGain; }
    // In percent.
    juce::Slider& getWaveformOpacity() { return waveformOpacity; }

    void setWaveformFocus(bool on) { focusToggle.setToggleState(on, juce::dontSendNotification); }
    std::function<void(bool on)> onWaveformFocusChanged;

    // The header menus' scale and where the window's bars end, so the panels match them and
    // stay between them.
    void setPanelFrame(float menuScale, int headerBottom)
    {
        waveformButton.setScale(menuScale);
        waveformButton.setPanelTopMargin(headerBottom);
        waveformButton.setPanelBottomMargin(getHeight());
        if (metronome != nullptr) metronome->setPanelBottomMargin(getHeight());
    }

    // The metronome, owned by the toolbar with its monitor and speed controls, shown here
    // beside the waveform so the audio controls sit together. One menu open at a time, with
    // the header's.
    void setMetronomeButton(PopupMenuButton& button, MenuGroup& menus)
    {
        metronome = &button;
        addAndMakeVisible(button);
        button.onPanelShown = [this](bool) { updateVersionVisibility(); };
        waveformButton.setMenuGroup(&menus);
        menus.add(&waveformButton, [this]() { waveformButton.dismissPanel(); });
        resized();
    }

    void init(const juce::String& versionText)
    {
        versionLabel.setText(versionText, juce::dontSendNotification);
        resized();
    }

    // The version, styled and sized here but parented by the editor, which puts it just above
    // the footer at the right edge.
    juce::Label& getVersionLabel() { return versionLabel; }
    juce::Rectangle<int> versionBoundsAbove() const
    {
        const auto font = versionLabel.getFont();
        const int w = juce::roundToInt(std::ceil(font.getStringWidthFloat(versionLabel.getText()))) + versionTextSlackPx;
        const int h = juce::roundToInt(std::ceil(font.getHeight()));
        const int pad = juce::roundToInt(getHeight() * paddingRatio);
        return { getRight() - pad - w, getY() - h, w, h };
    }

    void setUpdateAvailable()
    {
        banner.setVisible(true);
        resized();
    }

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

        // Sized off the footer, though the editor places it: it sits just above the footer.
        versionLabel.setFont(Theme::getUIFont(juce::jmax(versionFontMin, h * versionFontRatio)));

        // Right to left: the update banner, then the waveform button.
        int rightX = area.getWidth();
        int x = rightX;
        if (banner.hasUpdate())
            x -= pad + juce::roundToInt(h * bannerWidthRatio);

        // The waveform, then the metronome left of it: the audio pair, one size.
        const int buttonSize = juce::roundToInt(h * HEADER_BUTTON_RATIO);
        if (waveformButton.isVisible())
        {
            x -= pad + buttonSize;
            waveformButton.setBounds(x, (h - buttonSize) / 2, buttonSize, buttonSize);
        }
        if (metronome != nullptr)
        {
            x -= pad + buttonSize;
            metronome->setBounds(x, (h - buttonSize) / 2, buttonSize, buttonSize);
        }

        helpArea = { pad, 0, x - pad * 2, h };
        helpFontSize = juce::jmax(helpFontMin, h * FOOTER_HELP_FONT_RATIO);

        if (banner.hasUpdate())
        {
            int bs = juce::roundToInt(h * bannerWidthRatio);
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
    friend class EditorRenderHarness;

    void sliderValueChanged(juce::Slider*) override { updateReadouts(); }

    // The version sits where the audio panels' corners land, so it steps aside while one is open.
    void updateVersionVisibility()
    {
        const bool panelOpen = waveformButton.isPanelVisible()
                            || (metronome != nullptr && metronome->isPanelVisible());
        versionLabel.setVisible(!panelOpen);
    }

    void updateReadouts()
    {
        const double db = waveformGain.getValue();
        gainReadout.setText(formatDb(db) + " dB", juce::dontSendNotification);
        opacityReadout.setText(juce::String(juce::roundToInt(waveformOpacity.getValue())) + "%",
                               juce::dontSendNotification);
    }

    // Gain and opacity in the Monitor rows' layout, then the drum focus switch. Which tracks it
    // reads is the menu's Tracks page, beside each part's MIDI.
    void layoutWaveformPanel(juce::Component* panel)
    {
        const float s = waveformButton.getScale();
        auto px = [s](float ref) { return juce::roundToInt(ref * s); };
        const int margin = px(panelMarginPx);
        const int w = panel->getWidth() - margin * 2;
        const int rowH = px(panelRowPx);
        int y = margin;

        updateReadouts();
        const int nameW = px(panelNameWPx), readoutW = px(panelReadoutWPx), gap = px(panelGapPx);
        auto sliderRow = [&](juce::Label& name, juce::Slider& slider, juce::Label& readout)
        {
            name.setFont(Theme::menuFont(panelFontPx, s));
            readout.setFont(Theme::menuFont(panelReadoutFontPx, s));
            ChartchoticLookAndFeel::setSliderSizePx(slider, sliderTrackPx * s, sliderThumbPx * s);
            name.setBounds(margin, y, nameW, rowH);
            readout.setBounds(margin + w - readoutW, y, readoutW, rowH);
            slider.setBounds(margin + nameW + gap, y, w - nameW - readoutW - gap * 2, rowH);
            y += rowH;
        };
        sliderRow(gainLabel, waveformGain, gainReadout);
        sliderRow(opacityLabel, waveformOpacity, opacityReadout);

        focusToggle.setScale(s);
        focusToggle.setBounds(margin, y, w, rowH);
        y += rowH;

        panel->setSize(panel->getWidth(), y + margin);
    }

    void paintHelpText(juce::Graphics& g, const HelpText& segs)
    {
        juce::Font normalFont = Theme::getUIFont(helpFontSize);
        juce::Colour dimColour = Theme::dimText();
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
                        : (float)helpArea.getCentreY() - normalFont.getHeight() * 0.5f;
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
    juce::Label versionLabel;
    WaveformButton waveformButton;
    PopupMenuButton* metronome = nullptr;
    // The waveform panel's contents.
    juce::Label gainLabel { {}, "Gain" };
    NotchSlider waveformGain { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label gainReadout;
    juce::Label opacityLabel { {}, "Opacity" };
    NotchSlider waveformOpacity { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label opacityReadout;
    SlideToggle focusToggle { "Drum focus" };
    // The waveform panel, in the header menus' px.
    static constexpr float waveformPanelWPx = 300.0f;
    static constexpr int waveformPanelInitialH = 200;    // a starting size: the layout sets the real one
    static constexpr float panelMarginPx = 12.0f;
    static constexpr float panelRowPx = 32.0f;
    static constexpr float panelGapPx = 8.0f;
    static constexpr float panelNameWPx = 52.0f;
    static constexpr float panelReadoutWPx = 48.0f;
    static constexpr float panelFontPx = 13.0f;
    static constexpr float panelReadoutFontPx = 12.0f;
    static constexpr float sliderTrackPx = 3.0f, sliderThumbPx = 12.0f;
    static constexpr float versionFontRatio    = 0.25f;
    static constexpr float versionFontMin      = 8.0f;
    static constexpr float versionTextAlpha    = 0.3f;
    static constexpr int   versionTextSlackPx  = 2;
    static constexpr float bannerWidthRatio    = 0.4f;
    static constexpr float helpFontMin         = 11.0f;
    HelpText helpDefault;
    HelpText helpOverride;
    juce::Rectangle<int> helpArea;
    float helpFontSize = 12.0f;
    // Its own controls' help, shown in its own help area. Last, so each lets go first.
    HelpSink ownHelp { [this](const HelpText& h) { setHelpText(h); }, [this]() { clearHelpText(); } };
    std::vector<std::unique_ptr<HoverHelp>> hoverHelp;
};
