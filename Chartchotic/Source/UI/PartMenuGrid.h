#pragma once

#include <JuceHeader.h>
#include <set>
#include <vector>
#include "Theme.h"
#include "ControlConstants.h"

// The part menu's grid: a row per part, a column per difficulty. A flat tab heads each column
// and a thin one sits between each part's name and its cells; clicking a tab takes the whole
// column or row. Tabs are shortcuts, never state: they glow on hover, and hovering one gives
// every cell under it the cell hover. PRO rides on the Drums row as a small toggle.
class PartMenuGrid : public juce::Component
{
public:
    static constexpr int columns = difficultyCount;

    struct Row
    {
        juce::String name;
        juce::Image icon;
        bool hasPro = false;   // the Drums row carries the PRO toggle
    };

    std::function<void(int row, int difficulty, bool shift)> onCell;
    std::function<void(int row)> onRowTab;
    std::function<void(int difficulty)> onColumnTab;
    std::function<void()> onPro;

    void setRows(std::vector<Row> r) { rows = std::move(r); repaint(); }
    // A cell's key in setLit: its row, then its difficulty column (0 = Expert).
    static constexpr int cellIndex(int row, int column) { return row * columns + column; }
    void setLit(std::set<int> cells) { lit = std::move(cells); repaint(); }
    void setPro(bool on) { pro = on; repaint(); }
    // Called from inside the toolbar's panel layout, so it must not ask for another layout.
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    int preferredHeight() const
    {
        return juce::roundToInt(rowTop((int)rows.size()) - px(rowGapRef));
    }

    void paint(juce::Graphics& g) override
    {
        const auto titleRow = juce::Rectangle<float>(0.0f, 0.0f, (float)getWidth(), px(titleRef));
        g.setColour(juce::Colour(Theme::textWhite));
        g.setFont(Theme::menuFont(titleFontRef, scale));
        g.drawText("Parts", titleRow, juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(Theme::menuHint));
        g.setFont(Theme::menuFont(hintFontRef, scale));
        g.drawText("Shift-click to add", titleRow, juce::Justification::centredRight, false);

        for (int c = 0; c < columns; ++c)
        {
            const auto tab = columnTab(c);
            g.setColour(tabColour(hovered == Hit { Kind::ColumnTab, -1, c }));
            g.fillRoundedRectangle(tab, px(tabCornerRef));
            g.setColour(Theme::difficultyColour(c));
            g.setFont(Theme::menuFont(tabFontRef, scale).boldened());
            g.drawText(difficultyLetter(c), tab, juce::Justification::centred, false);
        }

        for (int r = 0; r < (int)rows.size(); ++r)
        {
            const auto& row = rows[(size_t)r];
            const bool anyLit = rowAnyLit(r);
            const auto name = nameArea(r);

            const float iconSize = px(iconRef);
            const auto iconBox = name.withWidth(iconSize).withSizeKeepingCentre(iconSize, iconSize);
            if (row.icon.isValid())
            {
                g.setOpacity(anyLit ? 1.0f : dimAlpha);
                g.drawImage(row.icon, iconBox, juce::RectanglePlacement::centred);
                g.setOpacity(1.0f);
            }
            g.setColour(juce::Colour(anyLit ? Theme::textWhite : Theme::menuCaption));
            g.setFont(Theme::menuFont(nameFontRef, scale));
            const auto text = name.withTrimmedLeft(iconSize + px(iconGapRef));
            g.drawText(row.name, text, juce::Justification::centredLeft, false);

            if (row.hasPro)
            {
                const auto chip = proChip(r);
                if (pro)
                {
                    g.setColour(juce::Colour(Theme::coral));
                    g.fillRoundedRectangle(chip, chip.getHeight() * 0.5f);
                }
                else
                {
                    g.setColour(juce::Colour(Theme::menuSwitchRing));
                    g.drawRoundedRectangle(chip.reduced(0.5f), chip.getHeight() * 0.5f, 1.0f);
                }
                g.setColour(juce::Colour(pro ? Theme::textWhite : Theme::menuCaption));
                g.setFont(Theme::menuFont(proFontRef, scale).boldened().withExtraKerningFactor(proKerning));
                g.drawText("PRO", chip, juce::Justification::centred, false);
            }

            g.setColour(tabColour(hovered == Hit { Kind::RowTab, r, -1 }));
            g.fillRoundedRectangle(rowTab(r), px(tabCornerRef));

            for (int c = 0; c < columns; ++c)
            {
                const auto cell = cellArea(r, c);
                const bool on = lit.count(cellIndex(r, c)) > 0;
                const bool hot = hovered == Hit { Kind::Cell, r, c }
                              || hovered == Hit { Kind::RowTab, r, -1 }
                              || hovered == Hit { Kind::ColumnTab, -1, c };
                paintCell(g, cell, c, on, hot);
            }
        }
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(hitTest(e.position)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered({}); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const auto hit = hitTest(e.position);
        switch (hit.kind)
        {
            case Kind::Cell:      if (onCell) onCell(hit.row, hit.column, e.mods.isShiftDown() || e.mods.isAltDown()); break;
            case Kind::RowTab:    if (onRowTab) onRowTab(hit.row); break;
            case Kind::ColumnTab: if (onColumnTab) onColumnTab(hit.column); break;
            case Kind::Pro:       if (onPro) onPro(); break;
            case Kind::None:      break;
        }
    }

private:
    enum class Kind { None, Cell, RowTab, ColumnTab, Pro };
    struct Hit
    {
        Kind kind = Kind::None;
        int row = -1, column = -1;
        bool operator==(const Hit& o) const { return kind == o.kind && row == o.row && column == o.column; }
    };

    std::vector<Row> rows;
    std::set<int> lit;
    bool pro = false;
    Hit hovered;
    float scale = 1.0f;

    // The mock's CSS px.
    static constexpr float titleRef = 17.0f;
    static constexpr float titleGapRef = 8.0f;
    static constexpr float tabRef = 14.0f;
    static constexpr float tabCornerRef = 3.0f;
    static constexpr float rowGapRef = 4.0f;
    static constexpr float rowRef = 30.0f;
    static constexpr float cellWRef = 34.0f;
    static constexpr float cellGapRef = 6.0f;
    static constexpr float rowTabWidthRef = 8.0f;
    static constexpr float iconRef = 26.0f;
    static constexpr float iconGapRef = 8.0f;
    static constexpr float titleFontRef = 13.0f;
    static constexpr float hintFontRef = 11.0f;
    static constexpr float tabFontRef = 9.0f;
    static constexpr float nameFontRef = 14.0f;
    static constexpr float cellFontRef = 13.0f;
    static constexpr float proHeightRef = 16.0f;
    static constexpr float proPadRef = 6.0f;
    static constexpr float proGapRef = 10.0f;      // the name to the chip
    static constexpr float proFontRef = 9.0f;
    static constexpr float proKerning = 0.05f;
    static constexpr float dimAlpha = 0.55f;
    // Hit slop round the thin tabs and the PRO chip, which are too small to hit exactly.
    static constexpr float columnTabSlopRef = 1.0f;
    static constexpr float rowTabSlopRef = 2.0f;

    float px(float ref) const { return ref * scale; }

    static juce::Colour tabColour(bool hot) { return juce::Colour(hot ? Theme::menuTabHot : Theme::menuTab); }

    bool rowAnyLit(int r) const
    {
        for (int c = 0; c < columns; ++c)
            if (lit.count(cellIndex(r, c))) return true;
        return false;
    }

    // Cells hug the right edge; the row tab sits just left of them.
    float cellsLeft() const { return (float)getWidth() - (px(cellWRef) * columns + px(cellGapRef) * (columns - 1)); }

    float gridTop() const { return px(titleRef) + px(titleGapRef); }
    float rowTop(int r) const { return gridTop() + px(tabRef) + px(rowGapRef) + (px(rowRef) + px(rowGapRef)) * (float)r; }

    juce::Rectangle<float> cellArea(int r, int c) const
    {
        const float x = cellsLeft() + (px(cellWRef) + px(cellGapRef)) * (float)c;
        return { x, rowTop(r), px(cellWRef), px(rowRef) };
    }

    juce::Rectangle<float> columnTab(int c) const
    {
        const float x = cellsLeft() + (px(cellWRef) + px(cellGapRef)) * (float)c;
        return { x, gridTop(), px(cellWRef), px(tabRef) };
    }

    juce::Rectangle<float> rowTab(int r) const
    {
        return { cellsLeft() - px(cellGapRef) - px(rowTabWidthRef), rowTop(r), px(rowTabWidthRef), px(rowRef) };
    }

    juce::Rectangle<float> nameArea(int r) const
    {
        return { 0.0f, rowTop(r), rowTab(r).getX() - px(cellGapRef), px(rowRef) };
    }

    juce::Rectangle<float> proChip(int r) const
    {
        const auto name = nameArea(r);
        const float textW = Theme::menuFont(nameFontRef, scale).getStringWidthFloat(rows[(size_t)r].name);
        const auto font = Theme::menuFont(proFontRef, scale).boldened().withExtraKerningFactor(proKerning);
        const float w = font.getStringWidthFloat("PRO") + px(proPadRef) * 2.0f;
        const float h = px(proHeightRef);
        return { name.getX() + px(iconRef) + px(iconGapRef) + textW + px(proGapRef), name.getCentreY() - h * 0.5f, w, h };
    }

    Hit hitTest(juce::Point<float> p) const
    {
        for (int c = 0; c < columns; ++c)
            if (columnTab(c).expanded(px(columnTabSlopRef)).contains(p)) return { Kind::ColumnTab, -1, c };
        for (int r = 0; r < (int)rows.size(); ++r)
        {
            if (rows[(size_t)r].hasPro && proChip(r).expanded(px(rowTabSlopRef)).contains(p)) return { Kind::Pro, r, -1 };
            if (rowTab(r).expanded(px(rowTabSlopRef), 0.0f).contains(p)) return { Kind::RowTab, r, -1 };
            for (int c = 0; c < columns; ++c)
                if (cellArea(r, c).contains(p)) return { Kind::Cell, r, c };
        }
        return {};
    }

    void paintCell(juce::Graphics& g, juce::Rectangle<float> cell, int c, bool on, bool hot) const
    {
        const float radius = cell.getHeight() * 0.5f;
        if (on)
        {
            g.setColour(Theme::difficultyColour(c));
            g.fillRoundedRectangle(cell, radius);
            if (hot)
            {
                g.setColour(juce::Colour(Theme::textWhite));
                g.drawRoundedRectangle(cell.expanded(1.0f), radius + 1.0f, 2.0f * scale);
            }
            g.setColour(juce::Colour(Theme::textWhite));
        }
        else
        {
            g.setColour(juce::Colour(hot ? Theme::menuCellHot : Theme::menuCellOff));
            g.fillRoundedRectangle(cell, radius);
            g.setColour(juce::Colour(hot ? Theme::menuCaption : Theme::menuCellRing));
            g.drawRoundedRectangle(cell.reduced(0.5f), radius - 0.5f, 1.0f);
            g.setColour(Theme::difficultyColour(c));
        }
        g.setFont(Theme::menuFont(cellFontRef, scale).boldened());
        g.drawText(difficultyLetter(c), cell, juce::Justification::centred, false);
    }

    void setHovered(Hit h)
    {
        if (h == hovered) return;
        hovered = h;
        repaint();
    }
};
