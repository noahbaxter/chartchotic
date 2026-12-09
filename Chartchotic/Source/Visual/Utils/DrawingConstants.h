/*
    ==============================================================================

        DrawingConstants.h
        Author: Noah Baxter

        Central location for drawing and rendering constants used throughout
        the visualization pipeline. Includes opacity values, visual effects,
        and rendering parameters.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include <vector>
#include <functional>
#include "../Geometry/BemaniConfig.h"
#include "../../Utils/LaneCount.h"

// Windows compatibility
#if defined(_WIN32) || defined(_WIN64) || defined(__WINDOWS__) || defined(_MSC_VER)
    typedef unsigned int uint;
#endif

//==============================================================================
// Opacity & Visual Effects
//==============================================================================

// Gem and note opacity
constexpr float SUSTAIN_OPACITY = 0.7f;      // Sustain note opacity
// A lane has to stay readable under a wall of gems and kick bars, which is exactly the passage
// most likely to carry one. Sustains can afford to be quieter: they sit under a single note.
constexpr float LANE_OPACITY = 0.6f;         // Lane sustain opacity

// SP view: each star power phrase as one white lane across the highway, faint enough that the
// gems it covers still read through it.
// A literal, not juce::Colours::white: that is a static in another translation unit, so a
// namespace-scope copy of it can initialise first and come out black.
// What sits beside the board when the highway is letterboxed. Matches the editor's own backdrop,
// so an opaque highway is indistinguishable from a transparent one wherever no background image
// is showing through.
inline const juce::Colour HIGHWAY_LETTERBOX_COLOUR { 0xFF000000 };

inline const juce::Colour PHRASE_STAR_POWER_COLOUR { 0xFFFFFFFF };
constexpr float PHRASE_STAR_POWER_OPACITY = 0.3f;
// Star power is the one phrase drawn in pure white, so the shared phrase-view boost blows it out
// where it merely strengthens the coloured ones. It takes its own value there instead.
constexpr float PHRASE_STAR_POWER_VIEW_OPACITY = 0.4f;

// Phrase view: a solo covers the whole board too, in the blue the games light it. Bright enough
// to survive a dense section: at the old dark 0x1E3F78 over 0.22 the wash all but vanished under
// a double kick run, where the bars and gems leave little board showing.
inline const juce::Colour PHRASE_SOLO_COLOUR { 0xFF2F6BC8 };
constexpr float PHRASE_SOLO_OPACITY = 0.34f;

// Gates across the board, one colour per kind. A disco flip is white; a section takes the
// strip's label blue, so the same section reads as the same thing on both surfaces.
inline const juce::Colour GATE_DISCO_COLOUR { 0xFFFFFFFF };
inline const juce::Colour SECTION_ACCENT_COLOUR { 0xFF9CC4F5 };
inline const juce::Colour GATE_TIME_SIG_COLOUR { 0xFF8FE0C0 };
inline const juce::Colour GATE_TEMPO_COLOUR { 0xFFF2B866 };
// How far a gate's label may be squeezed sideways to fit its lane before it wraps or truncates.
constexpr float GATE_LABEL_MIN_SCALE = 0.7f;

// Overview speed: a faint wash over every other section, and each name where its section starts.
inline const juce::Colour OVERVIEW_SECTION_COLOUR { 0xFFFFFFFF };
constexpr float OVERVIEW_SECTION_WASH_ALPHA = 0.09f;
constexpr float OVERVIEW_SECTION_LABEL_ALPHA = 0.85f;
constexpr float OVERVIEW_SECTION_FONT_SIZE = 13.0f;
constexpr int OVERVIEW_SECTION_BAND_STEPS = 8;              // rows the wash is traced through
constexpr float OVERVIEW_SECTION_LABEL_INSET_X = 4.0f;
constexpr float OVERVIEW_SECTION_LABEL_RISE = 16.0f;        // label box top above the section line
constexpr float OVERVIEW_SECTION_LABEL_HEIGHT = 15.0f;
constexpr float OVERVIEW_SECTION_LABEL_MIN_WIDTH = 10.0f;

// Bar mode: how far the lanes that are not bar notes fade back.
constexpr float BAR_MODE_DIM = 0.3f;

//==============================================================================
// Waveform layer
//==============================================================================

// Every default below was dialled in against a real mix rather than reasoned about, so they
// are what they are because they looked right, not because a number was derived.

// Near solid, the way an editor draws a clip, so the spikes read against the board's texture.
// The gems draw on top, so they stay readable.
constexpr float WAVEFORM_OPACITY = 0.85f;
// The footer's opacity slider, in percent: never down to nothing, since the layer switch is that.
constexpr double WAVEFORM_OPACITY_MIN_PCT = 10.0;
constexpr double WAVEFORM_OPACITY_STEP_PCT = 5.0;

// Hit shaping (WaveformRenderer.cpp explains it). Release: how slowly a hit's decay falls, so
// it tapers rather than flickers. Bed: how far back the sustained level is looked for; longer
// strips more of a busy mix, shorter keeps quick repeats apart. Warm-up: releases of history
// run before the first visible row so the shape is settled when it comes on screen.
constexpr float WAVEFORM_RELEASE_MS = 60.0f;
constexpr float WAVEFORM_BED_MS = 150.0f;
constexpr float WAVEFORM_WARM_RELEASES = 4.0f;
// What stands out of a full mix is a fraction of its peak, so it is doubled to fill the board
// at 0 dB. A drum stem, with no bed to take away, clips at the edge instead; the gain slider
// brings it back.
constexpr float WAVEFORM_HIT_SCALE = 2.0f;

// Focus view lifts, so each band stands out of its bed about as far as the whole signal does.
// Measured against the full signal on a drum stem and a full mix and set between the two: the
// kick band needs 1.27 on a stem but 0.61 on a mix, the snare band 2.68 and 1.30. The cymbal
// band is held well under its match (1.0 to 1.8) on purpose: at full strength it covered the
// snare on nearly every hit.
constexpr float WAVEFORM_BAND_GAIN_LOW  = 0.9f;
constexpr float WAVEFORM_BAND_GAIN_MID  = 1.9f;
constexpr float WAVEFORM_BAND_GAIN_HIGH = 0.6f;

// Each band drawn narrower than the one beneath it, so all three stay visible where a hit has
// all three in it. The cymbals are a thin spine down the middle, there to show where they land
// without hiding the kick and snare around them.
constexpr float WAVEFORM_NEST_MID  = 0.8f;
constexpr float WAVEFORM_NEST_HIGH = 0.35f;

// Whether focus draws the cymbal spine at all, or only the kick and snare.
constexpr bool WAVEFORM_FOCUS_CYMBALS = true;

// The thin line down the centre, so silence still reads as a lane rather than nothing.
constexpr float WAVEFORM_ZERO_LINE_OPACITY = 0.35f;
constexpr float WAVEFORM_ZERO_LINE_WIDTH = 1.0f;

// The full half-board. Anything narrower throws away the resolution that makes a quiet passage
// legible.
constexpr float WAVEFORM_WIDTH_FRACTION = 1.0f;
constexpr float WAVEFORM_MIN_WIDTH_FRACTION = 0.01f;   // floor, so the level scale never divides by zero

// How much time one drawn point covers, in milliseconds. Fine enough that an attack lands on a
// 4ms boundary rather than being quantised to the width of the envelope around it, coarse enough
// that a point averages over several cycles of anything above the very bottom of the mix.
//
// Finer does nothing below about 2ms: the board needs one row per point, and past MAX_ROWS the
// renderer coarsens the grouping back up.
constexpr float WAVEFORM_RESOLUTION_MS = 4.0f;

// The lane's edge is 0dBFS at unity gain. There is deliberately no normalising: it needs the
// whole source read to find the loudest moment, and it makes a quiet passage draw as loud as a
// chorus. The footer's gain slider is the control for a quiet mix.
constexpr float WAVEFORM_GAIN_MIN_DB = -12.0f;
constexpr float WAVEFORM_GAIN_MAX_DB = 24.0f;
constexpr float WAVEFORM_GAIN_DEFAULT_DB = 0.0f;
constexpr float WAVEFORM_GAIN_INTERVAL_DB = 0.5f;
constexpr int   WAVEFORM_GAIN_DISPLAY_DECIMALS = 1;
// Scrolling over the waveform button, a shortcut for the footer's gain slider.
constexpr float WAVEFORM_GAIN_DB_PER_NOTCH = 1.0f;
// Kick, snare and cymbals drawn as their own shapes, rather than the whole signal in white.
constexpr bool WAVEFORM_FOCUS_DEFAULT = false;


// Phrase view: a phrase is what the view is for, so it draws well up from the faint wash it is
// in the note views. Multiplied rather than replaced, so each kind keeps its relative weight, and
// capped short of opaque so the gems under it stay findable.
constexpr float PHRASE_VIEW_OPACITY_BOOST = 2.5f;

// A BRE covers the same columns as a fill, so the two are told apart by shape rather than colour:
// the BRE is its lanes filled flat, the fill is that same colour as a border around a darkened
// interior. Border thickness is a fraction of the lane's own width so it narrows with the lane
// instead of swallowing the far end.
constexpr float PHRASE_FILL_BORDER_FRACTION = 0.13f;
// The gap a fill leaves on every side, as a fraction of lane width: the same between two fills as
// between an outer fill and the highway edge.
constexpr float PHRASE_FILL_GUTTER_FRACTION = 0.11f;
constexpr float PHRASE_FILL_INNER_DARKEN = 0.85f;
// The interior draws harder than the border it sits in: left at the border's alpha the board
// reads straight through it and the lane looks tinted rather than hollow.
constexpr float PHRASE_FILL_INNER_OPACITY = 0.92f;
// Depth step the border's pixel thickness is measured against, to inset the two ends by as much
// as the sides.
constexpr float PHRASE_FILL_DEPTH_PROBE = 0.002f;
// Points along a phrase quad's curved ends, enough for the gridline arc to read smooth.
constexpr int PHRASE_EDGE_SAMPLES = 24;

// Whether each phrase kind is drawn at all. Here rather than with the other control defaults so
// the renderers can default their own members from the same constant the saved state is seeded
// with, instead of each carrying its own copy that has to be kept in step by hand.
// A fill paints every hand lane solid for its whole length, which buries the notes under it. Off
// by default: the activation lane and its recoloured gem say where the fill is without that.
constexpr bool DEFAULT_SHOW_FILLS = false;
// The strip's phrase view has no notes for a fill to bury, and without fills it loses a column.
constexpr bool DEFAULT_SHOW_FILLS_STRIP = true;
constexpr bool DEFAULT_SHOW_BRE = true;
constexpr bool DEFAULT_SHOW_ACTIVATION = true;

// Phrase view: the activation note at the end of a drum fill is recut in a more vivid version of
// its own lane colour, so it reads as the note that takes star power without changing size -- a
// note drawn at the wrong size reads as a different note.
constexpr float PHRASE_ACTIVATION_VIVID_SATURATION = 1.5f;
constexpr float PHRASE_ACTIVATION_VIVID_BRIGHTEN = 0.25f;
// How far the gem's neutral pixels -- its white highlights and framing -- get pulled to the lane
// hue. This is the part that actually reads: the rest of the gem is already that colour.
constexpr float PHRASE_ACTIVATION_VIVID_NEUTRAL_PULL = 0.7f;

// The activation band is the lane's own colour at full strength where it meets the gem, fading
// to nothing along its length, so it reads as pointing at the note rather than covering it.
constexpr float PHRASE_ACTIVATION_OPACITY = 0.8f;

// Clone Hero draws the activation lane as the lane's two rails rather than a filled lane, which
// keeps the gems underneath readable. This is how much of the middle is missing.
constexpr float PHRASE_ACTIVATION_HOLE_FRACTION = 0.1f;

// A kick's lane is the whole board, so the same fraction leaves a gap several times wider in
// pixels than it does on a hand lane. Its rails reach further in to close that back up.
constexpr float PHRASE_ACTIVATION_HOLE_FRACTION_BAR = 0.07f;

// Each rail also fades across its width, solid at the lane's outer edge to nothing at the inner.
// It is banded because a fill takes one gradient and the length fade already has it: enough strips
// to read as smooth. Strips abut rather than overlap: overlapping translucent fills stack to
// roughly double alpha in the shared strip, which reads louder than the thin seam it would hide.
// Hand lanes cut lengthwise into vertical strips, sized in pixels so a wider lane gets more of
// them rather than wider ones. A kick's board-wide lane cuts across depth instead.
constexpr float PHRASE_ACTIVATION_EDGE_STRIP_PX = 5.0f;
constexpr int PHRASE_ACTIVATION_EDGE_STRIPS_MIN = 8;
constexpr int PHRASE_ACTIVATION_EDGE_STRIPS_MAX = 80;
constexpr int PHRASE_ACTIVATION_DEPTH_BANDS = 28;
constexpr int PHRASE_ACTIVATION_EDGE_CURVE_STOPS = 6;

// The bar closing the band's top end at the note, as a fraction of the lane's width there, so it
// keeps its thickness relative to the lane at any depth.
constexpr float PHRASE_ACTIVATION_CAP_THICKNESS = 0.07f;
// A kick's lane is the whole board, roughly five times a hand lane, so its cap takes a fraction
// scaled down to match -- landing near the thickness of the kick bar it caps.
constexpr float PHRASE_ACTIVATION_CAP_THICKNESS_BAR = 0.014f;

// How far gems fade back under a phrase drawn over them. Faded, not hidden: which notes a
// phrase covers is the point of these views.
constexpr float PHRASE_VIEW_GEM_DIM = 0.55f;

// Elite hi-hat ringing zone: solid until fadeStart, then a fainter tail. The span matches the
// pedal bar's so a ring lines up with the bar that generated it.
constexpr float HIHAT_SUSTAIN_LANE_SPAN = 3.0f;      // full lane widths, cols 1-3
constexpr float HIHAT_SUSTAIN_OPACITY = 0.30f;
constexpr float HIHAT_SUSTAIN_FADE_OPACITY = 0.11f;

// Gridline opacity by type
constexpr float MEASURE_OPACITY = 1.0f;      // Gridline opacity for measure lines
constexpr float BEAT_OPACITY = 0.3f;         // Gridline opacity for beat lines
constexpr float HALF_BEAT_OPACITY = 0.15f;   // Gridline opacity for half-beat lines

// Write-mode gridline opacities. The marker PNGs already bake in alpha
// (MEASURE peaks ~191/255, BEAT/HALF_BEAT peak ~128/255), which compresses
// the per-type contrast. We pick multipliers that, AFTER the baked alpha,
// keep MEASURE clearly brightest, BEAT clearly the rhythm anchor, and STEP
// the dimmest "subgrid". HALF_BEAT is hidden in write mode (renderer skips it).
// STEP is generated only in write mode.
constexpr float WRITE_MEASURE_OPACITY   = 1.0f;   // baked-in 0.75 -> ~0.75 effective
constexpr float WRITE_BEAT_OPACITY      = 0.9f;   // baked-in 0.50 -> ~0.45 effective
constexpr float WRITE_HALF_BEAT_OPACITY = 0.35f;  // hidden in write mode (kept for completeness)
constexpr float WRITE_STEP_OPACITY      = 0.25f;  // baked-in 0.50 -> ~0.13 effective (faded with depth)

// Maximum non-MEASURE gridlines rendered per frame. Budget is filled
// by subdivision priority (coarsest first) front-to-back, so zooming
// out naturally drops finer divisions. This is a ceiling — fewer render
// when fewer exist.
constexpr int MAX_HIGHWAY_GRIDLINES = 150;

// View mode: about how many lines each 100% of highway length may hold before half-beats, then
// beats, are dropped. Lower thins sooner.
constexpr double GRID_VIEW_MAX_LINES = 48.0;

// Side-of-highway protrusions: flat white tabs at write-mode MEASURE/BEAT
// gridlines, sticking horizontally outward from each highway edge. STEP
// gets no protrusion. The protrusion is THE structural anchor indicator —
// the on-highway lines stay subtle (same look as the placement grid).
//
// All sizes are fractions of strike-reference highway width — they scale
// with the highway like gems/glyphs do, NOT with absolute window pixels.
// Multiplied by widthRatio at render time for perspective foreshortening.
constexpr float WRITE_PROTRUSION_MEASURE_LENGTH_FRAC    = 0.080f;
constexpr float WRITE_PROTRUSION_BEAT_LENGTH_FRAC       = 0.045f;
constexpr float WRITE_PROTRUSION_MEASURE_THICKNESS_FRAC = 0.008f;
constexpr float WRITE_PROTRUSION_BEAT_THICKNESS_FRAC    = 0.008f;
// Small downward (closer-to-camera) Y nudge — protrusions are flat 2D, so
// they draw at the gridline's projected centerY, but the marker PNG's
// visible alpha line sits slightly below sprite center on the highway
// plane. This nudges the tabs to visually meet the line as drawn.
constexpr float WRITE_PROTRUSION_Z_NUDGE_FRAC           = 0.006f;

// Right-side measure number labels in write mode. Font size and gap are
// fractions of strike-reference highway width (scale with the highway
// the same way gems do). Anchored past the MEASURE protrusion's tip so
// the label sits clear of the white tab. Left-aligned so digits read
// consistently. REAPER-style 1-indexed display.
constexpr float WRITE_MEASURE_LABEL_FONT_FRAC      = 0.075f;
constexpr float WRITE_MEASURE_LABEL_GAP_FRAC       = 0.030f;
constexpr float WRITE_MEASURE_LABEL_MIN_FONT_PX    = 9.0f;   // screen-pixel readability floor — kept absolute

// Single visibility knob: approximate maximum number of labels visible
// across the rendered highway at once.
//
// Higher = more labels (denser, sub-divisions fill in). Lower = fewer
// (sparser, only structural beats). Internally converted to a normalized-
// position spacing threshold (1.0 / count) — labels are linear in TIME /
// scroll speed, so faster scroll naturally fits fewer measures-of-music
// per highway and finer divisions drop out, while the back of the
// highway can't stack regardless of perspective compression.
//
// Priority order when filtering: MEASURE > BEAT > HALF_BEAT > STEP.
constexpr float WRITE_LABEL_TARGET_COUNT = 3.0f;
// Lines closer than this are one line twice (a step on a beat), not a gap.
constexpr double LABEL_SAME_LINE_SECONDS = 1.0e-4;
// The label ladder, in quarter notes: every 32nd, doubling while shorter than a bar, then every
// bar, 2nd bar... up to every 64th bar. With no whole bar in view to measure, it doubles up to
// a whole note.
constexpr double LABEL_FINEST_QN = 1.0 / 8.0;
constexpr double LABEL_QN_WITHOUT_BAR = 4.0;
constexpr int LABEL_MAX_MEASURE_STRIDE = 64;
// How close a line must sit to a rung's multiple, in multiples, to count as on it.
constexpr double LABEL_ON_RUNG_TOLERANCE = 1.0e-3;
// How far past the threshold the label spacing must go before the step changes, either way.
constexpr double LABEL_STEP_MARGIN = 0.1;
// A sub-bar label needs at least this share of its step's spacing to the nearest bar line.
constexpr double LABEL_BAR_CLEARANCE = 0.75;

// Highway texture
constexpr float TEXTURE_OPACITY_DEFAULT = 1.0f;  // Default highway texture opacity

// Hit animation rendering
constexpr float HIT_FLASH_OPACITY = 0.8f;    // Hit flash frame opacity at strikeline
constexpr float HIT_FLARE_OPACITY = 0.6f;    // Colored flare overlay opacity
constexpr double HIT_ANIMATION_DURATION = 0.10;   // Hit flash total duration (seconds)
constexpr double KICK_ANIMATION_DURATION = 0.15;  // Kick/bar flash total duration (seconds)
constexpr int HIT_FLARE_MAX_FRAME = 2;            // Show flare for first N frames of hit animation

// Far-end fade (highway length)
constexpr float FAR_FADE_DEFAULT = 1.20f;     // Default user slider value (position space)
constexpr float FAR_FADE_MIN     = 0.50f;     // Minimum user slider value
constexpr float FAR_FADE_MAX     = 5.00f;     // Maximum user slider value
constexpr float FAR_FADE_LEN     = 0.35f;     // Length of fade zone
constexpr float FAR_FADE_CURVE   = 1.0f;      // Fade exponent (1=linear)

inline float getHwyScale(bool isDrums) { return bemaniConfig.hwyScale(isDrums); }


inline float calculateFarFade(float position, float fadeEnd, float fadeLen, float fadeCurve)
{
    float fadeStart = fadeEnd - fadeLen;
    if (position <= fadeStart) return 1.0f;
    if (position >= fadeEnd)   return 0.0f;
    float t = (position - fadeStart) / fadeLen;
    return 1.0f - std::pow(t, fadeCurve);
}

//==============================================================================
// Draw Order & Render Pipeline
//==============================================================================

enum class DrawOrder
{
    BACKGROUND,
    TRACK,
    GRID,
    TRACK_SIDEBARS,
    TRACK_LANE_LINES,
    // Over the board and its gridlines, under everything that is chart. The waveform is
    // context for the notes, so no note, sustain or bar is ever dimmed by it; the strikeline
    // stays above it too, since that is the one line you read position against.
    WAVEFORM,
    TRACK_STRIKELINE,
    SUSTAIN,
    BAR,
    // Above the bars, below the gems. Down with the track art it was buried by every kick bar
    // that crossed it, which during a blast beat is most of them, so the lane read as a few
    // scraps of colour between notes. Gems still draw on top, so what you are playing is never
    // obscured by the marker telling you how to play it.
    LANE,
    NOTE,
    TRACK_CONNECTORS,
    OVERLAY,
    BAR_ANIMATION,
    NOTE_ANIMATION,
    TEXT_EVENT,
};

static constexpr int DRAW_ORDER_COUNT = 16;

//==============================================================================
// Text Event Data
//==============================================================================

struct TimeBasedFlipRegion {
    double startTime;
    double endTime;
};
using TimeBasedFlipRegions = std::vector<TimeBasedFlipRegion>;

// What a gate across the board marks. Each kind that is showing gets its own lane, side by
// side in this order, so two kinds landing on the same beat sit beside each other instead of
// stacking into one unreadable wall.
enum class GateKind { Section, TimeSig, Tempo, DiscoFlip, Count };
constexpr int GATE_KIND_COUNT = (int)GateKind::Count;

inline juce::Colour gateColour(GateKind kind)
{
    switch (kind)
    {
        case GateKind::Section:   return SECTION_ACCENT_COLOUR;
        case GateKind::TimeSig:   return GATE_TIME_SIG_COLOUR;
        case GateKind::Tempo:     return GATE_TEMPO_COLOUR;
        case GateKind::DiscoFlip:
        case GateKind::Count:     break;
    }
    return GATE_DISCO_COLOUR;
}

struct TimeBasedEventMarker {
    double time;
    juce::String label;
    GateKind kind = GateKind::Section;
};
using TimeBasedEventMarkers = std::vector<TimeBasedEventMarker>;
// One bucket per chart column, virtual ones included (elite's 2x kick and pedal columns).
static constexpr int MAX_DRAW_COLUMNS = (int)LANE_COUNT;
using DrawCallBucket = std::vector<std::function<void(juce::Graphics&)>>;
using DrawCallGrid = std::array<std::array<DrawCallBucket, MAX_DRAW_COLUMNS>, DRAW_ORDER_COUNT>;
using DrawCallMap = DrawCallGrid;

// Every column-indexed write goes through here, so a column past the grid lands in the last
// bucket instead of off the end.
inline DrawCallBucket& drawCallBucket(DrawCallGrid& grid, int order, int column)
{
    return grid[(size_t)order][(size_t)juce::jlimit(0, MAX_DRAW_COLUMNS - 1, column)];
}
