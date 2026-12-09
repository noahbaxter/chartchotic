/*
    ==============================================================================

        WaveformRenderer.h
        Author:  Noah Baxter

        The audio drawn onto the highway, stood on end so time runs up the board,
        shaped to show where hits land rather than the raw signal: each hit is a
        sharp front that tapers off, standing out of the sustained mix around it.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include "../../Audio/WaveformPeaks.h"
#include "../../Utils/ChartTypes.h"
#include "../Geometry/PositionConstants.h"
#include "../Geometry/PositionMath.h"
#include "../Utils/DrawingConstants.h"
#include "../Utils/WaveformTuning.h"
#include "HighwayRenderer.h"

class WaveformRenderer : public HighwayRenderer
{
public:
    // Reads an already-built peak cache and never asks for samples: the whole point of the
    // cache is that the frame does no audio work. Emits one draw call, whatever the chart
    // holds, so the layer costs the same in a blast beat as in silence.
    //
    // windowOriginTime is the absolute project second that windowStartTime stands for. The
    // chart's own times are playhead-relative, but the peak cache is keyed to the project's
    // clock, so every lookup here is shifted by it. Without that the view reads the opening
    // seconds of the project no matter where the cursor is.
    void populate(DrawCallMap& drawCallMap, const Waveform::Peaks& peaks,
                  const Waveform::Tuning& tuning, double windowStartTime, double windowEndTime, double windowOriginTime,
                  uint width, uint height, float posEnd,
                  float farFadeEnd, float farFadeLen, float farFadeCurve);

private:
    // One drawn shape: the bands it follows, bit k for band k (0 for the whole signal), how much
    // of the half-board it may take, and its colour.
    struct Layer
    {
        int bands;
        float scale;
        juce::uint32 colour;
    };
    static constexpr int MAX_LAYERS = Waveform::BAND_COUNT;

    // One horizontal slice of the shape: where its centre sits on screen, how far the board
    // reaches at that depth, and how far each layer's audio stands out, 0 to 1 of the half-board.
    struct Row
    {
        float centreX, halfWidth, y;
        float level[MAX_LAYERS];
    };

    // Follows one signal's peak, instant up and released down, and reports how far it stands
    // out of the quietest it has been over the last bed window.
    struct HitShaper
    {
        float follow = 0.0f;
        // Newest overwriting oldest. Sized for the finest grouping; coarser ones use the front.
        static constexpr size_t MAX_BED_ROWS = 256;
        std::array<float, MAX_BED_ROWS> history {};
        int fill = 0, at = 0;

        void restart() { follow = 0.0f; fill = 0; at = 0; }

        float step(float peak, float release, int bedRows)
        {
            follow = peak > follow ? peak : follow * release + peak * (1.0f - release);
            history[(size_t)at] = follow;
            at = (at + 1) % bedRows;
            fill = juce::jmin(fill + 1, bedRows);
            float bed = follow;
            for (int h = 0; h < fill; ++h)
                bed = juce::jmin(bed, history[(size_t)h]);
            return follow - bed;
        }
    };

    // A frame's worth of diagnostics is the same as the last frame's, so the readout is a
    // once-a-second sample rather than 60 identical lines.
    static constexpr double LOG_INTERVAL_MS = 1000.0;
    double lastLogMs = 0.0;

    std::array<HitShaper, MAX_LAYERS> shapers;
};
