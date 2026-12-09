/*
    ==============================================================================

        GridlineRenderer.cpp
        Author:  Noah Baxter

        Gridline rendering extracted from SceneRenderer.

    ==============================================================================
*/

#include "GridlineRenderer.h"
#include "../Geometry/RenderTypeConfig.h"
#include "../Utils/Frame.h"
#include "../Utils/FrameRenderer.h"
#include "../../UI/Theme.h"
#include "../../Midi/Utils/TempoTimeSignatureEventHelper.h"
#include <limits>

using namespace PositionConstants;
using namespace Render;

static int gridlineSubdivLevel(Gridline type, double beatInMeasure)
{
    if (type == Gridline::BEAT) return 0;
    if (type == Gridline::HALF_BEAT) return 1;

    double frac = beatInMeasure - std::floor(beatInMeasure + 1e-9);
    if (frac < 1e-9) frac = 0.0;

    for (int level = 1; level <= 5; level++)
    {
        double divisor = 1.0 / (1 << level);
        double mod = std::fmod(frac + 1e-9, divisor);
        if (mod < 2e-9 || std::abs(mod - divisor) < 2e-9)
            return level;
    }
    return 6;
}

GridlineRenderer::GridlineRenderer(juce::ValueTree& state, AssetManager& assetManager)
    : state(state), assetManager(assetManager)
{
}

void GridlineRenderer::populate(DrawCallMap& drawCallMap, const TimeBasedGridlineMap& gridlines,
                                double windowStartTime, double windowEndTime,
                                uint width, uint height,
                                float posEnd,
                                float gridlinePosOffset, float gridZOffset,
                                float farFadeEnd, float farFadeLen, float farFadeCurve)
{
    setFrame(activePart, width, height, posEnd);

    bool isDrums = isDrumLike(activePart);
    const auto* config = currentConfig;   // resolved by setFrame() from the active part
    const auto& fbCoords = *config->fretboardCoords;
    auto perspParams = config->getPerspectiveParams();

    // Strike-reference geometry — same for every gridline at this resolution.
    auto strikeEdge = getColumnEdge(0.0f, fbCoords, PositionConstants::GRIDLINE_WIDTH_SCALE);
    float strikeWidth = strikeEdge.rightX - strikeEdge.leftX;
    float strikeHeight = (perspParams.barNoteHeightRatio > 0.0f)
                       ? (strikeWidth / perspParams.barNoteHeightRatio)
                       : strikeWidth;
    // Elite renders into a wider canvas (boardWidthScale), which would make the full-width
    // gridline proportionally thicker too. Gridlines should stretch WIDER, not thicker, so
    // divide the thickness back down (1.0 for non-widened guitar / 4-lane types).
    strikeHeight /= config->boardWidthScale;

    double windowTimeSpan = windowEndTime - windowStartTime;

    // ------------------------------------------------------------------
    // LOD budget: classify visible gridlines by subdivision level, then
    // fill a fixed budget from coarsest (BEAT) to finest (1/64, tuplet),
    // front-to-back within each level. MEASURE is exempt (always renders).
    // ------------------------------------------------------------------
    static constexpr int NUM_SUBDIV_LEVELS = 7;

    struct BudgetEntry { size_t idx; float normPos; };
    std::array<std::vector<BudgetEntry>, NUM_SUBDIV_LEVELS> buckets;

    for (size_t i = 0; i < gridlines.size(); i++)
    {
        const auto& gl = gridlines[i];
        if (gl.type == Gridline::MEASURE) continue;

        float normPos = (float)((gl.time - windowStartTime) / windowTimeSpan) + gridlinePosOffset;
        if (normPos < HIGHWAY_POS_START || normPos > farFadeEnd) continue;

        int level = gridlineSubdivLevel(gl.type, gl.beatInMeasure);
        level = juce::jlimit(0, NUM_SUBDIV_LEVELS - 1, level);
        buckets[level].push_back({i, normPos});
    }

    for (auto& bucket : buckets)
        std::sort(bucket.begin(), bucket.end(),
                  [](const BudgetEntry& a, const BudgetEntry& b) { return a.normPos < b.normPos; });

    std::vector<bool> shouldRender(gridlines.size(), false);
    int budget = MAX_HIGHWAY_GRIDLINES;
    for (int level = 0; level < NUM_SUBDIV_LEVELS && budget > 0; level++)
    {
        int levelCount = (int)buckets[level].size();
        if (levelCount > budget) break;
        for (const auto& entry : buckets[level])
        {
            shouldRender[entry.idx] = true;
            budget--;
        }
    }

    // ------------------------------------------------------------------
    // Pre-pass: build the label set. Spacing compares NORMALIZED HIGHWAY
    // POSITION (linear in time / scroll speed), not screen Y, so perspective
    // compression at the back of the highway doesn't cull labels.
    //
    // Labels are emitted in a separate post-pass below; the main loop
    // below renders gridlines + protrusions only.
    // ------------------------------------------------------------------
    struct LabelCandidate {
        size_t gridlineIdx;
        int    priority;            // 0=MEASURE, 1=BEAT, 2=HALF_BEAT
        float  widthRatio;
        float  normalizedPosition;
        juce::String text;
    };
    std::vector<LabelCandidate> labelCandidates;
    std::map<size_t, juce::String> labelToRender;  // gridlineIdx -> label text

    if (showMeasureNumbers && !view.bemani)
    {
        for (size_t i = 0; i < gridlines.size(); ++i)
        {
            const auto& gl = gridlines[i];
            if (gl.type != Gridline::MEASURE && !shouldRender[i]) continue;
            if (gl.measureNumber < 0) continue;

            int prio;
            juce::String text;
            if (gl.type == Gridline::MEASURE)
            {
                prio = 0;
                text = juce::String(gl.measureNumber + 1);
            }
            else if (gl.beatInMeasure > 0.0)
            {
                // Priority order: BEAT > HALF_BEAT > STEP, coarsest first.
                if      (gl.type == Gridline::BEAT)      prio = 1;
                else if (gl.type == Gridline::HALF_BEAT) prio = 2;
                else if (gl.type == Gridline::STEP)      prio = 3;
                else continue;
                text = TempoTimeSignatureEventHelper::formatMeasureBeat(
                           gl.measureNumber + 1, gl.beatInMeasure);
            }
            else
            {
                continue;
            }

            float normPos = (float)((gl.time - windowStartTime) / windowTimeSpan) + gridlinePosOffset;
            if (normPos < HIGHWAY_POS_START || normPos > farFadeEnd) continue;

            auto edge = getColumnEdge(normPos, fbCoords, PositionConstants::GRIDLINE_WIDTH_SCALE);
            float curWidth = edge.rightX - edge.leftX;
            float wr = (strikeWidth > 0.0f) ? (curWidth / strikeWidth) : 1.0f;

            labelCandidates.push_back({i, prio, wr, normPos, text});
        }

        // Which labels show is one choice for the whole highway, made from the music, never from
        // what else is on screen or from each line's own gap. A greedy pass anchored on the
        // lowest label re-picked as that label scrolled under the strikeline; deciding per line
        // let a tempo-mapped song, a hair different every bar, label one bar's beats and not
        // the next. The choice is a rung on a ladder that halves and doubles in quarter notes: a
        // 32nd, 16th, 8th, quarter, half... while shorter than the bar, then every bar, 2nd bar,
        // 4th... Quarter notes rather than the time signature's beats, so 8/8, 4/4 and 2/2 label
        // alike. It is the finest rung whose typical spacing in view clears the threshold, and it
        // only moves once past a margin, so a spacing sitting on the threshold does not flip it
        // frame to frame. Labels only ever sit on lines that are drawn, so a rung finer than the
        // grid labels every line there is.
        const float threshold = 1.0f / std::max(1.0f, WRITE_LABEL_TARGET_COUNT);

        auto placed = [](const TimeBasedGridline& gl) {
            return gl.measureNumber >= 0 && gl.qnInBar >= 0.0;
        };
        auto median = [](std::vector<double> v) {
            if (v.empty()) return 0.0;
            std::nth_element(v.begin(), v.begin() + (long)v.size() / 2, v.end());
            return v[v.size() / 2];
        };

        // Typical bar and quarter note lengths in view, in highway units. A quarter is read off
        // any two neighbouring lines in one bar, their time apart over their quarters apart, so
        // it holds whether the grid is beats, half beats or snap steps.
        std::vector<const TimeBasedGridline*> byTime;
        for (const auto& gl : gridlines)
            if (placed(gl)) byTime.push_back(&gl);
        std::sort(byTime.begin(), byTime.end(),
                  [](const TimeBasedGridline* a, const TimeBasedGridline* b) { return a->time < b->time; });
        std::vector<double> barLengths, qnLengths;
        const TimeBasedGridline* lastBar = nullptr;
        for (size_t i = 0; i < byTime.size(); ++i)
        {
            const auto& gl = *byTime[i];
            if (gl.type == Gridline::MEASURE)
            {
                if (lastBar != nullptr && gl.time - lastBar->time > LABEL_SAME_LINE_SECONDS)
                    barLengths.push_back(gl.time - lastBar->time);
                lastBar = &gl;
            }
            if (i == 0) continue;
            const auto& prev = *byTime[i - 1];
            const double qn = gl.qnInBar - prev.qnInBar;
            if (prev.measureNumber == gl.measureNumber && qn > 1.0e-6)
                qnLengths.push_back((gl.time - prev.time) / qn);
        }
        const double barGap = median(barLengths) / windowTimeSpan;
        const double qnGap = median(qnLengths) / windowTimeSpan;

        // A rung of `qn` labels the lines a whole number of them into the bar; a rung of `bars`
        // labels every that-many-th bar line.
        struct LabelStep { double qn; int bars; double spacing; };
        std::vector<LabelStep> ladder;
        // Note rungs double for as long as they stay shorter than a bar, so a long bar (8/4)
        // still steps through every whole note on its way to bar lines alone.
        const double qnPerBar = qnGap <= 0.0 ? 0.0
                              : barGap > 0.0 ? barGap / qnGap
                                             : LABEL_QN_WITHOUT_BAR;
        for (double qn = LABEL_FINEST_QN; qn < qnPerBar - LABEL_ON_RUNG_TOLERANCE; qn *= 2.0)
            ladder.push_back({ qn, 0, qn * qnGap });
        for (int bars = 1; bars <= LABEL_MAX_MEASURE_STRIDE; bars *= 2)
            ladder.push_back({ 0.0, bars, barGap > 0.0 ? bars * barGap : std::numeric_limits<double>::max() });

        auto finestClearing = [&](double t) {
            for (int i = 0; i < (int)ladder.size(); ++i)
                if (ladder[(size_t)i].spacing >= t) return i;
            return (int)ladder.size() - 1;
        };
        // The rung last used, found by what it is: the ladder's length follows the meter.
        int current = -1;
        for (int i = 0; i < (int)ladder.size(); ++i)
            if (ladder[(size_t)i].bars == labelBars
                && std::abs(ladder[(size_t)i].qn - labelQn) < LABEL_ON_RUNG_TOLERANCE)
                current = i;
        if (current < 0 || ladder[(size_t)current].spacing < threshold * (1.0 - LABEL_STEP_MARGIN))
            current = finestClearing(threshold);
        else
            current = std::min(current, finestClearing(threshold * (1.0 + LABEL_STEP_MARGIN)));
        const auto step = ladder[(size_t)current];
        labelQn = step.qn;
        labelBars = step.bars;

        // The gap from a line to the nearest bar line, in highway units.
        std::vector<double> barTimes;
        for (const auto& gl : gridlines)
            if (gl.type == Gridline::MEASURE) barTimes.push_back(gl.time);
        std::sort(barTimes.begin(), barTimes.end());
        auto gapToBar = [&](size_t idx) {
            const double at = gridlines[idx].time;
            double gap = std::numeric_limits<double>::max();
            const auto next = std::lower_bound(barTimes.begin(), barTimes.end(), at);
            if (next != barTimes.end())   gap = std::min(gap, *next - at);
            if (next != barTimes.begin()) gap = std::min(gap, at - *std::prev(next));
            return gap / windowTimeSpan;
        };

        bool anySubMeasureKept = false;
        for (const auto& c : labelCandidates)
        {
            const auto& gl = gridlines[c.gridlineIdx];
            bool keep;
            if (c.priority == 0)
                keep = step.bars == 0 || gl.measureNumber % step.bars == 0;
            else if (step.bars > 0)
                keep = false;
            // A label in an odd bar can land right against the next bar line; it gives way.
            else if (gapToBar(c.gridlineIdx) < step.spacing * LABEL_BAR_CLEARANCE)
                keep = false;
            else
            {
                // Counted from the bar line, so a half-note rung in 4/4 is x.1 and x.3, and in
                // 8/8 x.1 and x.5: the same place in the bar either way.
                const double multiples = gl.qnInBar / step.qn;
                keep = std::abs(multiples - std::round(multiples)) < LABEL_ON_RUNG_TOLERANCE;
            }
            if (!keep) continue;
            labelToRender[c.gridlineIdx] = c.text;
            if (c.priority > 0) anySubMeasureKept = true;
        }

        // Precision parity: if any sub-measure label (BEAT/HALF_BEAT/STEP)
        // survived, MEASURE labels gain a ".1" suffix so the right-side
        // column reads consistently — "474.1" next to "474.2" / "474.3"
        // beats more naturally than a bare "474" that looks like it lost
        // its sub-beat number.
        if (anySubMeasureKept)
        {
            for (const auto& c : labelCandidates)
            {
                if (c.priority != 0) continue;
                auto it = labelToRender.find(c.gridlineIdx);
                if (it != labelToRender.end()) it->second = c.text + ".1";
            }
        }
    }

    for (size_t i = 0; i < gridlines.size(); i++)
    {
        const auto& gridline = gridlines[i];
        Gridline gridlineType = gridline.type;

        if (gridlineType != Gridline::MEASURE && !shouldRender[i])
            continue;

        float normalizedPosition = (float)((gridline.time - windowStartTime) / windowTimeSpan) + gridlinePosOffset;

        if (normalizedPosition < HIGHWAY_POS_START || normalizedPosition > farFadeEnd)
            continue;

        juce::Image* markerImage = assetManager.getGridlineImage(gridlineType);
        if (markerImage == nullptr)
            continue;

        float baseOpacity = 1.0f;
        if (writeMode)
        {
            switch (gridlineType) {
                case Gridline::MEASURE:    baseOpacity = WRITE_MEASURE_OPACITY;   break;
                case Gridline::BEAT:       baseOpacity = WRITE_BEAT_OPACITY;      break;
                case Gridline::HALF_BEAT:  baseOpacity = WRITE_HALF_BEAT_OPACITY; break;
                case Gridline::STEP:       baseOpacity = WRITE_STEP_OPACITY;      break;
            }
        }
        else
        {
            switch (gridlineType) {
                case Gridline::MEASURE:    baseOpacity = MEASURE_OPACITY;   break;
                case Gridline::BEAT:       baseOpacity = BEAT_OPACITY;      break;
                case Gridline::HALF_BEAT:  baseOpacity = HALF_BEAT_OPACITY; break;
                case Gridline::STEP:       baseOpacity = HALF_BEAT_OPACITY; break;
            }
        }
        float fadeOpacity = view.bemani
                          ? 1.0f
                          : calculateFarFade(normalizedPosition, farFadeEnd, farFadeLen, farFadeCurve);

        if (writeMode && (gridlineType == Gridline::MEASURE || gridlineType == Gridline::BEAT))
            fadeOpacity = 1.0f;

        float opacity = baseOpacity * fadeOpacity;

        if (view.bemani)
        {
            // Bemani gridline = horizontal gradient line, no marker image. Push
            // the draw call directly; doesn't fit the Frame model.
            float bemaniOpacity = std::min(1.0f, opacity * bemaniConfig.gridlineBoost);
            uint w = width;
            uint h = height;
            float pe = posEnd;
            Part part = activePart;
            ViewGeometry vg = view;
            float pos = normalizedPosition;
            drawCallMap[(int)DrawOrder::GRID][0].push_back([w, h, pe, part, vg, pos, bemaniOpacity](juce::Graphics& g) {
                auto edge = PositionMath::getFretboardEdge(vg, getRenderType(part), pos, w, h,
                                PositionConstants::HIGHWAY_POS_START, pe);
                float lineH = std::max(1.0f, (float)w * 0.003f);
                float lineY = edge.centerY - lineH * 0.5f + bemaniConfig.gridlineZ;

                juce::ColourGradient grad(
                    juce::Colours::white.withAlpha(bemaniOpacity), (edge.leftX + edge.rightX) * 0.5f, lineY,
                    juce::Colours::white.withAlpha(bemaniOpacity * 0.3f), edge.leftX, lineY, false);
                grad.addColour(0.0, juce::Colours::white.withAlpha(bemaniOpacity * 0.3f));
                grad.addColour(0.5, juce::Colours::white.withAlpha(bemaniOpacity));
                grad.addColour(1.0, juce::Colours::white.withAlpha(bemaniOpacity * 0.3f));
                g.setGradientFill(grad);
                g.fillRect(edge.leftX, lineY, edge.rightX - edge.leftX, lineH);
            });
            continue;
        }

        // Perspective path: single-sprite Frame at the gridline's depth.
        auto edge = getColumnEdge(normalizedPosition, fbCoords, PositionConstants::GRIDLINE_WIDTH_SCALE);
        float curWidth = edge.rightX - edge.leftX;
        float widthRatio = (strikeWidth > 0.0f) ? (curWidth / strikeWidth) : 1.0f;

        // In write mode, swap MEASURE/BEAT to a brighter "write" version of
        // the marker image. The boosted images have their alpha amplified at
        // load time in AssetManager, so we get full opacity through the same
        // perspective sprite path (no parallel rendering code).
        bool writeAnchor = writeMode && (gridlineType == Gridline::MEASURE || gridlineType == Gridline::BEAT);
        if (writeMode && gridlineType == Gridline::MEASURE)
            markerImage = assetManager.getMarkerMeasureWriteImage();
        else if (writeMode && gridlineType == Gridline::BEAT)
            markerImage = assetManager.getMarkerBeatWriteImage();
        if (markerImage == nullptr) markerImage = assetManager.getGridlineImage(gridlineType);

        juce::Point<float> anchor((edge.leftX + edge.rightX) * 0.5f, edge.centerY);
        juce::Point<float> frameScale(widthRatio, widthRatio);

        Frame frame;

        FrameSprite s;
        s.image     = markerImage;
        s.offsetX   = 0.0f;
        s.offsetY   = gridZOffset;
        s.width     = strikeWidth;
        s.height    = strikeHeight;
        // All gridlines render at GRID — above the highway texture, BEHIND
        // the track sidebars / lane lines / strikeline so the rails clip
        // the marker's 12% overhang. View-mode parity for the on-highway
        // line; MEASURE/BEAT distinguish themselves via the side
        // protrusions below, not via on-highway prominence treatments.
        s.drawOrder = (int)DrawOrder::GRID;
        s.drawColumn = 0;
        s.opacity   = opacity;
        frame.sprites.push_back(s);

        drawFrame(frame, anchor, frameScale, drawCallMap);

        // Side-of-highway protrusions: flat white tabs sticking outward from
        // the highway edges at every write-mode MEASURE/BEAT. Drawn as direct
        // fillRect — they're NOT on the highway plane (they protrude past the
        // edges), so the perspective sprite path doesn't apply. Same GRID
        // draw order as the on-highway line: track frame contains the tabs
        // visually where they meet the rim. STEP gets no protrusion — the
        // step grid is the placement grid, kept visually quiet.
        if (writeAnchor)
        {
            RenderType rt = getRenderType(activePart);
            ViewGeometry vg = view;
            float pos = normalizedPosition;
            float zoff = gridZOffset;
            uint w = width, h = height;
            float pe = posEnd;
            float wr = widthRatio;
            float sw = strikeWidth;
            float op = opacity;
            float lengthFrac = (gridlineType == Gridline::MEASURE)
                             ? WRITE_PROTRUSION_MEASURE_LENGTH_FRAC
                             : WRITE_PROTRUSION_BEAT_LENGTH_FRAC;
            float thickFrac  = (gridlineType == Gridline::MEASURE)
                             ? WRITE_PROTRUSION_MEASURE_THICKNESS_FRAC
                             : WRITE_PROTRUSION_BEAT_THICKNESS_FRAC;
            drawCallMap[(int)DrawOrder::GRID][0].push_back([rt, vg, pos, zoff, w, h, pe, wr, sw, op, lengthFrac, thickFrac](juce::Graphics& g) {
                auto fbEdge = PositionMath::getFretboardEdge(vg, rt, pos, w, h,
                                PositionConstants::HIGHWAY_POS_START, pe);
                float thickness = std::max(1.5f, sw * thickFrac * wr);
                float length    = std::max(4.0f, sw * lengthFrac * wr);
                float zNudge = sw * WRITE_PROTRUSION_Z_NUDGE_FRAC * wr;
                float lineY = fbEdge.centerY + zoff * wr + zNudge - thickness * 0.5f;
                g.setColour(juce::Colours::white.withAlpha(op));
                g.fillRect(fbEdge.leftX  - length, lineY, length, thickness);
                g.fillRect(fbEdge.rightX,           lineY, length, thickness);
            });
        }

    }

    // ------------------------------------------------------------------
    // Post-pass: emit kept labels. Each label uses MEASURE-protrusion
    // anchoring so the right-side label column aligns horizontally
    // regardless of the gridline's type. Labels render at full alpha
    // (legibility > matching the gridline's faded opacity).
    // ------------------------------------------------------------------
    for (const auto& c : labelCandidates)
    {
        auto it = labelToRender.find(c.gridlineIdx);
        if (it == labelToRender.end()) continue;

        RenderType rt = getRenderType(activePart);
        ViewGeometry vg = view;
        float pos  = c.normalizedPosition;
        float zoff = gridZOffset;
        uint  w    = width, h_ = height;
        float pe   = posEnd;
        float wr   = c.widthRatio;
        float sw   = strikeWidth;
        juce::String labelText = it->second;

        drawCallMap[(int)DrawOrder::GRID][0].push_back([rt, vg, pos, zoff, w, h_, pe, wr, sw, labelText](juce::Graphics& g) {
            float fontPx = sw * WRITE_MEASURE_LABEL_FONT_FRAC * wr;
            if (fontPx < WRITE_MEASURE_LABEL_MIN_FONT_PX) return;
            auto fbEdge = PositionMath::getFretboardEdge(vg, rt, pos, w, h_,
                            PositionConstants::HIGHWAY_POS_START, pe);
            // Anchor past the MEASURE protrusion tip — keeps the label
            // column horizontally aligned across MEASURE/BEAT/HALF_BEAT.
            float protLen = sw * WRITE_PROTRUSION_MEASURE_LENGTH_FRAC * wr;
            float gap     = sw * WRITE_MEASURE_LABEL_GAP_FRAC * wr;
            float textX = fbEdge.rightX + protLen + gap;
            float textY = fbEdge.centerY + zoff * wr;
            float textBoxW = fontPx * 6.0f;  // generous: fits "999.4.5" comfortably
            float textBoxH = fontPx * 1.2f;
            g.setColour(juce::Colours::white);
            g.setFont(Theme::getUIFont(fontPx));
            g.drawText(labelText,
                       juce::Rectangle<float>(textX, textY - textBoxH * 0.5f, textBoxW, textBoxH),
                       juce::Justification::centredLeft, false);
        });
    }
}
