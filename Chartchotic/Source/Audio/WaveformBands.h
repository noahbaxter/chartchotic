/*
    ==============================================================================

        WaveformBands.h
        Author: Noah Baxter

        Takes the build's mono signal and reports its peak per bucket, whole and
        split into kick, snare and cymbal bands for the waveform's focus view.

    ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include "WaveformPeaks.h"

namespace Waveform
{
    /*
        Tuned to tell a kick from a snare, which is what the focus view is for. Scored against a
        drum chart on a full mix, the snare band fired 1.8x harder on snares than on kicks, where
        a generic 200Hz to 2.5kHz mid managed 1.1x: that wider band was mostly the kick's beater
        click and the guitars. The cymbal band starts high, past the guitars' fizz, so what is
        left is cymbals and hats.
    */
    inline constexpr double KICK_TOP_HZ    = 100.0;
    inline constexpr double SNARE_LOW_HZ   = 150.0;
    inline constexpr double SNARE_TOP_HZ   = 400.0;
    inline constexpr double CYMBAL_LOW_HZ  = 6000.0;
    // Second-order sections cascaded per band edge: each adds 12dB an octave to the slope.
    inline constexpr size_t SECTIONS_PER_EDGE = 2;

    /*
        Two cascaded second-order sections per edge, so a band falls off at 24dB an octave. One
        section leaves enough of the neighbouring drum in each band to blur the distinction.

        Stateful across calls: a build feeds it chunk after chunk, and resetting between chunks
        would put a click at every chunk boundary.
    */
    class BandSplitter
    {
    public:
        void reset()
        {
            const double sr = READ_SAMPLE_RATE;
            for (auto& f : kick)      f.setCoefficients(juce::IIRCoefficients::makeLowPass(sr, KICK_TOP_HZ));
            for (auto& f : snareHigh) f.setCoefficients(juce::IIRCoefficients::makeHighPass(sr, SNARE_LOW_HZ));
            for (auto& f : snareLow)  f.setCoefficients(juce::IIRCoefficients::makeLowPass(sr, SNARE_TOP_HZ));
            for (auto& f : cymbal)    f.setCoefficients(juce::IIRCoefficients::makeHighPass(sr, CYMBAL_LOW_HZ));
            for (auto* set : { &kick, &snareHigh, &snareLow, &cymbal })
                for (auto& f : *set) f.reset();
        }

        // One sample in, folded into the running bucket's peaks.
        void push(float v)
        {
            const float l = run(kick, v);
            const float m = run(snareLow, run(snareHigh, v));
            const float h = run(cymbal, v);
            bucket.full = juce::jmax(bucket.full, std::abs(v));
            bucket.low  = juce::jmax(bucket.low,  std::abs(l));
            bucket.mid  = juce::jmax(bucket.mid,  std::abs(m));
            bucket.high = juce::jmax(bucket.high, std::abs(h));
        }

        // The bucket's peaks, and a fresh one started.
        Bands take()
        {
            const Bands done = bucket;
            bucket = {};
            return done;
        }

    private:
        using Sections = std::array<juce::IIRFilter, SECTIONS_PER_EDGE>;

        static float run(Sections& s, float v)
        {
            for (auto& f : s) v = f.processSingleSampleRaw(v);
            return v;
        }

        Sections kick, snareHigh, snareLow, cymbal;
        Bands bucket;
    };
}
