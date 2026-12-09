/*
    ==============================================================================

        UtilityStripComponent.h
        Author: Noah Baxter

        Vertical time-axis strip beside the highways: a read-only overview of the
        editor's current view at song scale, and a way around the project. Nothing
        is written from it; the highways author.

        The view is a window on the whole project: a position and a span, free to sit
        anywhere and at any width. A chart is a region the window may be inside, never
        a mode you enter, and the only thing holding it is the timeline itself. Zoomed
        out far enough it draws each chart as a named block instead of sections.

        The view scrolls on its own and only follows the playhead during playback,
        which is where song structure is read, so bar lines are drawn in chunks rather
        than per bar: a line every bar is a wash, a line every 4 or 8 is a ruler.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include <optional>
#include "../Midi/SongSections.h"
#include "../Midi/SongList.h"
#include "../Midi/Utils/TimeConverter.h"   // defines TempoTimeSignatureMap, which the helper assumes
#include "../Midi/Utils/TempoTimeSignatureEventHelper.h"
#include "../Midi/Providers/REAPER/MidiCache.h"
#include "../Midi/Providers/TrackNoteProvider.h"   // defines ClipSpan
#include "../Midi/Utils/InstrumentMapper.h"
#include "../Midi/Utils/GridMath.h"
#include "Managers/AssetManager.h"
#include "../Editor/StripCommandMapper.h"
#include "StripViewMath.h"
#include "PhraseMath.h"
#include "ViewLayers.h"
#include "../UI/ControlConstants.h"
#include "../UI/Theme.h"

// Neutral and dark, in the same family as the neck rather than a UI blue.
namespace UtilityColours
{
    inline const juce::Colour background   = juce::Colour(0xFF121214);
    // The ground a chart sits on, a shade up from the strip's own background. Everywhere
    // else is timeline with nothing charted on it, and which side of an edge you are on has
    // to read at a glance: a hairline alone does not say that, it only says "something here".
    inline const juce::Colour chartGround  = juce::Colour(0xFF2A2A33);
    // Off-chart timeline is striped, so a gap between songs reads as "nothing here" at any zoom.
    inline const juce::Colour gapHatch     = juce::Colour(0xFF2C2C34);
    // Every other song's ground a step lighter, so neighbours separate without any colour; the
    // song you are in and the one under the pointer a step lighter again. Neutral, not blue:
    // blue is what sections are.
    inline const juce::Colour songGroundAlt     = juce::Colour(0xFF323239);
    inline const juce::Colour songGroundCurrent = juce::Colour(0xFF3B3B44);
    inline const juce::Colour songGroundHover   = juce::Colour(0xFF45454F);
    // Where a song starts. Grey: the notes are the only colour on the map.
    inline const juce::Colour songRule     = juce::Colour(0xFF9A9AA4);
    inline const juce::Colour border       = juce::Colour(0xFF303036);
    inline const juce::Colour chunkLine    = juce::Colour(0xFF3A3A42);
    inline const juce::Colour chunkLineBig = juce::Colour(0xFF56565F);
    // The grid's own lines, a step above the chart ground: the beat, the bar, and every fourth
    // bar, each a step brighter so a subdivision never reads as a bar. The shared greys above
    // sat at or below the ground and the grid all but vanished.
    inline const juce::Colour gridBeat     = juce::Colour(0xFF383841);
    inline const juce::Colour gridBar      = juce::Colour(0xFF464650);
    inline const juce::Colour gridBarMajor = juce::Colour(0xFF5E5E68);
    // Structure stays neutral like the neck; the section label is the one accent.
    inline const juce::Colour sectionLine  = juce::Colour(0xFF6E8FB5);
    // Faint on purpose: the band sits under the note map, so anything heavier reads as a
    // colour the notes are, rather than as ground they sit on.
    inline const juce::Colour sectionBand  = juce::Colour(0x0D2F5F96);
    // The section the playhead is in, filled a step brighter than the rest.
    inline const juce::Colour sectionBandCurrent = juce::Colour(0x2C3E77B8);
    // Same blue as a section line but dashed and thinner: a clip edge is a fact about the
    // timeline, not a thing you charted.
    inline const juce::Colour clipEdge     = juce::Colour(0x996E8FB5);
    inline const juce::Colour sectionText  = SECTION_ACCENT_COLOUR;
    // Behind a section name: dark enough to read the name over notes, light enough to see them.
    inline const juce::Colour sectionNamePlate = juce::Colour(0x8C2A2A30);
    inline const juce::Colour uiText       = juce::Colour(0xFFE2E2E8);
    // The chart name in the footer, in the same white as the name over the highway.
    inline const juce::Colour chartName    = juce::Colour(Theme::textWhite);
    inline const juce::Colour hoverLine    = juce::Colour(0xFFBFD4EC);
    inline const juce::Colour measureText  = juce::Colour(0xFF5E5E68);
    inline const juce::Colour playhead     = juce::Colour(0xFFFFFFFF);
    // The bar-number tab is a readout, not the playhead itself, so it sits a good way
    // below white: a solid white plate that size is the brightest thing on the strip.
    inline const juce::Colour playheadTab  = juce::Colour(0xFF9CA1AB);
    inline const juce::Colour playheadGlow = juce::Colour(0x2AFFFFFF);
    inline const juce::Colour label        = juce::Colour(0xFF7D7D85);
    inline const juce::Colour panelFill    = juce::Colour(0xFF1B1B1F);
    inline const juce::Colour noteMark     = juce::Colour(0xFF6E6E7A);
    inline const juce::Colour loopFill     = juce::Colour(0x2FD8B65A);
    // Follow still switched on but taken out of gear by a scroll: armed rather than acting,
    // which is a different thing from off and reads as a warning rather than as a layer.
    inline const juce::Colour followHeldFill = juce::Colour(0x3AD8B65A);
    inline const juce::Colour followHeldLine = juce::Colour(0xFFD8B65A);
    inline const juce::Colour followHeldText = juce::Colour(0xFFE8CE96);

    // Phrase columns, in the colours the games draw them: star power white, solo the deeper
    // blue of a solo lane, a fill purple and a BRE orange.
    inline const juce::Colour phraseStarPower = juce::Colour(0xCCFFFFFF);
    inline const juce::Colour phraseSolo      = juce::Colour(0xCC3F7FE0);
    inline const juce::Colour phraseFill      = juce::Colour(0xCCA06CD8);
    inline const juce::Colour phraseBre       = juce::Colour(0xCCE08A3C);
    // 120-124 on a part that has no fills, sitting before the coda: not a BRE yet, so it is
    // drawn as the data it is rather than as something that plays.
    inline const juce::Colour phraseInert     = juce::Colour(0x665E5E68);
    inline const juce::Colour phraseColumnLine = juce::Colour(0xFF26262C);
    inline const juce::Colour codaLine        = juce::Colour(0xFFE08A3C);
}

class UtilityStripComponent : public juce::Component
{
public:
    UtilityStripComponent()
    {
        setInterceptsMouseClicks(true, false);
        // paint() opens with an unconditional fillAll, so every pixel of our bounds is ours.
        // Saying so keeps the editor's background from being repainted underneath us each frame.
        setOpaque(true);
        rebuildMetrics();  // before the first resize, so nothing reads an unset size
    }

    void setSections(const SongSections* s)          { sections = s; }
    void setTempoMap(const TempoTimeSignatureMap* m) { tempoMap = m; }
    void setPlayhead(PPQ ppq)
    {
        playheadPPQ = ppq;

        // Nothing to drop out of any more: the view is a window on the project, so playing
        // from one chart into the next just scrolls, and follow carries the view across the
        // boundary the same way it carries it across a section.
        if (playing && followOn() && followEngaged) centreViewOn(ppq.toDouble());
    }

    // Pressing play re-arms follow. Scrolling during playback switches it off until then,
    // which is how every DAW handles someone reading ahead while the transport runs: it
    // stops chasing, and it starts again when you next ask for playback rather than making
    // you go and re-tick anything.
    void setPlaying(bool nowPlaying)
    {
        if (playing == nowPlaying) return;
        playing = nowPlaying;
        if (playing) followEngaged = true;
    }

    // Whole-song notes, drawn as a density map rather than a chart, or as phrase columns in
    // the phrase views. One per visible highway. The strip splits its width between them, so
    // a single instrument spreads across it and four share it.
    struct NoteSource
    {
        const std::vector<MidiCache::CachedNote>* notes = nullptr;
        Part part = Part::GUITAR;
        SkillLevel skill = SkillLevel::EXPERT;
    };

    void setNoteSources(std::vector<NoteSource> s) { noteSources = std::move(s); }

    // The editor's view, which decides what the strip draws. It never decides what a click
    // does: the strip only navigates.
    void setEditorView(EditorView v)
    {
        if (editorView == v) return;
        editorView = v;
        repaint();
    }

    // The strip's column of the View menu.
    void applyView(const ViewOptions& v)
    {
        if (view == v) return;
        view = v;
        repaint();
    }

    // Merged MIDI clip extents for the whole project. Where several charts share one
    // timeline this is the only thing that says where each of them stops.
    void setClipSpans(const std::vector<ClipSpan>* s) { clipSpans = s; }

    // EVENTS items cannot overlap, so which song you are in is a fact about where the
    // playhead is rather than something to be chosen. There is no selection to keep.
    void setSongs(const SongList* s) { songs = s; }

    // Section the playhead is inside, for the banner over the highway. Empty when there is
    // none.
    juce::String currentSectionName() const;

    // The chart the playhead is in, for the banner over the highway. Empty in the gap between
    // two charts: you are not in one, and the nearest is not the same claim.
    juce::String currentSongName() const
    {
        const auto* song = songAtPlayhead();
        return song != nullptr ? song->name : juce::String();
    }

    // Lane colours come from the same place the gems and strikeline pads get them, so the
    // map cannot drift from the highway it summarises.
    void setAssetManager(AssetManager* am) { assetManager = am; }

    static constexpr int DEFAULT_ZOOM_BARS = SongList::DEFAULT_ZOOM_BARS;

    void zoomIn()  { stepSpanAbout(0.5, -1); }
    void zoomOut() { stepSpanAbout(0.5, 1); }

    /*
        What the map shows is decided by one zoom level, not by each layer on its own:

          Project  every chart: a named block each, nothing inside them.
          Coarse   a few charts: charts named on the map, notes faded to texture, section
                   lines dimmed with no names, no grid.
          Fine     a chart or closer: notes, section lines and the names that fit, the grid
                   where a section has room, chart names faded over the top.

        Coarse and Fine split on how far in you are alone, as height per bar, so scrolling at
        one zoom never changes the level. Where things crowd inside a level, they give way to
        each other by priority instead.
    */
    enum class ZoomLevel { Project, Coarse, Fine };
    ZoomLevel zoomLevel() const;
    double visibleBars() const { return viewSpanQN / std::max(MIN_BAR_QN, barQN()); }
    // Floor on the bar length, so a missing or degenerate tempo map cannot divide by zero.
    static constexpr double MIN_BAR_QN = 0.25;

    // What the song and session rungs turned into. A view of one chart is a thing to ask
    // for, not a place to be, so it is a command like any other rather than a mode with its
    // own rules about what the wheel may do next.
    void fitChart();
    void fitProject();

    // The neighbouring chart's start, which is the navigation you want once nothing confines
    // the view: a chart is a place on the timeline rather than somewhere you enter.
    void gotoAdjacentChart(int direction);

    // Straight to the whole project and back to where you were working, since those are the
    // two ends anyone actually wants to reach in one keystroke.
    void toggleZoom()
    {
        if (GridMath::atLeast(viewSpanQN, projectEndQN())) fitChart();
        else                                               fitProject();
    }


    // Zooming keeps the moment under the pointer where it is, the way a map does, by moving
    // the view rather than the playhead. Entering a chart from the session view is the one
    // exception, since which chart the strip is in is read off the playhead.
    void zoomAbout(int y, int direction);

    // Scrolling the map seeks, freely: the wheel's travel scaled by the visible span, so
    // one notch covers the same proportion of screen at every zoom. Clicking snaps to a bar.
    std::function<void(double targetQN)> onSeekTo;

    std::function<void(double startQN, double endQN)> onTimeSelection;

    // Naming a song names its EVENTS item, addressed by where the item starts. Project
    // metadata rather than chart data, so it is the one thing the strip still writes.
    std::function<void(double startQN, const juce::String& name)> onSongRenamed;

    // Follow was switched on or off, for saving. The latch is deliberately not reported: what
    // you asked for persists, where you are does not.
    std::function<void(bool on)> onFollowChanged;
    void setFollowOn(bool on) { followSetting = on; }

    StripCommandMapper& commandMapper() { return mapper; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;

private:
    friend class EditorRenderHarness;

    void clearHover();

    // Pixels of map travel per unit of wheel delta. JUCE's own viewport rate (14px of a
    // 16px step), so the strip scrolls at the speed everything else in the OS does.
    static constexpr double WHEEL_PIXELS_PER_UNIT = 224.0;

    // How long after landing on a start a second step back means the one before it rather
    // than that same start again. Long enough to press twice deliberately, short enough that
    // coming back later restarts what you are listening to. Shared by sections and charts:
    // both are things you step back through while the transport keeps moving underneath.
    static constexpr double BACKSTEP_GRACE_S = 1.5;
    // Lane colour, dimmed by alpha alone. Desaturating turned every mark towards the band
    // behind it, so the map stopped reading as the highway it summarises.
    static constexpr float NOTE_MAP_SATURATION = 0.9f;
    static constexpr float NOTE_MAP_ALPHA = 0.8f;
    // Each mark starts this far into its lane and leaves this much of the lane empty, so
    // neighbouring lanes read apart. The gap doubles as the narrowest a mark gets.
    static constexpr float NOTE_MAP_LANE_INSET = 0.5f;
    static constexpr float NOTE_MAP_LANE_GAP = 1.5f;
    // Section names: in from the plate's sides, above and below the text, and the plate's corner.
    static constexpr int SECTION_NAME_INSET_X = 3;
    static constexpr int SECTION_NAME_PAD_Y = 1;
    static constexpr float SECTION_NAME_PLATE_RADIUS = 2.0f;
    // More columns than any part has (elite is ten), for the map's per-lane scratch arrays.
    static constexpr int MAX_MAP_LANES = 12;

    static constexpr float CLIP_EDGE_DASH = 4.0f;
    static constexpr float GAP_STRIPE_SPACING = 6.0f;
    // The dark seam left between neighbouring songs in the overview.
    static constexpr int   SONG_SEAM = 2;
    static constexpr float SONG_START_H = 3.0f;
    // Heavier at Fine, where the line between two charts is the only thing marking it among the
    // section lines.
    static constexpr float SONG_START_FINE_H = 5.0f;
    static constexpr float SECTION_LINE_ALPHA = 0.7f;
    static constexpr float SECTION_LINE_COARSE_ALPHA = 0.3f;

    static juce::Colour songGround(size_t index)
    { return index % 2 == 0 ? UtilityColours::chartGround : UtilityColours::songGroundAlt; }
    // A section within this of a clip edge counts as marking it, so the two never double up.
    static constexpr double CLIP_EDGE_TOLERANCE_QN = 0.01;
    // Every constant below is a size at REF_WIDTH, the width the strip was drawn for. The
    // editor hands it a share of the window instead now, so the whole panel scales bodily
    // from that reference rather than each number being tuned by eye: a font and the row it
    // sits in cannot drift apart if they come off the same multiplier.
    static constexpr float REF_WIDTH = 188.0f;
    // Text stops tracking the column past these. A wide strip should spend the extra width
    // on longer section names, not on headlines, and a narrow one still has to be readable.
    static constexpr float MIN_SCALE = 0.8f;
    static constexpr float MAX_SCALE = 1.6f;

    // What those constants come out as at the width we were actually given. Resolved once
    // per resize: paint() runs off the render clock, and a juce::Font built per item costs
    // more than everything it draws.
    struct Metrics
    {
        float scale = 1.0f;

        juce::Font sectionLabel, columnLabel, measure, measureBold, footerButton, playheadTab,
                   songName;

        int labelH, sectionPlateH, labelMinGap, labelLineGap, labelInsetX, labelTextPad;
        int segmentGap;
        int buttonW, zoomInset;
        int songInfoH, songNameH, songInfoPad;
        int songChunkInset, measureDrop, measureRowH, playheadTabH;

        float sectionLineH;
        float stickyHoverLineGap, stickyHoverLineH;
    };

    Metrics m;
    void rebuildMetrics();

    // Plate widths by name rather than by index: sections are edited between resizes and a
    // name is what the width depends on. Measuring one costs a font build, and labelPlates
    // walks every section three times a frame.
    mutable std::map<juce::String, int> plateWidthCache;
    static constexpr size_t PLATE_CACHE_MAX = 2048;
    int plateTextWidth(const juce::String& name) const;

    // What you are in: the chart's name between the arrows that step to its neighbours.
    static constexpr int SONG_INFO_H = 28;
    static constexpr int SONG_NAME_H = 20;
    static constexpr int SONG_INFO_PAD = 4;
    static constexpr float SONG_NAME_PT = 12.0f;
    int footerAreaHeight() const { return m.songInfoH; }
    int songInfoTop() const { return getHeight() - footerAreaHeight(); }
    void drawSongInfo(juce::Graphics& g) const;
    static constexpr int BUTTON_W = 24;
    static constexpr float FOOTER_BUTTON_PT = 16.0f;

    // Every size the strip draws text at, in one place and all through Theme::getUIFont, so
    // the panel uses the app's typeface rather than whatever JUCE defaults to.
    static constexpr float SECTION_LABEL_PT = 16.0f;
    static constexpr float COLUMN_LABEL_PT = 11.0f;
    static constexpr float MEASURE_PT = 10.0f;
    // How far above its line a ruler number sits: clear of the line without reading as part
    // of the bar above it.
    static constexpr int MEASURE_DROP = 14;
    static constexpr float PLAYHEAD_TAB_PT = 11.0f;
    static constexpr int SEGMENT_GAP = 2;
    static constexpr float FOLLOW_GLYPH_INSET = 0.28f;   // of the button, each side
    static constexpr float FOLLOW_GLYPH_STROKE = 1.5f;   // scaled by the strip, floored at 1px
    static constexpr float FOLLOW_GLYPH_HEAD_X = 0.45f;  // arrowhead base, of the glyph width
    static constexpr float FOLLOW_GLYPH_HEAD_H = 0.5f;   // arrowhead half-height, of the glyph height
    static constexpr int FOLLOW_GLYPH_DASHES = 2;

    EditorView editorView = EditorView::Notes;
    bool followSetting = true;

    struct View { double startQN, endQN; };
    View visibleRange() const;

    // Sets the window outright, clamped into the project. Everything that moves the view
    // ends up here, so there is one place that decides what a legal view is.
    void setView(double startQN, double spanQN);

    // Moves the view, never the playhead, and stops at the edges of the song it is in.
    // Answers false when it changed nothing, which is what keeps a wheel notch against a
    // wall from counting as a scroll.
    bool scrollViewBy(double deltaQN);

    // Puts `qn` at the follow position, or as near as the song's edges allow: at the start
    // and end of a chart the view runs out of room, so the playhead travels from the bottom
    // up to the middle and from the middle up to the top rather than the view scrolling
    // past the chart to keep it centred.
    void centreViewOn(double qn);

    // Fraction of the view above the bottom edge, so a little below centre: more of what is
    // coming than of what has gone, without losing sight of what you just played.
    static constexpr double FOLLOW_POSITION = 0.35;

    int trackTop() const { return 0; }
    int trackHeight() const { return std::max(1, getHeight() - footerAreaHeight() - trackTop()); }

    double yForQN(double qn, const View& v) const
    {
        double span = std::max(1.0e-6, v.endQN - v.startQN);
        return trackTop() + trackHeight() - (qn - v.startQN) / span * trackHeight();
    }

    double qnForY(double y, const View& v) const
    {
        double span = std::max(1.0e-6, v.endQN - v.startQN);
        return v.startQN + (trackTop() + trackHeight() - y) / trackHeight() * span;
    }

    // Position under `y`, snapped to the grid that is drawn at this zoom, plus sections.
    double snappedBarQN(int y, const View& v) const;
    double barLineAtOrBefore(double qn) const;
    double chunkLineAtOrBefore(double qn, const View& v) const;
    // The grid step in quarter notes at this zoom. Below a bar it is a beat, or a division
    // of one, rather than a fraction of the bar.
    double visibleChunk(const View& v) const;
    // Everywhere shift+scroll will stop, sorted and deduped. Chart edges, section edges, and
    // out past the charts, the scraps of MIDI that sit on their own.
    std::vector<double> snapPoints() const;
    double snapStep(int direction) const;

    // Unlike songAt, a shared boundary goes to the chart that ends there. A snap step landing
    // exactly on a chart's end has not left it yet: that is the stop before the one that leaves.
    const SongList::Song* chartContaining(double qn) const;

    // Holds a snap step that would leave the chart you are in at that chart's edge, so
    // crossing takes a deliberate second notch rather than happening on the way past.
    double resistChartCross(double targetQN);
    static constexpr int CHART_CROSS_NOTCHES = 2;
    static constexpr int CHART_CROSS_RESET_MS = 400;

    // Silence this long ends a cluster. Anything shorter is a rest inside one, not a gap
    // between two: too small and a sparse intro becomes a stop per phrase, too large and two
    // separate scraps read as one.
    static constexpr double CLUSTER_GAP_BARS = 4.0;

    // Nearest bar line, which is where a cluster edge is reported rather than at whatever
    // offbeat the first note happens to sit on.
    double nearestBarLine(double qn) const;

    // Last charted QN: where the final section has to stop.
    double contentEndQN() const;
    double clipEndAt(double qn) const;

    // Every seek the strip issues goes through here, so the project bounds scrubbing,
    // clicking and section stepping alike rather than only one of them.
    double clampSeek(double qn) const;

    // Zoomed out far enough that per-section detail is a wash, so the strip stops being a
    // view of one chart's sections and becomes a map of the project's charts. A span test
    // rather than a mode: there is no longer a rung to be on.
    bool songOverview() const
    { return hasSongs() && viewSpanQN >= projectEndQN() * SONG_OVERVIEW_SPAN; }

    // Most of the project on screen at once. Below this the blocks are wider than the view
    // and the shelf stops telling you anything the section lines do not.
    static constexpr double SONG_OVERVIEW_SPAN = 0.6;

    // What each level draws, read by the paint and by the hover and snapping alike, so what you
    // can land on is always what you can see. Fine has the grid, sections and their names.
    // Coarse keeps the section lines, dimmed, names the charts on the map instead of the
    // sections, and has no grid.
    bool gridShown() const         { return zoomLevel() == ZoomLevel::Fine; }
    bool sectionLinesShown() const { return zoomLevel() != ZoomLevel::Project; }
    bool sectionNamesShown() const { return zoomLevel() == ZoomLevel::Fine; }
    bool chartNamesOnMap() const   { return zoomLevel() == ZoomLevel::Coarse; }
    void drawChartNames(juce::Graphics& g, const View& v) const;
    // Fine from this much height per bar. At the strip's usual size it falls between the 192
    // and 96 bar notches, where single notes start to read.
    static constexpr double FINE_PX_PER_BAR = 4.0;
    static constexpr float  COARSE_NOTE_FADE = 0.3f;

    std::vector<juce::Rectangle<int>> songChunkBounds(const View& v) const;
    int songChunkAt(juce::Point<int> p) const;

    // Where a song block's name sits, on its bottom edge: time runs upward, so that is where the
    // song starts, the same side of its line a section names itself on. The full width and as
    // many lines as the name wraps to, up to what the block holds: a block is otherwise empty,
    // so a long name may as well fill it. None in a block too short for a line.
    // How far a section name's text sits above its line, so a song name can sit the same.
    int sectionNameLift() const { return (m.sectionPlateH + m.labelLineGap - m.labelH) / 2; }

    juce::Rectangle<int> songNamePlate(juce::Rectangle<int> block, const juce::String& name) const
    {
        auto r = block.withTrimmedTop(SONG_SEAM);
        const int room = r.getHeight() / m.labelH;
        const int lines = std::min(room, (int)songNameRows(name, r.getWidth() - m.songChunkInset * 2).size());
        return r.withTrimmedTop(r.getHeight() - m.labelH * lines);
    }
    // A song name broken into rows at this width, filled from the bottom: the bottom row takes
    // as many words as fit and the rest go above, so the row on the song's start line is the
    // full one. Cached: laid out once per name and width rather than every paint.
    const std::vector<juce::String>& songNameRows(const juce::String& name, int width) const;
    mutable std::map<std::pair<juce::String, int>, std::vector<juce::String>> songNameRowCache;
    static constexpr float NAME_WRAP_SLACK = 1.0f;
    static constexpr float NAME_ROW_MIN_SCALE = 0.97f;
    // Draws a name into its plate, row by row. Too many rows for the plate cuts it short with
    // an ellipsis instead.
    void drawSongName(juce::Graphics& g, const juce::String& name, juce::Rectangle<int> plate) const;
    void drawSongChunks(juce::Graphics& g, const View& v) const;
    void beginSongRename(int index);

    static constexpr int SONG_CHUNK_INSET = 5;

    // Measured and drawn through the same font, or a plate sized with one and filled with
    // another ellipsises names that would have fit.
    const juce::Font& sectionLabelFont() const { return m.sectionLabel; }

    // The song covering `qn`, or nullptr in a gap.
    const SongList::Song* songAt(double qn) const
    {
        return songs != nullptr ? songs->songAt(qn) : nullptr;
    }

    // The chart nearest `qn`, used where a command has to pick one and the position may sit
    // in a gap: fitting a chart, and stepping to the next.
    const SongList::Song* nearestSong(double qn) const
    {
        if (const auto* hit = songAt(qn)) return hit;
        if (songs == nullptr) return nullptr;

        const SongList::Song* best = nullptr;
        double bestGap = 0.0;

        for (const auto& song : songs->getSongs())
        {
            double gap = qn < song.startQN ? song.startQN - qn : qn - song.endQN;
            if (best == nullptr || gap < bestGap) { best = &song; bestGap = gap; }
        }
        return best;
    }

    const SongList::Song* songAtPlayhead() const { return songAt(playheadPPQ.toDouble()); }

    bool hasSongs() const { return songs != nullptr && songs->size() > 0; }

    // Where the project stops. The only bound the view has now: scrolling and seeking are
    // held inside the timeline and nothing narrower, so crossing between charts is a thing
    // you do rather than a thing you are prevented from doing.
    double projectEndQN() const { return std::max(contentEndQN(), 1.0); }

    // The closest zoom: about a phrase and its neighbours.
    static constexpr double MIN_ZOOM_BARS = 12.0;

    // Bars are the unit the ladder is written in, so every rung needs a bar length to become
    // a span. One fixed bar, the project's first: taken wherever the view started, a change of
    // metre there made a rung narrower in bars than the one before it.
    double barQN() const;
    double minSpanQN() const;
    std::vector<double> zoomSpans() const;

    // `anchor` is 0 at the bottom of the track and 1 at the top: the point the zoom holds
    // still, so the moment under the pointer stays under the pointer.
    void stepSpanAbout(double anchor, int direction);

    static constexpr int MAX_BARS_WALKED = 100000;

    bool inTrackArea(juce::Point<int> p) const
    {
        return p.y >= trackTop() && p.y <= trackTop() + trackHeight();
    }

    void drawHover(juce::Graphics& g, const View& v) const;

    // Measure of the last structural edge at or before `qn`: a section start, or a chart
    // start or end. What the chunk grouping counts from.
    int groupAnchorMeasure(double qn) const;
    int measureAtQN(double qn) const;
    // "6" on a downbeat, "6.2" on a beat, "6.2.5" off one. Takes a position rather than a
    // measure, because once the grid subdivides the bar number alone stops saying where you
    // are: every line in the bar would read the same.
    juce::String positionLabel(double qn) const;
    static constexpr float CURSOR_NUMBER_PLATE_ALPHA = 0.8f;
    static constexpr int   CURSOR_NUMBER_PAD_X = 8;      // added to the text width
    static constexpr int   CURSOR_NUMBER_INSET_R = 3;    // from the strip's right edge
    static constexpr int   CURSOR_NUMBER_H = 12;
    void drawMeasureNumber(juce::Graphics& g, float y, double qn) const;

    // The right-hand gutter is shared by the cursor's number, the playhead's tab and the zoom
    // buttons, and names that run the full width. The rows are resolved before anything is
    // drawn, and a number that would collide with a row already taken is dropped rather than
    // stacked under it.
    struct NumberDraw { float y; double qn; };
    mutable std::vector<NumberDraw> numberDraws;
    mutable std::vector<juce::Range<int>> numberRows;

    void resolveMeasureNumbers(const View& v) const;
    juce::Range<int> numberRowAt(float y) const;
    bool claimNumberRow(juce::Range<int> row) const;
    bool claimNumber(float y, double qn) const;
    void drawMeasureNumbers(juce::Graphics& g) const;

    // Plates for this paint, built once by resolveMeasureNumbers and read by drawSections
    // rather than rebuilt.
    mutable std::vector<juce::Rectangle<int>> framePlates;

    static constexpr int MEASURE_ROW_H = 12;
    static constexpr int PLAYHEAD_TAB_H = 16;

    int sectionHeaderAt(juce::Point<int> p) const;
    juce::Rectangle<int> sectionHeaderBounds(size_t index, const View& v) const;
    juce::Rectangle<int> sectionRowBounds(size_t index) const;
    int stickyIndex(const View& v) const;

    // Where a section stops: the next one, or the end of its own clip if that comes first.
    double sectionEndQN(size_t index, const View& v) const;

    // Plate per section, empty where the name was dropped for crowding.
    std::vector<juce::Rectangle<int>> labelPlates(const View& v) const;

    static constexpr float SECTION_LINE_H = 2.0f;

    static constexpr int LABEL_H = 19;
    static constexpr int LABEL_MIN_GAP = 2;
    // A plate sits this far above the line it names, and this far in from each edge of the
    // strip. The gap is what the pinned label has to clear to leave the next name its room.
    static constexpr int LABEL_LINE_GAP = 2;
    static constexpr int LABEL_INSET_X = 3;
    // The name's inset either side, plus a pixel each so a measured width never ellipsises.
    static constexpr int LABEL_TEXT_PAD = 8;
    // Clear of the pinned plate, close enough to read as that label's own underline.
    static constexpr float STICKY_HOVER_LINE_GAP = 2.0f;
    static constexpr float STICKY_HOVER_LINE_H = 2.0f;
    // A section this close to the snapped hover bar counts as the one being pointed at.

    // Follow and zoom float over the top-right of the track instead of taking a row. Opaque, so
    // the map scrolling under them does not show through.
    static constexpr int ZOOM_INSET = 4;
    bool zoomHovered = false;

    juce::Rectangle<int> zoomBounds() const
    {
        int w = m.buttonW * 3 + m.segmentGap * 2;
        return { getWidth() - m.zoomInset - w, trackTop() + m.zoomInset, w, m.buttonW };
    }
    juce::Rectangle<int> followButtonBounds() const { return zoomBounds().withWidth(m.buttonW); }
    juce::Rectangle<int> minusBounds() const
    { return zoomBounds().withTrimmedLeft(m.buttonW + m.segmentGap).withWidth(m.buttonW); }
    juce::Rectangle<int> plusBounds() const
    { return zoomBounds().withTrimmedLeft((m.buttonW + m.segmentGap) * 2); }
    void drawZoomOverlay(juce::Graphics& g) const;
    void drawFollowButton(juce::Graphics& g) const;

    // Square arrows at either end of the name row. Arrows alone, no words: the name between
    // them says what they move off.
    juce::Rectangle<int> prevChartBounds() const
    { return { m.songInfoPad, songInfoTop() + m.songInfoPad, m.songNameH, m.songNameH }; }
    juce::Rectangle<int> nextChartBounds() const
    { return { getWidth() - m.songInfoPad - m.songNameH, songInfoTop() + m.songInfoPad,
               m.songNameH, m.songNameH }; }

    void drawChartGround(juce::Graphics& g, const View& v) const;
    void drawChunkLines(juce::Graphics& g, const View& v) const;
    bool gridRoomAt(double qn, float y, const View& v) const;
    // A section shorter than this gets no grid, and no grid line comes closer than the clearance
    // to its section's lines or name.
    static constexpr float GRID_MIN_SECTION_PX = 60.0f;
    static constexpr float GRID_SECTION_CLEARANCE_PX = 6.0f;
    void drawSectionBands(juce::Graphics& g, const View& v) const;
    void drawSections(juce::Graphics& g, const View& v) const;
    void drawClipEdges(juce::Graphics& g, const View& v) const;
    void drawSongEdges(juce::Graphics& g, const View& v) const;
    int litSectionIndex(const View& v) const;
    // `strength` scales the whole map, so it can sit faint under something else.
    void drawNotes(juce::Graphics& g, const View& v, float strength = 1.0f) const;

    //==========================================================================
    // Phrase columns, drawn in place of the note map in the SP and Phrase views

    bool showsPhrases() const
    { return editorView == EditorView::StarPower || editorView == EditorView::Phrase; }

    ViewOptions view = ViewOptions::defaults();
    bool shows(ViewLayers::Layer l) const { return view.has(l, ViewLayers::Surface::Strip); }

    // The note map's side inset, so phrase columns line up with the notes they replace.
    static constexpr float PHRASE_COLUMN_INSET = 3.0f;
    // How far a column name may squash to fit its column before it is cut.
    static constexpr float PHRASE_LEGEND_MIN_SCALE = 0.5f;
    // Most of a phrase sub-column's width a bar may give up to padding, each side.
    static constexpr float PHRASE_BAR_MAX_PAD = 0.2f;

    // The kinds the current view shows. Each visible highway gets its own column, like the
    // note map, and each kind a sub-column inside it.
    std::vector<PhraseMath::Kind> phraseColumns() const;
    // The kinds the strip's Markings layers have on, whatever the view.
    std::vector<PhraseMath::Kind> shownPhraseKinds() const;

    // Horizontal extent of one kind's sub-column inside one note source's column.
    struct PhraseColumnSpan { float x, w; };
    PhraseColumnSpan phraseColumnSpan(size_t source, size_t kind, size_t kindCount) const;

    // One kind's phrases on one part, read off its reference pitch.
    std::vector<PhraseMath::PhraseSpan> phraseSpans(PhraseMath::Kind kind,
                                                         const NoteSource& source) const;
    // The coda of the chart `qn` sits in. A project of several charts has one per chart, and
    // the first one must not turn every later chart's fills into BREs.
    std::optional<double> codaQN(double qn) const;
    std::vector<double> codasInView(const View& v) const;

    juce::Colour phraseColour(PhraseMath::Kind kind, Part part) const;
    void drawPhrases(juce::Graphics& g, const View& v) const;
    void drawPhraseBands(juce::Graphics& g, const View& v) const;
    // How strongly a phrase band shows behind the note map.
    static constexpr float PHRASE_BAND_ALPHA = 0.3f;
    // How strongly the note map shows behind the phrase views' columns.
    static constexpr float PHRASE_VIEW_NOTE_ALPHA = 0.25f;

    // The row naming each phrase column, kept to its own band at the foot of the track so a
    // pinned section name sits above it instead of across it. Only where there is more than
    // one column: the SP view's single column is named by the view itself.
    int phraseLegendHeight() const;
    // Where section names stop: the bottom of the track, less the legend band.
    int labelFloor() const { return trackTop() + trackHeight() - phraseLegendHeight(); }
    void drawPhraseLegend(juce::Graphics& g) const;

    const SongSections* sections = nullptr;
    const TempoTimeSignatureMap* tempoMap = nullptr;
    std::vector<NoteSource> noteSources;
    const std::vector<ClipSpan>* clipSpans = nullptr;
    const SongList* songs = nullptr;

    // How much of the project the view spans. A plain length rather than a rung on a ladder:
    // the view is a window on the whole timeline, and a chart is a region it may happen to
    // sit inside. Seeded in QN because the tempo map is not loaded yet at construction.
    double viewSpanQN = DEFAULT_ZOOM_BARS * 4.0;

    // Where the bottom of the view sits. The strip scrolls on its own and never chases the
    // playhead: clicking sets where playback starts without dragging the view somewhere you
    // did not ask to be, and the playhead is free to run off the top while you read
    // somewhere else. Same as clicking around a DAW's arrange view with follow turned off.
    double viewStartQN = 0.0;

    StripViewMath::Detent crossDetent;

    bool playing = false;
    // Follow is the user's setting; engaged is whether it is currently acting. Scrolling
    // during playback drops the latch without touching the setting, and pressing play sets
    // it again.
    bool followEngaged = true;
    bool followOn() const { return followSetting; }

    AssetManager* assetManager = nullptr;
    PPQ playheadPPQ { 0.0 };
    int hoverY = -1;
    int hoverSection = -1;

    // Where the pointer was when a scroll last started. Hover stays off until it is
    // somewhere else, so the move event a scroll leaves behind does not count as pointing.
    bool hoverHeld = false;
    juce::Point<int> hoverHeldFrom;

    StripCommandMapper mapper;

    bool   dragActive = false;
    int    dragAnchorY = 0;
    int    dragCurrentY = 0;
    StripCommand dragCommand = StripCommand::None;

    std::unique_ptr<juce::TextEditor> renameEditor;
    int renameIndex = -1;
    int hoverSongChunk = -1;

    void dispatch(StripCommand cmd, const juce::MouseEvent& e);
    void commitRename();
    void drawTimeSelection(juce::Graphics& g) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UtilityStripComponent)
};
