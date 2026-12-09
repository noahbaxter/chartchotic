#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>
#include "Theme.h"
#include "Controls/SlideToggle.h"
#include "../Visual/ViewLayers.h"

// The menu's Layers page. A Read / Write / Mark switch picks whose layers are shown, opening on
// the mode on screen. The groups run down the left, each with a switch that turns the whole
// group on or off on every surface; the picked group's layers sit on the right with a checkbox
// per surface. A group with nothing on the strip shows only the Highway column.
class LayersPanel : public juce::Component
{
public:
    using Layer = ViewLayers::Layer;
    using Group = ViewLayers::Group;
    using Surface = ViewLayers::Surface;
    using Mode = ViewLayers::Mode;

    std::function<void(Mode, const ViewOptions&)> onViewChanged;
    std::function<void()> onLayoutChanged;

    void setViews(const ViewSet& set, Mode onScreenMode)
    {
        views = set;
        onScreen = onScreenMode;
        repaint();
    }
    void setWaveformAvailable(bool on) { waveformAvailable = on; relayout(); }
    // Called from inside the toolbar's panel layout, so it must not ask for another layout.
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    int preferredHeight() const
    {
        const int list = ViewLayers::groupCount * groupRowH();
        return headerH() + juce::jmax(list, columnHeadH() + layersHeight());
    }

    // Every time the menu opens it shows the mode on screen.
    void parentHierarchyChanged() override
    {
        shown = onScreen;
        hovered = {};
    }

    void paint(juce::Graphics& g) override
    {
        paintHeader(g);
        paintGroups(g);
        paintLayers(g);
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(hitTest(e.position)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered({}); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const auto hit = hitTest(e.position);
        auto& v = views[shown];
        switch (hit.kind)
        {
            case HitKind::Mode:
                shown = (Mode)hit.index;
                repaint();
                return;
            case HitKind::GroupSwitch:
            {
                const auto grp = (Group)hit.index;
                const bool on = !v.groupOn(grp, Surface::Highway);
                v.setGroup(grp, Surface::Highway, on);
                v.setGroup(grp, Surface::Strip, on);
                changed();
                break;
            }
            case HitKind::GroupRow:
                picked = (Group)hit.index;
                relayout();
                return;
            case HitKind::Cell:
                if (!ViewLayers::applies(hit.layer, hit.surface)) return;
                v.set(hit.layer, hit.surface, !v.layerOn(hit.layer, hit.surface));
                changed();
                break;
            case HitKind::None:
                return;
        }
        repaint();
    }

private:
    enum class HitKind { None, Mode, GroupRow, GroupSwitch, Cell };
    struct Hit
    {
        HitKind kind = HitKind::None;
        int index = 0;
        Layer layer = Layer::Gems;
        Surface surface = Surface::Highway;
        bool operator==(const Hit& o) const
        { return kind == o.kind && index == o.index && layer == o.layer && surface == o.surface; }
    };

    friend class EditorRenderHarness;

    ViewSet views;
    Mode onScreen = Mode::Read;
    Mode shown = Mode::Read;
    Group picked = Group::Notes;
    bool waveformAvailable = false;   // REAPER only: the audio comes from its accessor
    Hit hovered;
    float scale = 1.0f;

    // The mock's CSS px.
    static constexpr float headerRef = 40.0f;         // the title row and the gap under it
    static constexpr float groupRowRef = 32.0f;
    static constexpr float groupPadRef = 10.0f;
    static constexpr float layerRowRef = 26.0f;
    static constexpr float columnHeadRef = 15.0f;
    static constexpr float listWidthRef = 136.0f;
    static constexpr float listGapRef = 14.0f;
    static constexpr float highwayColRef = 46.0f;
    static constexpr float stripColRef = 34.0f;
    static constexpr float boxRef = 14.0f;
    static constexpr float boxCornerRef = 3.0f;
    static constexpr float switchWRef = SlideToggle::trackWRef;
    static constexpr float switchHRef = SlideToggle::trackHRef;
    static constexpr float segWidthRef = 190.0f;
    static constexpr float segHeightRef = 28.0f;
    static constexpr float segCornerRef = 5.0f;
    static constexpr float fontRef = 13.0f;
    static constexpr float segFontRef = 12.0f;
    static constexpr float smallFontRef = 10.0f;
    static constexpr float groupOffDim = 0.4f;
    static constexpr float segLineAlpha = 0.22f;
    static constexpr float segEdgeAlpha = 0.3f;

    float px(float ref) const { return ref * scale; }
    int headerH() const { return juce::roundToInt(px(headerRef)); }
    int groupRowH() const { return juce::roundToInt(px(groupRowRef)); }
    int layerRowH() const { return juce::roundToInt(px(layerRowRef)); }
    int columnHeadH() const { return juce::roundToInt(px(columnHeadRef)); }

    std::vector<Layer> layersIn(Group g) const
    {
        std::vector<Layer> out;
        for (const auto& row : ViewLayers::table)
            if (row.group == g && (row.id != Layer::Waveform || waveformAvailable))
                out.push_back(row.id);
        return out;
    }

    bool groupHasStrip(Group g) const
    {
        for (auto l : layersIn(g))
            if (ViewLayers::applies(l, Surface::Strip)) return true;
        return false;
    }

    int layersHeight() const { return (int)layersIn(picked).size() * layerRowH(); }

    // --- Geometry ---

    juce::Rectangle<float> segBounds() const
    {
        const float w = px(segWidthRef), h = px(segHeightRef);
        return { (float)getWidth() - w, 0.0f, w, h };
    }

    juce::Rectangle<float> segCell(int i) const
    {
        const auto b = segBounds();
        const float w = b.getWidth() / (float)ViewLayers::modeCount;
        return { b.getX() + w * (float)i, b.getY(), w, b.getHeight() };
    }

    juce::Rectangle<float> groupRow(int i) const
    {
        return { 0.0f, (float)(headerH() + groupRowH() * i), px(listWidthRef), (float)groupRowH() };
    }

    juce::Rectangle<float> groupSwitch(int i) const
    {
        const auto r = groupRow(i);
        return { r.getRight() - px(switchWRef) - px(groupPadRef), r.getCentreY() - px(switchHRef) * 0.5f,
                 px(switchWRef), px(switchHRef) };
    }

    float layersLeft() const { return px(listWidthRef) + 1.0f + px(listGapRef); }

    // Columns hug the right edge: the strip outermost, the highway inside it.
    juce::Rectangle<float> cell(float rowY, Surface s) const
    {
        const bool strip = groupHasStrip(picked);
        const float right = (float)getWidth();
        if (s == Surface::Strip)
            return { right - px(stripColRef), rowY, px(stripColRef), (float)layerRowH() };
        const float x = right - px(highwayColRef) - (strip ? px(stripColRef) : 0.0f);
        return { x, rowY, px(highwayColRef), (float)layerRowH() };
    }

    float layerRowY(int i) const { return (float)(headerH() + columnHeadH() + layerRowH() * i); }

    // --- Hit testing ---

    Hit hitTest(juce::Point<float> p) const
    {
        for (int i = 0; i < ViewLayers::modeCount; ++i)
            if (segCell(i).contains(p)) return { HitKind::Mode, i };

        for (int i = 0; i < ViewLayers::groupCount; ++i)
        {
            if (groupSwitch(i).expanded(px(4.0f)).contains(p)) return { HitKind::GroupSwitch, i };
            if (groupRow(i).contains(p)) return { HitKind::GroupRow, i };
        }

        const auto layers = layersIn(picked);
        int row = 0;
        for (auto l : layers)
        {
            const float y = layerRowY(row++);
            for (auto s : { Surface::Highway, Surface::Strip })
                if ((s == Surface::Highway || groupHasStrip(picked)) && cell(y, s).contains(p))
                    return { HitKind::Cell, 0, l, s };
        }
        return {};
    }

    // --- Painting ---

    void paintHeader(juce::Graphics& g) const
    {
        const auto seg = segBounds();
        g.setColour(juce::Colour(Theme::textWhite));
        g.setFont(Theme::menuFont(fontRef, scale));
        g.drawText("Layers", seg.withX(0.0f).withRight(seg.getX()), juce::Justification::centredLeft, false);

        static const char* names[] = { "Read", "Write", "Mark" };
        juce::Path outline;
        outline.addRoundedRectangle(seg.reduced(0.5f), px(segCornerRef));
        {
            juce::Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(outline);
            for (int i = 0; i < ViewLayers::modeCount; ++i)
            {
                const auto c = segCell(i);
                const bool on = (int)shown == i;
                const bool hot = hovered.kind == HitKind::Mode && hovered.index == i;
                if (on || hot)
                {
                    g.setColour(juce::Colour(on ? Theme::menuSegOn : Theme::menuPicked));
                    g.fillRect(c);
                }
                if (i > 0)
                {
                    g.setColour(juce::Colour(Theme::textDim).withAlpha(segLineAlpha));
                    g.fillRect(c.getX(), c.getY(), 1.0f, c.getHeight());
                }
                g.setColour(juce::Colour(on || hot ? Theme::textWhite : Theme::menuOffText));
                g.setFont(Theme::menuFont(segFontRef, scale));
                g.drawText(names[i], c, juce::Justification::centred, false);
            }
        }
        g.setColour(juce::Colour(Theme::textDim).withAlpha(segEdgeAlpha));
        g.strokePath(outline, juce::PathStrokeType(1.0f));
    }

    void paintGroups(juce::Graphics& g) const
    {
        const auto& v = views[shown];
        for (int i = 0; i < ViewLayers::groupCount; ++i)
        {
            const auto r = groupRow(i);
            const bool isPicked = (int)picked == i;
            const bool hot = hovered.kind == HitKind::GroupRow && hovered.index == i;
            if (isPicked || hot)
            {
                g.setColour(juce::Colour(Theme::menuPicked).withAlpha(isPicked ? 1.0f : 0.6f));
                g.fillRect(r);
            }
            g.setColour(juce::Colour(isPicked || hot ? Theme::textWhite : Theme::menuListText));
            g.setFont(Theme::menuFont(fontRef, scale));
            g.drawText(ViewLayers::groupLabels[i], r.withTrimmedLeft(px(groupPadRef)), juce::Justification::centredLeft, false);
            SlideToggle::paintSwitch(g, groupSwitch(i), v.groupOn((Group)i, Surface::Highway) ? 1.0f : 0.0f, false);
        }

        g.setColour(juce::Colour(Theme::panelNeutralLine));
        g.fillRect(px(listWidthRef), (float)headerH(), 1.0f, (float)(ViewLayers::groupCount * groupRowH()));
    }

    void paintLayers(juce::Graphics& g) const
    {
        const auto& v = views[shown];
        const bool strip = groupHasStrip(picked);
        const bool live = v.groupOn(picked, Surface::Highway);

        g.setColour(juce::Colour(Theme::menuCaption));
        g.setFont(Theme::menuFont(smallFontRef, scale));
        const float headY = (float)headerH();
        g.drawText("Highway", cell(headY, Surface::Highway).withHeight((float)columnHeadH()), juce::Justification::centred, false);
        if (strip)
            g.drawText("Strip", cell(headY, Surface::Strip).withHeight((float)columnHeadH()), juce::Justification::centred, false);

        if (!live) g.beginTransparencyLayer(groupOffDim);
        int row = 0;
        for (auto l : layersIn(picked))
        {
            const float y = layerRowY(row++);
            g.setColour(juce::Colour(Theme::menuText));
            g.setFont(Theme::menuFont(fontRef, scale));
            g.drawText(ViewLayers::info(l).label,
                       juce::Rectangle<float>(layersLeft(), y, (float)getWidth() - layersLeft(), (float)layerRowH()),
                       juce::Justification::centredLeft, false);

            paintBox(g, cell(y, Surface::Highway), v.layerOn(l, Surface::Highway), true);
            if (strip)
                paintBox(g, cell(y, Surface::Strip), v.layerOn(l, Surface::Strip), ViewLayers::applies(l, Surface::Strip));
        }
        if (!live) g.endTransparencyLayer();
    }

    // A layer's checkbox: coral with a white tick when on. A dash where the surface has no
    // such layer.
    void paintBox(juce::Graphics& g, juce::Rectangle<float> c, bool on, bool applies) const
    {
        if (!applies)
        {
            g.setColour(juce::Colour(Theme::menuTabHot));
            g.fillRect(juce::Rectangle<float>(px(7.0f), juce::jmax(1.0f, px(1.2f))).withCentre(c.getCentre()));
            return;
        }
        const float size = px(boxRef);
        const auto box = juce::Rectangle<float>(size, size).withCentre(c.getCentre());
        const float corner = px(boxCornerRef);
        if (on)
        {
            g.setColour(juce::Colour(Theme::controlSelected));
            g.fillRoundedRectangle(box, corner);
            // The mock's tick, drawn on a 14px box: M3.5 7.2 l2.4 2.4 l4.6 -5.
            const float u = size / boxRef;
            juce::Path tick;
            tick.startNewSubPath(box.getX() + 3.5f * u, box.getY() + 7.2f * u);
            tick.lineTo(box.getX() + 5.9f * u, box.getY() + 9.6f * u);
            tick.lineTo(box.getX() + 10.5f * u, box.getY() + 4.6f * u);
            g.setColour(juce::Colour(Theme::textWhite));
            g.strokePath(tick, juce::PathStrokeType(2.0f * u));
        }
        else
        {
            g.setColour(juce::Colour(Theme::menuSwitchRing));
            g.drawRoundedRectangle(box.reduced(0.5f), corner, 1.0f);
        }
    }

    void changed()
    {
        repaint();
        if (onViewChanged) onViewChanged(shown, views[shown]);
    }

    void relayout()
    {
        repaint();
        if (onLayoutChanged) onLayoutChanged();
    }

    void setHovered(Hit h)
    {
        if (h == hovered) return;
        hovered = h;
        repaint();
    }
};
