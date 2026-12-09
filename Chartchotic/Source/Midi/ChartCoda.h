#pragma once

#include "SongSections.h"
#include "SongList.h"
#include <optional>

// A [coda] turns fills into BREs only to the end of its own chart: charts share one EVENTS
// timeline. With no charts known the project is one chart; a gap between charts has no coda.
namespace ChartCoda
{
    // Finite because PPQ rounds to ticks, and rounding infinity is undefined.
    inline constexpr double PROJECT_END_QN = 1.0e9;

    struct Span
    {
        double startQN = 0.0;
        double endQN = PROJECT_END_QN;
    };

    // The chart `qn` sits in, or nullopt in a gap. Half open, like the songs.
    inline std::optional<Span> chartAt(const SongList& songs, double qn)
    {
        if (songs.size() == 0) return Span {};

        for (const auto& song : songs.getSongs())
            if (qn >= song.startQN && qn < song.endQN) return Span { song.startQN, song.endQN };

        return std::nullopt;
    }

    inline std::optional<double> codaAt(const SongSections& sections, const SongList& songs, double qn)
    {
        if (!sections.hasCoda()) return std::nullopt;

        const auto chart = chartAt(songs, qn);
        if (!chart) return std::nullopt;

        const PPQ end(chart->endQN);
        const PPQ coda = sections.codaBetween(PPQ(chart->startQN), end);
        if (coda >= end) return std::nullopt;
        return coda.toDouble();
    }
}
