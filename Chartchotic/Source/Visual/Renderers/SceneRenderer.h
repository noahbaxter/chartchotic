/*
    ==============================================================================

        SceneRenderer.h
        Created: 15 Jun 2024 3:57:32pm
        Author:  Noah Baxter

        Coordinator for chart element rendering. Owns sub-renderers and the
        shared AssetManager. Delegates note/sustain/gridline/animation rendering
        to focused single-responsibility classes.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "../../Utils/ChartTypes.h"
#include "../../Midi/Utils/TimeConverter.h"
#include "../Managers/AssetManager.h"
#include "AnimationRenderer.h"
#include "NoteRenderer.h"
#include "SustainRenderer.h"
#include "GridlineRenderer.h"
#include "TextEventRenderer.h"
#include "WaveformRenderer.h"
#include "../Geometry/PositionConstants.h"
#include "../Geometry/PositionMath.h"
#include "../Utils/DrawingConstants.h"
#include "../Utils/RenderTiming.h"


class SceneRenderer
{
    public:
        SceneRenderer(juce::ValueTree &state, AssetManager &assetManager);

        Part activePart = Part::GUITAR;
        ViewGeometry view;   // owned by HighwayComponent, copied to sub-renderers each populate
        ~SceneRenderer();

        void paint(juce::Graphics &g, int viewportWidth, int viewportHeight, const TimeBasedTrackWindow& trackWindow, const TimeBasedSustainWindow& sustainWindow, const TimeBasedGridlineMap& gridlines, const TimeBasedFlipRegions& flipRegions, const TimeBasedEventMarkers& eventMarkers, double windowStartTime, double windowEndTime, bool isPlaying = true);

        // paint() is these two back to back. They are separable because everything that decides
        // WHAT to draw happens in the first and everything that draws it happens in the second:
        // populate resolves every image pointer and rect into drawCallMap, and execute only
        // replays them into a Graphics.
        //
        // The split exists so several highways can rasterise at once. populate is the half that
        // touches shared mutable state (the editor hands every highway one AssetManager, and its
        // asset and gem caches fill lazily), so it has to stay on the message thread; execute
        // reads what populate resolved and can run on a worker with its own image. Measured
        // 3.43x on four threads, see the render harness's --thread-spike.
        void populate(int viewportWidth, int viewportHeight, const TimeBasedTrackWindow& trackWindow, const TimeBasedSustainWindow& sustainWindow, const TimeBasedGridlineMap& gridlines, const TimeBasedFlipRegions& flipRegions, const TimeBasedEventMarkers& eventMarkers, double windowStartTime, double windowEndTime, bool isPlaying = true);
        void execute(juce::Graphics& g);

        // Pre-scale assets for the current viewport size. Call on window resize.
        void rescaleAssets(int viewportWidth)
        {
            assetManager.rescaleForWidth(viewportWidth);
            noteRenderer.clearCurvedCache();
        }

        bool showGems = true;
        bool showBars = true;
        bool showSustains = true;
        bool showLanes = true;
        bool showFills = DEFAULT_SHOW_FILLS;
        bool showBre = DEFAULT_SHOW_BRE;
        bool showActivationLane = DEFAULT_SHOW_ACTIVATION;
        bool showSolos = true;
        bool showGridlines = true;
        bool showMeasureNumbers = false;   // the View menu turns it on; bare renders draw the game's board
        bool showTrack = true;
        bool showLaneSeparators = true;
        bool showStrikeline = true;
        // Indexed by GateKind. Disco flips alone by default, which is what drew before gates
        // had kinds.
        std::array<bool, GATE_KIND_COUNT> showGate { false, false, false, true };

        // Forward write-mode flag to gridline renderer (changes opacities + enables STEP)
        void setWriteMode(bool on) { gridlineRenderer.writeMode = on; }

        struct GhostCursor
        {
            bool   visible = false;
            int    lane    = -1;
            float  position = 0.0f;
            juce::Image* image = nullptr;  // null = use real colored note asset
            float  opacity = 0.5f;
            GemWrapper gem;   // whole wrapper: the ghost previews SP and flam too
            juce::String positionLabel;    // "37.2" style label shown in write mode
            juce::String modeLabel;        // transient mode hint, drawn opposite the position
            struct StampGhostEntry { int lane; float position; GemWrapper gem; };
            std::vector<StampGhostEntry> stampGhosts;
        };
        GhostCursor ghostCursor;
        static constexpr bool useColoredGhostCursor = true;

        struct GhostPosition
        {
            int   lane = -1;
            float position = 0.0f;
            GemWrapper gem;
            bool  selected = false;
        };
        std::vector<GhostPosition> movePreviewGhosts;

        std::vector<NoteRenderer::SelectedGem>& getSelectedGems() { return noteRenderer.selectedGems; }
        std::vector<NoteRenderer::SelectedGem>& getEraseTargets() { return noteRenderer.eraseTargets; }
        std::vector<NoteRenderer::SelectedGem>& getHighlightedGems() { return noteRenderer.highlightedGems; }
        std::vector<SustainRenderer::TintedSustain>& getTintedSustains() { return sustainRenderer.tintedSustains; }
        // The waveform layer, pointed at a cache someone else owns and builds. Null is the
        // layer being off; the renderer holds no copy, so a cache that grows while it is on
        // just draws further up the board each frame.
        void setWaveformPeaks(const Waveform::Peaks* peaks) { waveformPeaks = peaks; }

        // The owning instance's gain, opacity and focus, read live each frame.
        void setWaveformTuning(const Waveform::Tuning* tuning) { waveformTuning = tuning; }

        // The absolute project second the window starts at. Set beside the peaks rather than
        // threaded through populate, whose signature every caller (harness and bench included)
        // would otherwise have to grow a parameter nothing but the waveform reads.
        void setWaveformOrigin(double originTime) { waveformOriginTime = originTime; }

        void setBarModeDim(float dim) { noteRenderer.barModeDim = dim; }
        void setShowActivation(bool on) { noteRenderer.showActivation = on; }
        void setPhraseDim(float dim) { noteRenderer.phraseDim = dim; }
        void setPhraseViewActive(bool on) { phraseViewActive = on; }
        const std::vector<NoteRenderer::NoteHitBox>& getNoteHitBoxes() const { return noteRenderer.getHitBoxes(); }

#ifdef DEBUG
        bool collectPhaseTiming = true;
#else
        bool collectPhaseTiming = false;
#endif
        PhaseTiming lastPhaseTiming;

        float highwayPosEnd = PositionConstants::HIGHWAY_POS_END;

        // Note curvature and scaling (runtime-adjustable for debug UI)
        float noteCurvatureGuitar = PositionConstants::NOTE_CURVATURE;
        float noteCurvatureDrums = PositionConstants::NOTE_CURVATURE_DRUMS;
        // Elite flam: how wide each of the two copies is, and how far apart their centres sit.
        PositionConstants::FlamTypeWidths flamTypeWidths = PositionConstants::FLAM_TYPE_WIDTHS;
        float flamSubLaneSpread = PositionConstants::FLAM_SUBLANE_SPREAD;
        bool  flamSingleOverlay = PositionConstants::FLAM_SINGLE_OVERLAY;
        float flamTilt = PositionConstants::FLAM_TILT;
        // Per-instrument base scales — paint() picks the active one.
        PositionConstants::ElementScale guitarGemScale = PositionConstants::GUITAR_GEM_SCALE;
        PositionConstants::ElementScale drumGemScale   = PositionConstants::DRUM_GEM_SCALE;
        PositionConstants::ElementScale guitarBarScale = PositionConstants::GUITAR_BAR_SCALE;
        PositionConstants::ElementScale drumBarScale   = PositionConstants::DRUM_BAR_SCALE;
        PositionConstants::HitScale hitGemScale = PositionConstants::HIT_GEM_SCALE;
        PositionConstants::HitScale hitBarScale = PositionConstants::HIT_BAR_SCALE;
        PositionConstants::HitTypeConfig hitTypeConfig;
        PositionConstants::GemTypeScales gemTypeScales;

        // Overlay adjustments
        PositionConstants::OverlayAdjust overlayAdjusts[PositionConstants::NUM_OVERLAY_TYPES];

        // Per-instrument offsets (Z positions + strike positions)
        PositionConstants::InstrumentOffsets guitarOffsets = PositionConstants::GUITAR_OFFSETS;
        PositionConstants::InstrumentOffsets drumOffsets = PositionConstants::DRUM_OFFSETS;

        // Per-column adjustments (Z offset, scale, W/H)
        PositionConstants::ColumnAdjust guitarColAdjust[6] = {
            PositionConstants::GUITAR_COL_ADJUST[0], PositionConstants::GUITAR_COL_ADJUST[1],
            PositionConstants::GUITAR_COL_ADJUST[2], PositionConstants::GUITAR_COL_ADJUST[3],
            PositionConstants::GUITAR_COL_ADJUST[4], PositionConstants::GUITAR_COL_ADJUST[5]};
        PositionConstants::ColumnAdjust drumColAdjust[5] = {
            PositionConstants::DRUM_COL_ADJUST[0], PositionConstants::DRUM_COL_ADJUST[1],
            PositionConstants::DRUM_COL_ADJUST[2], PositionConstants::DRUM_COL_ADJUST[3],
            PositionConstants::DRUM_COL_ADJUST[4]};
        PositionConstants::ColumnAdjust eliteDrumColAdjust[9] = {
            PositionConstants::ELITE_DRUM_COL_ADJUST[0], PositionConstants::ELITE_DRUM_COL_ADJUST[1],
            PositionConstants::ELITE_DRUM_COL_ADJUST[2], PositionConstants::ELITE_DRUM_COL_ADJUST[3],
            PositionConstants::ELITE_DRUM_COL_ADJUST[4], PositionConstants::ELITE_DRUM_COL_ADJUST[5],
            PositionConstants::ELITE_DRUM_COL_ADJUST[6], PositionConstants::ELITE_DRUM_COL_ADJUST[7],
            PositionConstants::ELITE_DRUM_COL_ADJUST[8]};

        // Gridline position nudge (normalized position space, exposed for debug UI)
        float gridlinePosOffset = PositionConstants::GRIDLINE_POS_OFFSET;

        // Lane shape config (tuneable)
        PositionConstants::LaneShapeConfig laneShape;

        // Set from the editor view: phrases draw stronger where they are the subject.
        bool phraseViewActive = false;


        // Far-end fade: farFadeEnd is user-controlled ("highway length")
        float farFadeEnd = FAR_FADE_DEFAULT;
        static constexpr float farFadeLen   = FAR_FADE_LEN;
        static constexpr float farFadeCurve = FAR_FADE_CURVE;

        // Mutable lane coord arrays (mutable for debug UI, defaults from PositionConstants)
        PositionConstants::NormalizedCoordinates guitarLaneCoordsLocal[6] = {
            PositionConstants::guitarBezierLaneCoords[0],
            PositionConstants::guitarBezierLaneCoords[1],
            PositionConstants::guitarBezierLaneCoords[2],
            PositionConstants::guitarBezierLaneCoords[3],
            PositionConstants::guitarBezierLaneCoords[4],
            PositionConstants::guitarBezierLaneCoords[5]
        };
        PositionConstants::NormalizedCoordinates drumLaneCoordsLocal[5] = {
            PositionConstants::drumBezierLaneCoords[0],
            PositionConstants::drumBezierLaneCoords[1],
            PositionConstants::drumBezierLaneCoords[2],
            PositionConstants::drumBezierLaneCoords[3],
            PositionConstants::drumBezierLaneCoords[4]
        };
        PositionConstants::NormalizedCoordinates eliteDrumLaneCoordsLocal[9] = {
            PositionConstants::eliteDrumBezierLaneCoords[0],
            PositionConstants::eliteDrumBezierLaneCoords[1],
            PositionConstants::eliteDrumBezierLaneCoords[2],
            PositionConstants::eliteDrumBezierLaneCoords[3],
            PositionConstants::eliteDrumBezierLaneCoords[4],
            PositionConstants::eliteDrumBezierLaneCoords[5],
            PositionConstants::eliteDrumBezierLaneCoords[6],
            PositionConstants::eliteDrumBezierLaneCoords[7],
            PositionConstants::eliteDrumBezierLaneCoords[8]
        };

    private:
        juce::ValueTree &state;
        AssetManager &assetManager;
        NoteRenderer noteRenderer;
        SustainRenderer sustainRenderer;
        GridlineRenderer gridlineRenderer;
        AnimationRenderer animationRenderer;
        TextEventRenderer textEventRenderer;
        WaveformRenderer waveformRenderer;
        const Waveform::Peaks* waveformPeaks = nullptr;
        const Waveform::Tuning* waveformTuning = nullptr;
        double waveformOriginTime = 0.0;

        uint width = 0, height = 0;
        double lastFrameTimeSeconds = 0.0;

        DrawCallMap drawCallMap;

    public:
        /** Register an image overlay to be drawn at a specific DrawOrder position.
            The image is drawn at (0, -overlayYOffset) with full opacity. Call before paint(). */
        void setOverlay(DrawOrder order, const juce::Image* img) { overlays[order] = img; }
        void clearOverlays() { overlays.clear(); }
        void setCustomDrawCall(DrawOrder order, std::function<void(juce::Graphics&)> fn) { customDrawCalls[order] = std::move(fn); }

        /** Y offset for overlay images (pixels above viewport origin to cover overflow area). */
        int overlayYOffset = 0;

    private:
        std::map<DrawOrder, const juce::Image*> overlays;
        std::map<DrawOrder, std::function<void(juce::Graphics&)>> customDrawCalls;
};
