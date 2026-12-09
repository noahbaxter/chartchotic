#include "EditController.h"
#include "../Midi/Utils/GridMath.h"

bool EditController::canEdit(const AuthoringPoint& p) const
{
    return !isPlaying()
        && p.onHighway
        && (barModeFlag || p.laneIndex >= 0)
        && noteEditorAvailable()
        && instrumentSession != nullptr;
}

bool EditController::isNoteSelected(double startQN, int pitch) const
{
    for (const auto& n : selection)
        if (GridMath::same(n.startQN, startQN) && n.pitch == pitch)
            return true;
    return false;
}

void EditController::clearSelection()
{
    commitArrowMoves();
    overlayState.moveDragVisible = false;
    overlayState.movePreviewNotes.clear();
    selection.clear();
    notifyChanged();
}

void EditController::notifyChanged()
{
    recomputeOverlay();
    if (onStateChanged) onStateChanged();
}

void EditController::onFrameTick()
{
}

void EditController::recomputeOverlay()
{
    overlayState.selectedNotes.clear();
    overlayState.selectionBoundsVisible = false;

    for (const auto& n : selection)
        overlayState.selectedNotes.push_back(n);

    if (!selection.empty())
    {
        auto& b = overlayState.selectionBounds;
        b.minLane = selection[0].lane;
        b.maxLane = selection[0].lane;
        b.minQN   = selection[0].startQN;
        b.maxQN   = selection[0].startQN;
        for (const auto& n : selection)
        {
            b.minLane = std::min(b.minLane, n.lane);
            b.maxLane = std::max(b.maxLane, n.lane);
            b.minQN   = std::min(b.minQN, n.startQN);
            b.maxQN   = std::max(b.maxQN, n.startQN);
        }
        overlayState.selectionBoundsVisible = true;
    }
}

//==============================================================================
// Input handlers

void EditController::onPointerMove(const AuthoringPoint& p, const AuthoringContext&)
{
    updateCursorLabel(p);
}

void EditController::onPointerDown(const AuthoringPoint& p, const AuthoringContext& ctx)
{
    bool hadArrowDelta = hasArrowDelta();
    commitArrowMoves();
    if (!canEdit(p)) return;
    doubleClickConsumed = false;

    auto cmd = commandMapper.resolve(SubMode::Edit, EventType::Down, ctx);
    if (cmd != WriteCommand::SelectAt) return;

    int clickPitch = resolveActivePitch(p.laneIndex);
    int clickLane = p.laneIndex;

    // Shift never moves anything: it starts a toggle, settled on release as a click or a box.
    toggleSelecting = ctx.mods.isShiftDown();
    if (toggleSelecting)
    {
        toggleBase = selection;
        toggleDownPoint = p;
        marqueeDragged = false;
        dragMode = DragMode::Marquee;
        marqueeScreenStart = p.screenPos;
        marqueeRect.begin(snapQN(p.rawProjectQN), clickLane);
        return;
    }

    bool hitInteractableNote = p.overExistingNote && !p.hitSustainBody
        && findNote(resolveTrackIdx(), p.hitNoteStartQN, clickPitch).noteIndex >= 0;

    if (!hitInteractableNote && hadArrowDelta)
    {
        auto hit = findNote(resolveTrackIdx(), p.rawProjectQN, clickPitch);
        if (hit.noteIndex >= 0 && isNoteSelected(hit.startQN, hit.pitch))
            hitInteractableNote = true;
    }

    if (hitInteractableNote)
    {
        if (isNoteSelected(p.hitNoteStartQN, clickPitch))
        {
            for (auto& n : selection)
                if (GridMath::same(n.startQN, p.hitNoteStartQN) && n.pitch == clickPitch)
                    n.sustainOnly = false;
            recomputeOverlay();
            dragMode = DragMode::Moving;
            moveScreenStart = p.screenPos;
            moveOriginQN = p.rawProjectQN;
            moveOriginLane = clickLane;
            moveAxisLock = ctx.mods.isAltDown();
            moveDragStarted = false;
        }
        else
        {
            int trackIdx = resolveTrackIdx();
            auto found = findNote(trackIdx, p.hitNoteStartQN, clickPitch);

            selection.clear();
            selection.push_back({ trackIdx, found.startQN, found.endQN, clickPitch, clickLane });
            recomputeOverlay();

            pendingSelect = true;
            pendingSelectPoint = p;
            dragMode = DragMode::Moving;
            moveScreenStart = p.screenPos;
            moveOriginQN = p.rawProjectQN;
            moveOriginLane = clickLane;
            moveAxisLock = ctx.mods.isAltDown();
            moveDragStarted = false;
        }
    }
    else
    {
        handleSelectAt(p);
        dragMode = DragMode::Marquee;
        marqueeScreenStart = p.screenPos;
        // Both edges snap, so starting a few pixels past a note still takes it in.
        marqueeRect.begin(snapQN(p.rawProjectQN), clickLane);
    }
}

void EditController::onPointerDrag(const AuthoringPoint& p, const AuthoringContext& ctx)
{
    if (!canEdit(p)) return;

    float dist = p.screenPos.getDistanceFrom(
        dragMode == DragMode::Moving ? moveScreenStart : marqueeScreenStart);

    if (dist < kDragThresholdPx) return;

    if (pendingSelect)
    {
        pendingSelect = false;
        doubleClickConsumed = true;
    }

    if (dragMode == DragMode::Marquee)
        handleContinueMarquee(p);
    else if (dragMode == DragMode::Moving)
    {
        moveAxisLock = ctx.mods.isAltDown();
        handleContinueMove(p);
    }
}

void EditController::onPointerUp(const AuthoringPoint& p, const AuthoringContext&)
{
    if (dragMode == DragMode::Marquee)
        handleCommitMarquee(p);
    else if (dragMode == DragMode::Moving && moveDragStarted)
        handleCommitMove(p);

    if (pendingSelect && !doubleClickConsumed)
    {
        auto pt = pendingSelectPoint;
        pendingSelect = false;
        std::weak_ptr<bool> weak = aliveFlag;
        juce::Timer::callAfterDelay(
            juce::MouseEvent::getDoubleClickTimeout(),
            [this, pt, weak]() {
                if (weak.expired()) return;
                if (doubleClickConsumed) return;
                handleSelectAt(pt);
                if (onStateChanged) onStateChanged();
            });
    }

    dragMode = DragMode::Idle;
    overlayState.marqueeVisible = false;
    overlayState.moveDragVisible = false;
    overlayState.movePreviewNotes.clear();
    if (onStateChanged) onStateChanged();
}

void EditController::onPointerDoubleClick(const AuthoringPoint& p, const AuthoringContext& ctx)
{
    if (!canEdit(p)) return;
    doubleClickConsumed = true;
    pendingSelect = false;
    auto cmd = commandMapper.resolve(SubMode::Edit, EventType::DoubleClick, ctx);
    // A double-click toggles a single note, which an overview is too coarse to aim.
    if (cmd == WriteCommand::DoubleClick && !overviewFlag)
        handleDoubleClick(p);
}

void EditController::onPointerExit()
{
    overlayState.ghostVisible = false;
    overlayState.ghostLane = -1;
    overlayState.ghostQN = 0.0;
}

bool EditController::onKeyPress(const juce::KeyPress& key)
{
    int code = key.getKeyCode();
    if (!selection.empty())
    {
        double step = stepSpacingQN(currentStepDivision, currentTuplet);
        if (code == juce::KeyPress::upKey)    { handleArrowMove(0,  step); return true; }
        if (code == juce::KeyPress::downKey)  { handleArrowMove(0, -step); return true; }
        if (code == juce::KeyPress::leftKey)  { handleArrowMove(-1, 0.0);  return true; }
        if (code == juce::KeyPress::rightKey) { handleArrowMove(1,  0.0);  return true; }
        if (code == juce::KeyPress::returnKey && hasArrowDelta())
        {
            commitArrowMoves();
            overlayState.moveDragVisible = false;
            overlayState.movePreviewNotes.clear();
            return true;
        }
    }

    auto cmd = commandMapper.resolveKey(true, key);
    switch (cmd)
    {
        case WriteCommand::DeleteSelection: handleDeleteSelection(); return true;
        case WriteCommand::DeselectAll:     clearSelection();        return true;
        default: return false;
    }
}

//==============================================================================
// Command handlers

void EditController::handleSelectAt(const AuthoringPoint& p)
{
    if (p.overExistingNote)
    {
        int trackIdx = resolveTrackIdx();
        int lane = p.laneIndex;
        int pitch = resolveActivePitch(p.laneIndex);

        if (isNoteSelected(p.hitNoteStartQN, pitch))
            return;

        auto found = findNote(trackIdx, p.hitNoteStartQN, pitch);
        if (found.noteIndex < 0)
        {
            selection.clear();
            notifyChanged();
            return;
        }

        bool sustainOnly = p.hitSustainBody
            && GridMath::atLeast(found.endQN - found.startQN, double(MIDI_MIN_SUSTAIN_LENGTH));

        selection.clear();
        selection.push_back({ trackIdx, found.startQN, found.endQN, pitch, lane, sustainOnly });
    }
    else
    {
        selection.clear();
    }
    notifyChanged();
}

std::vector<SelectedNote> EditController::notesInMarquee(int trackIdx)
{
    std::vector<SelectedNote> out;
    for (const auto& cn : classifyNotesInRect(trackIdx, marqueeRect))
        out.push_back({ trackIdx, cn.note.startQN, cn.note.endQN, cn.note.pitch, cn.lane, cn.sustainOnly });
    return out;
}

void EditController::handleContinueMarquee(const AuthoringPoint& p)
{
    marqueeRect.update(snapQN(p.rawProjectQN), p.laneIndex, barModeFlag, isDrums());
    overlayState.marqueeVisible = true;
    overlayState.marqueeErase   = false;
    overlayState.marqueeRect    = marqueeRect;

    // A toggle box previews its result as the selection itself, since tinting what is under
    // the box would show the notes it is about to drop as selected.
    marqueeDragged = true;
    overlayState.marqueeTintsContents = !toggleSelecting;
    if (toggleSelecting)
    {
        const int trackIdx = resolveTrackIdx();
        if (trackIdx >= 0) selection = SelectionMath::toggle(toggleBase, notesInMarquee(trackIdx));
        recomputeOverlay();
    }
    if (onStateChanged) onStateChanged();
}

void EditController::commitToggleSelection(const AuthoringPoint& p)
{
    toggleSelecting = false;
    overlayState.marqueeTintsContents = true;

    const int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) { selection = toggleBase; notifyChanged(); return; }

    if (marqueeDragged)
    {
        marqueeRect.update(snapQN(p.rawProjectQN), p.laneIndex, barModeFlag, isDrums());
        selection = SelectionMath::toggle(toggleBase, notesInMarquee(trackIdx));
        notifyChanged();
        return;
    }

    // A plain shift-click: the note under it flips, and empty space leaves the selection be.
    const auto& at = toggleDownPoint;
    selection = toggleBase;
    if (at.overExistingNote)
    {
        const int pitch = resolveActivePitch(at.laneIndex);
        auto found = findNote(trackIdx, at.hitNoteStartQN, pitch);
        if (found.noteIndex >= 0)
        {
            const bool sustainOnly = at.hitSustainBody
                && GridMath::atLeast(found.endQN - found.startQN, double(MIDI_MIN_SUSTAIN_LENGTH));
            selection = SelectionMath::toggle(toggleBase,
                { { trackIdx, found.startQN, found.endQN, pitch, at.laneIndex, sustainOnly } });
        }
    }
    notifyChanged();
}

void EditController::handleCommitMarquee(const AuthoringPoint& p)
{
    if (toggleSelecting) { commitToggleSelection(p); return; }

    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    marqueeRect.update(snapQN(p.rawProjectQN), p.laneIndex, barModeFlag, isDrums());

    selection.clear();
    for (const auto& cn : classifyNotesInRect(trackIdx, marqueeRect))
        selection.push_back({ trackIdx, cn.note.startQN, cn.note.endQN, cn.note.pitch, cn.lane, cn.sustainOnly });

    notifyChanged();
}

void EditController::handleContinueMove(const AuthoringPoint& p)
{
    moveDragStarted = true;

    double deltaQN = p.rawProjectQN - moveOriginQN;
    int deltaLane = barModeFlag ? 0 : (p.laneIndex - moveOriginLane);

    if (moveAxisLock)
    {
        if (std::abs(deltaQN) > std::abs(deltaLane * 0.5))
            deltaLane = 0;
        else
            deltaQN = 0.0;
    }

    overlayState.moveDragVisible = true;
    overlayState.movePreviewNotes.clear();
    for (const auto& n : selection)
    {
        int newLane = juce::jlimit(0, maxLane(), n.lane + deltaLane);
        double newQN = snapQN(n.startQN + deltaQN);
        if (newQN < 0.0) newQN = 0.0;
        int newPitch = resolvePitch(newLane);
        auto info = findNote(n.trackIdx, n.startQN, n.pitch);
        double duration = (info.noteIndex >= 0) ? (info.endQN - info.startQN) : kShortNoteDurationQN;
        // Velocity and markers come from the source note, resolved against the
        // lane it is moving to, so the drag preview looks like the real note.
        uint32_t mask = captureMarkerMask(n.trackIdx, n.startQN, n.lane);
        overlayState.movePreviewNotes.push_back({ newLane, newQN, newQN + duration, newPitch,
                                                  resolveCapturedWrapper(newLane, info.velocity, mask, newQN) });
    }

    if (onStateChanged) onStateChanged();
}

void EditController::handleCommitMove(const AuthoringPoint& p)
{
    if (selection.empty()) return;

    double deltaQN = p.rawProjectQN - moveOriginQN;
    int deltaLane = barModeFlag ? 0 : (p.laneIndex - moveOriginLane);

    if (!barModeFlag && moveAxisLock)
    {
        if (std::abs(deltaQN) > std::abs(deltaLane * 0.5))
            deltaLane = 0;
        else
            deltaQN = 0.0;
    }

    beginBatch("Chartchotic: Move notes");

    std::vector<SelectedNote> moved;
    for (const auto& n : selection)
    {
        int newLane = juce::jlimit(0, maxLane(), n.lane + deltaLane);
        double newStartQN = snapQN(n.startQN + deltaQN);
        if (newStartQN < 0.0) newStartQN = 0.0;

        auto found = findNote(n.trackIdx, n.startQN, n.pitch);
        if (found.noteIndex < 0) continue;

        double duration = found.endQN - found.startQN;
        double newEndQN = newStartQN + duration;
        int newPitch = resolvePitch(newLane);

        moveNote(n.trackIdx, n.startQN, n.pitch, n.lane,
                 newStartQN, newEndQN, newPitch, newLane);
        moved.push_back({ n.trackIdx, newStartQN, newEndQN, newPitch, newLane });
    }

    finishBatchMove(moved);
}

void EditController::handleDoubleClick(const AuthoringPoint& p)
{
    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    bool drums = isDrums();

    if (barModeFlag)
    {
        int barLane = p.laneIndex;
        if (p.overExistingNote)
        {
            for (int tryLane : {0, 6})
            {
                int tryPitch = resolveBarPitch(tryLane);
                auto existing = findNote(trackIdx, p.hitNoteStartQN, tryPitch);
                if (existing.noteIndex >= 0)
                {
                    eraseBarNote(trackIdx, existing.startQN, tryLane);
                    break;
                }
            }
        }
        else
            createBarNote(trackIdx, snapQN(p.rawProjectQN), barLane);
    }
    else if (p.overExistingNote)
    {
        int pitch = resolvePitch(p.laneIndex);
        eraseNote(trackIdx, p.hitNoteStartQN, pitch, p.laneIndex, currentActiveSkill);
        selection.erase(
            std::remove_if(selection.begin(), selection.end(),
                [&](const SelectedNote& n) {
                    return GridMath::same(n.startQN, p.hitNoteStartQN)
                        && n.pitch == pitch;
                }),
            selection.end());
    }
    else
    {
        double qn = snapQN(p.rawProjectQN);
        int pitch = resolvePitch(p.laneIndex);
        auto existing = findNote(trackIdx, qn, pitch);
        if (existing.noteIndex >= 0)
            eraseNote(trackIdx, qn, pitch, p.laneIndex, currentActiveSkill);
        else
        {
            placeNote(trackIdx, qn, pitch, p.laneIndex, resolveVelocity());
        }
    }

    notifyChanged();
}

void EditController::handleDeleteSelection()
{
    if (selection.empty()) return;
    if (hasArrowDelta())
    {
        commitArrowMoves();
        overlayState.moveDragVisible = false;
        overlayState.movePreviewNotes.clear();
    }

    beginBatch("Chartchotic: Delete notes");
    for (const auto& n : selection)
    {
        if (n.sustainOnly)
            truncateNote(n.trackIdx, n.startQN, n.pitch, n.lane);
        else
            eraseNote(n.trackIdx, n.startQN, n.pitch, n.lane, currentActiveSkill);
    }
    endBatch();

    selection.clear();
    notifyChanged();
}

void EditController::handleArrowMove(int deltaLane, double deltaQN)
{
    if (selection.empty()) return;
    if (barModeFlag) deltaLane = 0;

    if (arrowOriginalPositions.empty())
        arrowOriginalPositions = selection;

    double nextDeltaQN = arrowDeltaQN + deltaQN;
    int nextDeltaLane = arrowDeltaLane + deltaLane;

    for (const auto& n : arrowOriginalPositions)
    {
        int newLane = n.lane + nextDeltaLane;
        if (newLane < 0 || newLane > maxLane()) return;
        if (n.startQN + nextDeltaQN < 0.0) return;
    }

    arrowDeltaQN = nextDeltaQN;
    arrowDeltaLane = nextDeltaLane;
    updateArrowPreview();
}

void EditController::updateArrowPreview()
{
    overlayState.moveDragVisible = true;
    overlayState.movePreviewNotes.clear();
    for (const auto& n : arrowOriginalPositions)
    {
        int newLane = juce::jlimit(0, maxLane(), n.lane + arrowDeltaLane);
        // Snap the absolute destination, not just the delta. A note that was
        // already off-grid gets pulled onto it, instead of carrying its offset
        // forever. snapQN is a no-op while snap is disabled.
        double newQN = snapQN(n.startQN + arrowDeltaQN);
        if (newQN < 0.0) newQN = 0.0;
        int newPitch = resolvePitch(newLane);
        double duration = n.endQN - n.startQN;
        auto info = findNote(n.trackIdx, n.startQN, n.pitch);
        uint32_t mask = captureMarkerMask(n.trackIdx, n.startQN, n.lane);
        overlayState.movePreviewNotes.push_back({ newLane, newQN, newQN + duration, newPitch,
                                                  resolveCapturedWrapper(newLane, info.velocity, mask, newQN) });
    }
    notifyChanged();
}

void EditController::commitArrowMoves()
{
    if (!hasArrowDelta()) return;

    beginBatch("Chartchotic: Move notes");

    std::vector<SelectedNote> moved;
    for (const auto& n : arrowOriginalPositions)
    {
        auto found = findNote(n.trackIdx, n.startQN, n.pitch);
        if (found.noteIndex < 0) continue;

        int newLane = juce::jlimit(0, maxLane(), n.lane + arrowDeltaLane);
        // Matches updateArrowPreview: snap the destination so the commit lands
        // exactly where the preview showed it.
        double newStartQN = snapQN(n.startQN + arrowDeltaQN);
        if (newStartQN < 0.0) newStartQN = 0.0;
        double duration = found.endQN - found.startQN;
        double newEndQN = newStartQN + duration;
        int newPitch = resolvePitch(newLane);

        moveNote(n.trackIdx, n.startQN, n.pitch, n.lane,
                 newStartQN, newEndQN, newPitch, newLane);
        moved.push_back({ n.trackIdx, newStartQN, newEndQN, newPitch, newLane });
    }

    finishBatchMove(moved);

    arrowDeltaQN = 0.0;
    arrowDeltaLane = 0;
    arrowOriginalPositions.clear();
}

void EditController::finishBatchMove(std::vector<SelectedNote>& moved)
{
    for (const auto& m : moved)
        resolveOverlapsAt(m.trackIdx, m.startQN, m.pitch);

    for (auto& m : moved)
    {
        auto updated = findNote(m.trackIdx, m.startQN, m.pitch);
        if (updated.noteIndex >= 0) m.endQN = updated.endQN;
    }

    endBatch();
    selection = std::move(moved);
    notifyChanged();
}

void EditController::applyDrumDynamicToSelection(DrumDynamic dynamic)
{
    if (selection.empty() || !noteEditorAvailable()) return;
    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    int velocity = 100;
    if (dynamic == DrumDynamic::Ghost) velocity = 1;
    else if (dynamic == DrumDynamic::Accent) velocity = 127;

    beginBatch("Chartchotic: Set drum dynamic");
    for (const auto& sel : selection)
    {
        if (sel.sustainOnly) continue;
        setNoteVelocity(trackIdx, sel.startQN, sel.pitch, velocity, sel.lane);
    }
    endBatch();
}

void EditController::applyGuitarForceToSelection(GuitarForce force)
{
    if (selection.empty() || !noteEditorAvailable()) return;
    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    beginBatch("Chartchotic: Set guitar force");
    for (const auto& sel : selection)
    {
        if (sel.sustainOnly) continue;

        GuitarForce saved = currentGuitarForce;
        currentGuitarForce = force;
        writeMarkers(trackIdx, sel.startQN, sel.lane);
        currentGuitarForce = saved;
    }
    endBatch();
}

void EditController::applyCymbalModeToSelection(bool cymbal)
{
    if (selection.empty() || !noteEditorAvailable()) return;
    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    beginBatch("Chartchotic: Set cymbal/tom");
    for (const auto& sel : selection)
    {
        if (sel.sustainOnly) continue;
        bool saved = cymbalModeFlag;
        cymbalModeFlag = cymbal;
        writeMarkers(trackIdx, sel.startQN, sel.lane);
        cymbalModeFlag = saved;
    }
    endBatch();
}

SelectionKinds EditController::selectionKinds() const
{
    SelectionKinds kinds;
    const auto* cfg = authoring();
    if (selection.empty() || instrumentSession == nullptr || cfg == nullptr || !isDrums())
        return kinds;

    const auto& notes = instrumentSession->getNotes(resolveSessionTrackIdx());

    // Tom markers are spans, so a note is a tom when its colour's marker covers it, whether or
    // not the marker starts on the note's own tick.
    struct Span { double start, end; };
    std::vector<Span> toms[DRUM_TOM_MARKER_COUNT];
    const int firstTom = (int)MidiPitchDefinitions::Drums::TOM_YELLOW;
    for (const auto& n : notes)
    {
        int colour = (int)n.pitch - firstTom;
        if (!n.muted && colour >= 0 && colour < DRUM_TOM_MARKER_COUNT)
            toms[colour].push_back({ n.startPPQ.toDouble(), n.endPPQ.toDouble() });
    }

    for (const auto& sel : selection)
    {
        if (sel.sustainOnly) continue;

        // Notes are sorted by start, so the match is at or just after the first one in tolerance.
        auto it = std::lower_bound(notes.begin(), notes.end(), sel.startQN,
            [](const MidiCache::CachedNote& n, double qn) { return GridMath::before(n.startPPQ.toDouble(), qn); });
        for (; it != notes.end() && GridMath::same(it->startPPQ.toDouble(), sel.startQN); ++it)
        {
            if ((int)it->pitch != sel.pitch) continue;

            // Kicks only take dynamics on elite, matching the resolver.
            if (isElite() || !cfg->isKickPitch(it->pitch, currentActiveSkill))
            {
                if (it->velocity == GHOST_VELOCITY)       kinds.ghost = true;
                else if (it->velocity == ACCENT_VELOCITY) kinds.accent = true;
                else                          kinds.normal = true;
            }
            break;
        }

        const int tomPitch = resolveTomMarkerPitch(sel.lane);
        if (tomPitch < 0) continue;
        bool covered = false;
        for (const auto& s : toms[tomPitch - firstTom])
            if (!GridMath::before(sel.startQN, s.start) && GridMath::before(sel.startQN, s.end))
            {
                covered = true;
                break;
            }
        (covered ? kinds.tom : kinds.cymbal) = true;
    }
    return kinds;
}

// Kicks are skipped: their flam adds and removes notes rather than qualifying one.
void EditController::applyFlamModeToSelection(bool flam)
{
    if (selection.empty() || !noteEditorAvailable()) return;
    int trackIdx = resolveTrackIdx();
    if (trackIdx < 0) return;

    beginBatch("Chartchotic: Set flam");
    for (const auto& sel : selection)
    {
        if (sel.sustainOnly || eliteFlamMarkerPitch(sel.lane) < 0) continue;
        bool saved = flamModeFlag;
        flamModeFlag = flam;
        writeMarkers(trackIdx, sel.startQN, sel.lane);
        flamModeFlag = saved;
    }
    endBatch();
}

void EditController::updateCursorLabel(const AuthoringPoint& p)
{
    overlayState.ghostVisible = false;
    overlayState.ghostLane    = -1;
    overlayState.ghostQN      = 0.0;

    if (isPlaying()) return;
    if (!p.onHighway || p.laneIndex < 0) return;

    double qn = snapQN(p.rawProjectQN);
    if (qn < 0.0) qn = 0.0;

    overlayState.ghostVisible = true;
    overlayState.ghostQN      = qn;
}
