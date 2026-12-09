#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <string>
#include "../Midi/Discovery/TrackDiscovery.h"
#include "../UI/ControlConstants.h"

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
        A song's span in the file's own ticks. Membership is decided on the
        rounded tick, not on raw QN: REAPER hands back region edges and the bar
        lines sitting on them a hair either side of each other, and a downbeat
        on a region edge has to land in exactly one export, as its first tick.
    */
    struct TickRange
    {
        double startQN = 0.0;
        double endQN = 0.0;
        int ticksPerQuarter = 960;

        long long tickOf(double qn) const { return std::llround((qn - startQN) * ticksPerQuarter); }
        long long endTick() const { return tickOf(endQN); }

        bool before(double qn) const { return tickOf(qn) < 0; }
        bool atOrAfterEnd(double qn) const { return tickOf(qn) >= endTick(); }
        bool contains(double qn) const { return !before(qn) && !atOrAfterEnd(qn); }
    };
}
