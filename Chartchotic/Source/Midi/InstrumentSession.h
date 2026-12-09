#pragma once

#include <JuceHeader.h>
#include <deque>
#include <memory>
#include <vector>
#include "Discovery/TrackDiscovery.h"
#include "Providers/TrackNoteProvider.h"
#include "DiscoFlipState.h"
#include "StarPowerState.h"
#include "StrictHatPedalState.h"
#include "SongSections.h"
#include "SongList.h"

class InstrumentSession
{
public:
    InstrumentSession(std::unique_ptr<TrackDiscovery> discovery,
                      std::unique_ptr<TrackNoteProvider> provider);

    // Run discovery and fetch notes/text for all discovered tracks
    void discover();

    // Hash-check each track, refetch if changed. Returns true if any changed.
    bool pollForChanges();

    const std::vector<InstrumentTrackInfo>& getTracks() const { return tracks; }

    const std::vector<MidiCache::CachedNote>& getNotes(int trackIdx) const;
    const TrackTextEvents& getTextEvents(int trackIdx) const;
    const DiscoFlipState& getDiscoFlipState(int trackIdx) const;
    const StarPowerState& getStarPowerState(int trackIdx) const;
    const StrictHatPedalState& getStrictHatPedalState(int trackIdx) const;

    const SongSections& getSongSections() const { return songSections; }

    // Every track's MIDI clips merged into song-scoped spans, in order. A gap here is a gap
    // on every track at once, ie the space between two charts sharing one timeline.
    const std::vector<ClipSpan>& getClipSpans() const { return clipSpans; }

    // The EVENTS track's own items, unmerged: one song each. Empty when the project has no
    // EVENTS track, which leaves the strip on Session with nothing to pick.
    const SongList& getSongs() const { return songs; }

    int getTrackCount() const { return (int)tracks.size(); }

    // Bumped whenever any track's data is refetched, so derived data can tell it is stale.
    int getRevision() const { return revision; }
    bool isEmpty() const { return tracks.empty(); }

    // Replace the discovery strategy (e.g. switching between Global and Local)
    void setDiscovery(std::unique_ptr<TrackDiscovery> newDiscovery);

    // Force a refetch of one track's notes/text (e.g. after authoring writes).
    // Does NOT re-run discovery — only refreshes data for an existing track index.
    void invalidateTrack(int trackIdx);

    // Refetch the first track carrying this part, if any.
    void invalidatePart(Part part);

private:
    struct TrackData {
        std::vector<MidiCache::CachedNote> notes;
        TrackTextEvents textEvents;
        DiscoFlipState discoFlipState;
        StarPowerState starPowerState;
        StrictHatPedalState strictHatPedalState;
        std::vector<ClipSpan> clipSpans;
        std::string lastHash;
    };

    void fetchTrackData(int idx);
    void rebuildClipSpans();
    void fitTrackData();
    void fetchAllTrackData();
    bool isLive(int trackIdx) const { return trackIdx >= 0 && trackIdx < (int)tracks.size(); }

    std::unique_ptr<TrackDiscovery> discovery;
    std::unique_ptr<TrackNoteProvider> provider;
    std::vector<InstrumentTrackInfo> tracks;
    // A deque that only grows, so nothing here ever moves: the strip keeps pointers to these
    // notes between frames, and a track added in REAPER used to reallocate them under it and
    // crash the next paint. Entries past the live tracks are emptied, never freed.
    std::deque<TrackData> trackData;
    SongSections songSections;
    SongList songs;
    std::vector<ClipSpan> clipSpans;
    int revision = 0;

    // Empty fallbacks for out-of-range access
    static const std::vector<MidiCache::CachedNote> emptyNotes;
    static const TrackTextEvents emptyTextEvents;
    static const DiscoFlipState emptyDiscoFlip;
    static const StarPowerState emptyStarPower;
    static const StrictHatPedalState emptyStrictHatPedal;
};
