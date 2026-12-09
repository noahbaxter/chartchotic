#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include "../Midi/Discovery/TrackDiscovery.h"
#include "../UI/ControlConstants.h"
#include "../Utils/ChartTypes.h"

namespace ChartExportRules
{
    /**
        The spelling the chart format expects, or empty when the track is not
        an instrument part.

        A REAPER track called "PART ELITE DRUMS" has to be written as
        "PART ELITE_DRUMS" or nothing will load it. Parts we do not implement
        keep their REAPER name instead: several of them share one Part
        (REAL_GUITAR and REAL_GUITAR_22 are different tracks), so there is no
        single canonical spelling to map back to.

        EVENTS is in the part table for discovery, but it is a global track: its
        sections are positional, and carrying it as an instrument pins every
        earlier song's sections to the start of the export.
    */
    inline juce::String chartTrackName(const std::string& reaperName)
    {
        Part part;
        if (!matchTrackNameToPart(reaperName, part) || part == Part::EVENTS)
            return {};

        for (const auto& entry : getImplementedTrackNames())
            if (entry.part == part)
                return juce::String(entry.name);

        return juce::String(reaperName);
    }

    /**
        What REAPER's own MIDI export writes, and what the charts we ship are
        already at. 480 also works and is what click-midi normalises to, but
        measured against a shipped chart it cost a tick: one tempo marker
        landed a tick early and the shortest notes came out a tick long.
    */
    inline constexpr int kTicksPerQuarter = 960;

    // Any drum part, 4-lane or elite, going by the name it is written under.
    inline bool isDrumTrackName(const juce::String& trackName)
    {
        return trackName.containsIgnoreCase("DRUM");
    }

    /**
        A song's span in the file's own ticks. Membership is decided on the
        rounded tick, not on raw QN: REAPER hands back region edges and the bar
        lines sitting on them a hair either side of each other, and a downbeat
        on a region edge has to land in exactly one export, as its first tick.
        Whatever is written goes through tickFor, so the tick that decided
        membership is the tick in the file.
    */
    struct TickRange
    {
        double startQN = 0.0;
        double endQN = 0.0;
        int ticksPerQuarter = kTicksPerQuarter;

        long long tickOf(double qn) const { return std::llround((qn - startQN) * ticksPerQuarter); }
        long long tickFor(double qn) const { return std::max(0LL, tickOf(qn)); }
        long long endTick() const { return tickOf(endQN); }

        bool before(double qn) const { return tickOf(qn) < 0; }
        bool atOrAfterEnd(double qn) const { return tickOf(qn) >= endTick(); }
        bool contains(double qn) const { return !before(qn) && !atOrAfterEnd(qn); }
    };

    inline constexpr double kMicrosecondsPerMinute = 60000000.0;

    /**
        The tempo and time signature events of a range, in its own ticks. qnToSeconds is
        REAPER's beat clock (TimeMap2_QNToTime), passed in so this runs without REAPER.

        A marker's bpm is not what REAPER's beats play at. A time signature marker placed
        mid-measure makes REAPER count extra beats up to the next one, so the same bpm covers
        more beats than its seconds allow, and writing the field as is plays the chart slow and
        lands everything after it late. The beats over the seconds they take is always right.
    */
    inline juce::MidiMessageSequence tempoMap(const std::vector<TempoTimeSignatureEvent>& events,
                                              const TickRange& range,
                                              const std::function<double(double)>& qnToSeconds)
    {
        juce::MidiMessageSequence sequence;

        auto tempoOver = [&](double fromQN, double toQN, double markerBpm)
        {
            const double seconds = qnToSeconds(toQN) - qnToSeconds(fromQN);
            if (toQN <= fromQN || seconds <= 0.0) return markerBpm;
            return 60.0 * (toQN - fromQN) / seconds;
        };

        // A tempo that matches the one in force is not an event.
        int lastMicroseconds = -1;
        auto addTempo = [&](double tick, double fromQN, double toQN, double markerBpm)
        {
            const int microseconds = juce::roundToInt(
                kMicrosecondsPerMinute / juce::jmax(1.0, tempoOver(fromQN, toQN, markerBpm)));
            if (microseconds == lastMicroseconds) return;

            lastMicroseconds = microseconds;
            sequence.addEvent(juce::MidiMessage::tempoMetaEvent(microseconds), tick);
        };

        // Tick 0 is restated from whatever is in force below, so a marker counts as inside the
        // range only once it rounds past the first tick.
        std::vector<const TempoTimeSignatureEvent*> inRange;
        for (const auto& event : events)
            if (range.tickOf((double)event.ppqPosition) > 0 && !range.atOrAfterEnd((double)event.ppqPosition))
                inRange.push_back(&event);

        auto nextQN = [&](size_t index)
        {
            return index < inRange.size() ? (double)inRange[index]->ppqPosition : range.endQN;
        };

        // Whatever is in effect where the range starts has to be restated at tick 0. The marker
        // that set it usually sits far behind the range, and a chart whose tempo only arrives at
        // the first marker inside the range plays everything before that marker at the wrong
        // speed.
        const TempoTimeSignatureEvent defaults;
        double bpm = defaults.bpm;
        int numerator = defaults.timeSigNumerator, denominator = defaults.timeSigDenominator;
        for (const auto& event : events)
        {
            if (range.tickOf((double)event.ppqPosition) > 0) break;
            bpm = event.bpm;
            numerator = event.timeSigNumerator;
            denominator = event.timeSigDenominator;
        }

        sequence.addEvent(juce::MidiMessage::timeSignatureMetaEvent(numerator, denominator));
        addTempo(0.0, range.startQN, nextQN(0), bpm);

        for (size_t i = 0; i < inRange.size(); ++i)
        {
            const auto& event = *inRange[i];
            const double qn = (double)event.ppqPosition;
            const double tick = (double)range.tickOf(qn);

            // A marker that sets a time signature starts a measure where it sits, however far
            // into the last one that is: the signature says how long the measures after it are,
            // not that this one is whole. So every one is written, even repeating the signature
            // in force, and the cut-short measure before it comes out as REAPER draws it. A
            // parser counting bars from signature events restarts the count at each. Tempo-only
            // markers do not set one and are left out.
            if (event.timeSigReset)
            {
                numerator = event.timeSigNumerator;
                denominator = event.timeSigDenominator;
                sequence.addEvent(juce::MidiMessage::timeSignatureMetaEvent(numerator, denominator), tick);
            }

            addTempo(tick, qn, nextQN(i + 1), event.bpm);
        }

        return sequence;
    }
}
