#include "UtilityStripComponent.h"
#include "../DebugTools/Perf.h"
#include "../Midi/Utils/MidiTypes.h"
#include "../Midi/ChartCoda.h"
#include <algorithm>
#include <iterator>

namespace
{
    // Quarter notes in `seconds` at the tempo in force at `qn`.
    double secondsToQN(const TempoTimeSignatureMap* map, double qn, double seconds)
    {
        double bpm = 120.0;
        if (map != nullptr && !map->empty())
        {
            // Already falls back to 120 itself where the map has no tempo before this point.
            auto state = TempoTimeSignatureEventHelper::getEffectiveStateAtPPQ(*map, PPQ(qn));
            if (state.bpm > 0.0) bpm = state.bpm;
        }
        return seconds * bpm / 60.0;
    }

    double barLengthQN(const TempoTimeSignatureMap* map, double qn)
    {
        if (map == nullptr || map->empty()) return 4.0;
        auto state = TempoTimeSignatureEventHelper::getEffectiveStateAtPPQ(*map, PPQ(qn));
        int num = std::max(1, state.timeSigNumerator);
        int den = std::max(1, state.timeSigDenominator);
        return num * (4.0 / den);
    }

    // Lines are drawn per chunk, not per bar. A bar line every bar is a grey wash at any
    // useful zoom; 4 or 8 bars reads as a ruler. The chunk grows until it has room.
    //
    // It shrinks below a bar too, once there is room for that. Snapping follows whatever is
    // drawn, so this is also what decides the finest position the strip can place a section
    // at: floored at one bar, a section on beat 3 was simply not expressible.
    constexpr float CHUNK_MIN_GAP_PX = 26.0f;

    // One beat, which is what a bar is `num` of. Only equal to a quarter of a bar in 4/4.
    double beatLengthQN(const TempoTimeSignatureMap* map, double qn)
    {
        if (map == nullptr || map->empty()) return 1.0;
        auto state = TempoTimeSignatureEventHelper::getEffectiveStateAtPPQ(*map, PPQ(qn));
        return 4.0 / (double)std::max(1, state.timeSigDenominator);
    }

    MouseButton buttonOf(const juce::MouseEvent& e)
    {
        if (e.mods.isRightButtonDown())  return MouseButton::Right;
        if (e.mods.isMiddleButtonDown()) return MouseButton::Middle;
        return MouseButton::Left;
    }

    ModifierFlags modsOf(const juce::MouseEvent& e)
    {
        auto f = ModifierFlags::None;
        if (e.mods.isShiftDown()) f = f | ModifierFlags::Shift;
        if (e.mods.isCtrlDown())  f = f | ModifierFlags::Ctrl;
        if (e.mods.isAltDown())   f = f | ModifierFlags::Alt;
        return f;
    }

    // Column for a note, or -1 for anything that is not a playable gem at this skill.
    // The mappers signal that with uint(-1), which is private to InstrumentMapper.
    // 2x kicks are always resolved so the map has a column for them.
    int noteColumn(uint pitch, Part part, SkillLevel skill)
    {
        uint col;
        if (getRenderType(part) == RenderType::ELITE_DRUMS)
            col = InstrumentMapper::getEliteDrumColumn(pitch, skill, true);
        else if (isDrumLike(part))
            col = InstrumentMapper::getDrumColumn(pitch, skill, true);
        else
            col = InstrumentMapper::getGuitarColumn(pitch, skill);

        return col == (uint)-1 ? -1 : (int)col;
    }

    // Whether a 4-lane drum note is drawn as a cymbal, which is what decides its colour.
    // Yellow, blue and green are cymbals by DEFAULT: a tom marker (110/111/112) spanning the
    // note is what makes it a tom. So a map that always used the pad colour was showing the
    // tom colour for the notes that are most often cymbals.
    //
    // Elite is not asked: there the lane itself is a cymbal or a drum, and getLaneColour
    // already knows. Guitar has no cymbals at all.
    //
    // The marker spans are gathered once per source per paint, not searched per note: asking
    // the whole project for markers for every visible note was what cost the map 100ms a frame
    // zoomed out.
    struct TomSpan { PPQ start, end; };
    using TomSpans = std::array<std::vector<TomSpan>, DRUM_TOM_MARKER_COUNT>;   // yellow, blue, green

    bool hasCymbals(const UtilityStripComponent::NoteSource& src)
    {
        return src.notes != nullptr && isDrumLike(src.part)
            && getRenderType(src.part) != RenderType::ELITE_DRUMS;
    }

    TomSpans gatherTomSpans(const UtilityStripComponent::NoteSource& src)
    {
        TomSpans spans;
        if (!hasCymbals(src)) return spans;

        using Drums = MidiPitchDefinitions::Drums;
        for (const auto& m : *src.notes)
        {
            if      (m.pitch == (uint)Drums::TOM_YELLOW) spans[0].push_back({ m.startPPQ, m.endPPQ });
            else if (m.pitch == (uint)Drums::TOM_BLUE)   spans[1].push_back({ m.startPPQ, m.endPPQ });
            else if (m.pitch == (uint)Drums::TOM_GREEN)  spans[2].push_back({ m.startPPQ, m.endPPQ });
        }
        return spans;
    }

    bool isCymbalNote(const UtilityStripComponent::NoteSource& src, const TomSpans& toms,
                      int column, PPQ at)
    {
        if (!hasCymbals(src)) return false;
        // Kick and snare are never cymbals.
        if (column < DRUM_FIRST_CYMBAL_COLUMN || column > DRUM_LAST_CYMBAL_COLUMN) return false;

        // Spans come from time-sorted notes, so the one that could cover `at` is the last to
        // start at or before it.
        const auto& spans = toms[(size_t)(column - DRUM_FIRST_CYMBAL_COLUMN)];
        auto after = std::upper_bound(spans.begin(), spans.end(), at,
                                      [](PPQ t, const TomSpan& s) { return t < s.start; });
        return after == spans.begin() || !(at < std::prev(after)->end);
    }

    // Columns the part actually has, left to right. Gem column indices are neither
    // contiguous nor in reading order (4-lane skips 5 and puts the 2x kick at 6), so the
    // map needs an explicit order rather than a count. Kicks lead, loudest on the left.
    const std::vector<int>& displayColumns(Part part)
    {
        static const std::vector<int> guitar { 0, 1, 2, 3, 4, 5 };                  // open GRYBO
        static const std::vector<int> drums  { DRUM_KICK_2X_COLUMN, 0, 1, 2, 3, 4 }; // 2x 1x R Y B G
        static const std::vector<int> elite  { ELITE_KICK_2X_COLUMN, 0, 1, 2, 3,
                                               4, 5, 6, 7, 8 };

        if (getRenderType(part) == RenderType::ELITE_DRUMS) return elite;
        if (isDrumLike(part)) return drums;
        return guitar;
    }
}

// The one place that decides what a legal view is. Clamped to the project and to nothing
// narrower: a chart is a region the window may sit inside, never a cage it sits in.
double UtilityStripComponent::barQN() const { return barLengthQN(tempoMap, 0.0); }

double UtilityStripComponent::minSpanQN() const { return MIN_ZOOM_BARS * barQN(); }

std::vector<double> UtilityStripComponent::zoomSpans() const
{
    return StripViewMath::zoomSpansQN(projectEndQN(), barQN(), MIN_ZOOM_BARS);
}

void UtilityStripComponent::setView(double startQN, double spanQN)
{
    auto v = StripViewMath::clamp(startQN, spanQN, projectEndQN(), minSpanQN());
    if (v.startQN == viewStartQN && v.spanQN == viewSpanQN) return;

    viewStartQN = v.startQN;
    viewSpanQN = v.spanQN;
    repaint();
}

void UtilityStripComponent::stepSpanAbout(double anchor, int direction)
{
    double span = StripViewMath::nextSpanQN(zoomSpans(), viewSpanQN, direction);
    auto v = StripViewMath::spanAbout({ viewStartQN, viewSpanQN }, anchor, span,
                                      projectEndQN(), minSpanQN());

    setView(v.startQN, v.spanQN);
}

void UtilityStripComponent::fitChart()
{
    const auto* song = nearestSong(playheadPPQ.toDouble());
    if (song == nullptr) { fitProject(); return; }

    setView(song->startQN, song->endQN - song->startQN);
}

void UtilityStripComponent::fitProject()
{
    setView(0.0, projectEndQN());
}

// Seeks rather than scrolls: a chart is a place on the timeline, so going to the next one is
// moving the cursor there and letting follow and the view do what they always do.
void UtilityStripComponent::gotoAdjacentChart(int direction)
{
    if (!hasSongs()) return;

    double now = playheadPPQ.toDouble();
    const auto& list = songs->getSongs();
    const SongList::Song* target = nullptr;

    if (direction > 0)
    {
        for (const auto& song : list)
            if (GridMath::after(song.startQN, now)) { target = &song; break; }
    }
    else
    {
        // Landing on the current chart's own start counts once, the way stepping back
        // through sections does, so the first press parks you at the top of the chart you
        // are in rather than skipping over it.
        //
        // The grace is what makes the second press work during playback: the transport has
        // carried the cursor off that start by the time you press again, so without it every
        // press finds the same chart still behind you and drops you back on its start.
        double from = now;
        if (const auto* current = songAt(now))
        {
            double start = current->startQN;
            if (now - start <= secondsToQN(tempoMap, now, BACKSTEP_GRACE_S)) from = start;
        }

        for (const auto& song : list)
            if (GridMath::before(song.startQN, from)) target = &song;
    }

    if (target == nullptr) return;

    if (onSeekTo) onSeekTo(clampSeek(target->startQN));
    centreViewOn(target->startQN);
}

// Answers whether the view actually moved, which is what says a scroll counted as one.
bool UtilityStripComponent::scrollViewBy(double deltaQN)
{
    double before = viewStartQN;
    setView(viewStartQN + deltaQN, viewSpanQN);
    return viewStartQN != before;
}

void UtilityStripComponent::centreViewOn(double qn)
{
    setView(qn - viewSpanQN * FOLLOW_POSITION, viewSpanQN);
}

void UtilityStripComponent::zoomAbout(int y, int direction)
{
    // The point under the pointer is the one held still, in both directions: zooming is
    // looking, so it moves the view and never the playhead. During playback the pointer is
    // aimed at a moment that is sliding past, so the playhead is the only sensible anchor.
    double anchor = playing ? FOLLOW_POSITION
                            : (trackTop() + trackHeight() - y) / (double)trackHeight();

    if (playing)
    {
        double span = StripViewMath::nextSpanQN(zoomSpans(), viewSpanQN, direction);
        setView(playheadPPQ.toDouble() - anchor * span, span);
        return;
    }

    stepSpanAbout(anchor, direction);
}

UtilityStripComponent::View UtilityStripComponent::visibleRange() const
{
    return { viewStartQN, viewStartQN + viewSpanQN };
}

// Numbers only appear where they mean something: section starts, and wherever the cursor
// is. Numbering every chunk was the obnoxious version.
juce::String UtilityStripComponent::positionLabel(double qn) const
{
    int measure = measureAtQN(qn);
    if (tempoMap == nullptr) return juce::String(measure);

    auto mb = TempoTimeSignatureEventHelper::pPqToMeasureBeat(PPQ(qn), *tempoMap);

    // A downbeat is just the bar. The shared formatter appends ".1" to every one of them,
    // which is noise on a bar line and is its own long-standing wart rather than something
    // worth inheriting here.
    if (std::abs(mb.beatInMeasure - 1.0) < TempoTimeSignatureEventHelper::beatTick)
        return juce::String(measure);

    // The strip's own measure rather than the formatter's, so the beat is appended to the
    // same bar number the rest of the strip counts by and the two can never disagree.
    return TempoTimeSignatureEventHelper::formatMeasureBeat(measure, mb.beatInMeasure);
}

juce::Range<int> UtilityStripComponent::numberRowAt(float y) const
{
    int top = (int)y - m.measureDrop;
    return { top - m.labelMinGap, top + m.measureRowH + m.labelMinGap };
}

bool UtilityStripComponent::claimNumberRow(juce::Range<int> row) const
{
    for (const auto& taken : numberRows)
        if (row.getEnd() > taken.getStart() && taken.getEnd() > row.getStart()) return false;

    numberRows.push_back(row);
    return true;
}

bool UtilityStripComponent::claimNumber(float y, double qn) const
{
    if (!claimNumberRow(numberRowAt(y))) return false;

    numberDraws.push_back({ y, qn });
    return true;
}

// Most specific first, so the general ones give way. The playhead claims a row without
// asking for a number: it draws its own tab, and what matters here is that nothing else
// lands under it.
void UtilityStripComponent::resolveMeasureNumbers(const View& v) const
{
    numberDraws.clear();
    numberRows.clear();
    framePlates = labelPlates(v);

    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    auto inTrack = [&](float y) { return y >= top && y <= bottom; };

    // The zoom buttons sit over the right edge where the numbers go, so their row is taken
    // before any number can claim it.
    auto zoom = zoomBounds();
    claimNumberRow({ zoom.getY() - m.labelMinGap, zoom.getBottom() + m.labelMinGap });


    // Zoomed out, the song name tabs run the full width, over where the numbers go.
    if (songs != nullptr && songOverview())
    {
        const auto& list = songs->getSongs();
        const auto blocks = songChunkBounds(v);
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto tab = songNamePlate(blocks[i].withTrimmedBottom(sectionNameLift()), list[i].name);
            if (!tab.isEmpty())
                claimNumberRow({ tab.getY() - m.labelMinGap, tab.getBottom() + m.labelMinGap });
        }
    }

    float py = (float)yForQN(playheadPPQ.toDouble(), v);
    if (inTrack(py))
    {
        int tabTop = (int)py - m.playheadTabH - 3;
        claimNumberRow({ tabTop - m.labelMinGap, tabTop + m.playheadTabH + m.labelMinGap });
    }

    // The bar under the cursor, on the same guards drawHover draws its line by: where that
    // line is suppressed there is no cursor number to place either.
    if (hoverY >= 0 && hoverSection < 0)
    {
        double barQN = snappedBarQN(hoverY, v);
        float y = (float)yForQN(barQN, v);
        if (inTrack(y)) claimNumber(y, barQN);
    }

    // Only the cursor and the playhead carry a bar number. A number on every section start and
    // grid line read as a second playhead and crowded the names it sat beside.
}

void UtilityStripComponent::drawMeasureNumbers(juce::Graphics& g) const
{
    for (const auto& n : numberDraws)
        drawMeasureNumber(g, n.y, n.qn);
}

// The bar under the cursor, the one number on the map besides the playhead's tab. On a plate so
// it reads over the notes wherever it lands; above its line, like every other label here,
// because time runs upward and a number below its line reads as the bar before.
void UtilityStripComponent::drawMeasureNumber(juce::Graphics& g, float y, double qn) const
{
    g.setFont(m.measureBold);
    auto text = positionLabel(qn);
    int tw = g.getCurrentFont().getStringWidth(text) + CURSOR_NUMBER_PAD_X;
    int tx = getWidth() - tw - CURSOR_NUMBER_INSET_R;
    int ty = (int)y - m.measureDrop;

    g.setColour(UtilityColours::background.withAlpha(CURSOR_NUMBER_PLATE_ALPHA));
    g.fillRect(tx, ty, tw, CURSOR_NUMBER_H);
    g.setColour(UtilityColours::uiText);
    g.drawText(text, tx, ty, tw, CURSOR_NUMBER_H, juce::Justification::centred, false);
}

int UtilityStripComponent::measureAtQN(double qn) const
{
    return tempoMap ? TempoTimeSignatureEventHelper::pPqToMeasureNumber(PPQ(qn), *tempoMap)
                    : (int)(qn / 4.0) + 1;
}

// Where the 4/8/16 chunk grouping restarts: the last structural edge at or before `qn`. A
// section start is one, and so is a chart's own start and end. Counting bars across the gap
// between two charts puts the groupings on beats that mean nothing in either of them, and a
// chart that does not begin on a section start would inherit the one before it otherwise.
int UtilityStripComponent::groupAnchorMeasure(double qn) const
{
    double anchor = -1.0;

    if (sections != nullptr)
        if (const auto* s = sections->sectionAt(PPQ(qn)))
            anchor = s->position.toDouble();

    if (songs != nullptr)
        for (const auto& song : songs->getSongs())
        {
            if (song.startQN <= qn) anchor = std::max(anchor, song.startQN);
            if (song.endQN <= qn)   anchor = std::max(anchor, song.endQN);
        }

    return anchor >= 0.0 ? measureAtQN(anchor) : 1;
}

// Bar lines are walked rather than divided. Bar length is not constant (Embedded has a 6/4
// bar at QN 136), so qn/barLength drifts after any time signature change and lands off the
// downbeat. Everything that snaps on the strip goes through here, so it always hits beat 1.
double UtilityStripComponent::barLineAtOrBefore(double qn) const
{
    double cur = 0.0;
    for (int guard = 0; guard < MAX_BARS_WALKED; ++guard)
    {
        double len = std::max(0.25, barLengthQN(tempoMap, cur));
        if (cur + len > qn) return cur;
        cur += len;
    }
    return cur;
}

// How many bars a drawn grid line is worth at this zoom. Snapping and the ruler read the
// same number, so you can only ever land on a line you can see.
double UtilityStripComponent::visibleChunk(const View& v) const
{
    double pxPerQN = trackHeight() / std::max(1.0e-6, v.endQN - v.startQN);

    return StripViewMath::gridStepQN(barLengthQN(tempoMap, v.startQN),
                                     beatLengthQN(tempoMap, v.startQN),
                                     pxPerQN, CHUNK_MIN_GAP_PX);
}

// Walked from zero like every other grid question here, because chunk lines are counted in
// measures from the section they are in, not in QN from the origin.
double UtilityStripComponent::chunkLineAtOrBefore(double qn, const View& v) const
{
    double step = visibleChunk(v);
    double barLen = std::max(0.25, barLengthQN(tempoMap, qn));

    // Below a bar the answer is inside the bar `qn` falls in, so there is nothing to walk:
    // beats are counted from that bar's own start, which keeps them right across a meter
    // change instead of drifting from the origin.
    if (GridMath::before(step, barLen))
    {
        double barStart = barLineAtOrBefore(qn);
        double past = std::floor((qn - barStart) / step + 1.0e-9);

        return barStart + std::max(0.0, past) * step;
    }

    int chunk = std::max(1, (int)std::lround(step / barLen));
    double cur = 0.0;
    double best = 0.0;

    for (int guard = 0; guard < MAX_BARS_WALKED && cur <= qn; ++guard)
    {
        if ((measureAtQN(cur) - groupAnchorMeasure(cur)) % chunk == 0) best = cur;
        cur += std::max(0.25, barLengthQN(tempoMap, cur));
    }
    return best;
}

// The chunk you are in, not the nearest one. Rounding to nearest puts the indicator above
// the cursor for the top half of every chunk, which reads as pointing at the wrong thing
// and is worst at the bottom edge where it collides with the pinned label.
//
// Snapping is to the drawn chunk grid rather than to every bar: the chunk doubles each
// time the visible span does, so the strip holds roughly the same number of snap points
// at any zoom instead of thousands of bar lines a pixel apart. Section starts always snap
// whatever the chunk, since they are the thing you are usually aiming for.
// The line the pointer lands on: the latest one drawn at or before it. Grid lines where the grid
// shows, then section starts where their lines do, and chart starts always.
double UtilityStripComponent::snappedBarQN(int y, const View& v) const
{
    double qn = std::max(0.0, qnForY(y, v));

    // A grid line counts only where it is drawn: in a section too short for the grid, the
    // pointer lands on the section's own start instead.
    double snapped = 0.0;
    if (gridShown())
    {
        const double line = chunkLineAtOrBefore(qn, v);
        if (gridRoomAt(line, (float)yForQN(line, v), v)) snapped = line;
    }

    if (sections != nullptr && sectionLinesShown())
        if (const auto* s = sections->sectionAt(PPQ(qn)))
            snapped = std::max(snapped, s->position.toDouble());

    if (songs != nullptr)
        for (const auto& song : songs->getSongs())
            if (!GridMath::after(song.startQN, qn)) snapped = std::max(snapped, song.startQN);

    return snapped;
}

void UtilityStripComponent::drawHover(juce::Graphics& g, const View& v) const
{
    if (hoverY < 0) return;

    // Over a section's name, that section's own line stands in for this one: one line lit at a
    // time, never the bar under the pointer and a section somewhere else together.
    if (hoverSection >= 0) return;

    double barQN = snappedBarQN(hoverY, v);
    float y = (float)yForQN(barQN, v);
    if (y < (float)trackTop() || y > (float)(trackTop() + trackHeight())) return;

    const float w = (float)getWidth();
    g.setColour(UtilityColours::hoverLine);
    g.fillRect(0.0f, y, w, 1.5f);
}

// A grid line only where its section has room for it: a section too short to hold a few lines
// gets none, and no line sits close enough to a section's own lines to crowd them. Outside any
// section the grid draws as it is.
bool UtilityStripComponent::gridRoomAt(double qn, float y, const View& v) const
{
    if (sections == nullptr) return true;
    const auto* s = sections->sectionAt(PPQ(qn));
    if (s == nullptr) return true;

    const auto index = (size_t)(s - sections->getSections().data());
    const float startY = (float)yForQN(s->position.toDouble(), v);
    const float endY = (float)yForQN(sectionEndQN(index, v), v);
    if (startY - endY < GRID_MIN_SECTION_PX * m.scale) return false;

    // Time runs up: the section's name sits just above its start line, so the clearance on
    // that side is the name's own height, not only a gap.
    const float clearance = GRID_SECTION_CLEARANCE_PX * m.scale;
    return startY - y >= (float)(m.sectionPlateH + m.labelLineGap) + clearance && y - endY >= clearance;
}

void UtilityStripComponent::drawChunkLines(juce::Graphics& g, const View& v) const
{
    double step = visibleChunk(v);

    const float w = (float)getWidth();
    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();

    for (double qn = barLineAtOrBefore(std::max(0.0, v.startQN)); qn <= v.endQN;
         qn += std::max(0.25, barLengthQN(tempoMap, qn)))
    {
        float y = (float)yForQN(qn, v);

        int measure = tempoMap ? TempoTimeSignatureEventHelper::pPqToMeasureNumber(PPQ(qn), *tempoMap)
                               : (int)(qn / 4.0) + 1;

        // Counted from the section that contains this bar, so the 4/8/16 groupings land on
        // musical boundaries instead of wherever bar 1 happened to put them.
        int barsIn = measure - groupAnchorMeasure(qn);

        double barLen = std::max(0.25, barLengthQN(tempoMap, qn));
        bool subBar = GridMath::before(step, barLen);
        int chunk = std::max(1, (int)std::lround(step / barLen));

        // Subdivisions go down first and dimmer, so the bar they belong to still reads as the
        // stronger line. Without that separation the eye loses where the bars are entirely.
        if (subBar)
        {
            g.setColour(UtilityColours::gridBeat);
            for (double sub = qn + step; GridMath::before(sub, qn + barLen); sub += step)
            {
                float sy = (float)yForQN(sub, v);
                if (sy < top || sy > bottom || !gridRoomAt(sub, sy, v)) continue;

                g.fillRect(0.0f, sy, w, 1.0f);
            }
        }
        else if (barsIn % chunk != 0) continue;

        if (y < top || y > bottom || !gridRoomAt(qn, y, v)) continue;

        // Every fourth chunk is heavier, so the eye can count groups without reading numbers.
        // Below a bar the bar itself is that grouping, so every fourth bar takes the weight.
        // No numbers: the cursor says which bar you are pointing at.
        int group = subBar ? barsIn : barsIn / chunk;
        bool major = group % 4 == 0;

        g.setColour(major ? UtilityColours::gridBarMajor : UtilityColours::gridBar);
        g.fillRect(0.0f, y, w, major ? 2.0f : 1.0f);
    }
}

void UtilityStripComponent::drawNotes(juce::Graphics& g, const View& v, float strength) const
{
    if (noteSources.empty()) return;

    const float top = (float)trackTop();
    const float bottom = top + trackHeight();
    const float markH = 3.0f;
    const float inset = 3.0f;
    const float sourceW = (getWidth() - inset * 2.0f) / (float)noteSources.size();

    // Culled to the clip before the colour lookup, so a partial repaint only pays for the notes
    // inside it.
    const auto clip = g.getClipBounds().toFloat();
    const float clipTop = std::max(top, clip.getY() - markH);
    const float clipBottom = std::min(bottom, clip.getBottom() + markH);

    for (size_t s = 0; s < noteSources.size(); ++s)
    {
        const auto& src = noteSources[s];
        if (src.notes == nullptr) continue;

        const auto& columns = displayColumns(src.part);
        // The part's own colours. Guitar-likes share the 5-fret column LAYOUT, which is what
        // displayColumns is for, but they no longer share a palette.
        Part colourPart = src.part;

        const float x0 = inset + s * sourceW;
        const float laneW = sourceW / (float)columns.size();

        if (s > 0)
        {
            g.setColour(UtilityColours::chunkLine.withMultipliedAlpha(strength));
            g.fillRect(x0, top, 1.0f, bottom - top);
        }

        const auto toms = gatherTomSpans(src);

        // At Coarse the notes are texture under the structure, so they step back. The chart you
        // are in is marked by its lit ground, not by its notes.
        const bool coarse = zoomLevel() == ZoomLevel::Coarse;
        const float fade = (coarse ? COARSE_NOTE_FADE : 1.0f) * strength;

        // Each lane's colour per kind, worked out once rather than per note.
        std::array<std::array<std::optional<juce::Colour>, 2>, MAX_MAP_LANES> colours;
        auto colourFor = [&](int lane, int col, bool cymbal)
        {
            auto& slot = colours[(size_t)lane][cymbal ? 1 : 0];
            if (!slot)
                // Muted hard: the map is a glance reference for "oh right, that part", not a
                // surface you reach for. Full lane colour reads as interactive. No gem here,
                // only MIDI, so it resolves the tom markers itself and says which kind it means.
                slot = assetManager != nullptr
                     ? assetManager->getGlanceColour((uint)col, colourPart,
                                                     cymbal ? AssetManager::LaneKind::Cymbal
                                                            : AssetManager::LaneKind::Pad)
                           .withMultipliedSaturation(NOTE_MAP_SATURATION)
                           .withAlpha(NOTE_MAP_ALPHA)
                     : UtilityColours::noteMark.withAlpha(NOTE_MAP_ALPHA);
            return *slot;
        };

        /*
            Zoomed out, marks in a lane touch and overlap into solid bars, so each run of
            touching marks is drawn as one rect rather than mark by mark. Up close nothing
            touches and every run is a single mark, the same picture as before. Draws now grow
            with the gaps on screen, not with the notes.
        */
        struct Run { float lo = 0.0f, hi = -1.0f; int col = 0; };
        std::array<std::array<Run, 2>, MAX_MAP_LANES> runs {};
        auto flush = [&](int lane, int kind)
        {
            auto& run = runs[(size_t)lane][(size_t)kind];
            if (run.hi < run.lo) return;
            g.setColour(colourFor(lane, run.col, kind == 1).withMultipliedAlpha(fade));
            g.fillRect(x0 + lane * laneW + NOTE_MAP_LANE_INSET, run.lo - markH * 0.5f,
                       std::max(NOTE_MAP_LANE_GAP, laneW - NOTE_MAP_LANE_GAP),
                       run.hi - run.lo + markH);
            run.hi = run.lo - 1.0f;
        };

        // Time-sorted, so the view is found by search and the walk stops at its far end rather
        // than visiting the whole project every frame.
        const auto& notes = *src.notes;
        auto first = std::partition_point(notes.begin(), notes.end(), [&](const auto& n)
                                          { return n.startPPQ.toDouble() < v.startQN; });

        for (auto it = first; it != notes.end(); ++it)
        {
            const auto& n = *it;
            double qn = n.startPPQ.toDouble();
            if (qn > v.endQN) break;

            int col = noteColumn(n.pitch, src.part, src.skill);
            if (col < 0) continue;

            auto slot = std::find(columns.begin(), columns.end(), col);
            if (slot == columns.end()) continue;
            int lane = (int)std::distance(columns.begin(), slot);
            if (lane >= MAX_MAP_LANES) continue;

            float y = (float)yForQN(qn, v);
            if (y < clipTop || y > clipBottom) continue;

            const int kind = isCymbalNote(src, toms, col, n.startPPQ) ? 1 : 0;
            auto& run = runs[(size_t)lane][(size_t)kind];

            // Touching the run, so it grows; otherwise the run is drawn and this starts the next.
            if (run.hi >= run.lo && y >= run.lo - markH && y <= run.hi + markH)
            {
                run.lo = std::min(run.lo, y);
                run.hi = std::max(run.hi, y);
                continue;
            }

            flush(lane, kind);
            run = { y, y, col };
        }

        for (int lane = 0; lane < MAX_MAP_LANES; ++lane)
            for (int kind = 0; kind < 2; ++kind)
                flush(lane, kind);
    }
}

juce::Rectangle<int> UtilityStripComponent::sectionHeaderBounds(size_t index, const View& v) const
{
    if (sections == nullptr || index >= sections->getSections().size()) return {};
    const auto& list = sections->getSections();
    const auto& s = list[index];
    float y = (float)yForQN(s.position.toDouble(), v);

    // Capped at the strip's edge, so a long name is trimmed rather than running off it. The
    // plate is the hit test too, so what you can click stays what you can see.
    int plateW = std::min(getWidth() - m.labelInsetX * 2,
                          plateTextWidth(s.name) + m.labelTextPad);
    int top = (int)y - m.sectionPlateH - m.labelLineGap;

    // The section you are currently inside pins to the bottom once its own line has
    // scrolled past, so its name is always readable and still clickable. The next section
    // pushes it off from above rather than overlapping it, which is what lets it leave
    // exactly when you cross into that section.
    if (index == (size_t)stickyIndex(v))
    {
        float bottom = (float)labelFloor();
        float pinned = bottom - m.sectionPlateH - m.labelLineGap;

        if (index + 1 < list.size())
        {
            // Clear of the next section's plate, not just of its line. That plate ends 2px
            // above the line, so pinning to the line leaves the two exactly touching, the
            // collision pass counts that as an overlap, and one of them is dropped: the next
            // name blinks out and only comes back once this one has scrolled away. The name
            // you are scrolling towards is the one that must survive.
            float nextY = (float)yForQN(list[index + 1].position.toDouble(), v);
            pinned = std::max(pinned, nextY - (float)m.labelLineGap + (float)m.labelMinGap);
        }
        top = std::min(top, (int)pinned);
    }

    return { m.labelInsetX, top, plateW, m.sectionPlateH };
}

// Where the charted MIDI stops: the last note end on any mapped part, the end of the last
// clip, or an explicit [end] / [music_end] marker, whichever is later. 0 when none known.
double UtilityStripComponent::contentEndQN() const
{
    double end = sections != nullptr ? sections->getEndPPQ().toDouble() : 0.0;

    if (clipSpans != nullptr && !clipSpans->empty())
        end = std::max(end, clipSpans->back().endQN);

    // Last note rather than the whole sweep: this runs per paint and per mouse move, and
    // cached notes are in time order, so the tail of each part is one lookup.
    for (const auto& src : noteSources)
        if (src.notes != nullptr && !src.notes->empty())
            end = std::max(end, src.notes->back().endPPQ.toDouble());

    return end;
}

// End of the MIDI clip `qn` falls in, or 0 when there are no clips or it sits in a gap
// between them. Spans arrive merged and in order, so the first one that covers it wins.
double UtilityStripComponent::clipEndAt(double qn) const
{
    if (clipSpans == nullptr) return 0.0;

    for (const auto& span : *clipSpans)
    {
        if (span.startQN > qn) break;
        if (qn < span.endQN) return span.endQN;
    }
    return 0.0;
}

// The project, not the chart. Seeking is free to cross between charts now, so the only thing
// left to hold a position inside is the timeline itself.
double UtilityStripComponent::clampSeek(double qn) const
{
    double last = std::max(0.0, projectEndQN() - GridMath::TICK);
    return juce::jlimit(0.0, last, qn);
}

// Where section `i` stops. Normally the next section, but the end of its own clip cuts it
// short: with several charts on one timeline, the last section of one would otherwise run
// across the gap and into the start of the next. The final section of all falls back to
// the end of the MIDI, so it stops somewhere rather than owning the rest of the timeline.
double UtilityStripComponent::sectionEndQN(size_t i, const View& v) const
{
    const auto& list = sections->getSections();
    double qn = list[i].position.toDouble();
    bool last = i + 1 >= list.size();

    // Nothing after it, so it runs to wherever the MIDI itself stops.
    double stop = last ? std::max(contentEndQN(), v.endQN) : list[i + 1].position.toDouble();

    // Its own song's end cuts it short: the gap to the next chart is not part of any
    // section. The song rather than the merged clip spans, because those merge across every
    // track, and a guitar item reaching over a gap would hide it.
    const auto* song = songAt(qn);
    double clipEnd = song != nullptr ? song->endQN : clipEndAt(qn);
    if (clipEnd > qn) stop = std::min(stop, clipEnd);

    double marker = sections->endMarkerBetween(PPQ(qn), PPQ(stop)).toDouble();
    if (marker > qn) stop = std::min(stop, marker);

    return stop;
}

// Section containing the bottom of the view, ie the one the strip is currently inside.
int UtilityStripComponent::stickyIndex(const View& v) const
{
    if (sections == nullptr) return -1;
    const auto& list = sections->getSections();

    // Inside a section's own span, not merely after its line: past the end of a clip there
    // is nothing to be inside, so nothing pins until the next chart starts.
    for (int i = 0; i < (int)list.size(); ++i)
        if (list[(size_t)i].position <= PPQ(v.startQN) && v.startQN < sectionEndQN((size_t)i, v))
            return i;

    return -1;
}

juce::Rectangle<int> UtilityStripComponent::sectionRowBounds(size_t index, const View& v) const
{
    // Only names that made it onto the map: one that gave way has no row to hit, or hovering
    // where it would have been lit a section the pointer was not on.
    juce::ignoreUnused(v);
    if (index >= framePlates.size()) return {};
    auto plate = framePlates[index];
    if (plate.isEmpty()) return {};
    // Full width: the whole band at a section's line is that section, so you do not have to
    // hit a short name to act on it.
    return { 0, plate.getY(), getWidth(), plate.getHeight() + 3 };
}

int UtilityStripComponent::sectionHeaderAt(juce::Point<int> p) const
{
    // Only where names are drawn. Hidden names still had rows to hit, so the pointer lit a
    // section somewhere other than the line it had snapped to: two lines lit at once.
    if (sections == nullptr || !sectionNamesShown()) return -1;
    auto v = visibleRange();
    const auto& list = sections->getSections();

    // No range check: the pinned section's line sits outside the view while its label is
    // still on screen, and skipping it would make that label unclickable.
    for (size_t i = 0; i < list.size(); ++i)
        if (sectionRowBounds(i, v).contains(p)) return (int)i;
    return -1;
}

// Where each section's name plate goes, empty for the ones that do not get one. Where sections
// are too close for every name, a plate that would collide with one already kept is dropped,
// in priority order, and its line stays. Hit testing reads the same list, so a dropped name
// cannot be clicked where it is not drawn.
std::vector<juce::Rectangle<int>> UtilityStripComponent::labelPlates(const View& v) const
{
    std::vector<juce::Rectangle<int>> plates;
    if (sections == nullptr) return plates;

    const auto& list = sections->getSections();
    plates.assign(list.size(), juce::Rectangle<int>());

    const int bottom = labelFloor();

    auto clear = [&](const juce::Rectangle<int>& plate)
    {
        for (const auto& kept : plates)
            if (!kept.isEmpty()
                && plate.getBottom() + m.labelMinGap > kept.getY()
                && kept.getBottom() + m.labelMinGap > plate.getY())
                return false;
        return true;
    };

    auto place = [&](int i, bool claim)
    {
        if (i < 0 || i >= (int)list.size() || !plates[(size_t)i].isEmpty()) return;

        // Has to fit, not merely start inside. Testing the top let a plate whose line sits
        // just below the view begin a pixel above the bottom and then hang its whole height
        // into the footer.
        auto plate = sectionHeaderBounds((size_t)i, v);
        if (plate.isEmpty() || plate.getBottom() > bottom) return;
        if (!claim && !clear(plate)) return;

        // A name at the buttons' height stops short of them rather than running under.
        const auto buttons = zoomBounds();
        if (plate.getBottom() > buttons.getY() && plate.getY() < buttons.getBottom())
            plate.setRight(std::min(plate.getRight(), buttons.getX() - m.labelInsetX));

        plates[(size_t)i] = plate;
    };

    // Which names have room is settled over the whole project at this zoom, first come first
    // served from its start, so scrolling never changes it. Settling it over what was on
    // screen re-picked every time a name left the bottom, and in playback, with the view
    // moving every frame, names near each other flickered in and out.
    const double pxPerQN = trackHeight() / std::max(1.0e-6, v.endQN - v.startQN);
    const double room = (double)(m.sectionPlateH + m.labelMinGap);
    std::vector<bool> hasRoom(list.size(), false);
    double lastNamedQN = -std::numeric_limits<double>::max();
    for (size_t i = 0; i < list.size(); ++i)
    {
        const double qn = list[i].position.toDouble();
        if ((qn - lastNamedQN) * pxPerQN < room) continue;
        hasRoom[i] = true;
        lastNamedQN = qn;
    }

    // The section under the pointer always gets its name, since you are asking about it, and
    // the pinned one keeps its place at the bottom. Each only hides the names it lands on;
    // nothing else is re-picked around them. The playhead's section claims nothing: it is lit
    // already, and its claim moving through the song was what shuffled names in playback.
    if (hoverY >= 0)
    {
        const double hoverQN = qnForY(hoverY, v);
        for (size_t i = 0; i < list.size(); ++i)
            if (hoverQN >= list[i].position.toDouble() && hoverQN < sectionEndQN(i, v))
                place((int)i, true);
    }
    place(stickyIndex(v), false);

    for (int i = 0; i < (int)list.size(); ++i)
        if (hasRoom[(size_t)i]) place(i, false);

    return plates;
}

// The section the playhead is inside, for the banner over the highway. Empty in the gap
// between two charts.
juce::String UtilityStripComponent::currentSectionName() const
{
    if (sections == nullptr) return {};

    auto v = visibleRange();
    double now = playheadPPQ.toDouble();
    const auto& list = sections->getSections();

    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].position <= PPQ(now) && now < sectionEndQN(i, v))
            return list[i].name;

    return {};
}

// Which section is filled: the one the playhead is inside, and only that. It says where the
// song is, so it has to stay put while you read the rest of the strip; following the pointer
// made the fill chase the mouse and stop meaning anything. Pointing at a section still
// shows, through the hover band and the underline, which are separate.
//
// Only inside its own span though: in the gap between two charts there is nothing to light,
// even though the section before it is still the last one behind you.
int UtilityStripComponent::litSectionIndex(const View& v) const
{
    if (sections == nullptr) return -1;

    double referenceQN = playheadPPQ.toDouble();
    const auto& list = sections->getSections();

    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].position <= PPQ(referenceQN) && referenceQN < sectionEndQN(i, v))
            return (int)i;

    return -1;
}

// Full width each, because items cannot overlap: the blocks are a stack up the strip rather
// than a layout problem.
std::vector<juce::Rectangle<int>> UtilityStripComponent::songChunkBounds(const View& v) const
{
    std::vector<juce::Rectangle<int>> bounds;
    if (songs == nullptr) return bounds;

    for (const auto& song : songs->getSongs())
    {
        int top = (int)yForQN(song.endQN, v);
        int bot = (int)yForQN(song.startQN, v);
        bounds.push_back({ 0, top, getWidth(), std::max(1, bot - top) });
    }
    return bounds;
}

int UtilityStripComponent::songChunkAt(juce::Point<int> p) const
{
    if (!songOverview()) return -1;

    // Items cannot overlap, so nothing is stacked and the first match is the only match.
    auto bounds = songChunkBounds(visibleRange());
    for (int i = 0; i < (int)bounds.size(); ++i)
        if (bounds[(size_t)i].contains(p)) return i;

    return -1;
}

// Laid down before anything else, so every line, band and note is drawn onto it. Clipped to
// the track rather than the whole component, so a chart never reaches into the footer.
void UtilityStripComponent::drawChartGround(juce::Graphics& g, const View& v) const
{
    if (songs == nullptr) return;

    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    const float w = (float)getWidth();

    // Off-chart timeline striped across the whole track, then the charts laid over it, so only
    // the gaps keep the stripes. Upright 1px rects: they cannot be mistaken for bar lines, and
    // a fillRect is the one cheap thing here. Diagonal hatching, as stroked lines or as an image
    // pattern, cost 100ms a frame under CoreGraphics.
    g.setColour(UtilityColours::gapHatch);
    for (float x = GAP_STRIPE_SPACING * 0.5f; x < w; x += GAP_STRIPE_SPACING)
        g.fillRect(x, top, 1.0f, bottom - top);

    // Alternating grounds, so back-to-back songs read as two things from inside the box and
    // not only from the line between them. At Coarse the chart you are in is lit a step, the
    // way the current section's band is at Fine and the current block is at Project.
    const auto& list = songs->getSongs();
    const auto* current = zoomLevel() == ZoomLevel::Coarse ? songAtPlayhead() : nullptr;
    for (size_t i = 0; i < list.size(); ++i)
    {
        float hi = std::max((float)yForQN(list[i].endQN, v), top);
        float lo = std::min((float)yForQN(list[i].startQN, v), bottom);
        if (lo <= hi) continue;

        g.setColour(&list[i] == current ? UtilityColours::songGroundCurrent : songGround(i));
        g.fillRect(0.0f, hi, w, lo - hi);
    }
}

// Where each chart starts, as a grey rule across the strip: the one strong line on the map.
// Drawn over the bands and notes so it never hides under a section's fill. A song's end needs
// no rule of its own: the next start, the change of ground and the gap's stripes all mark it.
void UtilityStripComponent::drawSongEdges(juce::Graphics& g, const View& v) const
{
    if (songs == nullptr) return;

    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    const float w = (float)getWidth();
    const float thickness = zoomLevel() == ZoomLevel::Fine ? SONG_START_FINE_H : SONG_START_H;

    g.setColour(UtilityColours::songRule);
    for (const auto& song : songs->getSongs())
    {
        const float y = (float)yForQN(song.startQN, v);
        if (y >= top && y <= bottom) g.fillRect(0.0f, y - thickness * 0.5f, w, thickness);
    }
}

// At Coarse, each chart named on the map the way its block is at Project: on its start, as
// many lines as it wraps to, bright over the faded notes, and only while that start is in view.
// The footer names the chart you are in.
void UtilityStripComponent::drawChartNames(juce::Graphics& g, const View& v) const
{
    if (songs == nullptr) return;

    const int top = trackTop();
    const int bottom = top + trackHeight();
    const auto* current = songAtPlayhead();

    g.setFont(m.sectionLabel);
    for (const auto& song : songs->getSongs())
    {
        const int startY = (int)yForQN(song.startQN, v);
        const int hi = std::max((int)yForQN(song.endQN, v), top);
        if (startY > bottom || startY <= hi) continue;

        const auto plate = songNamePlate({ 0, hi, getWidth(), startY - hi - sectionNameLift() }, song.name);
        if (plate.isEmpty()) continue;

        g.setColour(&song == current ? UtilityColours::chartName : UtilityColours::uiText);
        drawSongName(g, song.name, plate);
    }
}

const std::vector<juce::String>& UtilityStripComponent::songNameRows(const juce::String& name,
                                                                    int width) const
{
    auto key = std::make_pair(name, width);
    auto it = songNameRowCache.find(key);
    if (it != songNameRowCache.end()) return it->second;

    juce::StringArray words;
    words.addTokens(name, " ", "");
    words.removeEmptyStrings();

    // Greedy from the last word back, so the bottom row is the full one. Same row count as
    // filling from the top; only which row is short changes. A single word wider than the
    // plate gets a row of its own and is cut off when drawn.
    // A pixel of slack, as JUCE's own layout gives: a name half a pixel over its plate still
    // reads as fitting, and pushing it onto a second row does not.
    const float fits = (float)width + NAME_WRAP_SLACK;

    std::vector<juce::String> rows;
    juce::String row;
    for (int i = words.size() - 1; i >= 0; --i)
    {
        const auto longer = row.isEmpty() ? words[i] : words[i] + " " + row;
        if (row.isEmpty() || m.sectionLabel.getStringWidthFloat(longer) <= fits)
            row = longer;
        else
        {
            rows.push_back(row);
            row = words[i];
        }
    }
    if (row.isNotEmpty() || rows.empty()) rows.push_back(row);
    std::reverse(rows.begin(), rows.end());

    return songNameRowCache.emplace(key, std::move(rows)).first->second;
}

void UtilityStripComponent::drawSongName(juce::Graphics& g, const juce::String& name,
                                         juce::Rectangle<int> plate) const
{
    const auto text = plate.reduced(m.songChunkInset, 0);
    const int room = plate.getHeight() / m.labelH;
    const auto& rows = songNameRows(name, text.getWidth());

    if ((int)rows.size() > room)
    {
        g.drawFittedText(name, text, juce::Justification::centredLeft, room, 1.0f);
        return;
    }

    // Fitted rather than plain, so a row inside the wrap's slack squeezes by a hair instead of
    // losing its last letters to an ellipsis.
    for (size_t k = 0; k < rows.size(); ++k)
        g.drawFittedText(rows[k], text.getX(), text.getY() + (int)k * m.labelH, text.getWidth(),
                         m.labelH, juce::Justification::centredLeft, 1, NAME_ROW_MIN_SCALE);
}

// At Session, zoomed out, the strip stops being one chart's sections and becomes the shelf
// the charts sit on: a block per EVENTS item, named, and the way into any of them.
void UtilityStripComponent::drawSongChunks(juce::Graphics& g, const View& v) const
{
    auto bounds = songChunkBounds(v);
    const auto& list = songs->getSongs();

    // Which chart the playhead is in, so the shelf says where you are rather than only what
    // is on it. Hover sits brighter still: one is where you are, the other where you are
    // about to go, and they have to be told apart when they are the same block.
    const auto* current = songAtPlayhead();

    // Neutral blocks a step apart in shade with a dark seam between, and the name written
    // straight onto the block: there are no notes here for it to need a plate against. Shade
    // and seam say where one song ends; brightness says which one you are in.
    g.setFont(m.sectionLabel);
    for (size_t i = 0; i < bounds.size(); ++i)
    {
        // The seam is the top of each block, so it falls between this song and the next.
        auto r = bounds[i];
        g.setColour(UtilityColours::panelFill);
        g.fillRect(r.withHeight(std::min(SONG_SEAM, r.getHeight())));
        r = r.withTrimmedTop(SONG_SEAM);
        if (r.isEmpty()) continue;
        bool isCurrent = current != nullptr && &list[i] == current;

        g.setColour((int)i == hoverSongChunk ? UtilityColours::songGroundHover
                  : isCurrent                ? UtilityColours::songGroundCurrent
                                             : songGround(i));
        g.fillRect(r);

        // Wrapped onto a second line rather than cut off with an ellipsis, at full size: a
        // squeezed name is as hard to read as a cut one.
        const auto plate = songNamePlate(bounds[i].withTrimmedBottom(sectionNameLift()), list[i].name);
        if (!plate.isEmpty())
        {
            g.setColour(isCurrent ? UtilityColours::chartName : UtilityColours::label);
            drawSongName(g, list[i].name, plate);
        }

        if (isCurrent)
        {
            g.setColour(UtilityColours::songRule);
            g.drawRect(r, 1);
        }
    }
}

// Bands go down before the note map so the notes keep their own colour: drawn over them,
// even a faint blue wash drags every lane towards blue.
void UtilityStripComponent::drawSectionBands(juce::Graphics& g, const View& v) const
{
    if (sections == nullptr) return;

    const float w = (float)getWidth();
    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    const auto& list = sections->getSections();
    const int lit = litSectionIndex(v);

    for (size_t i = 0; i < list.size(); ++i)
    {
        double qn = list[i].position.toDouble();
        double endQN = sectionEndQN(i, v);
        if (endQN < v.startQN || qn > v.endQN) continue;

        // A section owns everything from its own line up to where it stops. Clamped at both
        // ends, so a section running off either edge fills what is visible of it rather
        // than bleeding past the track into the footer.
        float bandTop = juce::jlimit(top, bottom, (float)yForQN(std::min(endQN, v.endQN), v));
        float bandBottom = juce::jlimit(top, bottom, (float)yForQN(qn, v));
        if (bandBottom <= bandTop) continue;

        g.setColour((int)i == lit ? UtilityColours::sectionBandCurrent : UtilityColours::sectionBand);
        g.fillRect(0.0f, bandTop, w, bandBottom - bandTop);
    }
}

// Where a MIDI clip starts and stops, for the timeline either side of the charts on it.
// A section line at the same spot says the same thing better, so it wins.
void UtilityStripComponent::drawClipEdges(juce::Graphics& g, const View& v) const
{
    if (clipSpans == nullptr) return;

    const float w = (float)getWidth();
    const float dashes[] = { CLIP_EDGE_DASH, CLIP_EDGE_DASH };

    auto onSection = [this](double qn)
    {
        if (sections == nullptr) return false;
        for (const auto& s : sections->getSections())
            if (std::abs(s.position.toDouble() - qn) <= CLIP_EDGE_TOLERANCE_QN) return true;
        return false;
    };

    for (const auto& span : *clipSpans)
        for (double qn : { span.startQN, span.endQN })
        {
            if (qn < v.startQN || qn > v.endQN || onSection(qn)) continue;

            float y = (float)yForQN(qn, v);
            if (y < (float)trackTop() || y > (float)(trackTop() + trackHeight())) continue;

            g.setColour(UtilityColours::clipEdge);
            g.drawDashedLine(juce::Line<float>(0.0f, y, w, y), dashes, 2, 1.0f);
        }
}

void UtilityStripComponent::drawSections(juce::Graphics& g, const View& v) const
{
    if (sections == nullptr || !sectionLinesShown()) return;

    const float w = (float)getWidth();
    const auto& list = sections->getSections();
    const float top = (float)trackTop();

    const auto& plates = framePlates;

    // The bar the cursor snapped to. A section sitting on it is the thing a click would
    // land on, so it answers in the hover's own colour rather than staying structure blue.
    double hoverQN = hoverY >= 0 ? snappedBarQN(hoverY, v) : -1.0;

    auto underCursor = [&](size_t i)
    {
        return GridMath::same(list[i].position.toDouble(), hoverQN) || (int)i == hoverSection;
    };

    // Every line before any label. Drawn together, a later section's line (often one whose
    // own label lost the collision pass) struck through the names below it when zoomed out.
    for (size_t i = 0; i < list.size(); ++i)
    {
        double qn = list[i].position.toDouble();
        if (qn < v.startQN || qn > v.endQN) continue;

        float y = (float)yForQN(qn, v);
        // Dimmed and a hairline at Coarse, where the sections are structure under the charts
        // rather than the thing being read.
        if (y >= top && y <= top + trackHeight())
        {
            const bool coarse = !sectionNamesShown();
            g.setColour(underCursor(i) ? UtilityColours::hoverLine
                        : UtilityColours::sectionLine.withAlpha(coarse ? SECTION_LINE_COARSE_ALPHA
                                                                       : SECTION_LINE_ALPHA));
            g.fillRect(0.0f, y, w, coarse && !underCursor(i) ? 1.0f : m.sectionLineH);
        }
    }

    for (size_t i = 0; i < list.size(); ++i)
    {
        double qn = list[i].position.toDouble();
        double endQN = sectionEndQN(i, v);
        if (endQN < v.startQN || qn > v.endQN) continue;

        bool sticky = ((int)i == stickyIndex(v));
        if ((qn < v.startQN || qn > v.endQN) && !sticky) continue;

        // The number belongs to the name beside it, so it goes when the name goes. Claimed
        // in resolveMeasureNumbers and drawn with the rest of them.
        if (plates[i].isEmpty()) continue;

        // Names are Fine's; at Coarse only the one under the pointer says itself.
        if (!sectionNamesShown() && !underCursor(i)) continue;

        g.setFont(m.sectionLabel);
        // Straight from the hit-test bounds, so a pinned label is clickable where it is
        // drawn rather than where its line would have put it.
        auto plate = plates[i];

        // Down to its line with square bottom corners, so it reads as the line's tab. A pinned
        // plate has no line under it and keeps the gap.
        const float lineY = (float)yForQN(qn, v);
        const float gapToLine = lineY - (float)plate.getBottom();
        const bool onLine = gapToLine >= 0.0f && gapToLine <= (float)m.labelLineGap + 1.0f;
        const float bottom = onLine ? lineY : (float)plate.getBottom();
        juce::Path tab;
        tab.addRoundedRectangle((float)plate.getX(), (float)plate.getY(), (float)plate.getWidth(),
                                bottom - (float)plate.getY(),
                                SECTION_NAME_PLATE_RADIUS, SECTION_NAME_PLATE_RADIUS,
                                true, true, !onLine, !onLine);
        g.setColour(UtilityColours::sectionNamePlate);
        g.fillPath(tab);

        // Centred in the drawn tab, which runs past the plate down to the line.
        const auto text = plate.withBottom(juce::roundToInt(bottom))
                               .withTrimmedLeft(SECTION_NAME_INSET_X)
                               .withTrimmedRight(SECTION_NAME_INSET_X);
        g.setColour(underCursor(i) ? UtilityColours::uiText : UtilityColours::sectionText);
        g.drawText(list[i].name, text, juce::Justification::centredLeft, true);

        // A frozen label sits nowhere near its own line, so hovering it underlines the
        // label in the hover's own white and hangs the measure it really starts on off the
        // end. That number is a long way from the bar under the cursor, which is the point:
        // the click goes back to the start of the section, not to where you pointed.
        if (sticky && (int)i == hoverSection)
        {
            // Kept inside the track: a line below the last row is drawn over by the footer.
            float ly = std::min((float)plate.getBottom() + m.stickyHoverLineGap,
                                top + (float)trackHeight() - m.stickyHoverLineH);
            g.setColour(UtilityColours::hoverLine);
            g.fillRect(0.0f, ly, w, m.stickyHoverLineH);
        }
    }
}

//==============================================================================
// Phrase columns

std::vector<PhraseMath::Kind> UtilityStripComponent::phraseColumns() const
{
    using Kind = PhraseMath::Kind;
    using L = ViewLayers::Layer;
    if (editorView == EditorView::StarPower) return { Kind::StarPower };
    if (editorView != EditorView::Phrase)    return {};
    return shownPhraseKinds();
}

std::vector<PhraseMath::Kind> UtilityStripComponent::shownPhraseKinds() const
{
    using Kind = PhraseMath::Kind;
    using L = ViewLayers::Layer;
    std::vector<Kind> kinds;
    if (shows(L::StarPower)) kinds.push_back(Kind::StarPower);
    if (shows(L::Solos))     kinds.push_back(Kind::Solo);
    if (shows(L::Fills))     kinds.push_back(Kind::Fill);
    if (shows(L::Bre))       kinds.push_back(Kind::Bre);
    return kinds;
}

// Read off the first pitch of the kind, which for a fill is 120: the one pitch every part
// writes, elite included. Fill and BRE share it, and the coda decides which one a span is.
std::vector<PhraseMath::PhraseSpan>
UtilityStripComponent::phraseSpans(PhraseMath::Kind kind, const NoteSource& source) const
{
    if (source.notes == nullptr) return {};
    auto kindPitches = PhraseMath::pitches(kind, source.part);
    if (kindPitches.empty()) return {};
    auto spans = PhraseMath::rangesOf(*source.notes, kindPitches.front());

    if (kind == PhraseMath::Kind::Fill || kind == PhraseMath::Kind::Bre)
    {
        const bool wantBre = kind == PhraseMath::Kind::Bre;
        spans.erase(std::remove_if(spans.begin(), spans.end(), [&](const PhraseMath::PhraseSpan& s)
                    { return PhraseMath::isBre(s.startQN, codaQN(s.startQN)) != wantBre; }),
                    spans.end());
    }
    return spans;
}

// The note views keep the note map and lay the shown phrases behind it, each over its own
// part's column, faint enough that the notes still read on top.
void UtilityStripComponent::drawPhraseBands(juce::Graphics& g, const View& v) const
{
    const auto kinds = shownPhraseKinds();
    if (noteSources.empty() || kinds.empty()) return;

    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    const float inset = PHRASE_COLUMN_INSET;
    const float sourceW = ((float)getWidth() - inset * 2.0f) / (float)noteSources.size();

    juce::Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(0, (int)top, getWidth(), (int)(bottom - top));

    for (size_t s = 0; s < noteSources.size(); ++s)
    {
        const auto& src = noteSources[s];
        const float x0 = inset + (float)s * sourceW;
        for (auto kind : kinds)
            for (const auto& span : phraseSpans(kind, src))
            {
                const float yEnd = (float)yForQN(span.endQN, v);
                const float yStart = (float)yForQN(span.startQN, v);
                if (yStart < top || yEnd > bottom) continue;
                g.setColour(phraseColour(kind, span.startQN, src.part).withMultipliedAlpha(PHRASE_BAND_ALPHA));
                g.fillRect(x0, yEnd, sourceW, yStart - yEnd);
            }
    }
}

std::optional<double> UtilityStripComponent::codaQN(double qn) const
{
    if (sections == nullptr) return std::nullopt;
    static const SongList noSongs;
    return ChartCoda::codaAt(*sections, songs != nullptr ? *songs : noSongs, qn);
}

std::vector<double> UtilityStripComponent::codasInView(const View& v) const
{
    std::vector<double> out;
    if (sections == nullptr || !sections->hasCoda()) return out;

    if (!hasSongs())
    {
        out.push_back(sections->getCodaPPQ().toDouble());
        return out;
    }

    for (const auto& song : songs->getSongs())
    {
        if (song.endQN < v.startQN || song.startQN > v.endQN) continue;
        if (auto coda = codaQN(song.startQN)) out.push_back(*coda);
    }
    return out;
}

juce::Colour UtilityStripComponent::phraseColour(PhraseMath::Kind kind,
                                                 double startQN, Part part) const
{
    switch (kind)
    {
        case PhraseMath::Kind::StarPower: return UtilityColours::phraseStarPower;
        case PhraseMath::Kind::Solo:      return UtilityColours::phraseSolo;

        // Both read off 120, so each has to ignore the spans that belong to the other.
        case PhraseMath::Kind::Fill:
            return isDrumLike(part) ? UtilityColours::phraseFill : UtilityColours::phraseInert;

        case PhraseMath::Kind::Bre:
            return UtilityColours::phraseBre;
    }
    return UtilityColours::phraseInert;
}

// One column per visible highway, laid out exactly like the note map, with a sub-column per
// phrase kind inside each.
void UtilityStripComponent::drawPhrases(juce::Graphics& g, const View& v) const
{
    if (noteSources.empty()) return;

    const auto kinds = phraseColumns();
    const int kindCount = (int)kinds.size();
    if (kindCount == 0) return;

    const float top = (float)trackTop();
    const float bottom = top + (float)trackHeight();
    const float inset = PHRASE_COLUMN_INSET;
    const float sourceW = ((float)getWidth() - inset * 2.0f) / (float)noteSources.size();
    const float kindW = sourceW / (float)kindCount;
    // Room either side of a bar, so neighbouring columns read as separate.
    const float barPad = std::min((float)m.labelInsetX, kindW * 0.2f);
    // Stepped back at Coarse like the notes they replace, or a short phrase squashed to a
    // couple of pixels reads as a grid line or a second playhead.
    const float fade = zoomLevel() == ZoomLevel::Coarse ? COARSE_NOTE_FADE : 1.0f;

    juce::Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(0, (int)top, getWidth(), (int)(bottom - top));

    for (size_t s = 0; s < noteSources.size(); ++s)
    {
        const auto& src = noteSources[s];
        const float x0 = inset + (float)s * sourceW;

        if (s > 0)
        {
            g.setColour(UtilityColours::chunkLine);
            g.fillRect(x0, top, 1.0f, bottom - top);
        }

        for (int k = 0; k < kindCount; ++k)
        {
            const auto kind = kinds[(size_t)k];
            const float colX = x0 + (float)k * kindW;

            if (k > 0)
            {
                g.setColour(UtilityColours::phraseColumnLine);
                g.fillRect(colX, top, 1.0f, bottom - top);
            }

            for (const auto& span : phraseSpans(kind, src))
            {
                float yEnd = (float)yForQN(span.endQN, v);
                float yStart = (float)yForQN(span.startQN, v);
                if (yStart < top || yEnd > bottom) continue;
                g.setColour(phraseColour(kind, span.startQN, src.part).withMultipliedAlpha(fade));
                g.fillRect(colX + barPad, yEnd, kindW - barPad * 2.0f, yStart - yEnd);
            }
        }
    }

    // The coda is what makes those markers a BRE, and it says so for the whole chart, not for
    // one column. Drawn the width of the strip like a section line, in the BRE's own orange.
    if (std::find(kinds.begin(), kinds.end(), PhraseMath::Kind::Bre) != kinds.end())
    {
        g.setColour(UtilityColours::codaLine);
        for (double coda : codasInView(v))
        {
            float y = (float)yForQN(coda, v);
            if (y >= top && y <= bottom)
                g.fillRect(0.0f, y, (float)getWidth(), m.sectionLineH);
        }
    }
}

int UtilityStripComponent::phraseLegendHeight() const
{
    if (!showsPhrases() || songOverview() || noteSources.empty()) return 0;
    if (phraseColumns().size() < 2) return 0;
    return m.measureRowH + m.labelLineGap * 2;
}

void UtilityStripComponent::drawPhraseLegend(juce::Graphics& g) const
{
    const int h = phraseLegendHeight();
    if (h == 0) return;

    const auto kinds = phraseColumns();
    const float inset = PHRASE_COLUMN_INSET;
    const float sourceW = ((float)getWidth() - inset * 2.0f) / (float)noteSources.size();
    const float kindW = sourceW / (float)kinds.size();
    const int y = labelFloor();

    g.setColour(UtilityColours::panelFill);
    g.fillRect(0, y, getWidth(), h);
    g.setColour(UtilityColours::phraseColumnLine);
    g.fillRect(0, y, getWidth(), 1);

    g.setColour(UtilityColours::label);
    g.setFont(m.columnLabel);
    for (size_t s = 0; s < noteSources.size(); ++s)
    {
        for (size_t k = 0; k < kinds.size(); ++k)
        {
            const auto kind = kinds[k];
            juce::String name = kind == PhraseMath::Kind::StarPower ? "SP"
                              : kind == PhraseMath::Kind::Solo      ? "solo"
                              : kind == PhraseMath::Kind::Fill      ? "fill"
                                                                    : "BRE";
            const float colX = inset + (float)s * sourceW + (float)k * kindW;
            g.drawFittedText(name, (int)colX, y, (int)kindW, h,
                             juce::Justification::centred, 1, PHRASE_LEGEND_MIN_SCALE);
        }
    }
}

// Three states rather than two: off, on and driving the view, and on but taken out of gear by
// a scroll. The third needs its own colour, or a view that has quietly stopped tracking looks
// exactly like one that is tracking.
void UtilityStripComponent::drawFollowButton(juce::Graphics& g) const
{
    auto r = followButtonBounds();
    bool on = followOn();
    bool held = on && !followEngaged;

    // The on and held tints are translucent, so they go over a solid base.
    g.setColour(UtilityColours::panelFill);
    g.fillRect(r);
    if (on)
    {
        g.setColour(held ? UtilityColours::followHeldFill : UtilityColours::sectionBandCurrent);
        g.fillRect(r);
    }
    g.setColour(held ? UtilityColours::followHeldLine
                     : on ? UtilityColours::sectionLine
                          : UtilityColours::chunkLineBig);
    g.drawRect(r, 1);

    // The DAW follow glyph: an arrowhead with a dashed trail running out ahead of it.
    auto glyph = r.toFloat().reduced(r.getWidth() * FOLLOW_GLYPH_INSET);
    const float midY = glyph.getCentreY();
    const float stroke = std::max(1.0f, m.scale * 1.5f);
    const float headX = glyph.getX() + glyph.getWidth() * 0.45f;
    const float headH = glyph.getHeight() * 0.5f;

    g.setColour(held ? UtilityColours::followHeldText
                     : on ? UtilityColours::uiText
                          : UtilityColours::label);
    g.fillRect(glyph.getX(), midY - stroke * 0.5f, headX - glyph.getX(), stroke);

    juce::Path head;
    head.addTriangle(headX, midY - headH, headX, midY + headH, headX + headH, midY);
    g.fillPath(head);

    const float dashStart = headX + headH + stroke;
    const float dashW = (glyph.getRight() - dashStart) / 3.0f;
    for (int d = 0; d < 2; ++d)
        g.fillRect(dashStart + dashW * 2.0f * (float)d, midY - stroke * 0.5f, dashW, stroke);
}

void UtilityStripComponent::drawZoomOverlay(juce::Graphics& g) const
{
    bool canOut = GridMath::before(viewSpanQN, projectEndQN());
    bool canIn  = GridMath::after(viewSpanQN, minSpanQN());

    drawFollowButton(g);

    g.setFont(m.footerButton);
    for (auto [r, text, enabled] : { std::tuple{ minusBounds(), "-", canOut },
                                     std::tuple{ plusBounds(),  "+", canIn } })
    {
        g.setColour(UtilityColours::panelFill);
        g.fillRect(r);
        g.setColour(UtilityColours::chunkLineBig);
        g.drawRect(r, 1);
        g.setColour(enabled ? UtilityColours::uiText : UtilityColours::label);
        g.drawText(text, r, juce::Justification::centred, false);
    }
}

void UtilityStripComponent::drawSongInfo(juce::Graphics& g) const
{
    const int top = songInfoTop();
    g.setColour(UtilityColours::panelFill);
    g.fillRect(0, top, getWidth(), footerAreaHeight());
    g.setColour(UtilityColours::border);
    g.fillRect(0, top, getWidth(), 1);

    // Greyed rather than hidden at the ends, so the pair keeps its shape and you can see
    // there is nothing that way rather than watching a button vanish.
    double now = playheadPPQ.toDouble();
    bool hasPrev = false, hasNext = false;
    if (songs != nullptr)
        for (const auto& song : songs->getSongs())
        {
            if (GridMath::before(song.startQN, now)) hasPrev = true;
            if (GridMath::after(song.startQN, now))  hasNext = true;
        }

    // Between two charts there is no name to give, and "nearest" would be a different claim
    // from "the one you are in", so it says so instead.
    const auto* inChart = songAt(now);
    const auto prev = prevChartBounds();
    const auto next = nextChartBounds();

    // Drawn like the zoom pair: filled, outlined, greyed when there is nothing that way.
    g.setFont(m.footerButton);
    for (auto [r, text, enabled] : { std::tuple{ prev, "<", hasPrev },
                                     std::tuple{ next, ">", hasNext } })
    {
        g.setColour(UtilityColours::panelFill);
        g.fillRect(r);
        g.setColour(UtilityColours::chunkLineBig);
        g.drawRect(r, 1);
        g.setColour(enabled ? UtilityColours::uiText : UtilityColours::label);
        g.drawText(text, r, juce::Justification::centred, false);
    }

    const int pad = m.songInfoPad;
    const int nameX = prev.getRight() + pad;
    g.setColour(inChart != nullptr ? UtilityColours::chartName : UtilityColours::label);
    g.setFont(m.songName);
    g.drawText(inChart != nullptr ? inChart->name : juce::String("no chart"),
               nameX, top + pad, next.getX() - pad - nameX, m.songNameH,
               juce::Justification::centred, true);
}

void UtilityStripComponent::resized()
{
    rebuildMetrics();
}

// One multiplier off the width the editor gave us, applied to every size the strip draws at.
// Nothing in the paint path may build a font or measure a string, so all of it lands here.
void UtilityStripComponent::rebuildMetrics()
{
    m.scale = juce::jlimit(MIN_SCALE, MAX_SCALE, getWidth() / REF_WIDTH);

    auto px = [this](auto ref) { return juce::roundToInt(ref * m.scale); };
    auto pt = [this](float ref) { return Theme::getUIFont(ref * m.scale); };

    m.sectionLabel = pt(SECTION_LABEL_PT).boldened();
    m.columnLabel  = pt(COLUMN_LABEL_PT);
    m.measure      = pt(MEASURE_PT);
    m.measureBold  = m.measure.boldened();
    m.footerButton = pt(FOOTER_BUTTON_PT);
    m.playheadTab  = pt(PLAYHEAD_TAB_PT).boldened();
    m.songName     = pt(SONG_NAME_PT);

    m.labelH       = px(LABEL_H);
    m.sectionPlateH = px(LABEL_H + SECTION_NAME_PAD_Y * 2);
    m.labelMinGap  = px(LABEL_MIN_GAP);
    m.labelLineGap = px(LABEL_LINE_GAP);
    m.labelInsetX  = px(LABEL_INSET_X);
    m.labelTextPad = px(LABEL_TEXT_PAD);

    m.segmentGap = px(SEGMENT_GAP);

    m.buttonW   = px(BUTTON_W);
    m.zoomInset = px(ZOOM_INSET);

    m.songInfoH   = px(SONG_INFO_H);
    m.songNameH   = px(SONG_NAME_H);
    m.songInfoPad = px(SONG_INFO_PAD);

    m.songChunkInset = px(SONG_CHUNK_INSET);
    m.measureDrop    = px(MEASURE_DROP);
    m.measureRowH    = px(MEASURE_ROW_H);
    m.playheadTabH   = px(PLAYHEAD_TAB_H);

    m.sectionLineH       = SECTION_LINE_H * m.scale;
    m.stickyHoverLineGap = STICKY_HOVER_LINE_GAP * m.scale;
    m.stickyHoverLineH   = STICKY_HOVER_LINE_H * m.scale;

    plateWidthCache.clear();
    songNameRowCache.clear();
}

// Measured once per name per scale. The plate is the hit test as well as the drawing, so
// both sides have to agree, and both run several times a frame.
int UtilityStripComponent::plateTextWidth(const juce::String& name) const
{
    auto hit = plateWidthCache.find(name);
    if (hit != plateWidthCache.end()) return hit->second;

    // Renaming leaves the old key behind, so this is dropped rather than grown without
    // bound. Refilling it costs one measure per visible section on the next frame.
    if (plateWidthCache.size() > PLATE_CACHE_MAX) plateWidthCache.clear();

    int w = m.sectionLabel.getStringWidth(name);
    plateWidthCache[name] = w;
    return w;
}

UtilityStripComponent::ZoomLevel UtilityStripComponent::zoomLevel() const
{
    if (songOverview()) return ZoomLevel::Project;

    // How far in you are, and nothing else: how much height a bar gets. Deciding by whether the
    // section names on screen fit made the level change as you scrolled at one zoom, notes
    // fading and names vanishing without a notch turned. Crowding is handled inside a level
    // instead, by which names give way.
    const double bars = visibleBars();
    const double pxPerBar = bars > 0.0 ? (double)trackHeight() / bars : 0.0;
    return pxPerBar >= FINE_PX_PER_BAR ? ZoomLevel::Fine : ZoomLevel::Coarse;
}

void UtilityStripComponent::paint(juce::Graphics& g)
{
    PERF_SCOPE("paint/strip");
    g.fillAll(UtilityColours::background);

    auto v = visibleRange();

    // Before anything draws: which numbers get a row, and the plate list the rest of the
    // paint reads rather than rebuilding.
    resolveMeasureNumbers(v);

    {
        PERF_SCOPE("paint/strip/ground");
        drawChartGround(g, v);
    }

    using L = ViewLayers::Layer;
    // The grid, and the numbers it carries, are a close-up's detail.
    if (shows(L::BeatLines) && gridShown())
    {
        PERF_SCOPE("paint/strip/lines");
        drawChunkLines(g, v);
    }

    // One block per song instead of every section in the project, which at this zoom is a
    // wash of names nobody can read. The clip edges are the blocks now, so they go too.
    if (songOverview())
    {
        drawSongChunks(g, v);
    }
    else
    {
        // Bands only at Fine: at Coarse the chart you are in is lit, and a lit section inside a
        // lit chart is one highlight too many.
        const bool sectionsDrawn = shows(L::Sections) && sectionLinesShown();
        if (sectionsDrawn && sectionNamesShown()) drawSectionBands(g, v);
        {
            PERF_SCOPE("paint/strip/notes");
            // The phrase views swap the note map for their columns. Tempo has nothing of its
            // own to draw yet, so it keeps the notes as a reference like Notes and Sections do.
            if (showsPhrases())
            {
                // The notes stay as a faint reference under the columns.
                if (shows(L::Gems)) drawNotes(g, v, PHRASE_VIEW_NOTE_ALPHA);
                drawPhrases(g, v);
            }
            else
            {
                drawPhraseBands(g, v);
                if (shows(L::Gems)) drawNotes(g, v);
            }
        }
        if (sectionsDrawn)
        {
            PERF_SCOPE("paint/strip/sections");
            drawSections(g, v);
        }
        drawClipEdges(g, v);
        PERF_SCOPE("paint/strip/songs");
        drawSongEdges(g, v);
        if (chartNamesOnMap() && shows(L::ChartNames)) drawChartNames(g, v);
        drawPhraseLegend(g);
    }

    drawTimeSelection(g);
    drawHover(g, v);

    // One pass over the whole arbitrated set, above every line that owns one of them, so a
    // number is never half under a band or a section plate.
    if (shows(L::MeasureNumbers)) drawMeasureNumbers(g);

    // The current moment has to win against everything else drawn here, so it gets a glow,
    // a solid bar and a nub on each edge rather than a hairline.
    float py = (float)yForQN(playheadPPQ.toDouble(), v);
    if (py >= (float)trackTop() && py <= (float)(trackTop() + trackHeight()))
    {
        const float w = (float)getWidth();
        g.setColour(UtilityColours::playheadGlow);
        g.fillRect(0.0f, py - 4.0f, w, 9.0f);
        g.setColour(UtilityColours::playhead);
        g.fillRect(0.0f, py - 1.0f, w, 2.0f);

        juce::Path nub;
        nub.addTriangle(0.0f, py - 6.0f, 0.0f, py + 6.0f, 7.0f, py);
        g.fillPath(nub);

        // The current bar hangs off the right edge, so "where am I" never needs a hover. Sits
        // above the line, the direction time runs.
        if (shows(L::MeasureNumbers))
        {
            g.setFont(m.playheadTab);
            auto text = juce::String(measureAtQN(playheadPPQ.toDouble()));
            int tw = g.getCurrentFont().getStringWidth(text) + 12;
            int th = 16;
            auto tab = juce::Rectangle<int>(getWidth() - tw, (int)py - th - 3, tw, th);

            juce::Path tabShape;
            tabShape.addRoundedRectangle((float)tab.getX(), (float)tab.getY(),
                                         (float)tab.getWidth(), (float)tab.getHeight(),
                                         3.0f, 3.0f, true, false, true, false);
            g.setColour(UtilityColours::playheadTab);
            g.fillPath(tabShape);
            g.setColour(UtilityColours::background);
            g.drawText(text, tab, juce::Justification::centred, false);
        }
    }

    drawZoomOverlay(g);
    drawSongInfo(g);

    g.setColour(UtilityColours::border);
    g.drawRect(getLocalBounds(), 1);
}

void UtilityStripComponent::mouseWheelMove(const juce::MouseEvent& e,
                                           const juce::MouseWheelDetails& wheel)
{
    double delta = wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX;
    if (delta == 0.0) return;

    double spanBefore = viewSpanQN;
    double viewBefore = viewStartQN;

    if (e.mods.isCommandDown())
    {
        zoomAbout(e.getPosition().y, delta > 0.0 ? -1 : 1);
    }
    // Shift skips structure: one notch, one moment worth stopping at, which is the jump you
    // actually want when reading a chart rather than scrubbing through it. The one wheel
    // gesture that moves the playhead, and it brings the view with it rather than leaving you
    // to find where it went. Leaving the chart you are in takes a second notch, since that is
    // the one jump that is easy to make by accident and annoying to undo.
    //
    // Deliberately does not drop the follow latch: it is a jump to somewhere specific, not
    // the reading-ahead that follow gets out of the way of, so playback carries on as it was.
    else if (e.mods.isShiftDown())
    {
        double target = clampSeek(resistChartCross(snapStep(delta > 0.0 ? 1 : -1)));
        if (onSeekTo) onSeekTo(target);
        centreViewOn(target);
    }
    // A bare wheel scrolls the view free of the grid: the wheel's own travel, scaled, so a
    // trackpad glides instead of clacking between bar lines. Snapping lives where it is
    // aimed, on hover and on click. The playhead does not come along.
    //
    // Only a scroll that moved something takes follow out of gear, and only while the
    // transport is running. Spinning the wheel on a fixed-span view, or against the end of a
    // chart, is not you asking to read elsewhere. Neither is scrolling while paused: follow
    // does nothing then and play re-arms it, so the latch would read out of gear over a view
    // nothing was chasing.
    else
    {
        auto v = visibleRange();
        double qnPerPx = (v.endQN - v.startQN) / trackHeight();

        if (scrollViewBy(delta * WHEEL_PIXELS_PER_UNIT * qnPerPx) && playing)
            followEngaged = false;
    }

    // A notch that moved nothing moved nothing under the pointer either, so the hover it is
    // already showing is still aimed at what it says. Same test the follow latch uses.
    if (viewSpanQN == spanBefore && viewStartQN == viewBefore) return;

    // The pointer has not moved, but everything under it has. Keeping the hover where the
    // cursor happens to sit means the highlight jumps between sections as they slide past,
    // which reads as the strip flickering rather than scrolling.
    //
    // Held down by position rather than by event: a scroll is followed by a mouseMove at
    // the same place, so simply waiting for the next move brings the hover straight back.
    // It stays away until the pointer is somewhere it was not when the scroll began.
    hoverHeldFrom = e.getPosition();
    hoverHeld = true;
    clearHover();
}

// The next section line from the playhead in `direction`, or where we already are when
// there is none that way. Stepping back from inside a section lands on its own start
// first, the way a transport's previous-marker key does.
double UtilityStripComponent::nearestBarLine(double qn) const
{
    double before = barLineAtOrBefore(qn);
    double after = before + std::max(0.25, barLengthQN(tempoMap, before));

    return (qn - before) <= (after - qn) ? before : after;
}

// Every moment worth stopping at, which is a different question from every section start.
// A chart's edges matter, a section's end matters where it is not just the next one's start,
// and a scrap of MIDI sitting on its own out past the charts matters because finding it any
// other way means scrubbing blind through empty timeline.
std::vector<double> UtilityStripComponent::snapPoints() const
{
    std::vector<double> points { 0.0, projectEndQN() };

    // Stepping stops at what is drawn: chart starts alone at Project, where the charts are the
    // only thing on the map, and sections only where their lines are.
    const bool top = zoomLevel() == ZoomLevel::Project;
    if (songs != nullptr)
        for (const auto& song : songs->getSongs())
        {
            points.push_back(song.startQN);
            if (!top) points.push_back(song.endQN);
        }
    if (top) return StripViewMath::mergedPoints(std::move(points), GridMath::TICK);

    if (sections != nullptr && sectionLinesShown())
    {
        const auto& list = sections->getSections();
        for (size_t i = 0; i < list.size(); ++i)
        {
            double start = list[i].position.toDouble();
            points.push_back(start);

            // Where the next section starts this is a duplicate and merges away, which is
            // the common case. It earns its place on the last section of a chart, whose end
            // is the chart's rather than another section's.
            const auto* song = songAt(start);
            points.push_back(i + 1 < list.size() ? list[i + 1].position.toDouble()
                           : song != nullptr    ? song->endQN
                                                : projectEndQN());
        }
    }

    // Only out past the charts. Inside one the sections already say where everything is, and
    // clustering there would bury them under a stop per phrase.
    std::vector<StripViewMath::NoteSpan> loose;
    for (const auto& src : noteSources)
    {
        if (src.notes == nullptr) continue;

        for (const auto& note : *src.notes)
        {
            double start = note.startPPQ.toDouble();
            if (songAt(start) != nullptr) continue;

            loose.push_back({ start, note.endPPQ.toDouble() });
        }
    }

    std::sort(loose.begin(), loose.end(),
              [](const StripViewMath::NoteSpan& a, const StripViewMath::NoteSpan& b)
              { return a.startQN < b.startQN; });

    double gapQN = CLUSTER_GAP_BARS * std::max(0.25, barLengthQN(tempoMap, 0.0));
    for (const auto& span : StripViewMath::clusterSpans(loose, gapQN))
    {
        points.push_back(nearestBarLine(span.startQN));
        points.push_back(nearestBarLine(span.endQN));
    }

    return StripViewMath::mergedPoints(std::move(points), GridMath::TICK);
}

const SongList::Song* UtilityStripComponent::chartContaining(double qn) const
{
    if (songs == nullptr) return nullptr;

    for (const auto& song : songs->getSongs())
        if (GridMath::within(qn, song.startQN, song.endQN))
            return &song;

    return nullptr;
}

// Leaving a chart is the jump worth making you mean it. Held at the edge you are leaving by,
// which is itself a snap point, so the first notch parks you on the boundary and the second
// takes you off it. Resting re-arms, the same way every other detent here does, so a notch
// after a pause never springs you into the next chart.
double UtilityStripComponent::resistChartCross(double targetQN)
{
    double now = playheadPPQ.toDouble();
    const auto* from = chartContaining(now);

    // Not in a chart, so there is no edge of one to be held at. Wandering the empty timeline
    // between charts is not a crossing.
    if (from == nullptr) { crossDetent.clear(); return targetQN; }
    if (chartContaining(targetQN) == from) { crossDetent.clear(); return targetQN; }

    double edge = targetQN > now ? from->endQN : from->startQN;

    return crossDetent.resolveCounted(targetQN, edge, CHART_CROSS_NOTCHES,
                                      (long long)juce::Time::currentTimeMillis(),
                                      CHART_CROSS_RESET_MS);
}

double UtilityStripComponent::snapStep(int direction) const
{
    auto points = snapPoints();
    if (points.empty()) return playheadPPQ.toDouble();

    double now = playheadPPQ.toDouble();

    if (direction > 0)
    {
        for (double p : points)
            if (GridMath::after(p, now)) return p;

        return points.back();
    }

    // Landing on the point you are sitting just past is the right answer once, the way a
    // transport's previous-marker key works. Press again while still near it and you meant
    // the one before, which is also what stops playback carrying you back onto it every
    // notch.
    double from = now;
    for (auto it = points.rbegin(); it != points.rend(); ++it)
        if (GridMath::before(*it, now))
        {
            if (now - *it <= secondsToQN(tempoMap, now, BACKSTEP_GRACE_S)) from = *it;
            break;
        }

    double best = points.front();
    for (double p : points)
    {
        if (!GridMath::before(p, from)) break;
        best = p;
    }
    return best;
}

void UtilityStripComponent::beginSongRename(int index)
{
    const auto* song = songs != nullptr ? songs->at(index) : nullptr;
    if (song == nullptr) return;

    renameIndex = index;

    auto r = songChunkBounds(visibleRange())[(size_t)index];

    renameEditor = std::make_unique<juce::TextEditor>();
    // The same face and size as the label it sits on top of, so the name does not jump as
    // it goes from drawn to editable.
    renameEditor->setFont(m.sectionLabel);
    renameEditor->setText(song->name, false);
    renameEditor->selectAll();
    renameEditor->setBounds(r.reduced(m.songChunkInset, 0)
                             .withTop(r.getY() + m.songChunkInset).withHeight(m.labelH));
    renameEditor->onReturnKey = [this] { commitRename(); };
    renameEditor->onEscapeKey = [this] { renameEditor.reset(); renameIndex = -1; };
    renameEditor->onFocusLost = [this] { commitRename(); };

    addAndMakeVisible(*renameEditor);
    renameEditor->grabKeyboardFocus();
}

void UtilityStripComponent::commitRename()
{
    if (renameEditor == nullptr || renameIndex < 0) return;

    auto name = renameEditor->getText().trim();
    int index = renameIndex;
    renameEditor.reset();
    renameIndex = -1;

    // Clearing a song's name is meaningful: an item with no name falls back to its ordinal
    // rather than disappearing.
    const auto* song = songs != nullptr ? songs->at(index) : nullptr;
    if (song != nullptr && name != song->name && onSongRenamed)
        onSongRenamed(song->startQN, name);
    else
        repaint();
}

void UtilityStripComponent::dispatch(StripCommand cmd, const juce::MouseEvent& e)
{
    auto v = visibleRange();
    auto p = e.getPosition();
    int object = sectionHeaderAt(p);

    switch (cmd)
    {
        case StripCommand::SeekToBar:
            if (onSeekTo) onSeekTo(clampSeek(snappedBarQN(p.y, v)));
            break;

        case StripCommand::JumpToSection:
            if (onSeekTo && object >= 0)
                onSeekTo(clampSeek(sections->getSections()[(size_t)object].position.toDouble()));
            break;

        case StripCommand::BeginTimeSelection:
            dragActive = true;
            dragAnchorY = dragCurrentY = p.y;
            dragCommand = StripCommand::UpdateTimeSelection;
            repaint();
            break;

        case StripCommand::UpdateTimeSelection:
            dragCurrentY = p.y;
            repaint();
            break;

        case StripCommand::CommitTimeSelection:
        {
            double a = snappedBarQN(dragAnchorY, v);
            double b = snappedBarQN(dragCurrentY, v);
            if (onTimeSelection && std::abs(a - b) > 1.0e-9)
                onTimeSelection(std::min(a, b), std::max(a, b));
            break;
        }

        default: break;
    }
}

void UtilityStripComponent::mouseDown(const juce::MouseEvent& e)
{
    auto p = e.getPosition();

    hoverHeld = false;   // clicking is aiming at something, whatever the scroll left behind

    if (renameEditor != nullptr) commitRename();

    if (followButtonBounds().contains(p))
    {
        // Yellow means follow is on but a scroll took it out of gear. Clicking there obviously
        // means start following again, so it re-engages rather than switching follow off and
        // making you click twice to get back to where you were.
        if (followSetting && !followEngaged)
        {
            followEngaged = true;
            repaint();
            return;
        }

        followSetting = !followSetting;
        if (onFollowChanged) onFollowChanged(followSetting);

        // Switching follow back on puts it in gear too, so it never reads on while doing
        // nothing.
        if (followSetting) followEngaged = true;

        repaint();
        return;
    }

    if (minusBounds().contains(p)) { zoomOut(); return; }
    if (plusBounds().contains(p))  { zoomIn();  return; }

    if (prevChartBounds().contains(p)) { gotoAdjacentChart(-1); return; }
    if (nextChartBounds().contains(p)) { gotoAdjacentChart(1);  return; }
    if (!inTrackArea(p)) return;

    // In the overview the chunks are the only objects there are, so they take the click
    // before the section mapping sees it. A right click renames; a left click anywhere on a
    // block selects it, the name included. Once names filled their blocks, a left click that
    // renamed on the name and jumped elsewhere renamed far more often than anyone meant to.
    if (songOverview())
    {
        int chunk = songChunkAt(p);
        if (chunk >= 0)
        {
            if (e.mods.isRightButtonDown()) beginSongRename(chunk);
            else if (onSeekTo)              onSeekTo(songs->getSongs()[(size_t)chunk].startQN);
            return;
        }
    }

    dispatch(mapper.resolve(EventType::Down, buttonOf(e), modsOf(e), sectionHeaderAt(p) >= 0), e);
}

void UtilityStripComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragActive) return;
    dispatch(dragCommand, e);
}

void UtilityStripComponent::mouseUp(const juce::MouseEvent& e)
{
    if (!dragActive) return;
    dragActive = false;

    StripCommand commit = StripCommand::None;
    switch (dragCommand)
    {
        case StripCommand::UpdateTimeSelection: commit = StripCommand::CommitTimeSelection; break;
        default: break;
    }

    dragCommand = StripCommand::None;
    if (commit != StripCommand::None) dispatch(commit, e);
    repaint();
}

void UtilityStripComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    // Two quick zoom clicks are two zooms, already handled in mouseDown, not a double click
    // on whatever section sits under the buttons.
    if (!inTrackArea(e.getPosition()) || zoomBounds().contains(e.getPosition())) return;

    // Opening a song lands the playhead at its start, because a click is the gesture that
    // moves the cursor, and frames the whole chart. Anywhere on the block, the name included:
    // renaming is the right click.
    if (songOverview())
    {
        int chunk = songChunkAt(e.getPosition());
        const auto* song = songs != nullptr ? songs->at(chunk) : nullptr;
        if (song != nullptr)
        {
            if (onSeekTo) onSeekTo(clampSeek(song->startQN));
            setView(song->startQN, song->endQN - song->startQN);
            return;
        }
    }
}

void UtilityStripComponent::mouseMove(const juce::MouseEvent& e)
{
    // Still parked where the scroll left it, so this is the scroll's own trailing move
    // rather than the pointer going anywhere.
    if (hoverHeld)
    {
        if (e.getPosition() == hoverHeldFrom) return;
        hoverHeld = false;
    }

    // Over the zoom buttons the pointer is on a control, not on the map, so the bar and
    // section hover under it goes away while they light up.
    bool onZoom = zoomBounds().contains(e.getPosition());
    if (onZoom != zoomHovered)
    {
        zoomHovered = onZoom;
        repaint();
    }

    int y = !onZoom && inTrackArea(e.getPosition()) ? e.getPosition().y : -1;
    int section = y >= 0 ? sectionHeaderAt(e.getPosition()) : -1;
    int chunk = y >= 0 ? songChunkAt(e.getPosition()) : -1;

    if (y == hoverY && section == hoverSection && chunk == hoverSongChunk) return;

    hoverY = y;
    hoverSection = section;
    hoverSongChunk = chunk;
    repaint();
}

// Forgets where the pointer was, so the lit section falls back to the playhead. Hover comes
// back on the next real mouseMove.
void UtilityStripComponent::clearHover()
{
    if (hoverY < 0 && hoverSection < 0 && hoverSongChunk < 0) return;
    hoverY = -1;
    hoverSection = -1;
    hoverSongChunk = -1;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

void UtilityStripComponent::mouseExit(const juce::MouseEvent&)
{
    hoverHeld = false;   // leaving and coming back is pointing again
    zoomHovered = false;
    clearHover();
    repaint();
}

// A band between the two drag points, drawn over everything so it reads as a transient overlay.
void UtilityStripComponent::drawTimeSelection(juce::Graphics& g) const
{
    if (!dragActive || dragCommand != StripCommand::UpdateTimeSelection) return;

    float y0 = (float)std::min(dragAnchorY, dragCurrentY);
    float y1 = (float)std::max(dragAnchorY, dragCurrentY);
    g.setColour(UtilityColours::loopFill);
    g.fillRect(0.0f, y0, (float)getWidth(), y1 - y0);
}
