#include "test_helpers.h"
#include "Export/ChartExportRules.h"

using ChartExportRules::TickRange;

TEST_CASE("Export rules - EVENTS is a global track, not an instrument", "[export]")
{
    // An instrument name sends a track down the path that carries the latest of every
    // distinct text event, which pinned each earlier song's sections to tick 0.
    CHECK(ChartExportRules::chartTrackName("EVENTS").isEmpty());
    CHECK(ChartExportRules::chartTrackName("events ").isEmpty());
    CHECK(ChartExportRules::chartTrackName("BEAT").isEmpty());

    CHECK(ChartExportRules::chartTrackName("PART DRUMS") == "PART DRUMS");
    CHECK(ChartExportRules::chartTrackName("PART ELITE DRUMS") == "PART ELITE_DRUMS");
}

TEST_CASE("Export rules - a note on a region edge lands in exactly one region", "[export]")
{
    // Back to back songs sharing the bar line at 412 QN. REAPER reports the edge and the
    // downbeat on it a hair apart, in either direction.
    const TickRange first  { 0.0,   412.0, 960 };
    const TickRange second { 412.0, 801.0, 960 };

    for (double jitter : { -1e-7, -1e-9, 0.0, 1e-9, 1e-7 })
    {
        const double downbeat = 412.0 + jitter;
        INFO("jitter " << jitter);
        CHECK_FALSE(first.contains(downbeat));
        CHECK(second.contains(downbeat));
        CHECK(second.tickOf(downbeat) == 0);
    }
}

TEST_CASE("Export rules - membership follows the written tick", "[export]")
{
    const TickRange r { 100.0, 104.0, 960 };

    CHECK(r.contains(100.0));
    CHECK(r.contains(103.999));                     // tick 3839, the last one inside
    CHECK_FALSE(r.contains(104.0));
    CHECK_FALSE(r.contains(104.0 - 1e-6));          // rounds onto the end tick
    CHECK(r.before(100.0 - 1.0 / 960.0));
    CHECK_FALSE(r.before(100.0 - 1e-6));            // rounds onto tick 0
    CHECK(r.endTick() == 3840);
}

// The writer decides membership with contains() and writes tickFor(), so the region decides
// both: a note on the start edge is tick 0, the last tick in is kept, the end is not.
TEST_CASE("Export rules - written ticks match membership at the region edges", "[export]")
{
    const double tick = 1.0 / ChartExportRules::kTicksPerQuarter;
    const TickRange r { 100.0, 104.0 };

    CHECK(r.ticksPerQuarter == ChartExportRules::kTicksPerQuarter);

    for (double jitter : { -1e-7, 0.0, 1e-7 })
    {
        INFO("jitter " << jitter);
        CHECK(r.contains(100.0 + jitter));
        CHECK(r.tickFor(100.0 + jitter) == 0);
        CHECK_FALSE(r.contains(104.0 + jitter));
    }

    CHECK(r.contains(104.0 - tick));
    CHECK(r.tickFor(104.0 - tick) == r.endTick() - 1);

    // Clamped: a note end or carried event before the range never writes a negative tick.
    CHECK(r.tickFor(100.0 - tick) == 0);
}
