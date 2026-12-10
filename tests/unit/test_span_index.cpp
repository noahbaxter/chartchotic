#include "test_helpers.h"
#include "Midi/Utils/SpanIndex.h"

TEST_CASE("SpanIndex - spans are half open", "[spans]")
{
    SpanIndex spans;
    spans.add(2.0, 4.0);
    spans.build();

    CHECK_FALSE(spans.covers(1.999));
    CHECK(spans.covers(2.0));
    CHECK(spans.covers(3.999));
    CHECK_FALSE(spans.covers(4.0));
}

TEST_CASE("SpanIndex - unsorted and overlapping spans answer like a linear scan", "[spans]")
{
    const std::vector<std::pair<double, double>> raw = {
        { 10.0, 12.0 }, { 1.0, 3.0 }, { 2.0, 5.0 }, { 20.0, 20.0 }, { 11.0, 11.5 }, { 5.0, 6.0 },
    };
    SpanIndex spans;
    for (const auto& [s, e] : raw) spans.add(s, e);
    spans.build();

    for (double qn = 0.0; qn <= 22.0; qn += 0.25)
    {
        bool linear = false;
        for (const auto& [s, e] : raw)
            if (qn >= s && qn < e) linear = true;
        INFO("qn " << qn);
        CHECK(spans.covers(qn) == linear);
    }
}

TEST_CASE("SpanIndex - empty covers nothing", "[spans]")
{
    SpanIndex spans;
    spans.build();
    CHECK_FALSE(spans.covers(0.0));
    CHECK(spans.empty());
}
