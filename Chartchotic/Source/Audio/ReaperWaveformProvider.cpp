/*
  ==============================================================================

    ReaperWaveformProvider.cpp

  ==============================================================================
*/

#include "ReaperWaveformProvider.h"
#include "../DebugTools/Perf.h"
#include "../DebugTools/ClipReadLog.h"
#include <algorithm>
#include <cmath>

void* ReaperWaveformProvider::resolveTrack(int sourceTrackIndex) const
{
    if (apis == nullptr) return nullptr;

    // Negative is "no track to read", not an error: a project with no audio in it yet resolves
    // to nothing, and there is nothing to open until one arrives.
    if (sourceTrackIndex < 0) return nullptr;

    // Null project: REAPER reads that as the current one, which is how every other call in
    // this plugin asks for it.
    return apis->GetTrack != nullptr ? apis->GetTrack(nullptr, sourceTrackIndex) : nullptr;
}

bool ReaperWaveformProvider::ensureAccessor()
{
    if (!accessors.empty()) return true;
    if (sources.empty()) return false;

    // Each failure gets its own line. "No waveform" has four causes that look identical on
    // screen, and naming which one happened is the whole point of logging here.
    if (apis == nullptr || apis->CreateTrackAudioAccessor == nullptr)
    {
        if (ClipReadLog::changed(loggedFailure, Failure::NoApi))
            ClipReadLog::audio("CreateTrackAudioAccessor not resolved: no accessor API to call");
        return false;
    }

    // A track with no audio yet may get some, so a failed set is retried, but not every frame.
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (openAttempted && now - lastOpenAttemptMs < OPEN_RETRY_MS) return false;
    openAttempted = true;
    lastOpenAttemptMs = now;

    // All or nothing. A set that opened half its sources would draw a sum that is quietly
    // missing a stem, which looks like a mix rather than like a failure, so a set that cannot
    // open completely draws nothing and says which track refused. The sources that did open
    // are held for the retry rather than reopened each time.
    // Sources are track indices, so a reorder since the last attempt leaves a held accessor on
    // the wrong track: start the set over.
    for (size_t i = 0; i < pendingAccessors.size(); ++i)
        if (resolveTrack(sources[i]) != pendingTracks[i])
        {
            if (apis->DestroyAudioAccessor != nullptr)
                for (void* a : pendingAccessors)
                    apis->DestroyAudioAccessor(a);
            pendingAccessors.clear();
            pendingTracks.clear();
            break;
        }

    const size_t heldFromEarlier = pendingAccessors.size();
    for (size_t i = heldFromEarlier; i < sources.size(); ++i)
    {
        const int sourceTrackIndex = sources[i];
        void* track = resolveTrack(sourceTrackIndex);
        if (track == nullptr)
        {
            if (ClipReadLog::changed(loggedFailure, Failure::NoTrack))
                ClipReadLog::audio(ClipReadLog::track(sourceTrackIndex)
                                   + " did not resolve to a REAPER track");
            break;
        }

        void* opening = apis->CreateTrackAudioAccessor(track);
        if (opening == nullptr)
        {
            if (ClipReadLog::changed(loggedFailure, Failure::NoAccessor))
                ClipReadLog::audio("REAPER refused an accessor for "
                                   + ClipReadLog::track(sourceTrackIndex));
            break;
        }

        pendingAccessors.push_back(opening);
        pendingTracks.push_back(track);
    }

    if (pendingAccessors.size() != sources.size()) return false;

    // The held ones may have waited through edits, so bring them up to date before the read.
    if (apis->AudioAccessorValidateState != nullptr)
        for (size_t i = 0; i < heldFromEarlier; ++i)
            apis->AudioAccessorValidateState(pendingAccessors[i]);

    accessors = std::move(pendingAccessors);
    pendingAccessors.clear();
    pendingTracks.clear();
    loggedFailure = Failure::None;
    ClipReadLog::audio("accessors opened on " + describe(sources));

    restartBuild();
    return true;
}

void ReaperWaveformProvider::releaseAccessor()
{
    if (apis != nullptr && apis->DestroyAudioAccessor != nullptr)
    {
        for (void* a : accessors)
            apis->DestroyAudioAccessor(a);
        for (void* a : pendingAccessors)
            apis->DestroyAudioAccessor(a);
    }

    accessors.clear();
    pendingAccessors.clear();
    pendingTracks.clear();
    openAttempted = false;
    complete = false;
    startTime  = 0.0;
    endTime    = 0.0;
    chunkRead.clear();
    chunksLeft = 0;
    lastChunk  = NO_CHUNK_READ;
    refreshing = false;
    staging.reset(0, 0.0);
    peaks.reset(0, 0.0);
}

void ReaperWaveformProvider::restartBuild()
{
    // The widest extent any source covers. A sum is only whole where every stem has been read,
    // so the span has to start at the earliest and run to the latest; taking one accessor's
    // extent would cut the sum off wherever that particular stem happened to stop.
    sourceStart = 0.0;
    double accessorEnd = 0.0;

    for (size_t i = 0; i < accessors.size(); ++i)
    {
        const double thisStart = apis->GetAudioAccessorStartTime != nullptr
                               ? apis->GetAudioAccessorStartTime(accessors[i]) : 0.0;
        const double thisEnd   = apis->GetAudioAccessorEndTime != nullptr
                               ? apis->GetAudioAccessorEndTime(accessors[i]) : 0.0;

        sourceStart = i == 0 ? thisStart : juce::jmin(sourceStart, thisStart);
        accessorEnd = juce::jmax(accessorEnd, thisEnd);
    }

    // The master carries the whole mix but owns no media items, so its accessor reports an
    // empty extent and the build would finish before reading a sample. The project's own
    // length is what there is to read; the accessor's extent still wins where it is longer,
    // since a stem can run past the last marker.
    const double projectEnd =
        apis->GetProjectLength != nullptr ? apis->GetProjectLength(nullptr) : 0.0;

    sourceEnd = juce::jmax(accessorEnd, projectEnd);
    placeWindow(startTime, endTime);

    complete      = endTime <= startTime;
    chunksLeft    = complete ? 0 : (int)std::llround((endTime - startTime) / CHUNK_SECONDS);
    chunkRead.assign((size_t)chunksLeft, false);
    lastChunk     = NO_CHUNK_READ;
    buildStartMs    = juce::Time::getMillisecondCounterHiRes();
    buildAccessorMs = 0.0;
    loudest       = 0.0f;
    silentChunks  = 0;
    audibleChunks = 0;

    // The accessor's extent and the project's length are logged separately because they
    // disagree in the case that matters: the master reports nothing of its own.
    ClipReadLog::audio("build start on " + describe(sources)
                       + " | accessor " + ClipReadLog::range(sourceStart, accessorEnd)
                       + " | project length " + ClipReadLog::secs(projectEnd)
                       + " | window " + ClipReadLog::range(startTime, endTime)
                       + (complete ? "  NOTHING TO READ" : ""));

    // A cache that already holds something is refreshed into staging and swapped when whole, so
    // the waveform on screen does not blank for the second it takes to re-read. With nothing to
    // show yet, the published cache is filled directly and the board fills in as it goes.
    refreshing = peaks.hasContent();

    // Always two channels: what the accessor is asked to deliver, not what the track holds.
    // Whether the source is really mono is answered by the samples, in Peaks::isStereo.
    target().reset(Waveform::MAX_CHANNELS, startTime);
    // Guarded: a negative span casts to a vast size_t and the allocation would take the process
    // with it.
    if (!complete)
        target().allocateSeconds(endTime - startTime);

    // The poll is a "has it changed since we read it" question, so it starts counting from the
    // read. Left at zero it fires on the first tick and restarts the build it just began.
    lastPollMs = juce::Time::getMillisecondCounterHiRes();

    const size_t chunkSamples = (size_t)(CHUNK_SECONDS * Waveform::READ_SAMPLE_RATE)
                              * (size_t)Waveform::MAX_CHANNELS;
    sampleBuffer.assign(chunkSamples, 0.0);
    mixBuffer.assign(chunkSamples, 0.0);
    const size_t warmSamples = (size_t)(FILTER_WARMUP_SECONDS * Waveform::READ_SAMPLE_RATE)
                             * (size_t)Waveform::MAX_CHANNELS;
    warmBuffer.assign(warmSamples, 0.0);
    warmMix.assign(warmSamples, 0.0);
    bandSplitter.reset();
}

void ReaperWaveformProvider::pollForChanges()
{
    if (apis->AudioAccessorStateChanged == nullptr) return;

    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastPollMs < CHANGE_POLL_MS) return;
    lastPollMs = now;

    // StateChanged only reports; ValidateState is what reloads the accessor. Split that way by
    // REAPER so a caller can decide whether the reload is worth it, and here it always is: the
    // cache describes audio that has moved.
    // Any one source moving invalidates the sum, so the question is asked of all of them and
    // the first yes is enough. Every accessor is still revalidated, because the rebuild reads
    // all of them and a stale one would be summed in as it was.
    const bool moved = std::any_of(accessors.begin(), accessors.end(),
                                   [this](void* a) { return apis->AudioAccessorStateChanged(a); });
    if (!moved) return;

    ClipReadLog::audio("audio under " + describe(sources) + " changed, rebuilding");

    if (apis->AudioAccessorValidateState != nullptr)
        for (void* a : accessors)
            apis->AudioAccessorValidateState(a);

    restartBuild();
}

void ReaperWaveformProvider::placeWindow(double& from, double& to) const
{
    // On the chunk grid from the source's start, so a moved window shares whole chunks with the
    // old one. The end is a whole chunk too: a chunk cut short by it would be marked read with
    // its tail missing, and stay that way once the window moves past it.
    const double first = std::floor((focusTime - WINDOW_BEHIND_SECONDS - sourceStart) / CHUNK_SECONDS);
    from = sourceStart + juce::jmax(0.0, first) * CHUNK_SECONDS;

    const double end = juce::jmin(sourceEnd, from + WINDOW_SECONDS);
    to = end <= from ? from : from + std::ceil((end - from) / CHUNK_SECONDS) * CHUNK_SECONDS;
}

bool ReaperWaveformProvider::windowCoversView() const
{
    const bool shortBehind = focusTime - VIEW_BEHIND_SECONDS < startTime && startTime > sourceStart;
    const bool shortAhead  = focusTime + VIEW_AHEAD_SECONDS > endTime && endTime < sourceEnd;
    return !shortBehind && !shortAhead;
}

void ReaperWaveformProvider::moveWindow()
{
    double from = 0.0, to = 0.0;
    placeWindow(from, to);
    if (to <= from || (from == startTime && to == endTime)) return;

    const int shift = (int)std::llround((from - startTime) / CHUNK_SECONDS);
    const int total = (int)std::llround((to - from) / CHUNK_SECONDS);

    std::vector<bool> moved((size_t)total, false);
    int left = total;
    for (int i = 0; i < total; ++i)
    {
        const int old = i + shift;
        if (old >= 0 && old < (int)chunkRead.size() && chunkRead[(size_t)old])
        {
            moved[(size_t)i] = true;
            --left;
        }
    }

    // A refresh in flight moves too; the published cache keeps what it shares with the new
    // window and shows the rest blank until the refresh swaps in.
    peaks.rebase(from, to - from);
    if (refreshing) staging.rebase(from, to - from);

    ClipReadLog::audio("window on " + describe(sources) + " moved to "
                       + ClipReadLog::range(from, to) + ", "
                       + juce::String(total - left) + " of " + juce::String(total)
                       + " chunks kept");

    startTime  = from;
    endTime    = to;
    chunkRead  = std::move(moved);
    chunksLeft = left;
    if (lastChunk != NO_CHUNK_READ) lastChunk -= shift;
    complete   = chunksLeft <= 0;
    if (!complete) buildStartMs = juce::Time::getMillisecondCounterHiRes();
    publishIfRefreshed();
}

// Swapped in whole, so nothing ever sees a half re-read cache.
void ReaperWaveformProvider::publishIfRefreshed()
{
    if (!complete || !refreshing) return;
    peaks = std::move(staging);
    staging.reset(0, 0.0);
    refreshing = false;
}

int ReaperWaveformProvider::nextChunk() const
{
    const int total = (int)chunkRead.size();
    if (chunksLeft <= 0 || total == 0) return -1;

    const int from = juce::jlimit(0, total - 1,
                                  (int)std::floor((focusTime - FOCUS_BEHIND_SECONDS - startTime)
                                                  / CHUNK_SECONDS));
    for (int i = from; i < total; ++i)
        if (!chunkRead[(size_t)i]) return i;
    for (int i = 0; i < from; ++i)
        if (!chunkRead[(size_t)i]) return i;
    return -1;
}

int ReaperWaveformProvider::readSummed(double from, int frames,
                                       std::vector<double>& scratch, std::vector<double>& mix)
{
    // Every source read into the same span, added together. Summing SAMPLES is the only correct
    // place to do it: max(a) + max(b) is not max(a + b), so adding reduced caches would
    // overstate every transient, and a transient is the whole content of this view.
    std::fill(mix.begin(), mix.end(), 0.0);
    bool silent = true;

    for (void* a : accessors)
    {
        // Timed separately from the reduction: this is the part a peak-file read would replace,
        // so knowing its share says what switching API would actually buy.
        const double readStart = juce::Time::getMillisecondCounterHiRes();
        const int result = apis->GetAudioAccessorSamples(a, Waveform::READ_SAMPLE_RATE,
                                                         Waveform::MAX_CHANNELS, from,
                                                         frames, scratch.data());
        buildAccessorMs += juce::Time::getMillisecondCounterHiRes() - readStart;

        if (result < 0) return -1;

        // 0 means no audio over this span, and the buffer is left UNTOUCHED rather than
        // cleared, so it still holds the previous source's samples. Adding it would double
        // that source into the mix, so a silent read contributes nothing and is skipped.
        if (result == 0) continue;

        silent = false;
        for (size_t s = 0; s < mix.size(); ++s)
            mix[s] += scratch[s];
    }
    return silent ? 0 : 1;
}

bool ReaperWaveformProvider::warmFilters(double chunkStart)
{
    bandSplitter.reset();

    const double from = juce::jmax(sourceStart, chunkStart - FILTER_WARMUP_SECONDS);
    const int frames = (int)std::round((chunkStart - from) * Waveform::READ_SAMPLE_RATE);
    if (frames <= 0) return true;

    if (readSummed(from, frames, warmBuffer, warmMix) < 0) return false;

    for (int f = 0; f < frames; ++f)
    {
        double mono = 0.0;
        for (int c = 0; c < Waveform::MAX_CHANNELS; ++c)
            mono += warmMix[(size_t)f * Waveform::MAX_CHANNELS + (size_t)c];
        bandSplitter.push((float)(mono / Waveform::MAX_CHANNELS));
    }
    bandSplitter.take();
    return true;
}

bool ReaperWaveformProvider::buildChunk()
{
    if (complete) return false;
    if (apis->GetAudioAccessorSamples == nullptr) { complete = true; return false; }

    const int chunk = nextChunk();
    if (chunk < 0) { complete = true; return false; }

    constexpr int framesPerChunk = (int)(CHUNK_SECONDS * Waveform::READ_SAMPLE_RATE);
    constexpr int bucketsPerChunk = framesPerChunk / Waveform::SAMPLES_PER_PEAK;
    const double chunkStart = startTime + chunk * CHUNK_SECONDS;

    // -1 is the accessor refusing. Stopping is the honest answer: retrying every frame would
    // spend the budget forever on a source that is not going to read.
    auto refused = [this, chunkStart]()
    {
        ClipReadLog::audio("accessor returned an error at " + ClipReadLog::secs(chunkStart)
                           + ", stopping the build");
        complete = true;
        return false;
    };

    // Picking up somewhere new rather than straight after the last chunk, so the band filters
    // are settled on the audio just before it first.
    if (chunk != lastChunk + 1 && !warmFilters(chunkStart)) return refused();

    const int read = readSummed(chunkStart, framesPerChunk, sampleBuffer, mixBuffer);
    if (read < 0) return refused();
    const bool silent = read == 0;
    if (silent) ++silentChunks;
    else        ++audibleChunks;

    // The last chunk runs past the end of the audio; writeFrame drops what falls outside.
    const int firstBucket = chunk * bucketsPerChunk;

    for (int b = 0; b < bucketsPerChunk; ++b)
    {
        Waveform::Peak frame[Waveform::MAX_CHANNELS];

        if (!silent)
        {
            for (int c = 0; c < Waveform::MAX_CHANNELS; ++c)
            {
                float lo = 0.0f, hi = 0.0f;
                double sumSquares = 0.0;
                const size_t base = (size_t)b * Waveform::SAMPLES_PER_PEAK;

                for (int s = 0; s < Waveform::SAMPLES_PER_PEAK; ++s)
                {
                    const float v = (float)mixBuffer[(base + (size_t)s)
                                                         * (size_t)Waveform::MAX_CHANNELS
                                                     + (size_t)c];
                    lo = juce::jmin(lo, v);
                    hi = juce::jmax(hi, v);
                    sumSquares += (double)v * (double)v;
                }

                frame[c] = { lo, hi,
                             (float)std::sqrt(sumSquares / (double)Waveform::SAMPLES_PER_PEAK) };
                loudest = juce::jmax(loudest, frame[c].magnitude());
            }
        }

        // Fed through a silent chunk too, as the zeros it is, so the filters ring down the way
        // the audio does rather than holding the last hit across the gap.
        const size_t base = (size_t)b * Waveform::SAMPLES_PER_PEAK;
        for (int s = 0; s < Waveform::SAMPLES_PER_PEAK; ++s)
        {
            const size_t at = (base + (size_t)s) * (size_t)Waveform::MAX_CHANNELS;
            double mono = 0.0;
            for (int c = 0; c < Waveform::MAX_CHANNELS; ++c)
                mono += mixBuffer[at + (size_t)c];
            bandSplitter.push((float)(mono / Waveform::MAX_CHANNELS));
        }

        target().writeFrame(firstBucket + b, frame, bandSplitter.take());
    }

    chunkRead[(size_t)chunk] = true;
    lastChunk = chunk;
    if (--chunksLeft <= 0) complete = true;
    publishIfRefreshed();

    // Said once each time the window goes from incomplete to covered, rather than once per
    // source: with a ring there is no single moment a source is "done", only a window that has
    // caught up with where the board is looking.
    // "Read nothing" and "read silence" are different faults with the same picture, so the
    // loudest sample found is reported either way. The timings say what a whole-source fill
    // costs and how much of it is REAPER reading rather than our own reduction to buckets.
    if (complete)
        ClipReadLog::audio("build done on " + describe(sources)
                           + " | " + juce::String(peaks.frameCount()) + " buckets covering "
                           + ClipReadLog::range(peaks.firstTime(), peaks.builtUntil())
                           + " | " + juce::String(audibleChunks) + " chunks with audio, "
                           + juce::String(silentChunks) + " silent"
                           + " | wall "
                           + juce::String((juce::Time::getMillisecondCounterHiRes()
                                           - buildStartMs) / 1000.0, 1) + "s"
                           + ", accessor " + juce::String(buildAccessorMs, 0) + "ms"
                           + " | loudest " + juce::String(loudest, 4)
                           + " | " + (peaks.isStereo() ? "stereo" : "mono")
                           + (loudest <= 0.0f ? "   READ ONLY SILENCE" : ""));

    return !complete;
}

void ReaperWaveformProvider::tick(double budgetMs)
{
    if (apis == nullptr) return;

    PERF_SCOPE("tick/waveform");

    if (!ensureAccessor()) return;

    pollForChanges();
    if (!windowCoversView()) moveWindow();
    if (complete) return;

    const double deadline = juce::Time::getMillisecondCounterHiRes() + budgetMs;
    while (buildChunk() && juce::Time::getMillisecondCounterHiRes() < deadline)
        ;
}
