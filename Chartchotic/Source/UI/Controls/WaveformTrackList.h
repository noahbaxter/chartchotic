#pragma once

#include <JuceHeader.h>
#include <set>
#include <vector>
#include "../Theme.h"

// Which tracks the waveform reads, as a checklist of the project's tracks. Several can be ticked
// and are summed into one shape. With none ticked the waveform reads a guess, and that track
// shows a hollow tick so the list still says where the picture comes from.
class WaveformTrackList : public juce::Component
{
public:
    struct Track { int index; juce::String name; bool hasAudio; };

    std::function<void(int trackIndex)> onToggle;

    void setTracks(std::vector<Track> t, std::set<int> ticked, int guessed)
    {
        tracks = std::move(t);
        picked = std::move(ticked);
        autoTrack = guessed;
        repaint();
    }

    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }
    int preferredHeight() const { return juce::roundToInt(px(rowRef) * (float)juce::jmax(1, (int)tracks.size())); }

    void paint(juce::Graphics& g) override
    {
        if (tracks.empty())
        {
            g.setColour(juce::Colour(Theme::menuHint));
            g.setFont(Theme::menuFont(nameFontRef, scale));
            g.drawText("No tracks in this project", getLocalBounds(), juce::Justification::centredLeft, false);
            return;
        }

        for (int i = 0; i < (int)tracks.size(); ++i)
        {
            const auto& t = tracks[(size_t)i];
            auto row = rowArea(i);
            if (i == hovered)
            {
                g.setColour(juce::Colour(Theme::menuPicked));
                g.fillRoundedRectangle(row, px(hoverCornerRef));
            }
            row.removeFromLeft(px(padRef));

            g.setFont(Theme::menuFont(nameFontRef, scale));
            g.setColour(juce::Colour(Theme::menuHint));
            g.drawText(juce::String(t.index + 1), row.removeFromLeft(px(numberRef)), juce::Justification::centredLeft, false);

            const auto box = row.removeFromRight(px(boxRef) + px(padRef)).withTrimmedRight(px(padRef));
            const bool on = picked.count(t.index) > 0;
            const bool guessed = picked.empty() && t.index == autoTrack;
            paintBox(g, box, on, guessed);

            // A track with nothing to draw sits back; it can still be ticked, for the clip that
            // is about to go on it.
            g.setColour(juce::Colour(t.hasAudio ? Theme::menuText : Theme::menuOffText));
            g.drawText(t.name + (guessed ? "  (auto)" : ""), row, juce::Justification::centredLeft, true);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override { setHovered(rowAt(e.position.y)); }
    void mouseExit(const juce::MouseEvent&) override  { setHovered(-1); }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const int i = rowAt(e.position.y);
        if (i >= 0 && onToggle) onToggle(tracks[(size_t)i].index);
    }

private:
    std::vector<Track> tracks;
    std::set<int> picked;
    int autoTrack = -1;
    int hovered = -1;
    float scale = 1.0f;

    // The menus' px, as the Layers page's rows and checkboxes.
    static constexpr float rowRef = 26.0f;
    static constexpr float padRef = 6.0f;
    static constexpr float numberRef = 24.0f;
    static constexpr float nameFontRef = 13.0f;
    static constexpr float boxRef = 14.0f;
    static constexpr float boxCornerRef = 3.0f;
    static constexpr float hoverCornerRef = 4.0f;

    float px(float ref) const { return ref * scale; }

    juce::Rectangle<float> rowArea(int i) const
    {
        return { 0.0f, px(rowRef) * (float)i, (float)getWidth(), px(rowRef) };
    }

    int rowAt(float y) const
    {
        const int i = (int)(y / px(rowRef));
        return (i >= 0 && i < (int)tracks.size()) ? i : -1;
    }

    void setHovered(int i) { if (i != hovered) { hovered = i; repaint(); } }

    // The Layers page's checkbox: coral with a white tick when on. The guess is a ring with a
    // dim tick, true right now but nobody's choice.
    void paintBox(juce::Graphics& g, juce::Rectangle<float> area, bool on, bool guessed) const
    {
        const float size = px(boxRef);
        const auto box = juce::Rectangle<float>(size, size).withCentre(area.getCentre());
        const float corner = px(boxCornerRef);
        if (on)
        {
            g.setColour(juce::Colour(Theme::controlSelected));
            g.fillRoundedRectangle(box, corner);
        }
        else
        {
            g.setColour(juce::Colour(Theme::menuSwitchRing));
            g.drawRoundedRectangle(box.reduced(0.5f), corner, 1.0f);
        }
        if (!on && !guessed) return;

        // The mock's tick, drawn on a 14px box: M3.5 7.2 l2.4 2.4 l4.6 -5.
        const float u = size / boxRef;
        juce::Path tick;
        tick.startNewSubPath(box.getX() + 3.5f * u, box.getY() + 7.2f * u);
        tick.lineTo(box.getX() + 5.9f * u, box.getY() + 9.6f * u);
        tick.lineTo(box.getX() + 10.5f * u, box.getY() + 4.6f * u);
        g.setColour(juce::Colour(on ? Theme::textWhite : Theme::menuCaption));
        g.strokePath(tick, juce::PathStrokeType(2.0f * u));
    }
};
