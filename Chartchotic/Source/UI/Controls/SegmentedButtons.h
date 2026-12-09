#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// A horizontal group of connected buttons where exactly one is selected.
// Selected button gets coral fill, others are dark with subtle borders.
// Looks like a single rounded-rect bar with internal dividers.
class SegmentedButtons : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedButtons() {}

    void setItems(const juce::StringArray& labels)
    {
        items = labels;
        repaint();
    }

    // Draws an item in place of its label. Labels still name the items, and an icon that
    // draws nothing (art not loaded yet) falls back to the label.
    using IconDrawer = std::function<bool(juce::Graphics&, juce::Rectangle<float>)>;
    void setItemIcons(std::vector<IconDrawer> drawers) { icons = std::move(drawers); repaint(); }
    void setPartialIndices(std::vector<bool> isPartial) { partial = std::move(isPartial); repaint(); }

    void setSelectedIndex(int index, juce::NotificationType notification = juce::dontSendNotification)
    {
        if (selectedIndex == index) return;
        selectedIndex = index;
        repaint();
        if (notification != juce::dontSendNotification && onSelectionChanged)
            onSelectionChanged(selectedIndex);
    }

    int getSelectedIndex() const { return selectedIndex; }

    int getSelectedId() const { return selectedIndex + 1; }

    std::function<void(int index)> onSelectionChanged;

    void setAccentColour(juce::Colour c) { accent = c; repaint(); }

    // A menu's segment: lit grey rather than coral, a faint edge, text at the mock's CSS size.
    void setMenuStyle(float fontPx, float scale, float cornerPx)
    {
        accent = juce::Colour(Theme::menuSegOn);
        outline = juce::Colour(Theme::textDim).withAlpha(menuOutlineAlpha);
        font = Theme::menuFont(fontPx, scale);
        cornerRadius = cornerPx * scale;
        repaint();
    }
    void setCornerRadius(float r) { cornerRadius = r; repaint(); }

    void paint(juce::Graphics& g) override
    {
        if (items.isEmpty()) return;

        auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        const auto metrics = Theme::metrics(*this);
        auto cornerSize = (cornerRadius >= 0.0f) ? cornerRadius : metrics.pillCorner;
        int count = items.size();
        float segW = bounds.getWidth() / (float)count;

        // Overall background
        g.setColour(juce::Colour(Theme::darkBg));
        g.fillRoundedRectangle(bounds, cornerSize);

        // Draw each segment
        for (int i = 0; i < count; i++)
        {
            auto segBounds = juce::Rectangle<float>(bounds.getX() + i * segW, bounds.getY(),
                                                     segW, bounds.getHeight());
            bool selected = (i == selectedIndex);
            bool hovering = (i == hoverIndex && !selected);

            if (selected)
            {
                // Clip to rounded rect for first/last segments
                juce::Path clip;
                if (count == 1)
                {
                    clip.addRoundedRectangle(segBounds, cornerSize);
                }
                else if (i == 0)
                {
                    clip.addRoundedRectangle(segBounds.getX(), segBounds.getY(),
                                              segBounds.getWidth(), segBounds.getHeight(),
                                              cornerSize, cornerSize, true, false, true, false);
                }
                else if (i == count - 1)
                {
                    clip.addRoundedRectangle(segBounds.getX(), segBounds.getY(),
                                              segBounds.getWidth(), segBounds.getHeight(),
                                              cornerSize, cornerSize, false, true, false, true);
                }
                else
                {
                    clip.addRectangle(segBounds);
                }

                g.saveState();
                g.reduceClipRegion(clip);
                g.setColour(accent);
                g.fillRect(segBounds);
                g.restoreState();

                g.setColour(juce::Colour(Theme::textWhite));
            }
            else
            {
                const bool isPartial = i < (int)partial.size() && partial[(size_t)i];
                if (hovering || isPartial)
                {
                    g.setColour(isPartial ? accent.withAlpha(hovering ? PARTIAL_HOVER_ALPHA : PARTIAL_ALPHA)
                                          : juce::Colour(Theme::darkBgHover));

                    juce::Path clip;
                    if (i == 0)
                        clip.addRoundedRectangle(segBounds.getX(), segBounds.getY(),
                                                  segBounds.getWidth(), segBounds.getHeight(),
                                                  cornerSize, cornerSize, true, false, true, false);
                    else if (i == count - 1)
                        clip.addRoundedRectangle(segBounds.getX(), segBounds.getY(),
                                                  segBounds.getWidth(), segBounds.getHeight(),
                                                  cornerSize, cornerSize, false, true, false, true);
                    else
                        clip.addRectangle(segBounds);

                    g.saveState();
                    g.reduceClipRegion(clip);
                    g.fillRect(segBounds);
                    g.restoreState();
                }

                g.setColour(juce::Colour(hovering ? Theme::textWhite : Theme::textDim));
            }

            bool drewIcon = false;
            if (i < (int)icons.size() && icons[(size_t)i])
            {
                juce::Graphics::ScopedSaveState save(g);
                drewIcon = icons[(size_t)i](g, segBounds.reduced(segBounds.getHeight() * ICON_INSET));
            }

            if (!drewIcon)
            {
                g.setFont(font.has_value() ? *font : metrics.controlFont);
                g.drawText(items[i], segBounds.toNearestInt(), juce::Justification::centred);
            }

            // Divider line between segments (not after last)
            if (i < count - 1 && i != selectedIndex && i + 1 != selectedIndex)
            {
                float divX = segBounds.getRight();
                g.setColour(juce::Colour(Theme::textDim).withAlpha(0.3f));
                g.drawLine(divX, bounds.getY() + 4.0f, divX, bounds.getBottom() - 4.0f, 0.5f);
            }
        }

        // Overall outline
        g.setColour(outline.value_or(accent.withAlpha(0.5f)));
        g.drawRoundedRectangle(bounds, cornerSize, 1.0f);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!getLocalBounds().contains(e.getPosition()) || items.isEmpty()) return;

        int count = items.size();
        float segW = (float)getWidth() / (float)count;
        int clicked = juce::jlimit(0, count - 1, (int)(e.x / segW));

        if (clicked != selectedIndex)
        {
            selectedIndex = clicked;
            repaint();
            if (onSelectionChanged) onSelectionChanged(selectedIndex);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        if (items.isEmpty()) return;
        int count = items.size();
        float segW = (float)getWidth() / (float)count;
        int newHover = juce::jlimit(0, count - 1, (int)(e.x / segW));
        if (newHover != hoverIndex) { hoverIndex = newHover; repaint(); }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoverIndex >= 0) { hoverIndex = -1; repaint(); }
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (items.isEmpty()) return;
        int delta = (wheel.deltaY > 0.0f) ? 1 : (wheel.deltaY < 0.0f) ? -1 : 0;
        if (delta == 0) return;
        int newIndex = juce::jlimit(0, items.size() - 1, selectedIndex + delta);
        if (newIndex != selectedIndex)
        {
            selectedIndex = newIndex;
            repaint();
            if (onSelectionChanged) onSelectionChanged(selectedIndex);
        }
    }

private:
    static constexpr float ICON_INSET = 0.03f;   // of the height, each side
    static constexpr float PARTIAL_ALPHA = 0.35f;
    static constexpr float PARTIAL_HOVER_ALPHA = 0.65f;
    // Segments that are partly true, like a dynamic some of a selection has: half-lit, so a mix
    // shows every value in it without claiming any one of them.
    std::vector<bool> partial;

    juce::StringArray items;
    std::vector<IconDrawer> icons;
    int selectedIndex = 0;
    int hoverIndex = -1;
    juce::Colour accent { Theme::coral };
    std::optional<juce::Colour> outline;
    std::optional<juce::Font> font;
    static constexpr float menuOutlineAlpha = 0.3f;
    float cornerRadius = -1.0f;
};
