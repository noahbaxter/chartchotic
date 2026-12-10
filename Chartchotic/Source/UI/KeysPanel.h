#pragma once

#include <JuceHeader.h>
#include <vector>
#include "Theme.h"
#include "HelpText.h"
#include "ControlConstants.h"
#include "Controls/HoverHelp.h"
#include "../Editor/Shortcuts.h"

// The menu's Keys page: every shortcut and what it is bound to, read only. The keys are changed
// in shortcuts.ini, which the button on top opens; hovering a command shows its line there.
class KeysPanel : public juce::Component
{
public:
    // Where a hovered command's shortcuts.ini line goes: the footer.
    HelpSink* help = nullptr;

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
                    group.rows.push_back({ c.id, c.description, shortcuts.chordsFor(c.command) });
            groups.push_back(std::move(group));
        }
        repaint();
    }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    // The groups sit side by side, so the page is as tall as the longest.
    int preferredHeight() const { return juce::roundToInt(listBottom()); }

    void paint(juce::Graphics& g) override
    {
        const auto button = editButtonArea();
        g.setColour(juce::Colour(editHot ? Theme::menuTabHot : Theme::menuTab));
        g.fillRoundedRectangle(button, px(keyCornerRef));
        g.setColour(juce::Colour(editHot ? Theme::textWhite : Theme::menuText));
        g.setFont(Theme::menuFont(rowFontRef, scale));
        g.drawText(editLabel, button, juce::Justification::centred, false);

        for (size_t col = 0; col < groups.size(); ++col)
        {
            const auto& group = groups[col];
            paintCaption(g, group.title, columnX((int)col), listTop(), columnW());

            for (size_t i = 0; i < group.rows.size(); ++i)
            {
                const auto& row = group.rows[i];
                const auto area = rowArea((int)col, (int)i);
                if (hovered == RowRef { (int)col, (int)i })
                {
                    g.setColour(juce::Colour(Theme::menuPicked));
                    g.fillRoundedRectangle(area.expanded(px(rowHighlightPadRef), 0.0f), px(keyCornerRef));
                }
                const float keysLeft = paintKeys(g, area, row.keys);
                g.setFont(Theme::menuFont(rowFontRef, scale));
                g.setColour(juce::Colour(Theme::menuText));
                g.drawText(row.description, area.withRight(keysLeft - px(keyGapRef)),
                           juce::Justification::centredLeft, true);
            }
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        setEditHot(editButtonArea().contains(e.position));
        setHovered(rowAt(e.position));
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        setEditHot(false);
        setHovered({});
    }

    // Opens the file in the system's editor for it, or shows it in its folder when nothing is set
    // to open .ini files.
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!editButtonArea().contains(e.position)) return;
        Shortcuts::get().reloadIfChanged();   // writes the file out if it is missing
        const auto f = Shortcuts::file();
        if (!f.startAsProcess()) f.revealToUser();
    }

private:
    friend class EditorRenderHarness;

    struct Row { juce::String id; juce::String description; juce::StringArray keys; };
    struct Group { const char* title; std::vector<Row> rows; };
    struct RowRef
    {
        int column = -1, index = -1;
        bool operator==(const RowRef& o) const { return column == o.column && index == o.index; }
        bool operator!=(const RowRef& o) const { return !(*this == o); }
    };

    static constexpr float editRowRef = 26.0f;
    static constexpr float editPadXRef = 10.0f;
    static constexpr float groupTopRef = 10.0f;
    static constexpr float columnGapRef = 24.0f;
    static constexpr float headRef = 18.0f;
    static constexpr float rowRef = 20.0f;
    static constexpr float rowFontRef = 12.0f;
    static constexpr float rowHighlightPadRef = 4.0f;
    static constexpr float keyFontRef = 11.0f;
    static constexpr float keyPadXRef = 5.0f;
    static constexpr float keyPadYRef = 2.0f;
    static constexpr float keyGapRef = 4.0f;
    static constexpr float keyCornerRef = 3.0f;
    static constexpr float captionFontRef = 10.0f;
    static constexpr float captionKerning = 0.15f;

    static constexpr const char* editLabel = "Edit shortcuts";

    float scale = 1.0f;
    bool editHot = false;
    RowRef hovered;
    std::vector<Group> groups;

    float px(float ref) const { return ref * scale; }

    int columns() const { return juce::jmax(1, (int)groups.size()); }
    float columnW() const { return ((float)getWidth() - px(columnGapRef) * (float)(columns() - 1)) / (float)columns(); }
    float columnX(int col) const { return (float)col * (columnW() + px(columnGapRef)); }
    float listTop() const { return px(editRowRef + groupTopRef); }
    float rowsTop() const { return listTop() + px(headRef); }

    juce::Rectangle<float> rowArea(int col, int i) const
    {
        return { columnX(col), rowsTop() + px(rowRef) * (float)i, columnW(), px(rowRef) };
    }

    float listBottom() const
    {
        size_t rows = 0;
        for (const auto& group : groups) rows = std::max(rows, group.rows.size());
        return rowsTop() + px(rowRef) * (float)rows;
    }

    RowRef rowAt(juce::Point<float> p) const
    {
        for (int col = 0; col < (int)groups.size(); ++col)
            for (int i = 0; i < (int)groups[(size_t)col].rows.size(); ++i)
                if (rowArea(col, i).contains(p)) return { col, i };
        return {};
    }

    void setHovered(RowRef r)
    {
        if (r == hovered) return;
        hovered = r;
        repaint();
        if (help == nullptr) return;
        if (r.column < 0)
        {
            if (help->clear) help->clear();
            return;
        }
        const auto& row = groups[(size_t)r.column].rows[(size_t)r.index];
        if (help->show) help->show(Help::keysRow(row.id, row.keys.joinIntoString(", ")));
    }

    void paintCaption(juce::Graphics& g, const juce::String& text, float x, float y, float w)
    {
        g.setFont(Theme::menuFont(captionFontRef, scale).withExtraKerningFactor(captionKerning));
        g.setColour(juce::Colour(Theme::menuCaption));
        g.drawText(text.toUpperCase(), juce::Rectangle<float>(x, y, w, px(headRef)),
                   juce::Justification::centredLeft, false);
    }

    juce::Rectangle<float> editButtonArea() const
    {
        const float textW = Theme::menuFont(rowFontRef, scale).getStringWidthFloat(editLabel);
        return { 0.0f, 0.0f, textW + px(editPadXRef) * 2.0f, px(editRowRef) };
    }

    void setEditHot(bool h) { if (h != editHot) { editHot = h; repaint(); } }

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
