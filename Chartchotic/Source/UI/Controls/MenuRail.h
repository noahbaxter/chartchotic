#pragma once

#include <JuceHeader.h>
#include <array>
#include "../Theme.h"
#include "TintedIcon.h"

// The menu's icon column, down its right edge: Layers, Look, Tracks, Settings, Keys pick the page
// beside it; Export sits apart at the foot, under a divider, because it is an action and opens
// its dialog straight away rather than a page. Each icon has its name under it, as the header's
// Read / Write / Mark do, so no page is a guess. Tracks and Export are REAPER's alone.
class MenuRail : public juce::Component
{
public:
    enum class Page { Layers, Look, Tracks, Settings, Keys };

    std::function<void(Page)> onPageChosen;
    std::function<void()> onExport;

    void setPage(Page p) { if (p != page) { page = p; repaint(); } }
    Page getPage() const { return page; }

    // Only REAPER has a project's tracks to map and audio to render.
    void setReaperItemsVisible(bool show) { if (show != reaperItems) { reaperItems = show; repaint(); } }

    // The mock's CSS px, times this.
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    // What the column needs, so the panel is never shorter than it.
    int preferredHeight() const
    {
        return juce::roundToInt((padRef * 2.0f + cellRef * (float)(pageCount() + (reaperItems ? 1 : 0))
                                 + dividerGapRef * 2.0f + 1.0f) * scale);
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(Theme::panelNeutralLine));
        g.fillRect(0.0f, 0.0f, 1.0f, (float)getHeight());

        for (int i = 0; i < itemCount; ++i)
        {
            if (!shown(i)) continue;
            const auto cell = cellBounds(i);
            const bool on = i < exportIndex && (int)page == i;
            const bool hot = hovered == i;
            if (on)
            {
                g.setColour(juce::Colour(Theme::menuPicked));
                g.fillRect(cell);
            }
            const auto ink = juce::Colour(on || hot ? Theme::textWhite : Theme::textDim);
            const float icon = iconRef * scale;
            icons[(size_t)i].draw(g, juce::Rectangle<float>(icon, icon)
                                         .withCentre({ cell.getCentreX(), cell.getY() + iconCentreRef * scale }), ink);
            g.setColour(ink);
            g.setFont(Theme::menuFont(labelFontRef, scale));
            g.drawText(labels[(size_t)i], cell.withTop(cell.getY() + labelTopRef * scale).withHeight(labelHRef * scale),
                       juce::Justification::centred, false);
        }

        if (reaperItems)
        {
            const float y = cellBounds(exportIndex).getY() - (dividerGapRef + 1.0f) * scale;
            const float inset = dividerInsetRef * scale;
            g.setColour(juce::Colour(Theme::panelNeutralLine));
            g.fillRect(inset, y, (float)getWidth() - inset * 2.0f, 1.0f);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(itemAt(e.position)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered(-1); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const int i = itemAt(e.position);
        if (i < 0) return;
        if (i == exportIndex)
        {
            if (onExport) onExport();
            return;
        }
        setPage((Page)i);
        if (onPageChosen) onPageChosen(page);
    }

private:
    static constexpr int tracksIndex = (int)Page::Tracks;
    static constexpr int exportIndex = (int)Page::Keys + 1;   // after the last page
    static constexpr int itemCount = exportIndex + 1;
    static constexpr float cellRef = 52.0f;
    static constexpr float iconRef = 20.0f;
    static constexpr float iconCentreRef = 20.0f;     // from the cell's top
    static constexpr float labelTopRef = 33.0f;
    static constexpr float labelHRef = 13.0f;
    static constexpr float labelFontRef = 10.0f;
    static constexpr float padRef = 6.0f;            // above the first page and below Export
    static constexpr float dividerGapRef = 4.0f;
    static constexpr float dividerInsetRef = 8.0f;

    float scale = 1.0f;
    Page page = Page::Layers;
    int hovered = -1;
    bool reaperItems = true;

    std::array<TintedIcon, itemCount> icons {{
        { BinaryData::icon_layers_svg,   BinaryData::icon_layers_svgSize },
        { BinaryData::icon_look_svg,     BinaryData::icon_look_svgSize },
        { BinaryData::icon_tracks_svg,   BinaryData::icon_tracks_svgSize },
        { BinaryData::icon_settings_svg, BinaryData::icon_settings_svgSize },
        { BinaryData::icon_keyboard_svg, BinaryData::icon_keyboard_svgSize },
        { BinaryData::icon_export_svg,   BinaryData::icon_export_svgSize },
    }};
    std::array<juce::String, itemCount> labels { "Layers", "Look", "Tracks", "Settings", "Keys", "Export" };

    bool shown(int i) const { return reaperItems || (i != tracksIndex && i != exportIndex); }
    int pageCount() const
    {
        int n = 0;
        for (int i = 0; i < exportIndex; ++i) if (shown(i)) ++n;
        return n;
    }

    // The pages stack from the top, skipping any not shown; Export sits at the foot.
    juce::Rectangle<float> cellBounds(int i) const
    {
        const float ch = cellRef * scale;
        const float top = padRef * scale;
        if (i == exportIndex)
            return { 1.0f, (float)getHeight() - top - ch, (float)getWidth() - 1.0f, ch };
        int slot = 0;
        for (int k = 0; k < i; ++k) if (shown(k)) ++slot;
        return { 1.0f, top + ch * (float)slot, (float)getWidth() - 1.0f, ch };
    }

    int itemAt(juce::Point<float> p) const
    {
        for (int i = 0; i < itemCount; ++i)
            if (shown(i) && cellBounds(i).contains(p)) return i;
        return -1;
    }

    void setHovered(int i) { if (i != hovered) { hovered = i; repaint(); } }
};
