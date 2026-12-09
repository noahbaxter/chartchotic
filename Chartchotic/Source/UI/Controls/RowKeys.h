#pragma once

#include <JuceHeader.h>
#include "../Theme.h"

// The write row's buttons: a key is its art over a small word, coral when lit. A KeyTrack is a
// pick-one set of keys sharing one dark track; a KeyToggle is an on/off key standing alone, with
// no edge until it is lit. Sizes are the mock's CSS px, times setScale.
namespace RowKey
{
    // Draws the art in the area it is given, line glyphs in the key's ink; false when there is
    // nothing to draw yet.
    using Art = std::function<bool(juce::Graphics&, juce::Rectangle<float>, juce::Colour ink)>;

    inline constexpr float artRef = 26.0f;
    inline constexpr float labelFontRef = 11.0f;
    inline constexpr float textFontRef = 12.0f;   // a key that is only a word
    inline constexpr float gapRef = 2.0f;
    inline constexpr float cornerRef = 3.0f;
    inline constexpr float unlitArtAlpha = 0.85f;
    inline constexpr float mixedAlpha = 0.55f;
    inline constexpr float disabledAlpha = 0.3f;

    // The art and word, stacked and centred in the key. With no art the word is the key.
    inline void paintContent(juce::Graphics& g, juce::Rectangle<float> key, const Art& art,
                             const juce::String& label, bool lit, float scale, float alpha = 1.0f)
    {
        const auto ink = juce::Colour(lit ? Theme::textWhite : Theme::rowKeyText).withMultipliedAlpha(alpha);
        if (!art)
        {
            g.setColour(ink);
            g.setFont(Theme::menuFont(textFontRef, scale));
            g.drawText(label, key, juce::Justification::centred, false);
            return;
        }
        const auto font = Theme::menuFont(labelFontRef, scale);
        const float artH = artRef * scale;
        const float labelH = label.isEmpty() ? 0.0f : font.getHeight();
        const float stackH = artH + (label.isEmpty() ? 0.0f : gapRef * scale + labelH);
        const float top = key.getCentreY() - stackH * 0.5f;
        const auto artArea = juce::Rectangle<float>(key.getX(), top, key.getWidth(), artH);
        {
            juce::Graphics::ScopedSaveState save(g);
            g.setOpacity((lit ? 1.0f : unlitArtAlpha) * alpha);
            art(g, artArea, ink);
        }
        if (label.isNotEmpty())
        {
            g.setColour(ink);
            g.setFont(font);
            g.drawText(label, juce::Rectangle<float>(key.getX(), artArea.getBottom() + gapRef * scale,
                                                     key.getWidth(), labelH),
                       juce::Justification::centred, false);
        }
    }

    // Half of a key lit along its diagonal: some of a selection has this, some does not.
    inline void paintMixed(juce::Graphics& g, juce::Rectangle<float> key)
    {
        juce::Path half;
        half.addTriangle(key.getRight(), key.getY(), key.getRight(), key.getBottom(), key.getX(), key.getBottom());
        g.setColour(juce::Colour(Theme::coral).withAlpha(mixedAlpha));
        g.fillPath(half);
    }
}

class KeyTrack : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setItems(const juce::StringArray& labels) { items = labels; repaint(); }
    void setItemIcons(std::vector<RowKey::Art> art) { icons = std::move(art); repaint(); }
    // Keys that only show their art: the word stays the item's name for tooltips and help.
    void setLabelsShown(bool shown) { labelsShown = shown; repaint(); }
    void setPartialIndices(std::vector<bool> isPartial) { partial = std::move(isPartial); repaint(); }
    // Keys shown faded and inert: tools the row has a place for that do not work yet.
    void setDisabledIndices(std::vector<bool> isDisabled) { disabled = std::move(isDisabled); repaint(); }
    // A gap inside the track before this key, splitting it into two sets of one choice.
    void setGapBefore(int index) { gapBefore = index; repaint(); }
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    void setSelectedIndex(int index, juce::NotificationType n = juce::dontSendNotification)
    {
        if (selectedIndex == index) return;
        selectedIndex = index;
        repaint();
        if (n != juce::dontSendNotification && onSelectionChanged) onSelectionChanged(selectedIndex);
    }
    int getSelectedIndex() const { return selectedIndex; }
    std::function<void(int index)> onSelectionChanged;

    // The width this track takes with keys of this width.
    int widthFor(int keyW) const { return keyW * items.size() + (hasGap() ? juce::roundToInt(gapRef * scale) : 0); }

    void paint(juce::Graphics& g) override
    {
        const float corner = RowKey::cornerRef * scale;
        juce::Path shape;
        for (int i = 0; i < items.size(); ++i)
        {
            if (i == 0 || i == gapBefore)
            {
                const int last = (hasGap() && i < gapBefore) ? gapBefore - 1 : items.size() - 1;
                shape.addRoundedRectangle(key(i).getUnion(key(last)), corner);
            }
        }
        g.setColour(juce::Colour(Theme::darkBg));
        g.fillPath(shape);

        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(shape);
        for (int i = 0; i < items.size(); ++i)
        {
            const auto k = key(i);
            const bool lit = i == selectedIndex;
            const bool mixed = !lit && i < (int)partial.size() && partial[(size_t)i];
            if (lit)
            {
                g.setColour(juce::Colour(Theme::coral));
                g.fillRect(k);
            }
            else if (i == hoverIndex && !isDisabled(i))
            {
                g.setColour(juce::Colour(Theme::darkBgHover));
                g.fillRect(k);
            }
            if (mixed) RowKey::paintMixed(g, k);
            const auto art = i < (int)icons.size() ? icons[(size_t)i] : RowKey::Art{};
            RowKey::paintContent(g, k, art, labelsShown ? items[i] : juce::String(), lit || mixed, scale,
                                 isDisabled(i) ? RowKey::disabledAlpha : 1.0f);
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const int i = indexAt(e.position);
        if (i < 0 || i == selectedIndex || isDisabled(i)) return;
        selectedIndex = i;
        repaint();
        if (onSelectionChanged) onSelectionChanged(selectedIndex);
    }
    void mouseMove(const juce::MouseEvent& e) override { setHover(indexAt(e.position)); }
    void mouseExit(const juce::MouseEvent&) override { setHover(-1); }

private:
    static constexpr float gapRef = 8.0f;

    juce::StringArray items;
    std::vector<RowKey::Art> icons;
    std::vector<bool> partial;
    std::vector<bool> disabled;
    bool labelsShown = true;
    int gapBefore = -1;
    int selectedIndex = 0;
    int hoverIndex = -1;
    float scale = 1.0f;

    bool hasGap() const { return gapBefore > 0 && gapBefore < items.size(); }
    bool isDisabled(int i) const { return i < (int)disabled.size() && disabled[(size_t)i]; }

    juce::Rectangle<float> key(int i) const
    {
        const float gap = hasGap() ? gapRef * scale : 0.0f;
        const float w = ((float)getWidth() - gap) / (float)juce::jmax(1, items.size());
        const float x = w * (float)i + (hasGap() && i >= gapBefore ? gap : 0.0f);
        return { x, 0.0f, w, (float)getHeight() };
    }

    int indexAt(juce::Point<float> p) const
    {
        for (int i = 0; i < items.size(); ++i)
            if (key(i).contains(p)) return i;
        return -1;
    }

    void setHover(int i) { if (i != hoverIndex) { hoverIndex = i; repaint(); } }
};

class KeyToggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit KeyToggle(const juce::String& text) : label(text) {}

    void setToggleState(bool shouldBeOn) { if (on != shouldBeOn) { on = shouldBeOn; repaint(); } }
    bool getToggleState() const { return on; }
    void setLabel(const juce::String& text) { label = text; repaint(); }
    void setLabelShown(bool shown) { labelShown = shown; repaint(); }
    void setArt(RowKey::Art a) { art = std::move(a); repaint(); }
    void setDisabled(bool d) { if (d != disabled) { disabled = d; repaint(); } }
    void setScale(float s) { if (s != scale) { scale = s; repaint(); } }

    std::function<void()> onClick;

    void paint(juce::Graphics& g) override
    {
        const auto k = getLocalBounds().toFloat();
        const float corner = RowKey::cornerRef * scale;
        const bool hot = !disabled && isMouseOver();
        if (on || hot)
        {
            g.setColour(juce::Colour(on ? Theme::coral : Theme::darkBgHover));
            g.fillRoundedRectangle(k, corner);
        }
        RowKey::paintContent(g, k, art, labelShown ? label : juce::String(), on, scale,
                             disabled ? RowKey::disabledAlpha : 1.0f);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (disabled || !getLocalBounds().contains(e.getPosition())) return;
        on = !on;
        repaint();
        if (onClick) onClick();
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::String label;
    RowKey::Art art;
    bool labelShown = true;
    bool on = false;
    bool disabled = false;
    float scale = 1.0f;
};
