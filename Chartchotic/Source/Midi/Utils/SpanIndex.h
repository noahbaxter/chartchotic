#pragma once

#include <algorithm>
#include <vector>

// Half-open [start, end) spans, sorted and merged once so a lookup is a binary search. Modifier
// markers (toms, hat pedal) are asked about once per note, and a linear scan per note is
// quadratic on a full album.
class SpanIndex
{
public:
    void add(double start, double end)
    {
        if (end > start) spans.push_back({ start, end });
    }

    // Call once after the last add, before any covers.
    void build()
    {
        std::sort(spans.begin(), spans.end(), [](const Span& a, const Span& b) { return a.start < b.start; });
        std::vector<Span> merged;
        for (const auto& s : spans)
        {
            if (!merged.empty() && s.start <= merged.back().end)
                merged.back().end = std::max(merged.back().end, s.end);
            else
                merged.push_back(s);
        }
        spans = std::move(merged);
    }

    bool covers(double qn) const
    {
        auto it = std::upper_bound(spans.begin(), spans.end(), qn,
                                   [](double v, const Span& s) { return v < s.start; });
        return it != spans.begin() && qn < std::prev(it)->end;
    }

    bool empty() const { return spans.empty(); }

private:
    struct Span { double start, end; };
    std::vector<Span> spans;
};
