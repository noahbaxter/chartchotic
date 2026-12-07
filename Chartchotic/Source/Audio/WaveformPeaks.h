/*
    ==============================================================================

        WaveformPeaks.h
        Author: Noah Baxter

        A track's audio reduced to min/max buckets on a fixed time grid, and the
        span query the renderer reads it through.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <vector>
#include <cmath>

namespace Waveform
{
    // How many min/max buckets one second of audio reduces to. THIS is the ceiling on detail,
    // not the row count: drawing more rows than there are buckets in view just draws the same
    // bucket twice. At 1000 a bucket is 1ms, so a two-second window holds 2000 of them and the
    // renderer runs out of rows before the cache runs out of answers, which is the right way
    // round. 400 was tried first and the attacks stayed blunt no matter how high Detail went.
    //
    // The cost is BYTES_PER_SECOND, about 39KB per second of audio.
    inline constexpr int PEAKS_PER_SECOND = 1000;

    inline constexpr double SECONDS_PER_PEAK = 1.0 / (double)PEAKS_PER_SECOND;

    // Stereo splits left and right; anything wider folds down to two. Mono draws its one
    // channel mirrored, so both sides still read as a waveform.
    inline constexpr int MAX_CHANNELS = 2;

    // What the accessor is asked for. REAPER resamples to whatever rate it is handed, so a
    // lower one would cost less and lose exactly the transient peaks this view exists to show.
    // 48k over 44.1k for one reason: it divides into whole samples per bucket, and a fractional
    // bucket boundary is a drifting one.
    inline constexpr int READ_SAMPLE_RATE = 48000;
    inline constexpr int SAMPLES_PER_PEAK = READ_SAMPLE_RATE / PEAKS_PER_SECOND;
    static_assert(READ_SAMPLE_RATE % PEAKS_PER_SECOND == 0,
                  "a bucket has to be a whole number of samples or its edges drift");

    /*
        A bucket's extremes AND its energy, because the two answer different questions and a
        waveform needs both.

        Peak alone is what makes a fine-resolution waveform look stringy: the loudest sample in
        one millisecond has almost nothing to do with the loudest sample in the next, so the
        outline whips in and out and the shape reads as hair rather than as audio. Smoothing
        hides that by averaging the peaks, which also rounds off the transients you wanted.

        RMS is the honest fix. It says how much energy the bucket holds rather than how far its
        single worst sample reached, so it moves like the music does: steady through a held
        note, jumping at an attack. Drawn as the body with the peak as the outline, the shape
        has both a readable mass and its true extremes, which is how every audio editor draws
        one and why none of them need a smoothing control.
    */
    struct Peak
    {
        float min = 0.0f;
        float max = 0.0f;
        float rms = 0.0f;

        void merge(const Peak& other)
        {
            min = juce::jmin(min, other.min);
            max = juce::jmax(max, other.max);
            // Not correct across differing bucket counts, which is why a span's RMS is summed
            // properly in over() instead of folded pairwise through here.
            rms = juce::jmax(rms, other.rms);
        }

        float magnitude() const { return juce::jmax(std::abs(min), std::abs(max)); }
    };

    /*
        A bucket's peak of both channels summed to mono, whole and in the kick, snare and cymbal
        bands. 16 bytes a bucket.

        The whole-signal peak is what the white waveform draws, and it has to be the mono sum,
        not the louder of the two channels. On a limited master one channel or the other sits at
        the ceiling nearly every millisecond, so the louder-channel peak barely moves and the
        drawn hits flattened into blocks. The two sides do not peak together, so their sum still
        rises and falls with the hits.
    */
    struct Bands
    {
        float full = 0.0f, low = 0.0f, mid = 0.0f, high = 0.0f;

        void merge(const Bands& other)
        {
            full = juce::jmax(full, other.full);
            low  = juce::jmax(low,  other.low);
            mid  = juce::jmax(mid,  other.mid);
            high = juce::jmax(high, other.high);
        }
    };

    // What one second of cache costs: a Peak per channel and a Bands per frame.
    inline constexpr size_t BYTES_PER_SECOND =
        (size_t)PEAKS_PER_SECOND * (MAX_CHANNELS * sizeof(Peak) + sizeof(Bands));

    /*
        The cache the renderer draws from. Built once per source and read every frame, so the
        read path is an index calculation and a bounded loop, never a fetch.

        Time is the project timeline, starting at the accessor's own start time: buckets are a
        fixed grid from there, so a bucket's index is arithmetic rather than a search.

        The span is a window round the playhead, longer than the furthest the board can show
        (see ReaperWaveformProvider). A ring over just the visible span was tried on 2026-09-22
        and reverted: moving backwards landed before it every frame and re-read it each time.
        The window moves only when the view nears its edge, and keeps what it already read.
    */
    class Peaks
    {
    public:
        // Start over for a new source. Channels above MAX_CHANNELS fold down to it; the
        // reader only ever draws two sides.
        void reset(int sourceChannels, double sourceStartTime)
        {
            channels = juce::jlimit(1, MAX_CHANNELS, sourceChannels);
            startTime = sourceStartTime;
            stereo = false;
            written = 0;
            buckets.clear();
            bands.clear();
        }

        /*
            The whole span laid out as silence, so frames can be written in any order. The build
            reads near the playhead first rather than from the top of the song, and a frame not
            read yet answers as silence, which draws as nothing rather than as a wrong shape.
        */
        void allocateSeconds(double seconds)
        {
            const size_t frames = (size_t)framesFor(seconds);
            buckets.assign(frames * (size_t)channels, Peak {});
            bands.assign(frames, Bands {});
        }

        // One frame at its own index, into a span laid out by allocateSeconds. Out of range is
        // ignored: the last chunk of a read can run past the end of the source.
        void writeFrame(int index, const Peak* perChannel, const Bands& frameBands)
        {
            if (index < 0 || index >= (int)bands.size()) return;

            bands[(size_t)index] = frameBands;
            noteStereo(perChannel);
            for (int c = 0; c < channels; ++c)
                buckets[(size_t)index * (size_t)channels + (size_t)c] = perChannel[c];
            ++written;
        }

        // Moves the span to [newStart, newStart + seconds), keeping every frame the old and new
        // spans share. newStart has to sit a whole number of frames from the old start.
        void rebase(double newStart, double seconds)
        {
            const long long frames = framesFor(seconds);
            const long long shift = std::llround((newStart - startTime) * PEAKS_PER_SECOND);
            const long long from = juce::jmax(0LL, shift);
            const long long to   = juce::jmin((long long)bands.size(), shift + frames);

            std::vector<Peak> movedBuckets((size_t)frames * (size_t)channels);
            std::vector<Bands> movedBands((size_t)frames);
            if (to > from)
            {
                std::copy(bands.begin() + from, bands.begin() + to, movedBands.begin() + (from - shift));
                std::copy(buckets.begin() + from * channels, buckets.begin() + to * channels,
                          movedBuckets.begin() + (from - shift) * channels);
            }
            else
            {
                written = 0;
            }

            buckets = std::move(movedBuckets);
            bands = std::move(movedBands);
            startTime = newStart;
        }

        // Whether any audio has been read in yet, as opposed to a span laid out and still silent.
        bool hasContent() const { return written > 0; }

        // One time slice, one Peak per channel, appended in channel order, plus the slice's
        // bands. Called by the builder as it walks the source; nothing else writes here.
        void appendFrame(const Peak* perChannel, const Bands& frameBands = {})
        {
            bands.push_back(frameBands);
            noteStereo(perChannel);
            for (int c = 0; c < channels; ++c)
                buckets.push_back(perChannel[c]);
            ++written;
        }

        int  channelCount() const { return channels; }

        // Whether the two channels ever differ. False for a mono source and for stereo that
        // happens to be identical on both. The drawing merges the channels either way, so this
        // is reported rather than acted on: it says what was read, which is worth knowing when
        // a source looks wrong.
        bool isStereo() const { return stereo; }

        bool isEmpty()    const { return buckets.empty(); }
        int  frameCount() const { return channels > 0 ? (int)(buckets.size() / (size_t)channels) : 0; }

        double firstTime() const { return startTime; }

        // Where the cache's span ends: the source's end once laid out by allocateSeconds, or how
        // far appendFrame has got. Frames inside it that are not read yet are silent.
        double builtUntil() const { return startTime + frameCount() * SECONDS_PER_PEAK; }

        // What this cache costs, for a pool that has to bound itself.
        size_t approxBytes() const
        {
            return buckets.capacity() * sizeof(Peak) + bands.capacity() * sizeof(Bands);
        }

        // Each band's peak across a span, the same clamping as over().
        Bands bandsOver(double spanStart, double spanEnd) const
        {
            Bands result;
            if (bands.empty()) return result;
            if (spanEnd < spanStart) std::swap(spanStart, spanEnd);

            const int last = (int)bands.size() - 1;
            const int firstBucket = juce::jmax(0, bucketFor(spanStart));
            const int lastBucket  = juce::jmin(last, bucketFor(spanEnd));

            for (int i = firstBucket; i <= lastBucket; ++i)
                result.merge(bands[(size_t)i]);
            return result;
        }

        // The extreme across a span of time, which is what a scanline covering many buckets
        // needs. A span shorter than one bucket still answers with the bucket it lands in, so
        // the near end of the highway never reads as gaps.
        Peak over(int channel, double spanStart, double spanEnd) const
        {
            Peak result;
            if (channels <= 0 || buckets.empty()) return result;
            if (channel < 0 || channel >= channels) return result;

            if (spanEnd < spanStart) std::swap(spanStart, spanEnd);

            const int last  = frameCount() - 1;
            int firstBucket = bucketFor(spanStart);
            int lastBucket  = bucketFor(spanEnd);

            // Wholly outside what has been built: nothing to say, and a flat Peak says it.
            if (lastBucket < 0 || firstBucket > last) return result;

            firstBucket = juce::jmax(0, firstBucket);
            lastBucket  = juce::jmin(last, lastBucket);

            // Extremes take the widest of the span; energy is averaged over it. Averaging the
            // squares rather than the RMS values is the difference between an honest answer
            // and one that drifts with how the span happened to be divided up.
            double sumSquares = 0.0;

            for (int i = firstBucket; i <= lastBucket; ++i)
            {
                const auto& bucket = buckets[(size_t)i * (size_t)channels + (size_t)channel];
                result.min = juce::jmin(result.min, bucket.min);
                result.max = juce::jmax(result.max, bucket.max);
                sumSquares += (double)bucket.rms * (double)bucket.rms;
            }

            const int count = lastBucket - firstBucket + 1;
            result.rms = count > 0 ? (float)std::sqrt(sumSquares / (double)count) : 0.0f;

            return result;
        }

    private:
        // A stereo file whose two channels are identical is mono content in a stereo wrapper,
        // and drawing it as a split waveform claims a width that is not there. Asked of the
        // samples rather than of the track's channel count, which only says how it is stored.
        void noteStereo(const Peak* perChannel)
        {
            if (channels > 1 && !stereo
                && (perChannel[0].min != perChannel[1].min || perChannel[0].max != perChannel[1].max))
                stereo = true;
        }

        // Rounded up, less a hair so a whole number of frames that floating point overshot by a
        // rounding error does not grow by one.
        static constexpr double FRAME_ROUNDING_EPSILON = 1e-6;
        static long long framesFor(double seconds)
        {
            return (long long)std::ceil(seconds * PEAKS_PER_SECOND - FRAME_ROUNDING_EPSILON);
        }

        // Floor rather than round: a bucket covers [t, t + SECONDS_PER_PEAK), so the time at
        // its start belongs to it. Can return out of range; over() clamps.
        int bucketFor(double time) const
        {
            return (int)std::floor((time - startTime) * PEAKS_PER_SECOND);
        }

        std::vector<Peak> buckets;   // frame-major, channels consecutive within a frame
        std::vector<Bands> bands;    // one per frame
        int    channels    = 0;
        double startTime   = 0.0;
        bool   stereo      = false;
        size_t written     = 0;
    };
}
