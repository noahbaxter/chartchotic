#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "../ControlConstants.h"
#include "PopupMenuButton.h"

// The header's part and difficulty, drawn as today's two circles, opening the part menu.
// Several parts stack: up to four circles (the fourth squeezed into the width three take), then
// a count of the rest. Several difficulties share one circle, cut into quarters clockwise from
// the top left (X, H, M, E): the picked ones lit in their colour with their letter, the rest dark.
class PartPickerButton : public PopupMenuButton
{
public:
    PartPickerButton() : PopupMenuButton({}) {}

    // The enabled parts' icons, front first.
    void setParts(std::vector<juce::Image> icons) { partIcons = std::move(icons); repaint(); }
    // Difficulty indices, 0 = Expert to 3 = Easy.
    void setDifficulties(std::set<int> picked) { difficulties = std::move(picked); repaint(); }

    // The button's size for circles of diameter d: the stack grows for a second and third part,
    // then stops, and a pad all round holds the hover pill.
    int preferredWidth(int d) const
    {
        const int shown = juce::jmax(1, juce::jmin((int)partIcons.size(), maxShown));
        const float stack = (float)d + (float)d * stackStep * (float)juce::jmin(shown - 1, 2);
        return juce::roundToInt(stack + (float)d * pairGapShare + (float)d + padFor((float)d) * 2.0f);
    }
    static int preferredHeight(int d) { return juce::roundToInt((float)d + padFor((float)d) * 2.0f); }

    void paintButton(juce::Graphics& g, bool hovered, bool held) override
    {
        const float d = (float)getHeight() / (1.0f + padShare * 2.0f);
        const float pad = padFor(d);
        const bool hot = hovered || held || getToggleState();

        // One grey pill round both circles while hovered: they are one control. Open, the pill's
        // top half becomes the top of the part menu.
        if (isPanelVisible())
            paintOpenTab(g, getLocalBounds().toFloat(), (float)getHeight() * 0.5f);
        else if (hot)
        {
            g.setColour(juce::Colour(Theme::darkBgHover));
            g.fillRoundedRectangle(getLocalBounds().toFloat(), (float)getHeight() * 0.5f);
        }

        g.saveState();
        g.addTransform(juce::AffineTransform::translation(pad, pad));
        paintParts(g, d, hot);
        paintDifficulty(g, juce::Rectangle<float>((float)getWidth() - pad * 2.0f - d, 0.0f, d, d));
        g.restoreState();
    }

private:
    std::vector<juce::Image> partIcons;
    std::set<int> difficulties { 0 };

    static constexpr int maxShown = 4;
    static constexpr float padShare = 0.1f;            // of the circle, all round: the hover pill's room
    static float padFor(float d) { return d * padShare; }
    static constexpr float stackStep = 0.22f;          // of the circle, between parts at 2 and 3
    static constexpr float pairGapShare = 0.12f;       // between the stack and the difficulty
    static constexpr float iconInset = 0.05f;
    static constexpr float ringAlpha = 0.5f;
    static constexpr float countShare = 0.4f;
    // The "+n" badge overhangs the stack's bottom right corner by these shares of itself.
    static constexpr float countInsetXShare = 0.75f;
    static constexpr float countInsetYShare = 0.9f;
    static constexpr float countFontShare = 0.62f;
    static constexpr float quarterGapPx = 1.5f;          // the cross between difficulty quarters
    static constexpr float letterShare = 0.72f;
    static constexpr float quarterLetterShare = 0.32f;
    static constexpr float quarterLetterOffset = 0.22f;  // from the centre, along each axis

    static juce::Font letterFont(float height)
    {
        static auto typeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::RussoOneRegular_ttf, BinaryData::RussoOneRegular_ttfSize);
        return juce::Font(typeface).withHeight(height);
    }

    void paintCircle(juce::Graphics& g, juce::Rectangle<float> c, const juce::Image& icon, bool hot) const
    {
        g.setColour(juce::Colour(Theme::coral));
        g.fillEllipse(c);
        if (icon.isValid())
        {
            g.saveState();
            juce::Path clip;
            clip.addEllipse(c);
            g.reduceClipRegion(clip);
            const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred)
                .getTransformToFit(icon.getBounds().toFloat(), c.reduced(c.getWidth() * iconInset));
            g.drawImageTransformed(icon, fit);
            g.restoreState();
        }
        g.setColour(juce::Colour(Theme::coral).withAlpha(hot ? 1.0f : ringAlpha));
        g.drawEllipse(c.reduced(0.5f), hot ? 1.5f : 1.0f);
    }

    void paintParts(juce::Graphics& g, float d, bool hot) const
    {
        if (partIcons.empty())
        {
            g.setColour(juce::Colour(Theme::darkBg));
            g.fillEllipse(0.0f, 0.0f, d, d);
            return;
        }
        const int n = (int)partIcons.size();
        const int shown = juce::jmin(n, maxShown);
        // The fourth part shares the width three take, so the stack stops growing at three.
        const float span = d * stackStep * (float)juce::jmin(shown - 1, 2);
        const float step = shown > 1 ? span / (float)(shown - 1) : 0.0f;
        // Back to front: the first part sits on top, at the right, next to its difficulty.
        for (int i = shown - 1; i >= 0; --i)
            paintCircle(g, { step * (float)(shown - 1 - i), 0.0f, d, d }, partIcons[(size_t)i], hot && i == 0);

        if (n > maxShown)
        {
            const float size = d * countShare;
            const auto badge = juce::Rectangle<float>(span + d - size * countInsetXShare, d - size * countInsetYShare, size, size);
            g.setColour(juce::Colour(Theme::darkBg));
            g.fillEllipse(badge);
            g.setColour(juce::Colour(Theme::textDim));
            g.drawEllipse(badge.reduced(0.5f), 1.0f);
            g.setColour(juce::Colour(Theme::textWhite));
            g.setFont(Theme::getUIFont(size * countFontShare));
            g.drawText("+" + juce::String(n - maxShown), badge, juce::Justification::centred, false);
        }
    }

    void paintDifficulty(juce::Graphics& g, juce::Rectangle<float> c) const
    {
        if (difficulties.size() <= 1)
        {
            const int i = difficulties.empty() ? 0 : *difficulties.begin();
            g.setColour(Theme::difficultyColour(i));
            g.fillEllipse(c);
            g.setColour(juce::Colour(Theme::textWhite));
            g.setFont(letterFont(c.getHeight() * letterShare));
            g.drawText(difficultyLetter(i), c.toNearestInt(), juce::Justification::centred);
        }
        else
        {
            // Quarters clockwise from the top left: X, H, M, E.
            static const juce::Point<float> dirs[] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
            const auto centre = c.getCentre();
            const float r = c.getWidth() * 0.5f;
            for (int i = 0; i < difficultyCount; ++i)
            {
                juce::Path quarter;
                const float start = juce::MathConstants<float>::pi * (1.5f + 0.5f * (float)i);
                quarter.addPieSegment(c, start, start + juce::MathConstants<float>::halfPi, 0.0f);
                const bool on = difficulties.count(i) > 0;
                g.setColour(on ? Theme::difficultyColour(i) : juce::Colour(Theme::darkBg));
                g.fillPath(quarter);
                if (!on) continue;
                g.setColour(juce::Colour(Theme::textWhite));
                g.setFont(letterFont(c.getHeight() * quarterLetterShare));
                const auto at = centre + dirs[i] * (r * quarterLetterOffset * 2.0f);
                g.drawText(difficultyLetter(i), juce::Rectangle<float>(r, r).withCentre(at), juce::Justification::centred, false);
            }
            g.setColour(juce::Colour(Theme::sceneBg));
            g.fillRect(juce::Rectangle<float>(quarterGapPx, c.getHeight()).withCentre(centre));
            g.fillRect(juce::Rectangle<float>(c.getWidth(), quarterGapPx).withCentre(centre));
        }
    }
};
