/*
    ==============================================================================

        NoteRenderer.h
        Author:  Noah Baxter

        Note/gem rendering: drawNotesFromMap, drawFrame, drawGem,
        plus overlay positioning (absorbed from GlyphRenderer).

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <map>
#include <tuple>
#include "../../Utils/ChartTypes.h"
#include "../../Midi/Utils/TimeConverter.h"
#include "../Managers/AssetManager.h"
#include "../Geometry/PositionConstants.h"
#include "../Geometry/PositionMath.h"
#include "../Utils/DrawingConstants.h"
#include "../Utils/Frame.h"
#include "../Utils/FrameRenderer.h"
#include "../Utils/GemLookup.h"
#include "../Utils/VisibleBounds.h"
#include "HighwayRenderer.h"

namespace PositionConstants { struct RenderTypeConfig; }

class NoteRenderer : public HighwayRenderer
{
public:
    NoteRenderer(juce::ValueTree& state, AssetManager& assetManager);

    bool showGems = true;
    bool showBars = true;
    float barModeDim = 1.0f;
    // Nothing else dims the hand gems, so the dim doubles as the bar-mode flag. In bar mode the
    // bars are what you are editing, so they draw above the lanes and phrases instead of under
    // them -- a fill covers the whole column, and a kick buried in one cannot be aimed at.
    bool barModeActive() const { return barModeDim < 1.0f; }
    // Phrase view: grow each fill's activation gem so the note that triggers star power stands out.
    bool showActivation = false;
    // SP and Phrase views: how far the gems fade back under the phrases drawn over them.
    float phraseDim = 1.0f;
    float noteCurvatureGuitar = PositionConstants::NOTE_CURVATURE;
    float noteCurvatureDrums = PositionConstants::NOTE_CURVATURE;
    PositionConstants::ElementScale gemScale = PositionConstants::GEM_SCALE;
    PositionConstants::ElementScale barScale = PositionConstants::BAR_SCALE;
    PositionConstants::GemTypeScales gemTypeScales;
    // Scene-side arrays referenced via const-pointer — no per-frame copy.
    // Initialized to compile-time defaults; SceneRenderer::paint repoints
    // to its (mutable) arrays so debug-panel edits flow through.
    const PositionConstants::OverlayAdjust* overlayAdjusts = PositionConstants::OVERLAY_DEFAULTS;
    const PositionConstants::ColumnAdjust* guitarColAdjust = PositionConstants::GUITAR_COL_ADJUST;
    const PositionConstants::ColumnAdjust* drumColAdjust   = PositionConstants::DRUM_COL_ADJUST;
    // Active highway's lane coords are held by HighwayRenderer (set per-part by
    // SceneRenderer); resScale (ColumnAdjust::z reads) too.
    float gemZOffset = 0.0f;
    float cymZOffset = 0.0f;  // Drums only — cymbals tuned separately from toms
    float barZOffset = 0.0f;
    float strikePosGem = 0.0f;
    float strikePosBar = 0.0f;

    void clearCurvedCache() { curvedCache.clear(); }

    // Flam sub-lane shape (see FLAM_TYPE_WIDTHS / FLAM_SUBLANE_SPREAD). Placement only: they
    // never reach the curvature bake, which is why they can't drive gem height. Only
    // flamTilt feeds the warp.
    PositionConstants::FlamTypeWidths flamTypeWidths = PositionConstants::FLAM_TYPE_WIDTHS;
    float flamSubLaneSpread = PositionConstants::FLAM_SUBLANE_SPREAD;
    // Ghost rings and accent chevrons are per-gem, so a flam draws two of them and they cross
    // in the overlap. On: draw one overlay centred on the whole lane instead.
    bool flamSingleOverlay = PositionConstants::FLAM_SINGLE_OVERLAY;
    float flamTilt = PositionConstants::FLAM_TILT;
    void setFlamShape(const PositionConstants::FlamTypeWidths& widths, float spread,
                      float tilt, bool singleOverlay)
    {
        flamSingleOverlay = singleOverlay;
        flamTypeWidths = widths;
        flamSubLaneSpread = spread;
        // Only the tilt is baked in, so only the tilt invalidates the bakes.
        if (tilt == flamTilt)
            return;
        flamTilt = tilt;
        clearCurvedCache();
    }

    void populate(DrawCallMap& drawCallMap, const TimeBasedTrackWindow& trackWindow,
                  double windowStartTime, double windowEndTime,
                  uint width, uint height,
                  float posEnd,
                  float farFadeEnd, float farFadeLen, float farFadeCurve);

    // Render a single ghost sprite through the same pipeline as real notes.
    // Call AFTER populate() so internal state (curvature, scales, etc.) is configured.
    // Whole GemWrapper, not a bare Gem: the ghost must preview exactly what placing draws,
    // and a Gem drops star power and flam.
    void renderGhost(DrawCallMap& drawCallMap, int lane, float position,
                     juce::Image* image, float opacity, const GemWrapper& gem = GemWrapper(),
                     bool selected = false);

    // Suppresses hitBoxes while renderGhost runs, or the cursor invents a note under itself.
    // Used to key off a null imageOverride, which broke when every ghost started passing one.
    bool ghostPass = false;

    using SelectedGem = GemLookup::Gem;
    std::vector<SelectedGem> selectedGems;
    std::vector<SelectedGem> eraseTargets;
    // Lane tool: notes the lane being drawn will capture. They keep full strength through the
    // phrase dim, so which notes are in play reads at a glance.
    std::vector<SelectedGem> highlightedGems;

    // Valid once populate() has sorted the lists, which it does first.
    bool isHighlighted(int lane, double time) const { return GemLookup::contains(highlightedGems, lane, time); }

    struct NoteHitBox
    {
        int   lane = -1;
        double timeSec = 0.0;
        juce::Rectangle<float> rect;
    };
    const std::vector<NoteHitBox>& getHitBoxes() const { return hitBoxes; }

private:
    juce::ValueTree& state;
    AssetManager& assetManager;

    // Cached per-populate call (frame geometry state lives in HighwayRenderer)
    DrawCallMap* currentDrawCallMap = nullptr;
    float currentVpDepth = 1.0f;
    float currentNoteCurvature = PositionConstants::NOTE_CURVATURE;
    double cachedNoteClipTime = 0, cachedBarClipTime = 0;

    // Per-time-slice composite context: one anchor + one scale shared by every
    // sprite in the row, so the bar and its stacked gems can't drift apart.
    struct SharedFrameContext
    {
        juce::Point<float> anchor;        // projected screen-space center of the lane plane at this depth
        juce::Point<float> frameScale;    // uniform (x == y); applied to all offsets and sprite sizes
        float fbStrikeWidth = 0.0f;        // fretboard width at strike (pixels)
        float fbStrikeCenterX = 0.0f;      // fretboard center X at strike (pixels)
        // Both kicks on this row, i.e. a kick flam. Draws as KICK mode's split bar.
        bool  kickFlam = false;
    };

    // A flam draws the gem twice inside its own lane, each copy squished horizontally and
    // pushed off the lane centre. None = an ordinary single gem filling the lane.
    enum class FlamHalf { None, Left, Right };

    SharedFrameContext buildFrameContext(float position);
    void drawNoteRow(const TimeBasedTrackFrame& gems, float position, double frameTime);

    // Overview levels draw each gem as a flat tick in its lane's colour. A long window holds
    // far more notes than the art path is built to blit, and at that size the art reads as
    // noise anyway; the tick keeps lane, colour, selection and the hit box.
    bool overviewMode = false;
    void drawNoteRowOverview(const TimeBasedTrackFrame& gems, float position, double frameTime);
    bool isOverviewBar(uint column, const GemWrapper& gw) const;
    juce::Rectangle<float> overviewTickRect(uint column, const GemWrapper& gw, float position) const;
    static void pushOverviewTick(DrawCallMap& map, DrawOrder order, uint column,
                                 juce::Rectangle<float> tick, juce::Colour colour);
    // Tick sizes as fractions of the lane's width at its row.
    static constexpr float OVERVIEW_TICK_INSET = 0.08f;         // each side, hand lanes only
    static constexpr float OVERVIEW_TICK_HEIGHT = 0.16f;
    static constexpr float OVERVIEW_BAR_TICK_HEIGHT = 0.012f;   // a bar's lane is the whole board
    static constexpr float OVERVIEW_TICK_MIN_HEIGHT_PX = 1.5f;
    static constexpr float OVERVIEW_HITBOX_MIN_HEIGHT_PX = 8.0f;
    void appendGemSprites(uint gemColumn, const GemWrapper& gemWrapper, float position,
                          double frameTime, const SharedFrameContext& ctx,
                          Render::Frame& outFrame,
                          juce::Image* imageOverride = nullptr,
                          float opacityOverride = -1.0f,
                          FlamHalf flamHalf = FlamHalf::None);
    // Bemani path: flat / no perspective. Builds and draws its own single-gem
    // Frame directly (anchor at gem's screen position, scale 1.0). Doesn't
    // contribute to the shared composite — bemani has no chord-stack drift.
    void drawGemBemani(uint gemColumn, const GemWrapper& gemWrapper, float position,
                       double frameTime, juce::Image* glyphImage, bool barNote, float opacity,
                       bool kickFlam);

    const PositionConstants::OverlayAdjust& getOverlayAdjustForGem(Gem gem, bool isDrums, bool hiHat, bool hiHatOpen) const;
    juce::Image* activationRecut(juce::Image* image, uint gemColumn, Gem gem) const;
    juce::Image* overlayFor(uint gemColumn, const GemWrapper& gemWrapper, bool barNote, bool isDrums) const;

    // True when this gem renders the elite Hi-Hat gem art (col 2, not star-power, not Indifferent)
    // -- mirrors getDrumGlyphImage's hi-hat branch so the overlay adjust matches the drawn glyph.
    bool isEliteHiHatGlyph(const GemWrapper& gemWrapper, uint gemColumn, bool starPowerActive) const;

    // The settings popup's Gem Size or Bar Size, with elite's gems starting from their larger base.
    float userSpriteScale(bool barNote) const;

    // Replace gem (and optional overlay) sprite images with cached curved variants
    // and adjust their height/offsetY accordingly. Shared between perspective and
    // bemani paths — anchorX/anchorY supply the path-specific overlay baseline
    // (strikeOffsetX / zOff+arc for perspective; 0 / 0 for bemani).
    struct CurvedSwapArgs
    {
        juce::Image* glyphImage;
        juce::Image* overlayImage;       // nullable
        const PositionConstants::OverlayAdjust* overlayAdj;  // nullable
        int   gemColumn;
        bool  isDrums;
        float gemBaseW;            // base width before scale
        float hScale;              // height scale multiplier
        float overlayBaseW;        // width the overlay's HEIGHT comes from. Whole lane, like
                                   // gemBaseW: the sprite rect already carries any squish
        float overlayAnchorX;      // overlay offsetX baseline
        float overlayAnchorY;      // overlay offsetY baseline
        float pixelScale;          // strike-reference px -> on-screen px, for bake sizing
    };
    void applyCurvedImageSwap(Render::Frame& frame, int gemIdx, int ovlIdx,
                              const CurvedSwapArgs& args);

    // Curved note image cache (per (image, column, isDrums))
    //
    // Every field is a fraction of the gem's FULL source canvas as drawn, so the draw site
    // rebuilds the rect without knowing what the bake trimmed or padded. Expressing it against
    // the canvas rather than against the bake is what makes the numbers scale-invariant: the
    // old `contentFraction = srcH/destH` was a ratio against a padding of `ceil(maxShift) + 2`
    // whole pixels, which is 6.25% of a 32px bake and 3.1% of a 64px one, so both the height
    // and the offset stepped at every bucket boundary and the gem jumped as it travelled.
    struct CurvedImageEntry
    {
        juce::Image image;
        // Pins the source pixels so their address, the cache key, cannot be reused while cached.
        juce::ImagePixelData::Ptr source;
        float wFraction = 1.0f;        // baked width  / full canvas width
        float hFraction = 1.0f;        // baked height / full canvas height
        float xOffsetFraction = 0.0f;  // bake centre - canvas centre, over canvas width
        float yOffsetFraction = 0.0f;  // bake centre - canvas centre, over canvas height
    };

    // Keyed by pixel data, not the juce::Image*: highways share one AssetManager, and another
    // highway's rescale can free and reuse an image node this cache still holds.
    // Curvature is quantized to 1e-4 so dragging the slider doesn't thrash the cache.
    struct CurveKey
    {
        const juce::ImagePixelData* src;
        int column;
        bool isDrums;
        int curvatureQ;   // curvature * 10000, rounded
        int sizeBucket;   // baked width in px, snapped to a power of two
        bool operator<(const CurveKey& o) const {
            return std::tie(src, column, isDrums, curvatureQ, sizeBucket)
                 < std::tie(o.src, o.column, o.isDrums, o.curvatureQ, o.sizeBucket);
        }
    };
    std::map<CurveKey, CurvedImageEntry> curvedCache;

    // A cached curved gem is baked at roughly the size it will be DRAWN at, not at a fixed
    // fraction of the source art. JUCE's image blit cost tracks the source size (a big source
    // blows the cache line budget per destination pixel), so blitting a strikeline-sized
    // master into a far-away 40px gem was costing an order of magnitude more than the pixels
    // warranted: on elite that was ~230us a sprite against ~45us right-sized. Sizes snap to
    // powers of two so a gem sliding down the highway reuses a handful of bakes instead of
    // baking a new one every frame.
    static constexpr int CURVE_BAKE_MIN_WIDTH = 32;
    static int curveSizeBucket(float drawnWidthPx, int sourceWidth);

    // Arc padding, as a fraction of the baked content height rather than a fixed pixel count.
    // A constant pad is a different share of every bucket, which is the snap this replaces.
    static constexpr float CURVE_BAKE_PAD_FRACTION = 0.02f;

    // Gem art is mostly transparent margin: measured across the real assets, note canvases are
    // 43.5% visible and hopos 22.9%, so 2.3x of every gem blit was blending nothing. The bake
    // keeps only the visible box and the entry's fractions put it back where it belongs.
    static constexpr juce::uint8 CURVE_VISIBLE_ALPHA = 2;
    VisibleBoundsCache visibleBounds { CURVE_VISIBLE_ALPHA };

    // When set, getCurvedImage warps across THESE coords instead of a single lane's. Only the
    // elite Stomp/Splash bar uses it, which spans the ~3-lane pedal zone (off-centre), so its
    // warp picks up the gridline's tilt AND curve over that span. Paired with a synthetic
    // cache-key column (PEDAL_CURVE_COLUMN). Reset to nullptr after each swap.
    const PositionConstants::NormalizedCoordinates* curveCoordsOverride = nullptr;
    // Multiplies the warp curvature for the current swap. 1.0 for everything except the pedal
    // bar, which steepens its tilt (ELITE_PEDAL_CURVE_GAIN) so its warp matches the FRETBOARD_SCALE
    // its whole-bar lift already carries, and a flam half, which scales it by FLAM_TILT.
    // Reset to 1.0 after each swap. It is part of the bake's cache key, so the variants
    // don't collide.
    float curveScaleOverride = 1.0f;
    static constexpr int PEDAL_CURVE_COLUMN = -100;   // synthetic cache-key column for the pedal bar

    const CurvedImageEntry& getCurvedImage(juce::Image* src, int column, bool isDrums,
                                           float drawnWidthPx);
    float getColumnDistFromCenter(int column, bool isDrums);
    float getColumnDistFromCenter(const PositionConstants::NormalizedCoordinates& colCoords,
                                  bool isDrums);

    std::vector<NoteHitBox> hitBoxes;
};
