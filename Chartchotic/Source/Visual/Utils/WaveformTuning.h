/*
    ==============================================================================

        WaveformTuning.h
        Author: Noah Baxter

        The waveform's appearance, as live values the renderer reads each frame.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "DrawingConstants.h"

namespace Waveform
{
    inline constexpr int BAND_COUNT = 3;

    /*
        One shared set of values rather than one per highway: four highways showing four
        differently-tuned waveforms is not a thing anyone wants.

        Message thread only. The editor writes here and the renderer reads it, and both run
        on the message thread already.
    */
    struct Tuning
    {
        // How much time one drawn point covers, in milliseconds. Set as a duration rather than
        // a point count so the group boundaries stay pinned to the project's clock whatever the
        // zoom or tempo.
        float resolutionMs = WAVEFORM_RESOLUTION_MS;

        // How far a full-scale peak reaches from the centre, as a fraction of the half-board.
        float width = WAVEFORM_WIDTH_FRACTION;

        // Straight multiplier on the samples, set by the waveform popup's gain slider. A lane's edge is
        // 0dBFS at 1.0, and anything pushed past full scale clips at the edge.
        float gain = juce::Decibels::decibelsToGain(WAVEFORM_GAIN_DEFAULT_DB);

        float opacity = WAVEFORM_OPACITY;

        // Kick, snare and cymbals as nested shapes in their own colours, so whether a hit is a
        // kick, a snare or both reads off the colour. Off draws the whole signal in white.
        bool focus = WAVEFORM_FOCUS_DEFAULT;
    };

    inline Tuning& tuning()
    {
        static Tuning t;
        return t;
    }

    // The most rows the renderer will ever be asked for, so its row buffer can be a fixed
    // array rather than an allocation every frame. Every row costs a perspective solve, so this
    // is a ceiling rather than a target.
    inline constexpr int MAX_ROWS = 2048;
}
