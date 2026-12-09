#pragma once

#include <JuceHeader.h>
#include <map>
#include <tuple>

// The box of an image's pixels above an alpha threshold, scanned once per image and kept.
// Keyed on the pixel buffer, which each entry holds so its address cannot be reused by a
// different image while the entry exists.
class VisibleBoundsCache
{
public:
    explicit VisibleBoundsCache(juce::uint8 alphaThreshold) : threshold(alphaThreshold) {}

    const juce::Rectangle<int>& of(const juce::Image& img)
    {
        const auto key = std::make_tuple((const juce::ImagePixelData*)img.getPixelData().get(),
                                         img.getWidth(), img.getHeight());
        auto hit = cache.find(key);
        if (hit != cache.end()) return hit->second.bounds;

        // Pinned images can be large, so the cache is dropped rather than grown past its cap.
        if (cache.size() >= MAX_ENTRIES) cache.clear();

        juce::Image::BitmapData bmp(img, juce::Image::BitmapData::readOnly);
        int x0 = img.getWidth(), y0 = img.getHeight(), x1 = -1, y1 = -1;
        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x)
                if (bmp.getPixelColour(x, y).getAlpha() > threshold)
                {
                    x0 = juce::jmin(x0, x); x1 = juce::jmax(x1, x);
                    y0 = juce::jmin(y0, y); y1 = juce::jmax(y1, y);
                }

        auto bounds = x1 < 0 ? img.getBounds()
                             : juce::Rectangle<int>(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        return cache.emplace(key, Entry { img.getPixelData(), bounds }).first->second.bounds;
    }

private:
    struct Entry
    {
        juce::ImagePixelData::Ptr pin;
        juce::Rectangle<int> bounds;
    };

    static constexpr size_t MAX_ENTRIES = 32;

    juce::uint8 threshold;
    std::map<std::tuple<const juce::ImagePixelData*, int, int>, Entry> cache;
};
