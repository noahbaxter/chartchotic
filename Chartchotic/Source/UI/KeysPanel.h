#pragma once

#include <JuceHeader.h>
#include <vector>
#include "Theme.h"
#include "HelpText.h"
#include "ControlConstants.h"
#include "Controls/TintedIcon.h"
#include "../Editor/Shortcuts.h"

// The menu's Keys page: every shortcut and what it is bound to, read only. The keys are changed
// in shortcuts.ini, which the row on top reveals.
class KeysPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    KeysPanel() { setTooltip(Help::openShortcutsFolder); }

    // Re-read each time the page shows, so an edit to the file is on it straight away.
    void refresh()
    {
        auto& shortcuts = Shortcuts::get();
        shortcuts.reloadIfChanged();
        groups.clear();
        for (bool writeMode : { false, true })
        {
            Group group { writeMode ? "Write mode" : "Anywhere", {} };
            for (const auto& c : Shortcuts::commands())
                if (c.requiresWriteMode == writeMode)
                    group.rows.push_back({ c.description, shortcuts.chordsFor(c.command) });
            groups.push_back(std::move(group));
        }
        repaint();
    }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    // The groups sit side by side, so the page is as tall as the longest.
    int preferredHeight() const
    {
        size_t rows = 0;
        for (const auto& group : groups) rows = std::max(rows, group.rows.size());
        return juce::roundToInt(px(folderRowRef + groupTopRef + headRef) + px(rowRef) * (float)rows);
    }

    void paint(juce::Graphics& g) override
    {
        const int columns = juce::jmax(1, (int)groups.size());
        const float w = ((float)getWidth() - px(columnGapRef) * (float)(columns - 1)) / (float)columns;
        const auto folderRow = folderArea();
        const auto ink = juce::Colour(folderHot ? Theme::textWhite : Theme::menuText);
        const float icon = px(folderIconRef);
        folderIcon.draw(g, juce::Rectangle<float>(icon, icon).withCentre({ icon * 0.5f, folderRow.getCentreY() }), ink);
        g.setColour(ink);
        g.setFont(Theme::menuFont(rowFontRef, scale));
        g.drawText(Shortcuts::file().getFileName(), folderRow.withTrimmedLeft(icon + px(folderGapRef)),
                   juce::Justification::centredLeft, false);

        for (size_t col = 0; col < groups.size(); ++col)
        {
            const auto& group = groups[col];
            const float x = (float)col * (w + px(columnGapRef));
            float y = folderRow.getBottom() + px(groupTopRef);
            g.setFont(Theme::menuFont(captionFontRef, scale).withExtraKerningFactor(captionKerning));
            g.setColour(juce::Colour(Theme::menuCaption));
            g.drawText(juce::String(group.title).toUpperCase(), juce::Rectangle<float>(x, y, w, px(headRef)),
                       juce::Justification::centredLeft, false);
            y += px(headRef);

            for (const auto& row : group.rows)
            {
                const juce::Rectangle<float> area(x, y, w, px(rowRef));
                const float keysLeft = paintKeys(g, area, row.keys);
                g.setFont(Theme::menuFont(rowFontRef, scale));
                g.setColour(juce::Colour(Theme::menuText));
                g.drawText(row.description, area.withRight(keysLeft - px(keyGapRef)),
                           juce::Justification::centredLeft, true);
                y += px(rowRef);
            }
        }
    }

    void mouseMove(const juce::MouseEvent& e) override { setFolderHot(folderArea().contains(e.position)); }
    void mouseExit(const juce::MouseEvent&) override  { setFolderHot(false); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (folderArea().contains(e.position))
            Shortcuts::file().revealToUser();
    }

    juce::String getTooltip() override { return folderHot ? SettableTooltipClient::getTooltip() : juce::String(); }

private:
    struct Row { juce::String description; juce::StringArray keys; };
    struct Group { const char* title; std::vector<Row> rows; };

    static constexpr float folderRowRef = 26.0f;
    static constexpr float folderIconRef = 16.0f;
    static constexpr float folderGapRef = 8.0f;
    static constexpr float groupTopRef = 10.0f;
    static constexpr float columnGapRef = 24.0f;
    static constexpr float headRef = 18.0f;
    static constexpr float rowRef = 20.0f;
    static constexpr float rowFontRef = 12.0f;
    static constexpr float keyFontRef = 11.0f;
    static constexpr float keyPadXRef = 5.0f;
    static constexpr float keyPadYRef = 2.0f;
    static constexpr float keyGapRef = 4.0f;
    static constexpr float keyCornerRef = 3.0f;
    static constexpr float captionFontRef = 10.0f;
    static constexpr float captionKerning = 0.15f;

    float scale = 1.0f;
    bool folderHot = false;
    std::vector<Group> groups;
    TintedIcon folderIcon { BinaryData::icon_folder_svg, BinaryData::icon_folder_svgSize };

    float px(float ref) const { return ref * scale; }

    juce::Rectangle<float> folderArea() const
    {
        const auto font = Theme::menuFont(rowFontRef, scale);
        const float textW = font.getStringWidthFloat(Shortcuts::file().getFileName());
        return { 0.0f, 0.0f, px(folderIconRef + folderGapRef) + textW, px(folderRowRef) };
    }

    void setFolderHot(bool h) { if (h != folderHot) { folderHot = h; repaint(); } }

    // Right to left from the row's end, each key in its own badge as the footer draws them.
    // Answers where the leftmost badge starts.
    float paintKeys(juce::Graphics& g, juce::Rectangle<float> row, const juce::StringArray& chords)
    {
        const auto font = Theme::menuFont(keyFontRef, scale);
        g.setFont(font);
        float right = row.getRight();
        if (chords.isEmpty())
        {
            const juce::String unbound("none");
            const float tw = font.getStringWidthFloat(unbound);
            g.setColour(juce::Colour(Theme::menuHint));
            g.drawText(unbound, row.withLeft(right - tw), juce::Justification::centredRight, false);
            return right - tw;
        }

        for (int i = chords.size(); --i >= 0;)
        {
            const float bw = font.getStringWidthFloat(chords[i]) + px(keyPadXRef) * 2.0f;
            const auto badge = juce::Rectangle<float>(right - bw, row.getY(), bw, row.getHeight()).reduced(0.0f, px(keyPadYRef));
            g.setColour(juce::Colour(Theme::toolbarBg));
            g.fillRoundedRectangle(badge, px(keyCornerRef));
            g.setColour(juce::Colour(Theme::controlSelected));
            g.drawText(chords[i], badge, juce::Justification::centred, false);
            right = badge.getX() - px(keyGapRef);
        }
        return right + px(keyGapRef);
    }
};
