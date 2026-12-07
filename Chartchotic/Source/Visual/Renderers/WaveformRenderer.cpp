/*
    ==============================================================================

        WaveformRenderer.cpp
        Author:  Noah Baxter

    ==============================================================================
*/

#include "WaveformRenderer.h"
#include "../Geometry/RenderTypeConfig.h"
#include "../../UI/Theme.h"
#include "../../DebugTools/ClipReadLog.h"
#include <array>
#include <algorithm>
#include <cmath>

using namespace PositionConstants;

void WaveformRenderer::populate(DrawCallMap& drawCallMap, const Waveform::Peaks& peaks,
                                double windowStartTime, double windowEndTime,
                                double windowOriginTime,
                                uint width, uint height, float posEnd,
                                float farFadeEnd, float farFadeLen, float farFadeCurve)
{
    setFrame(activePart, width, height, posEnd, farFadeEnd, farFadeLen, farFadeCurve);

    const double windowTimeSpan = windowEndTime - windowStartTime;
    if (windowTimeSpan <= 0.0) return;

    // How far up the board to draw. NOT posEnd: that is the fixed reference the perspective is
    // built against (HIGHWAY_POS_END), while farFadeEnd is the highway length the user set, so
    // at 250% the board keeps going long after posEnd. GridlineRenderer.cpp:86 culls against
    // farFadeEnd for the same reason.
    const float drawEnd = juce::jmax(posEnd, farFadeEnd);
    if (drawEnd <= HIGHWAY_POS_START) return;

    const auto renderType = getRenderType(activePart);
    const auto& tuning = Waveform::tuning();

    /*
        Sampled in the audio's own time, then projected onto the board, not the other way
        round. Walking fixed screen rows and asking what audio is there makes every row cover a
        slightly different slice each frame as the playhead moves, so the shape shimmers in place
        instead of travelling. A group is a whole number of cache buckets starting at a multiple
        of its own length from time zero, so it always covers the same audio and only where it
        is drawn changes.
    */
    const double viewOrigin = windowOriginTime + windowStartTime;
    const double viewStart = viewOrigin + (double)HIGHWAY_POS_START * windowTimeSpan;
    const double viewEnd   = viewOrigin + (double)drawEnd * windowTimeSpan;

    // From the requested duration alone. Deriving it from the time on screen let the group size
    // drift with the tempo, since the board shows a fixed number of beats, and the drifting
    // edges covered different audio each frame.
    int bucketsPerGroup = juce::jmax(1, (int)std::round((double)tuning.resolutionMs
                                                        * Waveform::PEAKS_PER_SECOND / 1000.0));
    double groupSeconds = (double)bucketsPerGroup * Waveform::SECONDS_PER_PEAK;

    // Coarsen rather than truncate if that many rows will not fit, so a long view draws the
    // whole board a little blunter instead of the bottom of it sharp and the top empty.
    while ((viewEnd - viewStart) / groupSeconds > (double)Waveform::MAX_ROWS - 2.0)
    {
        bucketsPerGroup *= 2;
        groupSeconds = (double)bucketsPerGroup * Waveform::SECONDS_PER_PEAK;
    }

    const long long firstGroup = (long long)std::floor(viewStart / groupSeconds);
    const int rowCount = (int)juce::jlimit(2LL, (long long)Waveform::MAX_ROWS,
                                           (long long)std::ceil((viewEnd - viewStart) / groupSeconds) + 1);

    // One mono shape. Two lanes halve the width each hit gets, and finding the hit is the job.
    const int channels = peaks.channelCount();

    // Deliberately not value-initialised: at the maximum row count that is a large memset per
    // highway per frame for values the loop below overwrites before anything reads them.
    std::array<Row, Waveform::MAX_ROWS + 1> rows;

    float  loudestDrawn = 0.0f;
    double queryStart = 0.0, queryEnd = 0.0;

    /*
        What is drawn is how far each moment stands out of the mix around it, not the raw peak.
        A dense mix keeps its raw peak near full scale the whole way through, so hits drown in a
        solid wall; tried against a real master, the raw shape and a plain smoothed one were both
        unreadable while this showed every hit.

          1. The peak level, followed with an instant attack and a slow release, so a hit's front
             stays a sharp edge and only its decay is smoothed.
          2. The bed: the quietest that followed level has been over the last stretch, which is
             the sustained mix the hits sit on.
          3. The level less the bed.

        Both steps look back in time, so they are run from a little before the first visible
        row. Rows sit on fixed group boundaries, so the warm-up covers the same audio every
        frame and the shape does not shift as the playhead moves.
    */
    const double groupMs = groupSeconds * 1000.0;
    const float  release = (float)std::exp(-groupMs / (double)WAVEFORM_RELEASE_MS);
    const int    bedRows = juce::jlimit(1, (int)shapers[0].history.size(),
                                        (int)std::ceil((double)WAVEFORM_BED_MS / groupMs));
    const int    warmRows = bedRows + (int)std::ceil(WAVEFORM_RELEASE_MS * WAVEFORM_WARM_RELEASES / groupMs);

    // Kick, snare and cymbal bands: their lifts, how much of the half-board each may take with
    // the wide kick behind the narrower ones in front of it, and their colours.
    static constexpr std::array<float, Waveform::BAND_COUNT> bandGain
        { WAVEFORM_BAND_GAIN_LOW, WAVEFORM_BAND_GAIN_MID, WAVEFORM_BAND_GAIN_HIGH };
    static constexpr std::array<float, Waveform::BAND_COUNT> nestScale
        { 1.0f, WAVEFORM_NEST_MID, WAVEFORM_NEST_HIGH };
    static constexpr std::array<juce::uint32, Waveform::BAND_COUNT> bandColour
        { Theme::waveformLow, Theme::waveformMid, Theme::waveformHigh };

    std::array<Layer, MAX_LAYERS> layers {};
    int layerCount = 0;
    if (tuning.focus)
    {
        const int drawn = WAVEFORM_FOCUS_CYMBALS ? Waveform::BAND_COUNT : Waveform::BAND_COUNT - 1;
        for (int k = 0; k < drawn; ++k)
            layers[(size_t)layerCount++] = { 1 << k, nestScale[(size_t)k], bandColour[(size_t)k] };
    }
    else
    {
        layers[(size_t)layerCount++] = { 0, 1.0f, Theme::waveform };
    }

    // Levels are in units of the waveform's own half-width, which the width setting can make
    // narrower than the board.
    const float boardEdgeLevel = 1.0f / juce::jmax(WAVEFORM_MIN_WIDTH_FRACTION, tuning.width);

    for (auto& s : shapers) s.restart();

    for (int i = -warmRows; i < rowCount; ++i)
    {
        const double rowStart = (double)(firstGroup + i) * groupSeconds;
        const double rowEnd   = rowStart + groupSeconds;

        // The mono sum's widest swing over the row, whole and per band, the bands lifted level
        // with the whole. Mono rather than the louder channel: see Waveform::Bands.
        const auto bands = peaks.bandsOver(rowStart, rowEnd);
        const float fullPeak = bands.full;
        const std::array<float, Waveform::BAND_COUNT> bandPeak
            { bands.low * bandGain[0], bands.mid * bandGain[1], bands.high * bandGain[2] };

        std::array<float, MAX_LAYERS> standOut {};
        for (int l = 0; l < layerCount; ++l)
        {
            const int mask = layers[(size_t)l].bands;
            float peak = mask == 0 ? fullPeak : 0.0f;
            for (int k = 0; k < Waveform::BAND_COUNT; ++k)
                if (mask & (1 << k))
                    peak = juce::jmax(peak, bandPeak[(size_t)k]);
            standOut[(size_t)l] = shapers[(size_t)l].step(peak * tuning.gain, release, bedRows);
        }

        if (i < 0) continue;

        // The exact inverse of the gridlines' time-to-position mapping, so the audio and the
        // grid agree. Taken from the group's midpoint so the point sits in the middle of the
        // audio it describes.
        const float position = (float)((rowStart + groupSeconds * 0.5 - viewOrigin)
                                       / windowTimeSpan);

        const auto edge = PositionMath::getFretboardEdge(renderType, position, width, height,
                                                         HIGHWAY_POS_START, posEnd);
        auto& row = rows[(size_t)i];
        row.centreX   = (edge.leftX + edge.rightX) * 0.5f;
        row.halfWidth = (edge.rightX - edge.leftX) * 0.5f * tuning.width;
        row.y         = edge.centerY;

        // The nest share only scales a layer, it never caps it: a loud hit runs on until the
        // highway's own edge, the one place anything is clipped.
        for (int l = 0; l < layerCount; ++l)
        {
            const float scale = layers[(size_t)l].scale;
            row.level[l] = juce::jlimit(0.0f, boardEdgeLevel,
                                        standOut[(size_t)l] * WAVEFORM_HIT_SCALE * scale);
            loudestDrawn = juce::jmax(loudestDrawn, row.level[l]);
        }

        if (i == 0)            queryStart = rowStart;
        if (i == rowCount - 1) queryEnd   = rowEnd;
    }

    // The one line that makes a flat waveform diagnosable: what this frame asked the cache for
    // against what the cache actually holds.
    if (ClipReadLog::due(lastLogMs, LOG_INTERVAL_MS))
        ClipReadLog::audio("drawing " + ClipReadLog::range(queryStart, queryEnd)
                           + " | cache holds " + ClipReadLog::range(peaks.firstTime(),
                                                                    peaks.builtUntil())
                           + " | gain " + juce::String(tuning.gain, 2)
                           + " | loudest drawn " + juce::String(loudestDrawn, 4)
                           + " | " + juce::String(channels) + "ch"
                           + (peaks.isEmpty() ? "   CACHE EMPTY"
                              : loudestDrawn <= 0.0f ? "   NOTHING IN RANGE" : ""));

    // One solid shape per layer mirrored about the centre, joined with straight segments so a
    // hit's front stays the hard edge it is. Drawn widest first, so the narrower bands sit on top.
    std::array<juce::Path, MAX_LAYERS> waves;
    juce::Path zeroLine;
    zeroLine.preallocateSpace(rowCount * 3 + 4);

    for (int l = 0; l < layerCount; ++l)
    {
        auto& wave = waves[(size_t)l];
        wave.preallocateSpace(rowCount * 2 * 3 + 8);
        for (int i = 0; i < rowCount; ++i)
        {
            const auto& row = rows[(size_t)i];
            const juce::Point<float> p(row.centreX + row.level[l] * row.halfWidth, row.y);
            if (i == 0) wave.startNewSubPath(p);
            else        wave.lineTo(p);
        }
        for (int i = rowCount - 1; i >= 0; --i)
        {
            const auto& row = rows[(size_t)i];
            wave.lineTo(row.centreX - row.level[l] * row.halfWidth, row.y);
        }
        wave.closeSubPath();
    }

    for (int i = 0; i < rowCount; ++i)
    {
        const auto& row = rows[(size_t)i];
        const juce::Point<float> p(row.centreX, row.y);
        if (i == 0) zeroLine.startNewSubPath(p);
        else        zeroLine.lineTo(p);
    }

    // Flat opacity, not the scene's depth fade: a gradient stretched to farFadeEnd dissolves the
    // waveform the whole way up and it reads as stopping early. Audio is reference material, so
    // it stays as legible at the top of the board as at the bottom. Short of opaque so the lanes
    // and the band behind show through.
    std::array<juce::Colour, MAX_LAYERS> fillColours;
    for (int l = 0; l < layerCount; ++l)
        fillColours[(size_t)l] = juce::Colour(layers[(size_t)l].colour).withAlpha(tuning.opacity);
    const auto lineColour = juce::Colour(Theme::waveform).withAlpha(WAVEFORM_ZERO_LINE_OPACITY);

    drawCallMap[(int)DrawOrder::WAVEFORM][0].push_back(
        [waves = std::move(waves), zeroLine = std::move(zeroLine), fillColours, lineColour,
         layerCount](juce::Graphics& g)
        {
            g.setColour(lineColour);
            g.strokePath(zeroLine, juce::PathStrokeType(WAVEFORM_ZERO_LINE_WIDTH));
            for (int l = 0; l < layerCount; ++l)
            {
                g.setColour(fillColours[(size_t)l]);
                g.fillPath(waves[(size_t)l]);
            }
        });
}
