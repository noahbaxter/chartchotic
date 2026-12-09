/*
    ==============================================================================

        HighwayComponent.cpp
        Author: Noah Baxter

    ==============================================================================
*/

#include "HighwayComponent.h"
#include "TrackImageCache.h"
#include "../UI/ControlConstants.h"
#include "../UI/Theme.h"
#include "../Midi/Utils/MidiConstants.h"
#include "../Midi/Utils/InstrumentMapper.h"
#include "../DebugTools/Perf.h"
#include "../Midi/Utils/GridMath.h"

HighwayComponent::HighwayComponent(juce::ValueTree& state, AssetManager& assetManager)
    : state(state),
      assetManager(assetManager),
      sceneRenderer(state, assetManager),
      trackRenderer(state)
{
    // Sync activePart from state
    setActivePart(getPartFromState(state));
    // The view flags default on here but off in the renderer, and nothing reconciled them until
    // something happened to toggle a view. Push them down once at birth so they start in step.
    applyEditorView();
#ifdef DEBUG
    debugColour = juce::Colour::fromHSV(
        juce::Random::getSystemRandom().nextFloat(), 0.4f, 0.4f, 1.0f);
#endif
}

const PositionConstants::NormalizedCoordinates* HighwayComponent::activeLaneCoords() const
{
    if (getRenderType(activePart) == RenderType::ELITE_DRUMS)
        return sceneRenderer.eliteDrumLaneCoordsLocal;
    return isDrumLike(activePart) ? sceneRenderer.drumLaneCoordsLocal
                                  : sceneRenderer.guitarLaneCoordsLocal;
}

int HighwayComponent::activeLaneCount() const
{
    if (getRenderType(activePart) == RenderType::ELITE_DRUMS)
        return (int)PositionConstants::ELITE_DRUM_LANE_COUNT;
    return isDrumLike(activePart) ? (int)PositionConstants::DRUM_LANE_COUNT
                                  : (int)PositionConstants::GUITAR_LANE_COUNT;
}

void HighwayComponent::setActivePart(Part part)
{
    pendingPart = part;
    // Defer renderer update until matching frame data arrives (avoids
    // wrong-color flash where activePart changes but frameData is stale)
}

void HighwayComponent::commitPendingPart()
{
    if (activePart == pendingPart) return;
    activePart = pendingPart;
    sceneRenderer.activePart = pendingPart;
    trackRenderer.activePart = pendingPart;
    rebuildTrack();
}

void HighwayComponent::paint(juce::Graphics& g)
{
    PERF_SCOPE("paint/highway");

    // Device pixels per point, straight from the context the way JUCE's own cached-component
    // image reads it (juce_StandardCachedComponentImage.h:47). Only knowable while painting,
    // so it is recorded here for the async track bake, which runs nowhere near a Graphics.
    // It starts at 1 and the first paint corrects it, which costs one extra bake on open.
    physicalScale = g.getInternalContext().getPhysicalPixelScaleFactor();

    // Opaque only when nothing is meant to show through the letterbox. Claiming opacity is what
    // stops JUCE repainting the editor underneath on every frame, but it obliges us to cover
    // every pixel of our own bounds, which the uniform-scale path does not otherwise do.
    if (isOpaque())
        g.fillAll(HIGHWAY_LETTERBOX_COLOUR);

#ifdef DEBUG
    if (showDebugColour && debugColour != juce::Colour()) g.fillAll(debugColour);
    ScopedPhaseMeasure _hwPaintMeasure(debugHighwayPaint_us, sceneRenderer.collectPhaseTiming);
#endif

    // During resize debounce, render at baked dimensions and scale to fit.
    // During highway-length debounce (same dimensions), fill+fade is fresh
    // but layer overlays and texture use stale baked images.
    bool debouncing = isTimerRunning() && bakedRenderW > 0 && bakedRenderH > 0;

    int w        = debouncing ? bakedRenderW  : renderWidth;
    int h        = debouncing ? bakedRenderH  : renderHeight;
    int overflow = debouncing ? bakedOverflow  : topOverflow;
    int totalH   = h + overflow;

    if (stretchToFill && !viewGeometry.bemani)
    {
        // Non-uniform stretch to fill all available space (perspective only)
        float sx = (float)getWidth()  / (float)w;
        float sy = (float)getHeight() / (float)totalH;
        g.addTransform(juce::AffineTransform::scale(sx, sy));
    }
    else
    {
        // Uniform scale to maximize height, centered horizontally, bottom-anchored.
        // Bemani always uses uniform scale to avoid aspect ratio distortion.
        float scale = std::min((float)getWidth() / (float)w,
                               (float)getHeight() / (float)totalH);
        float scaledW = (float)w * scale;
        float scaledH = (float)totalH * scale;
        float offsetX = ((float)getWidth() - scaledW) / 2.0f;
        float offsetY = (float)getHeight() - scaledH;
        g.addTransform(juce::AffineTransform(scale, 0.0f, offsetX, 0.0f, scale, offsetY));
    }

    // Track fill, layers, and texture are baked at totalH (viewport + overflow).
    // Draw them in component coordinates (no translation needed).
    if (showHighway)
    {
        // getFor, not get: the shared bake belongs to whichever palette it was made in, and a
        // part that has been recoloured draws its own board rather than wearing another's.
        auto* cachedTrack = (trackImageCache && !viewGeometry.bemani
                             && getRenderType(activePart) != RenderType::ELITE_DRUMS)
                          ? trackImageCache->getFor(activePart, w, h) : nullptr;
        bool useCache = cachedTrack != nullptr;
        // Split so a cache MISS reads as its own cost. A part whose palette nobody baked, or
        // elite, renders the whole board live here every frame, and that looked identical to a
        // cheap blit in every earlier measurement.
        { PERF_SCOPE(useCache ? "paint/highway/track-blit" : "paint/highway/track-LIVE");
#ifdef DEBUG
        {
            ScopedPhaseMeasure _trackMeasure(debugTrackRender_us, sceneRenderer.collectPhaseTiming);
            if (useCache)
                trackRenderer.paintFromCache(g, cachedTrack->fadedTrack, w, totalH);
            else
                trackRenderer.paint(g, w, totalH);
        }
#else
        if (useCache)
            trackRenderer.paintFromCache(g, cachedTrack->fadedTrack, w, totalH);
        else
            trackRenderer.paint(g, w, totalH);
#endif
        }
        { PERF_SCOPE("paint/highway/texture");
          trackRenderer.paintTexture(g, frameData.scrollOffset, w, totalH); }
    }
    // Bemani overlay (lane dividers, strikeline) always draws — independent of highway texture toggle
    if (showHighway || viewGeometry.bemani)
        trackRenderer.paintBemaniOverlay(g, w, totalH);

    // Translate so scene renderer (notes, gridlines, etc.) sees viewport coordinates.
    // Overlay images are drawn at (0, -overlayYOffset) to extend into the overflow area.
    if (overflow > 0)
        g.addTransform(juce::AffineTransform::translation(0.0f, (float)overflow));

    paintOverviewSections(g, w, h);

    // Ghost cursor: set before paint so it renders through the note pipeline.
    // The stamp list is cleared with the rest: the scene draws it whenever it is non-empty, so a
    // stamp left over from the last frame the ghost was up kept drawing after it went away.
    sceneRenderer.ghostCursor.visible = false;
    sceneRenderer.ghostCursor.positionLabel = {};
    sceneRenderer.ghostCursor.modeLabel = {};
    sceneRenderer.ghostCursor.stampGhosts.clear();
    if (overlayStateGetter)
    {
        const auto& ov = overlayStateGetter();
        // Nothing can be placed while playing, so the ghost would only cover the chart.
        if (ov.ghostVisible && projectQNToSeconds && !frameData.isPlaying)
        {
            double windowSpan = frameData.windowEndTime - frameData.windowStartTime;
            if (std::abs(windowSpan) > 1e-9)
            {
                double sec = projectQNToSeconds(ov.ghostQN);
                float pos = (float)((sec - frameData.windowStartTime) / windowSpan);
                sceneRenderer.ghostCursor.position = pos;
                sceneRenderer.ghostCursor.positionLabel = formatPositionQN
                    ? formatPositionQN(ov.ghostQN) : juce::String();
                sceneRenderer.ghostCursor.modeLabel = ov.ghostModeLabel;

                if (!ov.stampGhosts.empty())
                {
                    for (const auto& sg : ov.stampGhosts)
                    {
                        double sgSec = projectQNToSeconds(ov.ghostQN + sg.qnOffset);
                        float sgPos = (float)((sgSec - frameData.windowStartTime) / windowSpan);
                        sceneRenderer.ghostCursor.stampGhosts.push_back({ sg.lane, sgPos, sg.gem });
                    }
                }
                else if (ov.ghostLane >= 0)
                {
                    sceneRenderer.ghostCursor.visible = true;
                    sceneRenderer.ghostCursor.lane = ov.ghostLane;
                    sceneRenderer.ghostCursor.gem = ov.ghostGem;
                    sceneRenderer.ghostCursor.image = sceneRenderer.useColoredGhostCursor
                        ? nullptr
                        : assetManager.getGhostCursorImage(isDrumLike(activePart), ov.ghostLane);
                }
            }
        }
    }

    // Populate selection state for edit mode.
    // Selection tint is applied inline during gem rendering (via NoteRenderer::selectedGems).
    // Move preview ghosts are rendered separately at destination positions.
    sceneRenderer.getSelectedGems().clear();
    sceneRenderer.getEraseTargets().clear();
    sceneRenderer.getHighlightedGems().clear();
    sceneRenderer.getTintedSustains().clear();
    sceneRenderer.movePreviewGhosts.clear();
    if (overlayStateGetter && projectQNToSeconds)
    {
        const auto& ov = overlayStateGetter();

        // Lane tool: the notes the lane being drawn will capture keep full strength through
        // the phrase dim, which is what shows where its edges are going to snap to.
        for (const auto& lh : ov.laneHighlights)
            sceneRenderer.getHighlightedGems().push_back(
                { lh.lane, projectQNToSeconds(lh.qn) });

        double windowSpan = frameData.windowEndTime - frameData.windowStartTime;
        if (std::abs(windowSpan) > 1e-9)
        {
            if (ov.moveDragVisible)
            {
                bool autoHopo = !isDrumLike(activePart)
                    && state.hasProperty("autoHopo") && (bool)state["autoHopo"];
                PPQ hopoThreshold = PPQ(0.0);
                if (autoHopo)
                {
                    int ti = (int)state.getProperty("hopoThresh", HOPO_THRESHOLD_DEFAULT);
                    switch (ti)
                    {
                        case 0:  hopoThreshold = MIDI_HOPO_SIXTEENTH;  break;
                        case 2:  hopoThreshold = MIDI_HOPO_EIGHTH;     break;
                        default: hopoThreshold = MIDI_HOPO_CLASSIC_170; break;
                    }
                    hopoThreshold += MIDI_HOPO_THRESHOLD_BUFFER;
                }

                for (const auto& pn : ov.movePreviewNotes)
                {
                    double sec = projectQNToSeconds(pn.startQN);
                    float pos = (float)((sec - frameData.windowStartTime) / windowSpan);

                    // Start from what the note actually is. Auto-HOPO may only
                    // upgrade a plain note, since an explicit force marker
                    // wins, matching GemCalculator's priority order.
                    GemWrapper gem = pn.gem;
                    if (autoHopo && gem.gem == Gem::NOTE && secondsToProjectQN)
                    {
                        double qn = secondsToProjectQN(sec);
                        auto it = frameData.trackWindow.lower_bound(sec);
                        if (it != frameData.trackWindow.begin())
                        {
                            --it;
                            double prevQN = secondsToProjectQN(it->first);
                            PPQ dist = PPQ(qn - prevQN);

                            int prevLaneCount = 0, prevLane = -1;
                            for (int l = 0; l < (int)it->second.size(); ++l)
                                if (it->second[l].gem != Gem::NONE) { ++prevLaneCount; prevLane = l; }

                            bool prevChord = (prevLaneCount >= 2);
                            if (dist > PPQ(0.0) && dist <= hopoThreshold
                                && !prevChord && pn.lane != prevLane)
                                gem.gem = Gem::HOPO_GHOST;
                        }
                    }

                    sceneRenderer.movePreviewGhosts.push_back({ pn.lane, pos, gem, true });
                }
                for (const auto& pn : ov.movePreviewNotes)
                {
                    double sec = projectQNToSeconds(pn.startQN);
                    double endSec = projectQNToSeconds(pn.endQN);
                    sceneRenderer.getTintedSustains().push_back(
                        { pn.lane, sec, endSec, AuthoringColours::selectTint, true });
                }
            }
            else if (!ov.selectedNotes.empty())
            {
                for (const auto& sn : ov.selectedNotes)
                {
                    double sec = projectQNToSeconds(sn.startQN);
                    if (!sn.sustainOnly)
                        sceneRenderer.getSelectedGems().push_back({ sn.lane, sec });
                    double endSec = projectQNToSeconds(sn.endQN);
                    sceneRenderer.getTintedSustains().push_back(
                        { sn.lane, sec, endSec, AuthoringColours::selectTint, true });
                }
            }

            // Marquee preview tint: select = blue, erase = red
            if (ov.marqueeVisible && ov.marqueeTintsContents)
            {
                const auto& mr = ov.marqueeRect;
                auto& targets = ov.marqueeErase
                    ? sceneRenderer.getEraseTargets()
                    : sceneRenderer.getSelectedGems();
                double secLo = projectQNToSeconds(mr.qnLo);
                double secHi = projectQNToSeconds(mr.qnHi);
                for (const auto& [noteTime, frame] : frameData.trackWindow)
                {
                    double qn = secondsToProjectQN(noteTime);
                    if (GridMath::before(qn, mr.qnLo) || GridMath::after(qn, mr.qnHi)) continue;
                    for (int lane = mr.laneLo; lane <= mr.laneHi; ++lane)
                    {
                        if (ov.barMode && !isBarNote((uint)lane, activePart)) continue;
                        if (lane >= 0 && lane < (int)frame.size()
                            && frame[lane].gem != Gem::NONE)
                            targets.push_back({ lane, noteTime });
                    }
                }
                auto sustainCol = ov.marqueeErase
                    ? AuthoringColours::eraseTint : AuthoringColours::selectTint;
                // Matches the erase rule: a sustain trimmed to end exactly where
                // the clicked note starts is not part of that click.
                double clickedSec = ov.eraseClickedNoteQN >= 0.0
                    ? projectQNToSeconds(ov.eraseClickedNoteQN) : -1.0;
                for (const auto& s : frameData.sustainWindow)
                {
                    int lane = (int)s.gemColumn;
                    if (ov.barMode && !isBarNote((uint)lane, activePart)) continue;
                    if (lane < mr.laneLo || lane > mr.laneHi) continue;
                    if (s.startTime > secHi + kTimeEpsilon || s.endTime < secLo - kTimeEpsilon) continue;
                    if (clickedSec >= 0.0 && std::abs(s.endTime - clickedSec) < kTimeEpsilon) continue;
                    sceneRenderer.getTintedSustains().push_back(
                        { lane, secLo, secHi, sustainCol });
                }
            }

            // Tint the specific clicked note/sustain (may be outside the rect bounds)
            if (ov.marqueeErase && ov.eraseClickedNoteQN >= 0.0 && ov.eraseClickedLane >= 0)
            {
                double sec = projectQNToSeconds(ov.eraseClickedNoteQN);
                sceneRenderer.getEraseTargets().push_back({ ov.eraseClickedLane, sec });
                sceneRenderer.getTintedSustains().push_back(
                    { ov.eraseClickedLane, sec, sec, AuthoringColours::eraseTint, true });
            }
            if (ov.marqueeErase && ov.eraseClickedSustainQN >= 0.0 && ov.eraseClickedSustainLane >= 0)
            {
                double sec = projectQNToSeconds(ov.eraseClickedSustainQN);
                sceneRenderer.getTintedSustains().push_back(
                    { ov.eraseClickedSustainLane, sec, sec, AuthoringColours::eraseTint, true });
            }
        }
    }

    // Inject sustain drag preview into a local copy of the sustain window.
    auto sustainWindow = frameData.sustainWindow;

    // The phrase views draw their own phrases on the highway: star power in SP, solo and
    // fill/BRE in Phrase.
    {
        const auto view = shownView();
        auto shownHere = [view](SustainType t) {
            const bool phrase = t == SustainType::SOLO || t == SustainType::BRE
                             || t == SustainType::FILL;
            // The activation lane says where star power can be taken, which a player wants to
            // see while watching, not only while authoring. Its own toggle hides it; no view
            // does. Everything else below is about what this view is for.
            if (t == SustainType::ACTIVATION)  return true;
            // Notes shows solo, fill and BRE as read-only context. Star power is left to the
            // gems, which already draw themselves as SP inside a phrase.
            if (view == EditorView::Notes)     return phrase;
            if (view == EditorView::StarPower) return t == SustainType::STAR_POWER;
            // Phrase authors them all, so it shows them all.
            if (view == EditorView::Phrase)    return phrase || t == SustainType::STAR_POWER;
            return false;
        };
        auto typeForKind = [](int kind) {
            if (kind == OverlayState::PREVIEW_KIND_LANE) return SustainType::LANE;
            switch ((PhraseMath::Kind)kind)
            {
                case PhraseMath::Kind::StarPower: return SustainType::STAR_POWER;
                case PhraseMath::Kind::Solo:      return SustainType::SOLO;
                case PhraseMath::Kind::Bre:       return SustainType::BRE;
                default:                          return SustainType::FILL;
            }
        };

        // Fills and BREs are per column in every view: in the phrase view those columns are
        // packed into their own lane rather than spread across the board.
        auto emitPhrase = [this, &sustainWindow](SustainType type, double startQN, double endQN,
                                                 const std::vector<int>& columns) {
            const double startSec = projectQNToSeconds(startQN);
            const double endSec   = projectQNToSeconds(endQN);

            // A lane is drawn on the columns it lands on, which the write controller derives.
            if (type == SustainType::LANE)
            {
                for (int c : columns)
                    if (c >= 0 && (uint)c < LANE_COUNT)
                        sustainWindow.push_back({ startSec, endSec, (uint)c, type, GemWrapper() });
                return;
            }

            if (type != SustainType::BRE && type != SustainType::FILL)
            {
                sustainWindow.push_back({ startSec, endSec, 0u, type, GemWrapper() });
                return;
            }

            auto [firstColumn, lastColumn] = PhraseMath::handColumns(activePart);
            for (uint c = firstColumn; c <= lastColumn; ++c)
                sustainWindow.push_back({ startSec, endSec, c, type, GemWrapper() });
        };

        // Committed phrases always come from the frame data, which the session fills in per
        // part. Never from the overlay: that is gated to the focused highway, so sourcing them
        // there made phrases jump as the cursor moved between highways.
        for (const auto& p : frameData.phraseWindow)
            if (shownHere(p.sustainType)) sustainWindow.push_back(p);

        const OverlayState* ov = (overlayStateGetter && projectQNToSeconds)
                               ? &overlayStateGetter() : nullptr;

        // A global BRE preview is pushed to every highway, so it wins over the focus-gated
        // overlay: on the focused highway the two are the same thing, and elsewhere the overlay
        // is blank.
        if (projectQNToSeconds)
        {
            const GlobalPhrase global = globalPhraseGetter ? globalPhraseGetter() : GlobalPhrase{};

            const auto drag  = global.drag.visible  ? global.drag
                             : ov != nullptr        ? ov->phrasePreview
                                                    : OverlayState::PhrasePreview{};
            const auto hover = global.hover.visible ? global.hover
                             : ov != nullptr        ? ov->phraseHover
                                                    : OverlayState::PhrasePreview{};

            // The phrase being dragged, then the hover block, drawn as what they would write.
            if (drag.visible)  emitPhrase(typeForKind(drag.kind), drag.startQN, drag.endQN, drag.columns);
            if (hover.visible) emitPhrase(typeForKind(hover.kind), hover.startQN, hover.endQN, hover.columns);
        }
    }

    if (overlayStateGetter && projectQNToSeconds)
    {
        const auto& ov = overlayStateGetter();
        if (ov.drawPreviewVisible)
        {
            for (const auto& pn : ov.drawPreviewNotes)
            {
                sustainWindow.push_back({
                    projectQNToSeconds(pn.startQN),
                    projectQNToSeconds(pn.endQN),
                    static_cast<uint>(pn.lane),
                    SustainType::SUSTAIN,
                    GemWrapper()
                });
            }
        }
        if (ov.ghostVisible && !ov.stampGhosts.empty() && !frameData.isPlaying)
        {
            for (const auto& sg : ov.stampGhosts)
            {
                if (!GridMath::atLeast(sg.duration, double(MIDI_MIN_SUSTAIN_LENGTH))) continue;
                double startSec = projectQNToSeconds(ov.ghostQN + sg.qnOffset);
                double endSec = projectQNToSeconds(ov.ghostQN + sg.qnOffset + sg.duration);
                sustainWindow.push_back({
                    startSec, endSec,
                    static_cast<uint>(sg.lane),
                    SustainType::SUSTAIN,
                    GemWrapper()
                });
            }
        }

        // Move drag: hide original sustains, show preview sustains at destination
        if (ov.moveDragVisible)
        {
            for (const auto& sn : ov.selectedNotes)
            {
                double sec = projectQNToSeconds(sn.startQN);
                sustainWindow.erase(
                    std::remove_if(sustainWindow.begin(), sustainWindow.end(),
                        [&](const auto& s) {
                            return s.gemColumn == (uint)sn.lane
                                && std::abs(s.startTime - sec) < kTimeEpsilon;
                        }),
                    sustainWindow.end());
            }
            for (const auto& pn : ov.movePreviewNotes)
            {
                if (!GridMath::atLeast(pn.endQN - pn.startQN, double(MIDI_MIN_SUSTAIN_LENGTH)))
                    continue;
                double pnStartSec = projectQNToSeconds(pn.startQN);
                double pnEndSec = projectQNToSeconds(pn.endQN);
                for (const auto& s : sustainWindow)
                {
                    if ((int)s.gemColumn != pn.lane) continue;
                    if (s.startTime > pnStartSec + kTimeEpsilon
                        && s.startTime < pnEndSec - kTimeEpsilon)
                    { pnEndSec = s.startTime; break; }
                }
                sustainWindow.push_back({
                    pnStartSec, pnEndSec,
                    static_cast<uint>(pn.lane),
                    SustainType::SUSTAIN,
                    GemWrapper()
                });
            }
            for (const auto& pn : ov.movePreviewNotes)
            {
                double pnStartSec = projectQNToSeconds(pn.startQN);
                for (auto& s : sustainWindow)
                {
                    if ((int)s.gemColumn != pn.lane) continue;
                    if (pnStartSec > s.startTime + kTimeEpsilon
                        && pnStartSec < s.endTime - kTimeEpsilon)
                        s.endTime = pnStartSec;
                }
            }
            double minSustainSec = projectQNToSeconds(double(MIDI_MIN_SUSTAIN_LENGTH))
                                 - projectQNToSeconds(0.0);
            sustainWindow.erase(
                std::remove_if(sustainWindow.begin(), sustainWindow.end(),
                    [&](const auto& s) {
                        return (s.endTime - s.startTime) < minSustainSec;
                    }),
                sustainWindow.end());
        }
    }

    // Apply optimistic patches — instant visual feedback before MIDI pipeline catches up.
    auto trackWindow = frameData.trackWindow;
    if (projectQNToSeconds)
    {
        double windowSpan = frameData.windowEndTime - frameData.windowStartTime;

        // Hide originals during an active move drag
        if (overlayStateGetter)
        {
            const auto& ov = overlayStateGetter();
            if (ov.moveDragVisible)
            {
                for (const auto& sn : ov.selectedNotes)
                {
                    double sec = projectQNToSeconds(sn.startQN);
                    for (auto& [noteTime, frame] : trackWindow)
                        if (std::abs(noteTime - sec) < kTimeEpsilon
                            && sn.lane >= 0 && sn.lane < (int)frame.size())
                            frame[sn.lane].gem = Gem::NONE;
                }
                for (const auto& pn : ov.movePreviewNotes)
                {
                    double pnStartSec = projectQNToSeconds(pn.startQN);
                    for (auto& [noteTime, frame] : trackWindow)
                        if (std::abs(noteTime - pnStartSec) < kTimeEpsilon
                            && pn.lane >= 0 && pn.lane < (int)frame.size())
                            frame[pn.lane].gem = Gem::NONE;
                }
            }
        }

        if (patchBuffer)
        {
            for (const auto& patch : patchBuffer->getRemoves())
            {
                double sec = projectQNToSeconds(patch.startQN);
                for (auto& [noteTime, frame] : trackWindow)
                    if (std::abs(noteTime - sec) < kTimeEpsilon
                        && patch.lane >= 0 && patch.lane < (int)frame.size())
                        frame[patch.lane].gem = Gem::NONE;

                sustainWindow.erase(
                    std::remove_if(sustainWindow.begin(), sustainWindow.end(),
                        [&](const auto& s) {
                            return (int)s.gemColumn == patch.lane
                                && std::abs(s.startTime - sec) < kTimeEpsilon;
                        }),
                    sustainWindow.end());
            }

            for (const auto& patch : patchBuffer->getAdds())
            {
                double sec = projectQNToSeconds(patch.startQN);
                bool alreadyExists = false;
                for (const auto& [noteTime, frame] : trackWindow)
                {
                    if (std::abs(noteTime - sec) < kTimeEpsilon
                        && patch.lane >= 0 && patch.lane < (int)frame.size()
                        && frame[patch.lane].gem != Gem::NONE)
                    { alreadyExists = true; break; }
                }
                if (!alreadyExists && std::abs(windowSpan) > 1e-9)
                {
                    float pos = (float)((sec - frameData.windowStartTime) / windowSpan);
                    sceneRenderer.movePreviewGhosts.push_back({ patch.lane, pos, patch.gem });
                }

                // Not gated on alreadyExists: extending a sustain leaves the gem already parsed.
                if (patch.endQN > patch.startQN)
                {
                    double endSec = projectQNToSeconds(patch.endQN);
                    bool haveSustain = std::any_of(sustainWindow.begin(), sustainWindow.end(),
                        [&](const auto& s) {
                            return (int)s.gemColumn == patch.lane
                                && std::abs(s.startTime - sec) < kTimeEpsilon
                                && s.endTime >= endSec - kTimeEpsilon;
                        });

                    if (!haveSustain && patch.lane >= 0)
                    {
                        sustainWindow.erase(
                            std::remove_if(sustainWindow.begin(), sustainWindow.end(),
                                [&](const auto& s) {
                                    return (int)s.gemColumn == patch.lane
                                        && std::abs(s.startTime - sec) < kTimeEpsilon;
                                }),
                            sustainWindow.end());
                        sustainWindow.push_back({ sec, endSec, (uint)patch.lane,
                                                  SustainType::SUSTAIN, patch.gem, endSec });
                    }
                }
            }
        }
    }

    // Not from the overlay: that is gated to the focused highway, so the dim followed the cursor
    // around instead of showing bar mode on every highway at once.
    sceneRenderer.setBarModeDim(barModeShown() ? BAR_MODE_DIM : 1.0f);

    // Which gate kinds draw: whatever the View menu has on, plus the ones an editor view is
    // about. The Sections view always shows its sections, the Tempo view its tempo and time
    // signature changes.
    auto gates = gateLayerOn;
    if (shownView() == EditorView::Sections)
        gates[(size_t)GateKind::Section] = true;
    if (shownView() == EditorView::Tempo)
        gates[(size_t)GateKind::Tempo] = gates[(size_t)GateKind::TimeSig] = true;
    sceneRenderer.showGate = gates;

    // The gate a click in the Sections view would place, so it is never placed blind.
    auto eventMarkers = frameData.eventMarkers;
    if (shownView() == EditorView::Sections && overlayStateGetter && projectQNToSeconds)
    {
        const auto& ov = overlayStateGetter();

        // A dragged section leaves its old spot, so it reads as moving rather than as a new one.
        if (ov.sectionMovingFromQN)
        {
            const double from = projectQNToSeconds(*ov.sectionMovingFromQN);
            eventMarkers.erase(std::remove_if(eventMarkers.begin(), eventMarkers.end(),
                                              [from](const TimeBasedEventMarker& m) {
                                                  return m.kind == GateKind::Section
                                                      && std::abs(m.time - from) < SECTION_MATCH_SECONDS;
                                              }),
                               eventMarkers.end());
        }

        if (ov.ghostVisible && ov.sectionHoverNew)
            eventMarkers.push_back({ projectQNToSeconds(ov.ghostQN),
                                     juce::String(ov.sectionMovingName), GateKind::Section });
    }

    // The chart's times are playhead-relative; the waveform's cache is in project time, so it
    // takes the cursor's absolute position to line the two up.
    sceneRenderer.setWaveformOrigin(frameData.windowOriginTime);

    PERF_SCOPE("paint/highway/scene");
    sceneRenderer.paint(g, w, h,
                        trackWindow, sustainWindow, frameData.gridlines,
                        frameData.flipRegions, eventMarkers,
                        frameData.windowStartTime, frameData.windowEndTime, frameData.isPlaying);

#ifdef DEBUG
    if (showClickZones)
    {
        bool dbgBarMode = overlayStateGetter && overlayStateGetter().barMode;
        Part dbgPart = isDrumLike(activePart) ? Part::DRUMS : Part::GUITAR;
        g.setColour(juce::Colours::lime.withAlpha(0.35f));
        for (const auto& hb : sceneRenderer.getNoteHitBoxes())
            if (isBarNote((uint)hb.lane, dbgPart) == dbgBarMode)
                g.drawEllipse(hb.rect, 1.5f);

        if (debugLastHitY >= 0.0f)
        {
            int ly = (int)debugLastHitY;
            g.setColour(juce::Colours::red.withAlpha(0.8f));
            g.drawHorizontalLine(ly, 0.0f, (float)w);
            juce::String label = (formatPositionQN ? formatPositionQN(debugLastResolvedQN)
                                                   : juce::String(debugLastResolvedQN, 2))
                + "  lane=" + juce::String(debugLastLane);
            g.setFont(20.0f);
            g.setColour(juce::Colours::black.withAlpha(0.6f));
            g.fillRect(2, ly - 26, 380, 24);
            g.setColour(juce::Colours::red);
            g.drawText(label, 6, ly - 26, 372, 24, juce::Justification::left);
        }
    }
#endif

    // Edit-mode overlays (marquee, selection highlight)
    if (overlayStateGetter && projectQNToSeconds)
    {
        const auto& ov = overlayStateGetter();
        double windowSpan = frameData.windowEndTime - frameData.windowStartTime;
        bool isDrums = isDrumLike(activePart);
        float posEnd = sceneRenderer.farFadeEnd;

        auto qnToPos = [&](double qn) -> float {
            double sec = projectQNToSeconds(qn);
            return (windowSpan > 1e-9)
                ? (float)((sec - frameData.windowStartTime) / windowSpan)
                : 0.0f;
        };

        bool barModeMarquee = ov.barMode && isDrums;
        auto laneEdges = [&](int lane, float pos, bool splitKick = false) -> PositionConstants::LaneCorners {
            // isDrumKick, not isKickLane: the latter tests the 4-lane 2x column (6), which on
            // elite is Tom 3, and would draw a full-board rect for a tom.
            if (isDrums && isDrumKick((uint)lane, activePart))
            {
                auto fb = PositionMath::getFretboardEdge(viewGeometry,getRenderType(activePart), pos, (uint)w, (uint)h,
                    PositionConstants::HIGHWAY_POS_START, posEnd);
                if (splitKick)
                {
                    float mid = (fb.leftX + fb.rightX) * 0.5f;
                    return lane != DRUM_KICK_COLUMN
                        ? PositionConstants::LaneCorners{ fb.leftX, mid, fb.centerY }
                        : PositionConstants::LaneCorners{ mid, fb.rightX, fb.centerY };
                }
                return fb;
            }
            // Same table the renderer and hit test read, so the marquee can't sit on a
            // different column than the gems it is selecting.
            int clampedLane = juce::jlimit(0, activeLaneCount() - 1, lane);
            return PositionMath::getColumnPosition(viewGeometry,getRenderType(activePart), pos, (uint)w, (uint)h,
                PositionConstants::HIGHWAY_POS_START, posEnd,
                activeLaneCoords()[clampedLane], 1.0f, PositionConstants::FRETBOARD_SCALE);
        };

        // Marquee rectangle (blue = select, red = erase)
        if (ov.marqueeVisible)
        {
            const auto& mr = ov.marqueeRect;
            float posTop = qnToPos(mr.qnHi);
            float posBot = qnToPos(mr.qnLo);

            bool splitKick = barModeMarquee && !(mr.laneLo != mr.laneHi
                && isDrumKick((uint)mr.laneLo, activePart)
                && isDrumKick((uint)mr.laneHi, activePart));
            auto topLeft  = laneEdges(mr.laneLo, posTop, splitKick);
            auto topRight = laneEdges(mr.laneHi, posTop, splitKick);
            auto botLeft  = laneEdges(mr.laneLo, posBot, splitKick);
            auto botRight = laneEdges(mr.laneHi, posBot, splitKick);

            juce::Path marquee;
            marquee.startNewSubPath(topLeft.leftX, topLeft.centerY);
            marquee.lineTo(topRight.rightX, topRight.centerY);
            marquee.lineTo(botRight.rightX, botRight.centerY);
            marquee.lineTo(botLeft.leftX, botLeft.centerY);
            marquee.closeSubPath();

            auto col = ov.marqueeErase ? AuthoringColours::marqueeErase
                                       : AuthoringColours::marqueeSelect;
            g.setColour(col.withAlpha(0.15f));
            g.fillPath(marquee);
            g.setColour(col.withAlpha(0.5f));
            g.strokePath(marquee, juce::PathStrokeType(1.5f));
        }

    }

    // Bemani sidebar masks — drawn after notes/sustains to clip overflow.
    // Must cover the full component height. In Bemani mode overflow=0 so h=totalH.
    if (viewGeometry.bemani)
    {
        // Undo the overflow translation to draw in component coordinates
        if (overflow > 0)
            g.addTransform(juce::AffineTransform::translation(0.0f, -(float)overflow));
        trackRenderer.paintBemaniSidebars(g, w, totalH);
        if (overflow > 0)
            g.addTransform(juce::AffineTransform::translation(0.0f, (float)overflow));
    }

    // Disco ball indicator when disco flip is active at current playhead
    if (frameData.discoFlipActive)
    {
        auto* discoBall = assetManager.getDiscoBallImage();
        if (discoBall != nullptr && discoBall->isValid())
        {
            int size = juce::jmax(32, w / 8);
            int margin = size / 4;
            juce::Rectangle<float> dest((float)(w - size - margin), (float)margin,
                                         (float)size, (float)size);
            g.setOpacity(0.7f);
            g.drawImage(*discoBall, dest);
            g.setOpacity(1.0f);
        }
    }
}

void HighwayComponent::paintOverviewSections(juce::Graphics& g, int w, int h)
{
    if (!isOverviewSpeed(state.hasProperty("noteSpeed") ? (int)state["noteSpeed"] : NOTE_SPEED_DEFAULT))
        return;

    std::vector<const TimeBasedEventMarker*> sections;
    for (const auto& m : frameData.eventMarkers)
        if (m.kind == GateKind::Section) sections.push_back(&m);
    if (sections.empty()) return;
    std::sort(sections.begin(), sections.end(),
              [](const auto* a, const auto* b) { return a->time < b->time; });

    const double span = frameData.windowEndTime - frameData.windowStartTime;
    if (span <= 1e-9) return;
    const float posStart = PositionConstants::HIGHWAY_POS_START;
    const float posEnd   = sceneRenderer.farFadeEnd;
    const auto renderType = getRenderType(activePart);
    auto toPos = [&](double t) { return (float)((t - frameData.windowStartTime) / span); };
    auto edgeAt = [&](float pos)
    {
        return PositionMath::getFretboardEdge(viewGeometry,renderType, pos, (uint)w, (uint)h, posStart, posEnd);
    };

    g.setFont(Theme::getUIFont(13.0f));
    for (size_t i = 0; i < sections.size(); ++i)
    {
        const float p0 = std::max(posStart, toPos(sections[i]->time));
        const float p1 = std::min(posEnd, i + 1 < sections.size() ? toPos(sections[i + 1]->time) : posEnd);
        if (p1 <= p0) continue;

        // Every other section takes a wash, so where one ends and the next starts reads at a
        // glance even with the gems down to ticks. Traced through a few rows so the band follows
        // the board's perspective rather than cutting a straight trapezoid across it.
        if (i % 2 == 0)
        {
            juce::Path band;
            constexpr int steps = 8;
            for (int s = 0; s <= steps; ++s)
            {
                const auto e = edgeAt(p0 + (p1 - p0) * (float)s / steps);
                if (s == 0) band.startNewSubPath(e.leftX, e.centerY);
                else        band.lineTo(e.leftX, e.centerY);
            }
            for (int s = steps; s >= 0; --s)
            {
                const auto e = edgeAt(p0 + (p1 - p0) * (float)s / steps);
                band.lineTo(e.rightX, e.centerY);
            }
            band.closeSubPath();
            g.setColour(juce::Colours::white.withAlpha(0.09f));
            g.fillPath(band);
        }

        // The name sits where the section starts, or at the bottom of the board for the one
        // already under way.
        const auto e = edgeAt(p0);
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.drawText(sections[i]->label, juce::Rectangle<float>(e.leftX + 4.0f, e.centerY - 16.0f,
                                                              std::max(10.0f, e.rightX - e.leftX - 8.0f), 15.0f),
                   juce::Justification::bottomLeft, true);
    }
}

void HighwayComponent::paintOverChildren(juce::Graphics& g)
{
    if (showPartLabel)
    {
        auto iconData = getPartIcon(activePart);
        juce::String label = getPartDisplayName(activePart);

        juce::Image icon;
        if (iconData.data != nullptr)
            icon = juce::ImageCache::getFromMemory(iconData.data, iconData.size);
        bool hasIcon = icon.isValid();

        float s = (float)getWidth() / 600.0f;
        int iconSize = hasIcon ? juce::roundToInt(labelIconSize * s) : 0;
        int pad = juce::roundToInt(10.0f * s);
        float fontSize = 18.0f * s;
        auto font = Theme::getUIFont(fontSize);
        int textW = (int)font.getStringWidthFloat(label);
        int totalW = (hasIcon ? iconSize + pad : 0) + textW + pad * 2;
        int totalH = juce::jmax(iconSize, juce::roundToInt(fontSize * 1.5f)) + pad * 2;

        int x = (getWidth() - totalW) / 2;
        int y = getHeight() - totalH - pad;

        auto pillBounds = juce::Rectangle<float>((float)x, (float)y, (float)totalW, (float)totalH);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(pillBounds, 6.0f * s);

        float textX = pillBounds.getX() + pad;

        if (hasIcon)
        {
            auto iconBounds = juce::Rectangle<float>(
                pillBounds.getX() + pad, pillBounds.getCentreY() - iconSize * 0.5f,
                (float)iconSize, (float)iconSize);
            g.setOpacity(0.9f);
            g.drawImage(icon, iconBounds);
            g.setOpacity(1.0f);
            textX += iconSize + pad * 0.5f;
        }

        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.setFont(font);
        auto textBounds = juce::Rectangle<float>(
            textX, pillBounds.getY(),
            pillBounds.getRight() - textX - pad,
            (float)totalH);
        g.drawText(label, textBounds, hasIcon ? juce::Justification::centredLeft : juce::Justification::centred);
    }

    if (showDifficultyLabel)
    {
        juce::uint32 badgeColor;
        juce::String diffName;
        switch (displaySkillLevel)
        {
            case SkillLevel::EXPERT: badgeColor = Theme::red;    diffName = "Expert"; break;
            case SkillLevel::HARD:   badgeColor = Theme::orange;  diffName = "Hard"; break;
            case SkillLevel::MEDIUM: badgeColor = Theme::yellow;  diffName = "Medium"; break;
            case SkillLevel::EASY:   badgeColor = Theme::green;   diffName = "Easy"; break;
            default:                 badgeColor = Theme::textDim; diffName = "?"; break;
        }

        float s = (float)getWidth() / 600.0f;
        int circleSize = juce::roundToInt(labelIconSize * s);
        int pad = juce::roundToInt(10.0f * s);
        float fontSize = 18.0f * s;
        auto font = Theme::getUIFont(fontSize);
        int textW = (int)font.getStringWidthFloat(diffName);
        int totalW = circleSize + pad + textW + pad * 2;
        int totalH = juce::jmax(circleSize, juce::roundToInt(fontSize * 1.5f)) + pad * 2;

        int x = (getWidth() - totalW) / 2;
        int y = getHeight() - totalH - pad;

        auto pillBounds = juce::Rectangle<float>((float)x, (float)y, (float)totalW, (float)totalH);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(pillBounds, 6.0f * s);

        // Colored circle
        auto circleBounds = juce::Rectangle<float>(
            pillBounds.getX() + pad, pillBounds.getCentreY() - circleSize * 0.5f,
            (float)circleSize, (float)circleSize);
        g.setColour(juce::Colour(badgeColor));
        g.fillEllipse(circleBounds);

        // Difficulty letter inside circle
        juce::String letter;
        switch (displaySkillLevel)
        {
            case SkillLevel::EXPERT: letter = "X"; break;
            case SkillLevel::HARD:   letter = "H"; break;
            case SkillLevel::MEDIUM: letter = "M"; break;
            case SkillLevel::EASY:   letter = "E"; break;
            default:                 letter = "?"; break;
        }
        g.setColour(juce::Colours::white);
        g.setFont(Theme::getUIFont(20.0f * s));
        g.drawText(letter, circleBounds.toNearestInt(), juce::Justification::centred);

        // Difficulty name text
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.setFont(font);
        float textX = circleBounds.getRight() + pad * 0.5f;
        auto textBounds = juce::Rectangle<float>(
            textX, pillBounds.getY(),
            pillBounds.getRight() - textX - pad,
            (float)totalH);
        g.drawText(diffName, textBounds, juce::Justification::centredLeft);
    }
}

void HighwayComponent::resized()
{
    if (viewGeometry.bemani)
    {
        // No baked assets in Bemani mode — rebuild immediately, no debounce
        rebuildTrack();
    }
    else
    {
        startTimer(rebuildDebounceMs);
    }
}

void HighwayComponent::timerCallback()
{
    stopTimer();
    rebuildTrack();
}

void HighwayComponent::setFrameData(HighwayFrameData data)
{
    frameData = std::move(data);
    if (frameData.builtForPart == pendingPart)
        commitPendingPart();
}

void HighwayComponent::updateOverflow()
{
    if (renderWidth <= 0 || renderHeight <= 0) return;
    if (viewGeometry.bemani) { topOverflow = 0; return; }
    bool isDrums = isDrumLike(activePart);
    auto farEdge = PositionMath::getFretboardEdge(viewGeometry,
        getRenderType(activePart), sceneRenderer.farFadeEnd, renderWidth, renderHeight,
        PositionConstants::HIGHWAY_POS_START, sceneRenderer.highwayPosEnd);
    topOverflow = std::max(0, (int)std::ceil(-farEdge.centerY));
}

void HighwayComponent::rebuildTrack()
{
    int w = renderWidth;
    int h = renderHeight;
    if (w <= 0 || h <= 0) return;

    // Recompute overflow in case perspective params changed
    int prevOverflow = topOverflow;
    updateOverflow();

    bool isDrums = isDrumLike(activePart);
    bool isElite = getRenderType(activePart) == RenderType::ELITE_DRUMS;
    // The shared track-art cache only bakes guitar + 4-lane drums. Elite (which is
    // drum-like) would otherwise pull the drum bake and render as a 4-pad, 4-lane
    // board with drum assets. Until the cache learns a third elite variant, render
    // elite live through the non-cache path (same one bemani/standalone use), which
    // honours the 9-lane elite geometry/assets.
    // A recoloured part is in the same position as elite: the shared bake is not in its
    // colours, so it renders live rather than wearing someone else's strikeline.
    auto* cachedTrack = (trackImageCache && trackImageCache->isValid()
                         && !viewGeometry.bemani && !isElite)
                      ? trackImageCache->getFor(activePart, w, h) : nullptr;
    bool useCache = cachedTrack != nullptr;

    sceneRenderer.rescaleAssets(w);
    sceneRenderer.overlayYOffset = topOverflow;

    // Lane coords for perspective-projected lane lines, from the shared accessor.
    trackRenderer.setLaneCoords(activeLaneCoords(), activeLaneCount());

    if (useCache)
    {
        // With a valid shared cache: skip all image baking.
        // Rebuild geometry + texture prebake when dimensions or instrument changed
        // (texture scanline LUT depends on fretboard edges which differ guitar vs drums).
        bool dimsChanged = w != bakedRenderW || h != bakedRenderH || topOverflow != bakedOverflow;
        bool partChanged = getRenderType(activePart) != trackRenderer.getCachedRenderType();
        if (dimsChanged || partChanged)
            trackRenderer.rebuild(w, h, topOverflow,
                                  sceneRenderer.farFadeEnd, sceneRenderer.farFadeLen, sceneRenderer.farFadeCurve,
                                  sceneRenderer.highwayPosEnd, /*geometryOnly=*/true);

        // Point overlays at the correct cache entry for this instrument
        sceneRenderer.clearOverlays();
        {
            auto& cached = *cachedTrack;
            sceneRenderer.setOverlay(DrawOrder::TRACK_STRIKELINE, &cached.layers[TrackRenderer::STRIKELINE]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_LANE_LINES, &cached.layers[TrackRenderer::LANE_LINES]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_SIDEBARS,   &cached.layers[TrackRenderer::SIDEBARS]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_CONNECTORS, &cached.layers[TrackRenderer::CONNECTORS]);
        }
    }
    else
    {
        // No cache (standalone, first frame, or Bemani mode) — full rebuild
        trackRenderer.rebuild(w, h, topOverflow,
                              sceneRenderer.farFadeEnd, sceneRenderer.farFadeLen, sceneRenderer.farFadeCurve,
                              sceneRenderer.highwayPosEnd);

        // Always reset overlays — Bemani mode uses programmatic drawing, perspective uses baked images
        sceneRenderer.clearOverlays();
        if (viewGeometry.bemani)
        {
            int rw = w, rh = h + topOverflow;
            sceneRenderer.setCustomDrawCall(DrawOrder::TRACK_SIDEBARS,
                [this, rw, rh](juce::Graphics& g) { trackRenderer.paintBemaniRails(g, rw, rh); });
        }
        else
        {
            sceneRenderer.setOverlay(DrawOrder::TRACK_STRIKELINE, &trackRenderer.getLayerImage(TrackRenderer::STRIKELINE));
            sceneRenderer.setOverlay(DrawOrder::TRACK_LANE_LINES, &trackRenderer.getLayerImage(TrackRenderer::LANE_LINES));
            sceneRenderer.setOverlay(DrawOrder::TRACK_SIDEBARS,   &trackRenderer.getLayerImage(TrackRenderer::SIDEBARS));
            sceneRenderer.setOverlay(DrawOrder::TRACK_CONNECTORS, &trackRenderer.getLayerImage(TrackRenderer::CONNECTORS));
        }
    }

    bakedRenderW = w;
    bakedRenderH = h;
    bakedOverflow = topOverflow;

    if (topOverflow != prevOverflow && onOverflowChanged) onOverflowChanged();
}

// =============================================================================
// Mouse dispatch (M1.3) — turns JUCE mouse events into AuthoringPoint/Context
// payloads and forwards them to write-mode callbacks. Callbacks are no-op stubs
// in M1; this is purely the wire-up.
// =============================================================================

juce::Point<float> HighwayComponent::screenToRenderCoords(juce::Point<float> screen) const
{
    int w        = renderWidth;
    int h        = renderHeight;
    int overflow = topOverflow;
    int totalH   = h + overflow;

    if (w <= 0 || totalH <= 0)
        return screen;

    if (stretchToFill && !viewGeometry.bemani)
    {
        float sx = (float)getWidth()  / (float)w;
        float sy = (float)getHeight() / (float)totalH;
        return { screen.x / sx, screen.y / sy };
    }
    else
    {
        float scale = std::min((float)getWidth()  / (float)w,
                               (float)getHeight() / (float)totalH);
        float scaledW = (float)w * scale;
        float scaledH = (float)totalH * scale;
        float offsetX = ((float)getWidth() - scaledW) * 0.5f;
        float offsetY = (float)getHeight() - scaledH;
        return { (screen.x - offsetX) / scale, (screen.y - offsetY) / scale };
    }
}

void HighwayComponent::buildAuthoringPayload(const juce::MouseEvent& e,
                                             AuthoringPoint& outPoint,
                                             AuthoringContext& outContext) const
{
    auto local = e.getPosition().toFloat();

    // The hit-test math operates in render space (renderWidth x renderHeight
    // virtual canvas). Component-local pixels must be inverse-mapped through
    // the same paint() transform the ghost render uses, otherwise the click
    // resolves to a different render-space position than the ghost was drawn
    // at and ghost/click drift apart (especially under stretchToFill or any
    // letterboxing).
    auto renderPt = screenToRenderCoords(local);
    float hitY = renderPt.y - (float)topOverflow;

#ifdef DEBUG
    debugLastHitY = hitY;
    debugLastLane = -1;
    debugLastResolvedQN = 0.0;
#endif

    bool isDrums = isDrumLike(activePart);
    bool isElite = getRenderType(activePart) == RenderType::ELITE_DRUMS;
    // Hit-test against the SAME (debug-tunable) lane coords the renderers use, so click
    // zones can't drift from the rendered columns when the debug panel nudges coords.
    const PositionConstants::NormalizedCoordinates* activeHitCoords = activeLaneCoords();
    auto hit = hitTestMapper.hitTest(renderPt.x, hitY,
                                     (uint)juce::jmax(0, renderWidth),
                                     (uint)juce::jmax(0, renderHeight),
                                     frameData.windowStartTime, frameData.windowEndTime,
                                     activePart, viewGeometry, sceneRenderer.farFadeEnd,
                                     PositionConstants::FRETBOARD_SCALE, activeHitCoords);

    outPoint.screenPos = local;
    if (hit.valid && hit.laneIndex >= 0)
    {
        outPoint.onHighway = true;
        outPoint.laneIndex = hit.laneIndex;
    }
    else
    {
        outPoint.onHighway = false;
        outPoint.laneIndex = -1;
    }

    bool barMode = overlayStateGetter && overlayStateGetter().barMode;
    if (barMode && outPoint.onHighway)
    {
        bool kick2x = isDrums && (bool)state.getProperty("kick2x", false);
        if (kick2x && renderPt.x < renderWidth * 0.5f)
            outPoint.laneIndex = isElite ? ELITE_KICK_2X_COLUMN : DRUM_KICK_2X_COLUMN;
        else
            outPoint.laneIndex = DRUM_KICK_COLUMN;
    }

    // In bar mode, correct for barZ offset so ghost/placement center on the
    // click point instead of the top of the bar sprite.
    if (barMode && secondsToProjectQN)
    {
        float barZ = (isDrums ? PositionConstants::DRUM_OFFSETS : PositionConstants::GUITAR_OFFSETS).barZ;
        float resScale = (float)juce::jmax(1, renderHeight) / PositionConstants::REFERENCE_HEIGHT;
        auto barHit = hitTestMapper.hitTest(renderPt.x, hitY - barZ * resScale,
                                            (uint)juce::jmax(0, renderWidth),
                                            (uint)juce::jmax(0, renderHeight),
                                            frameData.windowStartTime, frameData.windowEndTime,
                                            activePart, viewGeometry, sceneRenderer.farFadeEnd,
                                            PositionConstants::FRETBOARD_SCALE, activeHitCoords);
        outPoint.rawProjectQN = secondsToProjectQN(barHit.timeFromCursor);
    }
    else
    {
        outPoint.rawProjectQN = secondsToProjectQN ? secondsToProjectQN(hit.timeFromCursor) : 0.0;
    }

#ifdef DEBUG
    debugLastResolvedQN = outPoint.rawProjectQN;
    debugLastLane = hit.laneIndex;
#endif

    outPoint.overExistingNote = false;
    outPoint.hitSustainBody   = false;
    outPoint.hitNoteStartQN   = 0.0;
    outPoint.hitNotePitch     = -1;

    if (outPoint.onHighway && secondsToProjectQN)
    {
        // Geometric hit test against rendered note rects.
        // Bar mode only matches bars; normal mode only matches gems.
        for (const auto& hb : sceneRenderer.getNoteHitBoxes())
        {
            // activePart, not a collapse to DRUMS: elite's bar lanes are 0 and 9, and
            // 4-lane's are 0 and 6, so collapsing treats elite Tom 3 as a bar.
            if (isBarNote((uint)hb.lane, activePart) != barMode)
                continue;
            if (hb.rect.contains(renderPt.x, hitY))
            {
                outPoint.overExistingNote = true;
                outPoint.hitSustainBody   = false;
                outPoint.hitNoteStartQN   = secondsToProjectQN(hb.timeSec);
                outPoint.laneIndex        = hb.lane;
                break;
            }
        }

        // Sustain body check (no rendered rect — use time tolerance)
        if (!outPoint.overExistingNote)
        {
            constexpr float kHeadHitPixels = 32.0f;
            double windowSpan = frameData.windowEndTime - frameData.windowStartTime;
            double timeTol = (windowSpan > 0.0 && renderHeight > 0)
                ? kHeadHitPixels * windowSpan / (double)renderHeight
                : 0.05;
            double hitTime = hit.timeFromCursor;
            uint hitLane = (uint)outPoint.laneIndex;

            for (const auto& s : frameData.sustainWindow)
            {
                if (s.gemColumn != hitLane) continue;

                bool nearHead = std::abs(hitTime - s.startTime) < timeTol;
                bool inBody   = hitTime >= s.startTime && hitTime < s.endTime;

                if (nearHead || inBody)
                {
                    outPoint.overExistingNote = true;
                    outPoint.hitSustainBody   = inBody && !nearHead;
                    outPoint.hitNoteStartQN   = secondsToProjectQN(s.startTime);
                    break;
                }
            }
        }
    }

    outContext.mods = juce::ModifierKeys::getCurrentModifiers();
    outContext.leftButton  = e.mods.isLeftButtonDown();
    outContext.rightButton = e.mods.isRightButtonDown();
}

void HighwayComponent::mouseEnter(const juce::MouseEvent& e)
{
    if (!onPointerMove) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerMove(p, ctx);
}

void HighwayComponent::mouseExit(const juce::MouseEvent&)
{
    if (onPointerExit) onPointerExit();

    // Clear the hover ghost when the cursor leaves the highway — only repaint
    // if a ghost was actually being drawn.
    if (overlayStateGetter && lastGhost.visible)
    {
        lastGhost = LastGhostState{};
        repaint();
    }
}

void HighwayComponent::mouseMove(const juce::MouseEvent& e)
{
    if (!onPointerMove) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerMove(p, ctx);

    // Only repaint when the ghost actually changed. Vblank already handles
    // continuous repaints at 60fps; this avoids piling extra full-renders on
    // top during dense step grids (mouseMove fires at 100+ Hz).
    if (overlayStateGetter)
    {
        const auto& ov = overlayStateGetter();
        if (ov.ghostVisible != lastGhost.visible ||
            ov.ghostLane    != lastGhost.lane    ||
            ov.ghostQN      != lastGhost.qn)
        {
            lastGhost = { ov.ghostVisible, ov.ghostLane, ov.ghostQN };
            repaint();
        }
    }
}

void HighwayComponent::mouseDown(const juce::MouseEvent& e)
{
    if (!onPointerDown) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerDown(p, ctx);
}

void HighwayComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!onPointerDrag) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerDrag(p, ctx);
}

void HighwayComponent::mouseUp(const juce::MouseEvent& e)
{
    if (!onPointerUp) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerUp(p, ctx);
}

void HighwayComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (!onPointerDoubleClick) return;
    AuthoringPoint p; AuthoringContext ctx;
    buildAuthoringPayload(e, p, ctx);
    onPointerDoubleClick(p, ctx);
}

void HighwayComponent::onInstrumentChanged()
{
    setActivePart(getPartFromState(state));

    auto* switchedTo = (trackImageCache && trackImageCache->isValid() && !viewGeometry.bemani)
                     ? trackImageCache->getFor(activePart, renderWidth, renderHeight) : nullptr;

    if (switchedTo != nullptr)
    {
        // Cache active and in this part's colours — just swap overlay pointers, no rebuild
        sceneRenderer.clearOverlays();
        {
            auto& cached = *switchedTo;
            sceneRenderer.setOverlay(DrawOrder::TRACK_STRIKELINE, &cached.layers[TrackRenderer::STRIKELINE]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_LANE_LINES, &cached.layers[TrackRenderer::LANE_LINES]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_SIDEBARS,   &cached.layers[TrackRenderer::SIDEBARS]);
            sceneRenderer.setOverlay(DrawOrder::TRACK_CONNECTORS, &cached.layers[TrackRenderer::CONNECTORS]);
        }
        repaint();
    }
    else
    {
        // No cache — full rebuild path
        trackRenderer.invalidate();
        rebuildTrack();
        repaint();
    }
}
