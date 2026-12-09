#pragma once

#include <JuceHeader.h>

//==============================================================================
// Theme: single source of truth for all UI styling.
//
// Colors and fixed constants are constexpr. Scaled values (fonts, sizes) live in a
// ThemeMetrics per editor, held by its look and feel and read with Theme::metrics(component).

// Fonts and sizes scaled off one editor's toolbar height.
struct ThemeMetrics
{
    juce::Font controlFont {};  // steppers, segments
    juce::Font buttonFont {};   // text buttons
    juce::Font smallFont {};    // compact pills, small buttons
    float arrowZone    = 0;     // arrow hit-zone width (px)
    float pillCorner   = 0;     // pill/stepper corner radius (px)
    float fontSize     = 0;     // label/slider text font size (px)
    float cornerRadius = 0;     // small controls (buttons, text editors)
    float panelRadius  = 0;     // popup panel corner radius
    float cardRadius   = 0;     // modal card corner radius
};

// Mixed into a look and feel so every component under it shares one editor's metrics.
class ThemeMetricsHolder
{
public:
    virtual ~ThemeMetricsHolder() = default;
    const ThemeMetrics& getThemeMetrics() const { return themeMetrics; }
    void setThemeMetrics(const ThemeMetrics& m) { themeMetrics = m; }

private:
    ThemeMetrics themeMetrics;
};

class Theme {
public:
    //==========================================================================
    // Colors

    static constexpr juce::uint32 coral         = 0xFFE8513A;
    static constexpr juce::uint32 darkBg        = 0xFF1A1A1A;
    static constexpr juce::uint32 darkBgLighter = 0xFF2A2A2A;
    static constexpr juce::uint32 darkBgHover   = 0xFF333333;
    static constexpr juce::uint32 textWhite     = 0xFFEEEEEE;
    static constexpr juce::uint32 textDim       = 0xFFAAAAAA;
    static constexpr juce::uint32 toolbarBg     = 0xCC111111;
    static constexpr juce::uint32 sceneBg      = 0xFF000000;
    // The utility strip's neutral ground and hairline, shared by the write bar so the two
    // read as one set of chrome.
    static constexpr juce::uint32 panelNeutralBg   = 0xFF121214;
    static constexpr juce::uint32 panelNeutralLine = 0xFF303036;
    // What a selected control in the write bar is filled with: the app's own orange, so selection
    // means the same thing here as everywhere else. One colour for both sub-modes, since Draw and
    // Edit are told apart by which segment is lit, not by the bar changing hue under you.
    static constexpr juce::uint32 controlSelected  = coral;

    // The parts menu's utility block (EVENTS, BEAT, VENUE). A wash a shade off the panel
    // ground plus a brighter rule where it starts, so the block reads as a different kind of
    // thing from the instrument columns without introducing another hue to the chrome.
    static constexpr juce::uint32 panelGroupBg     = 0xFF1B1B20;
    static constexpr juce::uint32 panelGroupLine   = 0xFF4A4A56;

    // Header menus. Sizes in these menus are given in the mock's CSS px (see menuFont).
    static constexpr juce::uint32 menuText      = 0xFFDDDDDD;   // a row's label
    static constexpr juce::uint32 menuValue     = 0xFFAAAAAA;   // an inline stepper's value
    static constexpr juce::uint32 menuOffText   = 0xFF9A9AA3;   // a row whose switch is off
    static constexpr juce::uint32 menuCaption   = 0xFF8A8A96;   // section headers, column heads
    static constexpr juce::uint32 menuHint      = 0xFF7D7D87;   // hints, scale marks
    static constexpr juce::uint32 menuPicked    = 0xFF2A2A30;   // a picked list row, the rail's page
    static constexpr juce::uint32 menuListText  = 0xFFA9A9B2;   // a list row that is not picked
    static constexpr juce::uint32 menuSegOn     = 0xFF38383D;   // a lit segment
    static constexpr juce::uint32 menuSwitchRing = 0xFF5A5A64;  // an off switch's edge
    static constexpr juce::uint32 menuTab       = 0xFF26262C;   // the part grid's row and column tabs
    static constexpr juce::uint32 menuTabHot    = 0xFF4A4A54;
    static constexpr juce::uint32 menuCellOff   = 0xFF141417;   // a difficulty cell that is off
    static constexpr juce::uint32 menuCellHot   = 0xFF2E2E35;
    static constexpr juce::uint32 menuCellRing  = 0xFF2F2F36;
    // The write row's keys: a key's word while unlit, and the row's group dividers.
    static constexpr juce::uint32 rowKeyText    = 0xFF8D8D97;
    static constexpr juce::uint32 rowZoneLine   = panelGroupLine;
    static constexpr juce::uint32 rowGroupLine  = panelNeutralLine;

    // A menu font at a size given as CSS px in the mock. Chakra Petch's line is 1.3 em, and
    // getUIFont scales by uiFontScale_, so the em size the mock asks for needs this height.
    static inline juce::Font menuFont(float cssPx, float scale)
    {
        return getUIFont(cssPx * scale * chakraLineEm_ / uiFontScale_);
    }

    // Accent palette (matches logo dot cluster)
    static constexpr juce::uint32 green  = 0xFF5CB85C;
    static constexpr juce::uint32 red    = coral;
    static constexpr juce::uint32 yellow = 0xFFF0C030;
    static constexpr juce::uint32 blue   = 0xFF3A7BD5;
    static constexpr juce::uint32 orange = 0xFFE8853A;

    // A difficulty's colour by its menu column, Expert first.
    static inline juce::Colour difficultyColour(int column)
    {
        static constexpr juce::uint32 cols[] = { red, orange, yellow, green };
        return juce::Colour(cols[juce::jlimit(0, (int)std::size(cols) - 1, column)]);
    }

    // The lane band in the LANE pill's art. Deliberately NOT controlSelected: the pill fills
    // with that colour when it is on, so a band painted the same vanished into it exactly when
    // the tool was active. Yellow reads against both that fill and the dark ground.
    // Declared down here because it borrows from the accent palette above.
    static constexpr juce::uint32 controlLaneArt = yellow;

    // The waveform layer over the highway. Off-white rather than an accent colour: it sits
    // under every gem on the board and has to say "this is the audio, not a chart element".
    // Borrowed from the text colour so the two neutrals on screen are the same neutral.
    static constexpr juce::uint32 waveform = textWhite;

    // The focus view's bands, red to orange to yellow: kick, snare, cymbals.
    static constexpr juce::uint32 waveformLow  = 0xFFD64A3A;
    static constexpr juce::uint32 waveformMid  = 0xFFEE7A2E;
    static constexpr juce::uint32 waveformHigh = 0xFFF2C94C;

    //==========================================================================
    // Overlay parent — returns the AudioProcessorEditor so overlays inherit
    // the host DPI scale transform. Falls back to getTopLevelComponent() for
    // standalone mode where the editor IS the top-level.

    static inline juce::Component* getOverlayParent(juce::Component* child)
    {
        if (auto* editor = child->findParentComponentOfClass<juce::AudioProcessorEditor>())
            return editor;
        return child->getTopLevelComponent();
    }

    //==========================================================================
    // Fixed constants (not scale-dependent)

    static constexpr float panelBgAlpha    = 0.96f;
    static constexpr float overlayDimAlpha = 0.65f;
    static constexpr float borderAlpha     = 0.12f;
    static constexpr int   hoverDismissMs  = 120;
    static constexpr float disabledAlpha   = 0.35f;   // a control that cannot be used right now
    static constexpr float disabledMenuItemAlpha = 0.4f;   // a menu row that cannot be picked
    static constexpr float offAlpha        = 0.35f;   // a control whose feature is off but still usable

    // Hairline edge of a popup and its separators.
    static inline juce::Colour border() { return juce::Colours::white.withAlpha(borderAlpha); }

    // Secondary text set back behind its highlights, like the footer's help line.
    static constexpr float dimTextAlpha = 0.35f;
    static inline juce::Colour dimText() { return juce::Colours::white.withAlpha(dimTextAlpha); }

    //==========================================================================
    // Typeface

    static inline juce::Typeface::Ptr& getUITypefaceRef()
    {
        static juce::Typeface::Ptr tf;
#ifndef CHARTCHOTIC_NO_BINARY_DATA
        if (tf == nullptr)
            tf = juce::Typeface::createSystemTypefaceFor(
                BinaryData::ChakraPetchMedium_ttf, BinaryData::ChakraPetchMedium_ttfSize);
#endif
        return tf;
    }

    static inline juce::Typeface::Ptr getUITypeface() { return getUITypefaceRef(); }

    static inline void clearTypefaces()
    {
        getUITypefaceRef() = nullptr;
    }

    // For one-off font sizes not covered by the scaled fonts below
    static inline juce::Font getUIFont(float height)
    {
        return juce::Font(getUITypeface()).withHeight(height * uiFontScale_);
    }

    //==========================================================================
    // Multi-selection editing. A control whose selected items disagree shows
    // this marker, italic, instead of picking one value. Never written back:
    // only an explicit edit resolves it.
    static constexpr const char* mixedText = "mixed";

    static inline juce::Font getMixedFont(float height)
    {
        return getUIFont(height).italicised();
    }


    //==========================================================================
    // Scaled values, per editor. The toolbar sets them from its control height on resize;
    // everything under that editor reads them through its look and feel.

    static inline ThemeMetrics metricsForControlHeight(float h)
    {
        ThemeMetrics m;
        m.controlFont  = getUIFont(h * controlFontR_);
        m.buttonFont   = getUIFont(h * buttonFontR_);
        m.smallFont    = getUIFont(h * smallFontR_);
        m.arrowZone    = h * arrowZoneR_;
        m.pillCorner   = h * pillRadiusR_;
        m.fontSize     = h * fontSizeR_;
        m.cornerRadius = h * cornerRadiusR_;
        m.panelRadius  = h * panelRadiusR_;
        m.cardRadius   = h * cardRadiusR_;
        return m;
    }

    // By value: a component outside any editor's look and feel gets the unscaled defaults.
    static inline ThemeMetrics metrics(const juce::Component& c)
    {
        if (auto* holder = dynamic_cast<const ThemeMetricsHolder*>(&c.getLookAndFeel()))
            return holder->getThemeMetrics();
        return {};
    }

    static inline void setControlHeight(const juce::Component& within, float h)
    {
        if (auto* holder = dynamic_cast<ThemeMetricsHolder*>(&within.getLookAndFeel()))
            holder->setThemeMetrics(metricsForControlHeight(h));
    }

private:
    Theme() = delete;

    //==========================================================================
    // Design ratios — tune these, components never reference them directly.

    static constexpr float uiFontScale_   = 1.2f;
    static constexpr float chakraLineEm_  = 1.3f;   // (ascent + descent) / em, from the font file
    static constexpr float controlFontR_  = 0.393f;
    static constexpr float buttonFontR_   = 0.46f;
    static constexpr float arrowZoneR_    = 0.571f;
    static constexpr float smallFontR_    = 0.36f;
    static constexpr float pillRadiusR_   = 0.35f;
    static constexpr float fontSizeR_     = 0.393f;  // 11/28
    static constexpr float cornerRadiusR_ = 0.107f;  // 3/28
    static constexpr float panelRadiusR_  = 0.214f;  // 6/28
    static constexpr float cardRadiusR_   = 0.357f;  // 10/28
};
