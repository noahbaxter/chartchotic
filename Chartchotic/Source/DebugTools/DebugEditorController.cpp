#ifdef DEBUG

#include "DebugEditorController.h"
#include "../PluginProcessor.h"
#include "../Midi/Processing/MidiInterpreter.h"
#include "../UI/ToolbarComponent.h"
#include "../Visual/Managers/GridlineGenerator.h"
#include "../Midi/Utils/TimeConverter.h"

#ifndef CHARTCHOTIC_MIDI_ASSET_DIR
  #define CHARTCHOTIC_MIDI_ASSET_DIR ""
#endif

DebugEditorController::DebugEditorController() {}

DebugEditorController::~DebugEditorController()
{
    frameProfileLogger.stop();
}

void DebugEditorController::init(ChartchoticAudioProcessor& processor, juce::ValueTree& state, bool isStandalone)
{
    processorPtr = &processor;
    statePtr = &state;
    standalone = isStandalone;

    scanMidiDirectory();

    if (AUTOLOAD_FIRST_CHART && standalone && (int)chartEntries.size() > FIRST_REAL_CHART_INDEX)
    {
        playbackController.setChartIndex(FIRST_REAL_CHART_INDEX);
        loadDebugChart(FIRST_REAL_CHART_INDEX);
    }

    frameProfileLogger.start();
}

void DebugEditorController::beginFrame(double delta_us)
{
    frameDelta_us = delta_us;
    frameProfileLogger.beginFrame();
}

void DebugEditorController::onFrame(PPQ& lastKnownPosition, bool& lastPlayingState)
{
    if (!standalone) return;

    playbackController.advancePlayhead();
    if (debugChartLengthInBeats > 0.0 && playbackController.getCurrentPPQ().toDouble() > debugChartLengthInBeats)
        playbackController.nudgePlayhead(-debugChartLengthInBeats);
    lastKnownPosition = playbackController.getCurrentPPQ();
    if (playbackController.isPlaying())
        lastPlayingState = true;
}

void DebugEditorController::recordFrameData(const HighwayFrameData& primaryFrameData, double dataBuild_us,
                                             int slotCount, Part activePart, SkillLevel skill,
                                             int viewportW, int viewportH, bool isPlaying)
{
    pendingDataBuild_us = dataBuild_us;
    frameProfileLogger.recordFrameData(
        frameDelta_us, dataBuild_us, lockWait_us,
        (int)primaryFrameData.trackWindow.size(),
        (int)primaryFrameData.sustainWindow.size(),
        (int)primaryFrameData.gridlines.size(),
        slotCount, activePart, skill, viewportW, viewportH, isPlaying);
}

void DebugEditorController::paintOverChildren(juce::Graphics& g, HighwayComponent* primaryHighway,
                                                HighwayComponent* const* allHighways, int highwayCount,
                                                bool hasSlotsVisible)
{
    if (hasSlotsVisible && primaryHighway)
    {
        // Collect per-highway timing
        HighwayProfileRecord hwRecords[MAX_PROFILED_HIGHWAYS] = {};
        int hwCount = std::min(highwayCount, (int)MAX_PROFILED_HIGHWAYS);
        for (int i = 0; i < hwCount; ++i)
        {
            auto& hw = *allHighways[i];
            auto& t = hw.getSceneRenderer().lastPhaseTiming;
            hwRecords[i].paint_us = (int)hw.debugHighwayPaint_us;
            hwRecords[i].scene_us = (int)t.total_us;
            hwRecords[i].notes_us = (int)t.notes_us;
            hwRecords[i].sustains_us = (int)t.sustains_us;
            hwRecords[i].execute_us = (int)t.execute_us;
            hwRecords[i].track_us = (int)hw.debugTrackRender_us;
        }

        frameProfileLogger.recordPaintData(
            primaryHighway->getSceneRenderer().lastPhaseTiming,
            primaryHighway->debugTrackRender_us,
            textureRender_us,
            primaryHighway->debugHighwayPaint_us,
            hwRecords, hwCount);
    }
    else
    {
        PhaseTiming empty;
        frameProfileLogger.recordPaintData(empty, 0.0, 0.0, 0.0);
    }
}

void DebugEditorController::buildStandaloneFrameData(HighwayFrameData& out,
                                             SceneRenderer& sceneRenderer,
                                             MidiInterpreter& midiInterpreter,
                                             double displaySizeInPPQ,
                                             double displayWindowTimeSeconds,
                                             const WriteGridConfig& gridConfig)
{
    if (!standalone || !playbackController.isNotesActive()) return;

    // Wire disco flip state to drum interpreters only
    bool isDrumSlot = midiInterpreter.instrumentPart == Part::DRUMS;
    midiInterpreter.setDiscoFlipState(isDrumSlot && discoFlipState.hasRegions() ? &discoFlipState : nullptr);

    bool isEliteSlot = midiInterpreter.instrumentPart == Part::ELITE_DRUMS;
    midiInterpreter.setStrictHatPedalState(isEliteSlot && strictHatPedalState.hasFlag() ? &strictHatPedalState : nullptr);

    PPQ trackWindowStartPPQ = playbackController.getCurrentPPQ();
    PPQ trackWindowEndPPQ = trackWindowStartPPQ + PPQ(displaySizeInPPQ);
    PPQ extendedStart = trackWindowStartPPQ - PPQ(displaySizeInPPQ);

    PartWindow partWindow = midiInterpreter.resolveAllDifficulties(extendedStart, trackWindowEndPPQ, trackWindowStartPPQ);
    SkillLevel activeSkill = (SkillLevel)((int)midiInterpreter.getState().getProperty("skillLevel"));
    auto& diffWindow = partWindow.forSkill(activeSkill);
    TrackWindow& ppqTrackWindow = diffWindow.trackWindow;
    SustainWindow& ppqSustainWindow = diffWindow.sustainWindow;

    double bpm = playbackController.getBPM();
    auto ppqToTime = [bpm](double ppq) { return ppq * (60.0 / bpm); };

    TempoTimeSignatureMap tempoTimeSigMap = debugMidiTempoMap;
    if (tempoTimeSigMap.empty())
        tempoTimeSigMap[PPQ(0.0)] = TempoTimeSignatureEvent(PPQ(0.0), bpm, 4, 4);

    PPQ cursorPPQ = trackWindowStartPPQ;
    TimeBasedTrackWindow timeTrackWindow = TimeConverter::convertTrackWindow(ppqTrackWindow, cursorPPQ, ppqToTime);
    TimeBasedSustainWindow timeSustainWindow = TimeConverter::convertSustainWindow(ppqSustainWindow, cursorPPQ, ppqToTime);
    TimeBasedGridlineMap timeGridlineMap = GridlineGenerator::generateGridlines(
        tempoTimeSigMap, extendedStart, trackWindowEndPPQ, cursorPPQ, ppqToTime, gridConfig);

    // The part's phrases plus this difficulty's activation bands, as FrameDataBuilder joins them.
    SustainWindow phrases = partWindow.phraseWindow;
    phrases.insert(phrases.end(), diffWindow.phraseWindow.begin(), diffWindow.phraseWindow.end());

    out.trackWindow = timeTrackWindow;
    out.sustainWindow = timeSustainWindow;
    out.phraseWindow = TimeConverter::convertSustainWindow(phrases, cursorPPQ, ppqToTime);
    out.gridlines = timeGridlineMap;
    out.eventMarkers = TempoTimeSignatureEventHelper::buildTempoEventMarkers(tempoTimeSigMap, cursorPPQ, ppqToTime);
    out.windowStartTime = 0.0;
    out.windowEndTime = displayWindowTimeSeconds;
    out.windowOriginTime = ppqToTime(cursorPPQ.toDouble());
    out.isPlaying = playbackController.isPlaying();

    bool isProDrums = (int)statePtr->getProperty("drumType") == 2;
    bool discoEnabled = (bool)statePtr->getProperty("discoFlip");
    int midiDiff = (int)statePtr->getProperty("skillLevel") - 1;
    out.discoFlipActive = isDrumSlot && isProDrums && discoEnabled
                          && discoFlipState.isFlipped(trackWindowStartPPQ, midiDiff);

    // Convert flip region boundaries to time-relative for highway markers (drums only)
    if (isDrumSlot && isProDrums && discoEnabled && discoFlipState.hasRegions())
    {
        double cursorTime = ppqToTime(cursorPPQ.toDouble());
        for (const auto& r : discoFlipState.getRegions(midiDiff))
        {
            double startTime = ppqToTime(r.start.toDouble()) - cursorTime;
            double endTime   = ppqToTime(r.end.toDouble())   - cursorTime;
            if (startTime > 0.0 || endTime > -displayWindowTimeSeconds)
                out.flipRegions.push_back({startTime, endTime});
        }
    }
}

bool DebugEditorController::computeScrollOffset(float& outOffset, double displayWindowTimeSeconds) const
{
    if (!standalone) return false;

    double bpm = playbackController.getBPM();
    double ppq = playbackController.getCurrentPPQ().toDouble();

    int latencyOffsetMs = (int)statePtr->getProperty("latencyOffsetMs");
    double latencyOffsetBeats = (latencyOffsetMs / 1000.0) * (bpm / 60.0);
    ppq -= latencyOffsetBeats;

    double absoluteTime = ppq * (60.0 / bpm);
    double scrollRate = 1.0 / displayWindowTimeSeconds;
    outOffset = (float)(-absoluteTime * scrollRate);
    return true;
}

bool DebugEditorController::keyPressed(const juce::KeyPress& key)
{
    if (!standalone) return false;

    if (key == juce::KeyPress::spaceKey)
    {
        playbackController.togglePlay();
        return true;
    }
    return false;
}

bool DebugEditorController::mouseWheelMove(const juce::MouseWheelDetails& wheel, bool shiftDown,
                                            double scrollNormalBeats, double scrollShiftBeats)
{
    if (!standalone) return false;

    double wheelDelta = wheel.deltaY != 0.0 ? wheel.deltaY : wheel.deltaX;
    double jumpBeats = shiftDown ? scrollShiftBeats : scrollNormalBeats;
    playbackController.nudgePlayhead(wheelDelta * jumpBeats);
    return true;
}


void DebugEditorController::scanMidiDirectory()
{
    chartEntries.clear();
    chartEntries.push_back({"None", {}});

    juce::File midiDir(CHARTCHOTIC_MIDI_ASSET_DIR);
    if (!midiDir.isDirectory()) return;

    auto files = midiDir.findChildFiles(juce::File::findFiles, false, "*.mid");
    files.sort();

    for (auto& f : files)
    {
        juce::String name = f.getFileNameWithoutExtension().replaceCharacter('_', ' ');
        chartEntries.push_back({name, f});
    }
}

void DebugEditorController::loadDebugChart(int index)
{
    if (index <= 0 || index >= (int)chartEntries.size() || !chartEntries[index].file.existsAsFile())
    {
        debugMidiTempoMap.clear();
        // Notify with empty chart to clear highways
        if (onChartLoaded)
        {
            DebugMidiFilePlayer::LoadedChart empty;
            onChartLoaded(empty);
        }
        return;
    }

    juce::MemoryBlock data;
    chartEntries[index].file.loadFileAsData(data);

    auto result = DebugMidiFilePlayer::loadMidiFile(
        (const char*)data.getData(), (int)data.getSize());

    debugMidiTempoMap = result.tempoMap;
    debugChartLengthInBeats = result.lengthInBeats;
    playbackController.setBPM(result.initialBPM);

    // Update MidiProcessor's tempo map (global, shared)
    {
        const juce::ScopedLock tempoLock(processorPtr->getTempoLock());
        processorPtr->getTempoTimeSignatureMap() = result.tempoMap;
    }

    // Build disco flip state from PART DRUMS text events only
    auto drumTextIt = result.trackTextEvents.find("PART DRUMS");
    if (drumTextIt != result.trackTextEvents.end())
        discoFlipState.buildFromTextEvents(drumTextIt->second);
    else
        discoFlipState = DiscoFlipState();

    // [STRICT_HAT_PEDAL_STATE] lives on the elite track, not PART DRUMS
    auto eliteTextIt = result.trackTextEvents.find("PART ELITE_DRUMS");
    if (eliteTextIt != result.trackTextEvents.end())
        strictHatPedalState.buildFromTextEvents(eliteTextIt->second);
    else
        strictHatPedalState = StrictHatPedalState();

    // Notify editor with full chart data — each slot processes its own track
    if (onChartLoaded)
        onChartLoaded(result);
}

#endif
