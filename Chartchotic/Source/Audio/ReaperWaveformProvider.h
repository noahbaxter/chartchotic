/*
    ==============================================================================

        ReaperWaveformProvider.h
        Author: Noah Baxter

        Builds a track's peak cache from a REAPER audio accessor, a slice at a
        time, and rebuilds it when the audio underneath moves.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <vector>
#include "WaveformPeaks.h"
#include "WaveformBands.h"
#include "../UI/ControlConstants.h"
#include "../Visual/Geometry/PositionConstants.h"
#include "../Midi/Providers/REAPER/ReaperApiHelpers.h"
#include "../DebugTools/ClipReadLog.h"

/*
    Accessors are main thread only: create, sample and destroy all have to happen on the
    message thread. So the build runs there too, in slices with a time budget, rather than on
    a worker that would be illegal or a single pass that would stall a frame. What crosses to
    the renderer is the finished cache, never the accessor.

    The renderer never asks this class for samples. It reads Peaks, which is already built.
*/
class ReaperWaveformProvider
{
public:
    ~ReaperWaveformProvider() { releaseAccessor(); }

    void initialize(const ReaperAPIs* reaperApis) { apis = reaperApis; }

    /*
        Which tracks to read, summed into one waveform. Empty is "nothing to read", which is
        what a project with no audio in it looks like and is not an error.

        Several tracks give ONE shape, not several drawn over each other: overlapping waveforms
        about a shared centre line are mush, and stacking them is the only version of this with
        a per-frame cost. Summed, the render draws exactly what it drew for one track.

        A new set drops the accessors and the cache with them; there is nothing in either worth
        keeping when the audio they describe is different audio.
    */
    void setSources(std::vector<int> sourceTrackIndices)
    {
        if (sourceTrackIndices == sources) return;

        ClipReadLog::audio("sources changed from " + describe(sources)
                           + " to " + describe(sourceTrackIndices));

        sources = std::move(sourceTrackIndices);
        loggedFailure = Failure::None;
        releaseAccessor();
    }

    const std::vector<int>& getSources() const { return sources; }

    static juce::String describe(const std::vector<int>& set)
    {
        if (set.empty()) return "nothing";

        juce::String out;
        for (size_t i = 0; i < set.size(); ++i)
            out << (i > 0 ? " + " : "") << ClipReadLog::track(set[i]);
        return out;
    }

    // One frame's worth of building, bounded by budgetMs. Main thread only. Cheap and early-out
    // when the cache is already complete, so it is safe to call every frame.
    void tick(double budgetMs);

    // Where the playhead is, in project seconds. The build reads outward from here.
    void setFocusTime(double seconds) { focusTime = seconds; }

    const Waveform::Peaks& getPeaks() const { return peaks; }

    // Everything this provider is holding, which during a refresh is TWO caches: the one still
    // being drawn and the one being filled to replace it. A pool budgeting by the published
    // cache alone would miss the moment of peak use, which is exactly the moment that matters.
    size_t approxBytes() const { return peaks.approxBytes() + staging.approxBytes(); }

    // Whether the cache covers the whole source yet. The renderer draws what exists either
    // way; this is for the debug readout.
    bool isComplete() const { return complete; }

private:
    // How much audio one read asks for. Small on purpose: the budget is only checked between
    // chunks, so a chunk is the longest the build can overrun by, and reading the master means
    // REAPER rendering that much of the mix on the message thread.
    static constexpr double CHUNK_SECONDS = 0.25;

    /*
        Read order. Front to back made a source change late in a song a wait of several seconds
        for audio nobody was looking at, so each chunk is the first unread one from a little
        behind the playhead onwards, then wrapping round to the start. Asked again for every
        chunk, so a seek mid-build turns the build to follow it.

        The stretch behind covers the bottom of the board and a short step back; the board shows
        what is ahead, so that is where nearly all of the reading goes first.
    */
    static constexpr double FOCUS_BEHIND_SECONDS = 2.0;

    // How much audio to run through the band filters, and throw away, before a chunk that does
    // not follow on from the last one read. Starting them cold puts a false spike at the top of
    // every such chunk; this is several times the slowest filter's settling time.
    static constexpr double FILTER_WARMUP_SECONDS = 0.1;

    // How often to ask whether the audio moved. Every frame would be a needless API call for
    // an answer that changes when someone edits, not when someone looks.
    static constexpr double CHANGE_POLL_MS = 250.0;

    // How often to retry a set that would not open, on the same reasoning as the change poll.
    static constexpr double OPEN_RETRY_MS = CHANGE_POLL_MS;

public:
    /*
        The cache holds a window round the playhead, not the whole source, so a session of any
        length costs the same. Every size here follows from the longest zoom and highway length
        the controls allow: change those and the window, its memory and the pool's cap follow.

        The view reaches the board's far end ahead and HIGHWAY_POS_START of a window behind,
        plus the renderer's warm-up before the first row. The margins are how far the playhead
        can travel before the window moves; forward gets more because playback goes forward.
    */
    static constexpr double LONGEST_VIEW_SECONDS = longestNoteSpeedWindowSeconds();
    static constexpr double VIEW_AHEAD_SECONDS =
        LONGEST_VIEW_SECONDS * std::max((double)FAR_FADE_MAX,
                                        (double)PositionConstants::HIGHWAY_POS_END);
    static constexpr double RENDER_WARMUP_SECONDS = 2.0;
    static constexpr double VIEW_BEHIND_SECONDS =
        LONGEST_VIEW_SECONDS * -(double)PositionConstants::HIGHWAY_POS_START + RENDER_WARMUP_SECONDS;
    static constexpr double WINDOW_MARGIN_BEHIND_SECONDS = 20.0;
    static constexpr double WINDOW_MARGIN_AHEAD_SECONDS  = 120.0;
    static constexpr double WINDOW_BEHIND_SECONDS = VIEW_BEHIND_SECONDS + WINDOW_MARGIN_BEHIND_SECONDS;
    static constexpr double WINDOW_SECONDS = WINDOW_BEHIND_SECONDS + VIEW_AHEAD_SECONDS
                                           + WINDOW_MARGIN_AHEAD_SECONDS + CHUNK_SECONDS;
    static constexpr size_t WINDOW_BYTES =
        (size_t)(WINDOW_SECONDS + 1.0) * Waveform::BYTES_PER_SECOND;

private:

    void* resolveTrack(int sourceTrackIndex) const;
    bool  ensureAccessor();
    void  releaseAccessor();
    void  restartBuild();
    void  pollForChanges();
    // Reads one chunk and reduces it into the cache. False when there is nothing left to read.
    bool  buildChunk();
    // The chunk to read next, by the order above. -1 when every chunk has been read.
    int   nextChunk() const;
    // Sums every source's audio over a span into mix, through scratch. 1 if any of it held
    // audio, 0 if all silent, -1 if an accessor refused.
    int   readSummed(double from, int frames, std::vector<double>& scratch, std::vector<double>& mix);
    // Settles the band filters on the audio just before `chunkStart`.
    bool  warmFilters(double chunkStart);
    // The window for the current focus, on the chunk grid from the source's start.
    void  placeWindow(double& from, double& to) const;
    bool  windowCoversView() const;
    // Moves the window to the focus, keeping every chunk the old and new windows share.
    void  moveWindow();
    void  publishIfRefreshed();

    const ReaperAPIs* apis = nullptr;

    // Empty until someone names a track, which is also what "this project has no audio" looks
    // like. Either way there is nothing to open. One accessor per source, in the same order.
    std::vector<int>   sources;
    std::vector<void*> accessors;
    // The front of a set that has not fully opened yet, kept across retries, with the track each
    // opened on so a reorder in the meantime is caught.
    std::vector<void*> pendingAccessors;
    std::vector<void*> pendingTracks;
    bool   openAttempted     = false;
    double lastOpenAttemptMs = 0.0;

    /*
        The published cache, and the one being filled when a rebuild is refreshing a cache that
        already exists.

        A rebuild used to reset the published cache and refill it, so any change at all blanked
        the waveform and it crawled back up the board over the next second. Nothing about the
        audio was unknown during that second; the data was thrown away and re-read.

        So a refresh fills staging and swaps only when it is whole. The FIRST build for a source
        still fills the published cache directly, because filling in from the bottom is the
        right thing to show when there is genuinely nothing yet.

        getPeaks() hands out a reference to the member, which the swap does not invalidate: the
        object stays, its contents change. Both live on the message thread, so a frame cannot
        read a half-swapped cache.
    */
    Waveform::Peaks peaks;
    Waveform::Peaks staging;
    bool refreshing = false;

    Waveform::Peaks& target() { return refreshing ? staging : peaks; }

    // The source's whole extent, and the window of it the cache holds.
    double sourceStart = 0.0;
    double sourceEnd   = 0.0;
    double startTime = 0.0;
    double endTime   = 0.0;
    bool   complete  = false;
    double lastPollMs = 0.0;
    double focusTime  = 0.0;

    // Which chunks of the span have been read, how many are left, and the last one read, so a
    // chunk that follows on from it can skip the filter warm-up.
    std::vector<bool> chunkRead;
    int chunksLeft = 0;
    // Nothing read yet. Not -1, which chunk 0 would count as following on from.
    static constexpr int NO_CHUNK_READ = -2;
    int lastChunk  = NO_CHUNK_READ;

    // Reused across chunks: interleaved doubles, sized once for a full chunk. sampleBuffer
    // takes one source's read; mixBuffer accumulates them.
    //
    // Summed as SAMPLES, before the reduction to buckets, which is the only correct place for
    // it: max(a) + max(b) is not max(a + b), so adding finished caches together would overstate
    // every transient, and transients are the whole content of this view.
    std::vector<double> sampleBuffer;
    std::vector<double> mixBuffer;
    std::vector<double> warmBuffer;   // the warm-up's own pair, sized for its shorter read
    std::vector<double> warmMix;

    // Runs through the whole build, so its filters carry over from one chunk to the next.
    Waveform::BandSplitter bandSplitter;

    // Diagnostics, read by ClipReadLog. The counters separate "read nothing" from "read
    // silence", which look the same on the highway and have different causes.
    float loudest       = 0.0f;
    int   silentChunks  = 0;
    int   audibleChunks = 0;

    // How long the whole build took and how much of that was spent inside REAPER actually
    // reading audio, so the cost of filling a source is a number rather than a guess.
    double buildStartMs    = 0.0;
    double buildAccessorMs = 0.0;

    // Which failure has already been reported, so a source that cannot open says so once
    // rather than every frame for as long as the layer is on.
    enum class Failure { None, NoApi, NoTrack, NoAccessor };
    Failure loggedFailure = Failure::None;
};
