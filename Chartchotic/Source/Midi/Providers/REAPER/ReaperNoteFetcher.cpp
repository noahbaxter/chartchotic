/*
  ==============================================================================

    ReaperNoteFetcher.cpp
    Implementation of REAPER MIDI note extraction

  ==============================================================================
*/

#include "ReaperNoteFetcher.h"
#include "ReaperApiHelpers.h"
#include "../../../Host/ReaperTrackDetector.h"

// REAPER writes into a caller-supplied buffer with no length argument, so this has to be
// comfortably longer than any take name a person types.
static constexpr int TAKE_NAME_BUF = 512;

ReaperNoteFetcher::ReaperNoteFetcher(std::function<void*(const char*)> reaperApiFunc, const ReaperAPIs& apis)
    : getReaperApi(reaperApiFunc), apis(apis)
{
}

ReaperNoteFetcher::~ReaperNoteFetcher()
{
}

std::vector<ReaperMidiProvider::ReaperMidiNote> ReaperNoteFetcher::fetchAllNotes(int trackIndex)
{
    return fetchNotesInRange(-std::numeric_limits<double>::infinity(),
                            std::numeric_limits<double>::infinity(),
                            trackIndex);
}

std::vector<ReaperMidiProvider::ReaperMidiNote> ReaperNoteFetcher::fetchNotesInRange(double startPPQ, double endPPQ, int trackIndex)
{
    // REAPER API is main-thread-only for functions that touch project state
    // (CountMediaItems, GetMediaItem, MIDI_GetNote, etc.). Calling from the
    // audio thread can deadlock against REAPER's own project/track locks —
    // this fired as a hang when duplicating a track (fix/reaper-duplicate-hang).
    JUCE_ASSERT_MESSAGE_THREAD

    std::vector<ReaperMidiProvider::ReaperMidiNote> notes;

    if (!apis.isLoaded() || !getReaperApi)
        return notes;

    try
    {
        juce::ScopedLock lock(apiLock);

        void* project = ReaperApiHelpers::getProject(getReaperApi);
        if (!project) return notes;

        void* targetTrack = getTargetTrack(project, trackIndex);
        if (!targetTrack)
        {
            juce::String failure = ClipReadLog::track(trackIndex) + " did not resolve";
            if (ClipReadLog::changed(lastNoteReadSummary, failure))
                ClipReadLog::midi(failure);
            return notes;
        }

        return iterateAndExtractNotes(project, targetTrack, startPPQ, endPPQ, true);
    }
    catch (...)
    {
        return notes;
    }
}

void* ReaperNoteFetcher::getTargetTrack(void* project, int& trackIndex)
{
    if (!project || !apis.GetTrack)
        return nullptr;

    // Auto-detect if not specified
    if (trackIndex < 0 && getReaperApi)
    {
        trackIndex = ReaperTrackDetector::detectPluginTrack(getReaperApi);
        if (trackIndex < 0)
            trackIndex = 0;
    }

    return apis.GetTrack(project, trackIndex);
}

std::vector<ReaperMidiProvider::ReaperMidiNote> ReaperNoteFetcher::iterateAndExtractNotes(
    void* project,
    void* targetTrack,
    double startPPQ,
    double endPPQ,
    bool filterByRange)
{
    std::vector<ReaperMidiProvider::ReaperMidiNote> notes;

    if (!project || !targetTrack || !apis.CountMediaItems || !apis.GetMediaItem)
        return notes;

    int itemCount = apis.CountMediaItems(project);

    // Counted for the log, not for the read: "no notes" has several causes and they are told
    // apart by where the items stopped surviving the walk.
    int itemsOnTrack = 0, midiItems = 0;

    for (int itemIdx = 0; itemIdx < itemCount; itemIdx++)
    {
        void* item = apis.GetMediaItem(project, itemIdx);
        if (!item) continue;

        void* take = apis.GetActiveTake(item);
        if (!take) continue;

        // Check track membership
        void* itemTrack = apis.GetMediaItemTake_Track(take);
        if (itemTrack != targetTrack) continue;

        ++itemsOnTrack;

        // Check if MIDI take
        int noteCount = 0, ccCount = 0, sysexCount = 0;
        if (!apis.MIDI_CountEvts || apis.MIDI_CountEvts(take, &noteCount, &ccCount, &sysexCount) == 0 || noteCount == 0)
            continue;

        ++midiItems;

        // Extract notes from this take
        extractNotesFromTake(take, notes, filterByRange ? startPPQ : -std::numeric_limits<double>::infinity(),
                            filterByRange ? endPPQ : std::numeric_limits<double>::infinity());
    }

    // This runs on every reload, so it reports only when the answer moves. An unchanging line
    // repeated forever is what buries the one read that went wrong.
    if (ClipReadLog::enabled())
    {
        juce::String summary = juce::String(itemCount) + " items in project, "
                             + juce::String(itemsOnTrack) + " on the track, "
                             + juce::String(midiItems) + " of those MIDI, "
                             + juce::String((int)notes.size()) + " notes read";

        if (ClipReadLog::changed(lastNoteReadSummary, summary))
            ClipReadLog::midi(summary
                              + (itemsOnTrack == 0 ? "   NO ITEMS ON THIS TRACK"
                                 : midiItems == 0  ? "   ITEMS ARE NOT MIDI" : ""));
    }

    return notes;
}

TrackTextEvents ReaperNoteFetcher::fetchAllTextEvents(int trackIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD

    TrackTextEvents events;

    if (!apis.isLoaded() || !getReaperApi || !apis.MIDI_GetTextSysexEvt)
        return events;

    try
    {
        juce::ScopedLock lock(apiLock);

        void* project = ReaperApiHelpers::getProject(getReaperApi);
        if (!project) return events;

        void* targetTrack = getTargetTrack(project, trackIndex);
        if (!targetTrack) return events;

        if (!apis.CountMediaItems || !apis.GetMediaItem)
            return events;

        int itemCount = apis.CountMediaItems(project);
        for (int itemIdx = 0; itemIdx < itemCount; itemIdx++)
        {
            void* item = apis.GetMediaItem(project, itemIdx);
            if (!item) continue;

            void* take = apis.GetActiveTake(item);
            if (!take) continue;

            void* itemTrack = apis.GetMediaItemTake_Track(take);
            if (itemTrack != targetTrack) continue;

            extractTextEventsFromTake(take, events);
        }
    }
    catch (...)
    {
    }

    return events;
}

// Item extents, not note extents: an item can be trimmed well past its last note, and the
// gap between two items is what separates one chart from the next on a shared timeline.
std::vector<ReaperMidiProvider::ReaperItemSpan> ReaperNoteFetcher::fetchItemSpans(int trackIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD

    std::vector<ReaperMidiProvider::ReaperItemSpan> spans;

    if (!apis.isLoaded() || !getReaperApi || !apis.GetMediaItemInfo_Value
        || !apis.TimeMap2_timeToQN || !apis.CountMediaItems || !apis.GetMediaItem)
        return spans;

    try
    {
        juce::ScopedLock lock(apiLock);

        void* project = ReaperApiHelpers::getProject(getReaperApi);
        if (!project) return spans;

        void* targetTrack = getTargetTrack(project, trackIndex);
        if (!targetTrack) return spans;

        int itemCount = apis.CountMediaItems(project);
        for (int itemIdx = 0; itemIdx < itemCount; itemIdx++)
        {
            void* item = apis.GetMediaItem(project, itemIdx);
            if (!item) continue;

            void* take = apis.GetActiveTake(item);
            if (!take) continue;

            if (apis.GetMediaItemTake_Track(take) != targetTrack) continue;

            double pos = apis.GetMediaItemInfo_Value(item, "D_POSITION");
            double len = apis.GetMediaItemInfo_Value(item, "D_LENGTH");
            if (len <= 0.0) continue;

            // Empty when the take was never named or the API is missing, which the song
            // list handles with its own fallbacks rather than inventing a name here.
            char nameBuf[TAKE_NAME_BUF] = { 0 };
            if (apis.GetSetMediaItemTakeInfo_String)
                apis.GetSetMediaItemTakeInfo_String(take, "P_NAME", nameBuf, false);

            spans.push_back({ apis.TimeMap2_timeToQN(project, pos),
                              apis.TimeMap2_timeToQN(project, pos + len),
                              juce::String(nameBuf) });
        }

        // The clips themselves, since where a chart starts and stops is decided by them and a
        // missing one moves a song boundary with no other trace.
        if (ClipReadLog::enabled())
        {
            juce::String summary = ClipReadLog::track(trackIndex) + ": "
                                 + juce::String((int)spans.size()) + " clips";
            if (!spans.empty())
                summary += " spanning " + juce::String(spans.front().startQN, 1)
                         + " .. " + juce::String(spans.back().endQN, 1) + " QN";

            if (ClipReadLog::changed(lastSpanReadSummary, summary))
                ClipReadLog::midi(summary);
        }
    }
    catch (...)
    {
    }

    std::sort(spans.begin(), spans.end(),
              [](const auto& a, const auto& b) { return a.startQN < b.startQN; });
    return spans;
}

void ReaperNoteFetcher::extractTextEventsFromTake(void* take, TrackTextEvents& outEvents)
{
    if (!take || !apis.MIDI_GetTextSysexEvt || !apis.MIDI_CountEvts || !apis.MIDI_GetProjQNFromPPQPos)
        return;

    int noteCount = 0, ccCount = 0, textsyxCount = 0;
    if (apis.MIDI_CountEvts(take, &noteCount, &ccCount, &textsyxCount) == 0 || textsyxCount == 0)
        return;

    for (int idx = 0; idx < textsyxCount; idx++)
    {
        bool selected = false, muted = false;
        double ppqpos = 0.0;
        int type = 0;
        char msg[1024] = {};
        int msgSize = sizeof(msg);

        if (!apis.MIDI_GetTextSysexEvt(take, idx, &selected, &muted, &ppqpos, &type, msg, &msgSize))
            continue;

        // type 1 = general text event (FF 01)
        if (type != 1)
            continue;

        double projectQN = apis.MIDI_GetProjQNFromPPQPos(take, ppqpos);

        ChartTextEvent evt;
        evt.position = PPQ(projectQN);
        evt.text = juce::String(msg, (size_t)msgSize);
        outEvents.push_back(evt);
    }
}

void ReaperNoteFetcher::extractNotesFromTake(void* take,
                                            std::vector<ReaperMidiProvider::ReaperMidiNote>& outNotes,
                                            double startPPQ,
                                            double endPPQ)
{
    if (!take || !apis.MIDI_GetNote || !apis.MIDI_GetProjQNFromPPQPos)
        return;

    int noteCount = 0, ccCount = 0, sysexCount = 0;
    if (!apis.MIDI_CountEvts || apis.MIDI_CountEvts(take, &noteCount, &ccCount, &sysexCount) == 0)
        return;

    for (int noteIdx = 0; noteIdx < noteCount; noteIdx++)
    {
        bool selected = false, muted = false;
        double noteStartPPQ = 0.0, noteEndPPQ = 0.0;
        int channel = 0, pitch = 0, velocity = 0;

        if (!apis.MIDI_GetNote(take, noteIdx, &selected, &muted, &noteStartPPQ, &noteEndPPQ, &channel, &pitch, &velocity))
            continue;

        // Convert to project QN
        double projectStartQN = apis.MIDI_GetProjQNFromPPQPos(take, noteStartPPQ);
        double projectEndQN = apis.MIDI_GetProjQNFromPPQPos(take, noteEndPPQ);

        // Filter by range if needed
        if (projectEndQN < startPPQ || projectStartQN > endPPQ)
            continue;

        ReaperMidiProvider::ReaperMidiNote note;
        note.startPPQ = projectStartQN;
        note.endPPQ = projectEndQN;
        note.channel = channel;
        note.pitch = pitch;
        note.velocity = velocity;
        note.selected = selected;
        note.muted = muted;

        outNotes.push_back(note);
    }
}
