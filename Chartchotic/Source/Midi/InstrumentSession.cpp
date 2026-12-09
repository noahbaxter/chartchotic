#include "InstrumentSession.h"
#include "Utils/InstrumentMapper.h"

#include <algorithm>

const std::vector<MidiCache::CachedNote> InstrumentSession::emptyNotes;
const TrackTextEvents InstrumentSession::emptyTextEvents;
const DiscoFlipState InstrumentSession::emptyDiscoFlip;
const StarPowerState InstrumentSession::emptyStarPower;
const StrictHatPedalState InstrumentSession::emptyStrictHatPedal;

InstrumentSession::InstrumentSession(std::unique_ptr<TrackDiscovery> disc,
                                     std::unique_ptr<TrackNoteProvider> prov)
    : discovery(std::move(disc)), provider(std::move(prov))
{
}

void InstrumentSession::discover()
{
    tracks = discovery->discoverTracks();
    fetchAllTrackData();
}

// Every track again after the set of them changed. The song-wide data is reset first: it is only
// rebuilt by fetching a track, so with the EVENTS track gone, or no tracks at all, the strip kept
// drawing sections, songs and clip edges from tracks that no longer exist.
void InstrumentSession::fetchAllTrackData()
{
    fitTrackData();
    songSections = {};
    songs = {};
    clipSpans.clear();

    for (int i = 0; i < (int)tracks.size(); ++i)
        fetchTrackData(i);
}

bool InstrumentSession::pollForChanges()
{
    // Re-run discovery to detect added/removed/renamed tracks
    auto freshTracks = discovery->discoverTracks();
    bool structureChanged = freshTracks.size() != tracks.size();
    if (!structureChanged)
    {
        for (int i = 0; i < (int)tracks.size(); ++i)
        {
            if (freshTracks[i].part != tracks[i].part
                || freshTracks[i].sourceTrackIndex != tracks[i].sourceTrackIndex)
            {
                structureChanged = true;
                break;
            }
        }
    }

    if (structureChanged)
    {
        tracks = std::move(freshTracks);
        fetchAllTrackData();
        return true;
    }

    // No structural change — just check for note edits on existing tracks
    bool anyChanged = false;
    for (int i = 0; i < (int)tracks.size(); ++i)
    {
        std::string currentHash = provider->getTrackHash(tracks[i]);
        if (currentHash != trackData[i].lastHash)
        {
            fetchTrackData(i);
            anyChanged = true;
        }
    }
    return anyChanged;
}

const std::vector<MidiCache::CachedNote>& InstrumentSession::getNotes(int trackIdx) const
{
    if (!isLive(trackIdx))
        return emptyNotes;
    return trackData[trackIdx].notes;
}

const TrackTextEvents& InstrumentSession::getTextEvents(int trackIdx) const
{
    if (!isLive(trackIdx))
        return emptyTextEvents;
    return trackData[trackIdx].textEvents;
}

const DiscoFlipState& InstrumentSession::getDiscoFlipState(int trackIdx) const
{
    if (!isLive(trackIdx))
        return emptyDiscoFlip;
    return trackData[trackIdx].discoFlipState;
}

const StarPowerState& InstrumentSession::getStarPowerState(int trackIdx) const
{
    if (!isLive(trackIdx))
        return emptyStarPower;
    return trackData[trackIdx].starPowerState;
}

const StrictHatPedalState& InstrumentSession::getStrictHatPedalState(int trackIdx) const
{
    if (!isLive(trackIdx))
        return emptyStrictHatPedal;
    return trackData[trackIdx].strictHatPedalState;
}

void InstrumentSession::setDiscovery(std::unique_ptr<TrackDiscovery> newDiscovery)
{
    discovery = std::move(newDiscovery);
}

// Clips overlap across tracks — guitar, drums and EVENTS all cover the same song — so the
// union is what matters: one span per chart on the timeline, whatever it is made of.
void InstrumentSession::rebuildClipSpans()
{
    std::vector<ClipSpan> all;
    for (int i = 0; i < (int)tracks.size(); ++i)
        all.insert(all.end(), trackData[(size_t)i].clipSpans.begin(), trackData[(size_t)i].clipSpans.end());

    std::sort(all.begin(), all.end(),
              [](const ClipSpan& a, const ClipSpan& b) { return a.startQN < b.startQN; });

    clipSpans.clear();
    for (const auto& span : all)
    {
        if (!clipSpans.empty() && span.startQN <= clipSpans.back().endQN)
            clipSpans.back().endQN = std::max(clipSpans.back().endQN, span.endQN);
        else
            clipSpans.push_back(span);
    }
}

// Room for every live track, growing only at the end. A track gone empties its entry in place,
// so a pointer still held to it reads no notes rather than freed memory.
void InstrumentSession::fitTrackData()
{
    while (trackData.size() < tracks.size()) trackData.emplace_back();
    for (size_t i = tracks.size(); i < trackData.size(); ++i) trackData[i] = TrackData{};
}

void InstrumentSession::fetchTrackData(int idx)
{
    auto& td = trackData[idx];
    td.notes = provider->fetchNotes(tracks[idx]);
    td.textEvents = provider->fetchTextEvents(tracks[idx]);
    td.clipSpans = provider->fetchClipSpans(tracks[idx]);
    td.discoFlipState.buildFromTextEvents(td.textEvents);
    td.strictHatPedalState.buildFromTextEvents(td.textEvents);
    td.starPowerState.buildFromNotes(td.notes, InstrumentMapper::starPowerPitch(tracks[idx].part));
    td.lastHash = provider->getTrackHash(tracks[idx]);

    // Song-scoped, so it lives on the session rather than the track it happens to come from.
    // The song list is built from this track's own spans rather than the merged ones: the
    // merge is what would collapse an album item and the per-song items inside it into one.
    if (tracks[idx].part == Part::EVENTS)
    {
        songSections.buildFromTextEvents(td.textEvents);
        songs.buildFromSpans(td.clipSpans);
    }

    rebuildClipSpans();
    ++revision;
}

void InstrumentSession::invalidateTrack(int trackIdx)
{
    if (!isLive(trackIdx))
        return;
    fetchTrackData(trackIdx);
}

void InstrumentSession::invalidatePart(Part part)
{
    for (int i = 0; i < (int)tracks.size(); ++i)
        if (tracks[(size_t)i].part == part)
        {
            fetchTrackData(i);
            return;
        }
}
