#pragma once

#include <JuceHeader.h>
#include <optional>
#include <vector>
#include "Theme.h"
#include "PartIcon.h"
#include "ControlConstants.h"

// The menu's Tracks page: where each part comes from. A row per part, its MIDI (the one track
// whose notes it draws) and its AUDIO (any number of tracks, summed into its waveform). The
// Song row on top is the chart-wide pair: the EVENTS track, and the audio every part reads
// until it is given its own. Parts the project could add sit under the rows. Set once per
// project, and only when the name guess is wrong.
class TracksPanel : public juce::Component
{
public:
    struct Row
    {
        Part part;
        juce::String midi;         // the track's name, or empty for none
        bool midiGuessed = false;  // found by name rather than picked
        juce::String audio;        // the part's own tracks, or empty to read the song's
    };

    // Screen areas, for the lists to open against. No part means the Song row.
    std::function<void(Part, juce::Rectangle<int>)> onMidi;
    std::function<void(std::optional<Part>, juce::Rectangle<int>)> onAudio;
    std::function<void(Part, juce::Rectangle<int>)> onAddPart;

    // The Song row: its MIDI is the EVENTS track (sections and song events), its audio what
    // every part reads until it has its own.
    struct Song
    {
        juce::String events;
        bool eventsGuessed = false;
        juce::String audio;
        bool audioGuessed = false;
    };

    void setContent(std::vector<Row> r, Song s, std::vector<Part> addable)
    {
        rows = std::move(r);
        song = std::move(s);
        chips = std::move(addable);
        repaint();
    }

    // With discovery off the plugin reads only its own track, so there is nothing to map: the
    // table gives way to a line saying so.
    void setDiscoveryOff(bool off) { if (off != discoveryOff) { discoveryOff = off; repaint(); } }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    // At the width it is about to be laid out at, since the chips wrap to it.
    int preferredHeight(int width) const
    {
        if (discoveryOff) return juce::roundToInt(px(rowRef));
        if (chips.empty()) return juce::roundToInt(rowTop(rowCount()));
        return juce::roundToInt(chipAreas((float)width).back().getBottom());
    }

    void paint(juce::Graphics& g) override
    {
        if (discoveryOff)
        {
            g.setColour(juce::Colour(Theme::menuHint));
            g.setFont(Theme::menuFont(cellFontRef, scale));
            g.drawText("Off: reads only the track this plugin is on.", getLocalBounds(),
                       juce::Justification::centredLeft, true);
            return;
        }

        g.setFont(Theme::menuFont(captionFontRef, scale).withExtraKerningFactor(captionKerning));
        g.setColour(juce::Colour(Theme::menuCaption));
        const auto head = juce::Rectangle<float>(0.0f, 0.0f, (float)getWidth(), px(headRef));
        g.drawText("PART", head, juce::Justification::centredLeft, false);
        g.drawText("MIDI", head.withX(midiX()).withWidth(columnW()), juce::Justification::centredLeft, false);
        g.drawText("AUDIO", head.withX(audioX()).withWidth(columnW()), juce::Justification::centredLeft, false);

        for (int i = 0; i < rowCount(); ++i)
        {
            const auto row = rowArea(i);
            if (hovered.row == i)
            {
                g.setColour(juce::Colour(Theme::menuPicked));
                g.fillRoundedRectangle(row, px(cornerRef));
            }
            paintName(g, i, row);

            if (i == 0)
            {
                paintCell(g, i, Kind::Midi, song.events.isEmpty() ? juce::String("No track") : song.events,
                          song.events.isEmpty() || song.eventsGuessed);
                paintCell(g, i, Kind::Audio,
                          song.audio.isEmpty() ? juce::String("No audio") : song.audio + (song.audioGuessed ? "  (auto)" : ""),
                          song.audio.isEmpty() || song.audioGuessed);
                continue;
            }
            const auto& r = rows[(size_t)i - 1];
            paintCell(g, i, Kind::Midi, r.midi.isEmpty() ? juce::String("No track") : r.midi,
                      r.midi.isEmpty() || r.midiGuessed);
            paintCell(g, i, Kind::Audio, r.audio.isEmpty() ? juce::String("Song") : r.audio, r.audio.isEmpty());
        }

        if (!chips.empty())
            paintChips(g);
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(hitTest(e.position)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered({}); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const auto hit = hitTest(e.position);
        const auto screen = [this](juce::Rectangle<float> r) { return localAreaToGlobal(r.getSmallestIntegerContainer()); };
        switch (hit.kind)
        {
            case Kind::Midi:
                if (onMidi) onMidi(hit.row == 0 ? Part::EVENTS : rows[(size_t)hit.row - 1].part,
                                   screen(cellArea(hit.row, Kind::Midi)));
                break;
            case Kind::Audio:
                if (onAudio) onAudio(hit.row == 0 ? std::optional<Part>{} : std::optional<Part>{ rows[(size_t)hit.row - 1].part },
                                     screen(cellArea(hit.row, Kind::Audio)));
                break;
            case Kind::Chip:
                if (onAddPart) onAddPart(chips[(size_t)hit.chip], screen(chipArea(hit.chip)));
                break;
            case Kind::None:
                break;
        }
    }

private:
    enum class Kind { None, Midi, Audio, Chip };
    struct Hit
    {
        Kind kind = Kind::None;
        int row = -1, chip = -1;
        bool operator==(const Hit& o) const { return kind == o.kind && row == o.row && chip == o.chip; }
    };

    std::vector<Row> rows;
    Song song;
    std::vector<Part> chips;
    bool discoveryOff = false;
    Hit hovered;
    float scale = 1.0f;

    // The menus' px.
    static constexpr float headRef = 18.0f;
    static constexpr float rowRef = 32.0f;
    static constexpr float nameWRef = 120.0f;
    static constexpr float iconRef = 22.0f;
    static constexpr float iconGapRef = 8.0f;
    static constexpr float cellPadRef = 6.0f;
    static constexpr float cornerRef = 4.0f;
    static constexpr float chevronRef = 3.0f;
    static constexpr float nameFontRef = 13.0f;
    static constexpr float cellFontRef = 12.0f;
    static constexpr float captionFontRef = 10.0f;
    static constexpr float captionKerning = 0.15f;
    static constexpr float defaultAlpha = 0.6f;    // a guess, or a part reading the song
    static constexpr float chipsGapRef = 12.0f;
    static constexpr float chipHRef = 24.0f;
    static constexpr float chipIconRef = 16.0f;
    static constexpr float chipPadRef = 8.0f;
    static constexpr float chipGapRef = 6.0f;
    static constexpr float chipFontRef = 12.0f;
    static constexpr float addLabelFontRef = 11.0f;
    static constexpr const char* addLabel = "Add a part";

    float px(float ref) const { return ref * scale; }
    int rowCount() const { return 1 + (int)rows.size(); }   // the Song row first
    float rowTop(int i) const { return px(headRef) + px(rowRef) * (float)i; }
    juce::Rectangle<float> rowArea(int i) const { return { 0.0f, rowTop(i), (float)getWidth(), px(rowRef) }; }
    float columnW() const { return ((float)getWidth() - px(nameWRef)) * 0.5f; }
    float midiX() const { return px(nameWRef); }
    float audioX() const { return px(nameWRef) + columnW(); }

    juce::Rectangle<float> cellArea(int i, Kind k) const
    {
        const auto row = rowArea(i);
        return { k == Kind::Midi ? midiX() : audioX(), row.getY(), columnW() - px(cellPadRef), row.getHeight() };
    }

    float chipsTop() const { return rowTop(rowCount()) + px(chipsGapRef); }
    juce::Font chipFont() const { return Theme::menuFont(chipFontRef, scale); }
    juce::Font addLabelFont() const { return Theme::menuFont(addLabelFontRef, scale); }

    // The chips run right of the label and wrap under themselves, never under the label, so
    // every part the project could add is on show however narrow the menu.
    std::vector<juce::Rectangle<float>> chipAreas(float width) const
    {
        std::vector<juce::Rectangle<float>> out;
        const float left = addLabelFont().getStringWidthFloat(addLabel) + px(chipGapRef) * 2.0f;
        float x = left, y = chipsTop();
        for (auto part : chips)
        {
            const float w = px(chipPadRef) * 2.0f + px(chipIconRef) + px(chipGapRef)
                          + chipFont().getStringWidthFloat(getPartDisplayName(part));
            if (x > left && x + w > width)
            {
                x = left;
                y += px(chipHRef) + px(chipGapRef);
            }
            out.push_back({ x, y, w, px(chipHRef) });
            x += w + px(chipGapRef);
        }
        return out;
    }

    juce::Rectangle<float> chipArea(int i) const
    {
        const auto areas = chipAreas((float)getWidth());
        return i >= 0 && i < (int)areas.size() ? areas[(size_t)i] : juce::Rectangle<float>();
    }

    void paintName(juce::Graphics& g, int i, juce::Rectangle<float> row) const
    {
        auto area = row.withWidth(px(nameWRef));
        const auto iconBox = area.removeFromLeft(px(iconRef)).withSizeKeepingCentre(px(iconRef), px(iconRef));
        area.removeFromLeft(px(iconGapRef));
        if (i > 0)
        {
            const auto icon = PartIcon::get(rows[(size_t)i - 1].part, juce::roundToInt(px(iconRef) * 2.0f));
            if (icon.isValid()) g.drawImage(icon, iconBox, juce::RectanglePlacement::centred);
        }
        g.setColour(juce::Colour(Theme::menuText));
        g.setFont(Theme::menuFont(nameFontRef, scale));
        g.drawText(i == 0 ? juce::String("Song") : getPartDisplayName(rows[(size_t)i - 1].part), area,
                   juce::Justification::centredLeft, true);
    }

    // The value and a chevron, a pill under the pointer: the click opens its list.
    void paintCell(juce::Graphics& g, int i, Kind k, const juce::String& text, bool dim) const
    {
        const auto cell = cellArea(i, k);
        const bool hot = hovered == Hit { k, i, -1 };
        if (hot)
        {
            g.setColour(juce::Colour(Theme::darkBgHover));
            g.fillRoundedRectangle(cell, px(cornerRef));
        }
        auto inner = cell.reduced(px(cellPadRef), 0.0f);
        const auto chevronBox = inner.removeFromRight(px(chevronRef) * 2.0f);

        auto colour = juce::Colour(hot ? Theme::textWhite : Theme::menuText);
        if (dim && !hot) colour = colour.withMultipliedAlpha(defaultAlpha);
        g.setColour(colour);
        g.setFont(Theme::menuFont(cellFontRef, scale));
        g.drawText(text, inner.withTrimmedRight(px(cellPadRef)), juce::Justification::centredLeft, true);

        const float cx = chevronBox.getCentreX(), cy = chevronBox.getCentreY(), c = px(chevronRef);
        juce::Path chevron;
        chevron.startNewSubPath(cx - c, cy - c * 0.5f);
        chevron.lineTo(cx, cy + c * 0.5f);
        chevron.lineTo(cx + c, cy - c * 0.5f);
        g.setColour(juce::Colour(Theme::textDim));
        g.strokePath(chevron, juce::PathStrokeType(juce::jmax(1.0f, px(1.2f)), juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    void paintChips(juce::Graphics& g) const
    {
        g.setColour(juce::Colour(Theme::menuCaption));
        g.setFont(addLabelFont());
        g.drawText(addLabel, juce::Rectangle<float>(0.0f, chipsTop(), (float)getWidth(), px(chipHRef)),
                   juce::Justification::centredLeft, false);

        for (int i = 0; i < (int)chips.size(); ++i)
        {
            const auto area = chipArea(i);
            const bool hot = hovered == Hit { Kind::Chip, -1, i };
            g.setColour(juce::Colour(hot ? Theme::menuTabHot : Theme::menuTab));
            g.fillRoundedRectangle(area, area.getHeight() * 0.5f);

            auto inner = area.reduced(px(chipPadRef), 0.0f);
            const auto iconBox = inner.removeFromLeft(px(chipIconRef)).withSizeKeepingCentre(px(chipIconRef), px(chipIconRef));
            const auto icon = PartIcon::get(chips[(size_t)i], juce::roundToInt(px(chipIconRef) * 2.0f));
            if (icon.isValid()) g.drawImage(icon, iconBox, juce::RectanglePlacement::centred);
            inner.removeFromLeft(px(chipGapRef));
            g.setColour(juce::Colour(hot ? Theme::textWhite : Theme::menuText));
            g.setFont(chipFont());
            g.drawText(getPartDisplayName(chips[(size_t)i]), inner, juce::Justification::centredLeft, false);
        }
    }

    Hit hitTest(juce::Point<float> p) const
    {
        for (int i = 0; i < rowCount(); ++i)
        {
            if (cellArea(i, Kind::Midi).contains(p)) return { Kind::Midi, i, -1 };
            if (cellArea(i, Kind::Audio).contains(p)) return { Kind::Audio, i, -1 };
        }
        for (int i = 0; i < (int)chips.size(); ++i)
            if (chipArea(i).contains(p)) return { Kind::Chip, -1, i };
        return {};
    }

    void setHovered(Hit h)
    {
        if (h == hovered) return;
        hovered = h;
        repaint();
    }
};
