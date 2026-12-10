#include "test_helpers.h"
#include "Export/ChartExportRules.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

// The conductor track an export writes, checked against a real album's tempo map: Lockslip's
// The Conversation, 2059 hand-placed markers that drift around 190 bpm and change between 8/8,
// 11/8, 12/8 and 15/8, eleven songs laid end to end as regions. The fixtures are the tempo
// envelope and regions copied out of lockslip-lp2.RPP and, for its cut-short bars, the earlier
// lockslip.RPP, nothing else.

namespace
{
    constexpr int kTicksPerQuarter = ChartExportRules::kTicksPerQuarter;

    // Under a tenth of a frame at 60 fps, and tighter than anyone hears. What it allows for is
    // tick rounding: a marker is written on the nearest of 960 ticks a beat.
    constexpr double kOnTimeSeconds = 0.001;

    struct Marker
    {
        double seconds = 0.0, bpm = 0.0, qn = 0.0;
        int numerator = 4, denominator = 4;
        bool setsSignature = false;
    };

    struct Region { juce::String name; double startSeconds = 0.0, endSeconds = 0.0; };

    struct Project
    {
        std::vector<Marker> markers;
        std::vector<Region> regions;

        // REAPER's beat clock over the markers: square tempo, so each step is a straight line.
        double qnToSeconds(double qn) const
        {
            auto it = std::upper_bound(markers.begin(), markers.end(), qn,
                                       [](double q, const Marker& m) { return q < m.qn; });
            const auto& m = it == markers.begin() ? markers.front() : *std::prev(it);
            return m.seconds + (qn - m.qn) * 60.0 / m.bpm;
        }

        double secondsToQN(double seconds) const
        {
            auto it = std::upper_bound(markers.begin(), markers.end(), seconds,
                                       [](double s, const Marker& m) { return s < m.seconds; });
            const auto& m = it == markers.begin() ? markers.front() : *std::prev(it);
            return m.qn + (seconds - m.seconds) * m.bpm / 60.0;
        }

        std::vector<TempoTimeSignatureEvent> events() const
        {
            std::vector<TempoTimeSignatureEvent> out;
            for (const auto& m : markers)
                out.emplace_back(PPQ(m.qn), m.bpm, m.numerator, m.denominator, m.setsSignature);
            return out;
        }
    };

    std::vector<std::string> words(const std::string& line)
    {
        std::istringstream in(line);
        std::vector<std::string> out;
        for (std::string w; in >> w;) out.push_back(w);
        return out;
    }

    // PT seconds bpm shape [signature ...], the signature packed as numerator | denominator << 16.
    // A marker's beat is the beats at each tempo before it, which is REAPER's own count on this
    // project: an export of it puts every signature change within 0.01 beats of this sum.
    Project loadLockslip(const char* fixture = "lockslip_tempo.rpp")
    {
        std::ifstream file((juce::String(UNIT_FIXTURES_DIR "/") + fixture).toStdString());
        REQUIRE(file.good());

        Project p;
        int numerator = 4, denominator = 4;
        std::map<int, Region> regions;

        for (std::string line; std::getline(file, line);)
        {
            const auto w = words(line);
            if (w.empty()) continue;

            if (w[0] == "TEMPO" && w.size() >= 4)
            {
                numerator = std::stoi(w[2]);
                denominator = std::stoi(w[3]);
            }
            else if (w[0] == "PT")
            {
                Marker m;
                m.seconds = std::stod(w[1]);
                m.bpm = std::stod(w[2]);
                if (w.size() > 4)
                {
                    const int packed = std::stoi(w[4]);
                    numerator = packed & 0xFFFF;
                    denominator = packed >> 16;
                    m.setsSignature = true;
                }
                m.numerator = numerator;
                m.denominator = denominator;
                if (!p.markers.empty())
                {
                    const auto& prev = p.markers.back();
                    m.qn = prev.qn + (m.seconds - prev.seconds) * prev.bpm / 60.0;
                }
                p.markers.push_back(m);
            }
            else if (w[0] == "MARKER" && w.size() >= 4)
            {
                // A region is two lines under one index: its start, named, then its end.
                const int index = std::stoi(w[1]);
                const double at = std::stod(w[2]);
                if (regions.count(index) == 0)
                {
                    const auto rest = juce::String(line).fromFirstOccurrenceOf(w[2], false, false).trim();
                    const auto name = rest.startsWith("\"") ? rest.fromFirstOccurrenceOf("\"", false, false)
                                                                  .upToFirstOccurrenceOf("\"", false, false)
                                                            : rest.upToFirstOccurrenceOf(" ", false, false);
                    regions[index] = { name, at, at };
                }
                else
                    regions[index].endSeconds = at;
            }
        }

        for (auto& [index, r] : regions) p.regions.push_back(r);
        return p;
    }

    struct Written { double tick; int microseconds; };

    std::vector<Written> tempos(const juce::MidiMessageSequence& seq)
    {
        std::vector<Written> out;
        for (const auto* e : seq)
            if (e->message.isTempoMetaEvent())
                out.push_back({ e->message.getTimeStamp(),
                                juce::roundToInt(e->message.getTempoSecondsPerQuarterNote() * 1e6) });
        return out;
    }

    // Where a tick falls in seconds, played the way a game reads the file: each tempo event
    // in force until the next.
    double secondsAtTick(const std::vector<Written>& t, double tick)
    {
        double seconds = 0.0;
        for (size_t i = 0; i < t.size() && t[i].tick < tick; ++i)
        {
            const double until = i + 1 < t.size() ? std::min(t[i + 1].tick, tick) : tick;
            seconds += (until - t[i].tick) / kTicksPerQuarter * t[i].microseconds / 1e6;
        }
        return seconds;
    }

    juce::MidiMessageSequence exportRange(const Project& p, double startQN, double endQN)
    {
        return ChartExportRules::tempoMap(p.events(), { startQN, endQN, kTicksPerQuarter },
                                          [&p](double qn) { return p.qnToSeconds(qn); });
    }

    // Every marker in [startQN, endQN) against the seconds the project puts it at, from the
    // range's start. Returns the worst miss.
    double worstMiss(const Project& p, double startQN, double endQN)
    {
        const auto written = tempos(exportRange(p, startQN, endQN));
        const ChartExportRules::TickRange range { startQN, endQN, kTicksPerQuarter };
        const double startSeconds = p.qnToSeconds(startQN);

        double worst = 0.0;
        for (const auto& m : p.markers)
        {
            if (!range.contains(m.qn)) continue;
            const double heard = secondsAtTick(written, (double)range.tickOf(m.qn));
            worst = std::max(worst, std::abs(heard - (m.seconds - startSeconds)));
        }
        return worst;
    }
}

TEST_CASE("Export tempo - the fixture is the whole album", "[export][tempo]")
{
    const auto p = loadLockslip();
    CHECK(p.markers.size() == 2059);
    CHECK(std::count_if(p.markers.begin(), p.markers.end(),
                        [](const Marker& m) { return m.setsSignature; }) == 343);
    REQUIRE(p.regions.size() == 11);
    CHECK(p.regions.front().name == "Gray World");
    CHECK(p.regions[5].name == "Inglorius");
    for (const auto& r : p.regions) CHECK(r.endSeconds > r.startSeconds);
}

TEST_CASE("Export tempo - every marker of the full album lands on time", "[export][tempo]")
{
    const auto p = loadLockslip();
    const double endQN = p.secondsToQN(p.regions.back().endSeconds);

    const double worst = worstMiss(p, 0.0, endQN);
    INFO("worst miss " << worst * 1000.0 << " ms");
    CHECK(worst < kOnTimeSeconds);
}

TEST_CASE("Export tempo - each song exported alone lands on time", "[export][tempo]")
{
    // What an album export does: one chart per region, each starting at its own tick 0 from
    // the middle of the map.
    const auto p = loadLockslip();
    for (const auto& r : p.regions)
    {
        const double startQN = p.secondsToQN(r.startSeconds);
        const double endQN = p.secondsToQN(r.endSeconds);
        const double worst = worstMiss(p, startQN, endQN);
        INFO(r.name << ": worst miss " << worst * 1000.0 << " ms");
        CHECK(worst < kOnTimeSeconds);
    }
}

TEST_CASE("Export tempo - each song states its signature and tempo at tick 0", "[export][tempo]")
{
    const auto p = loadLockslip();
    for (const auto& r : p.regions)
    {
        const double startQN = p.secondsToQN(r.startSeconds);
        const auto seq = exportRange(p, startQN, p.secondsToQN(r.endSeconds));

        // The signature in force where the song starts, which its marker usually set long before.
        auto inForce = std::find_if(p.markers.rbegin(), p.markers.rend(),
                                    [&](const Marker& m) { return std::llround((m.qn - startQN) * kTicksPerQuarter) <= 0; });
        REQUIRE(inForce != p.markers.rend());

        bool signature = false, tempo = false;
        for (const auto* e : seq)
        {
            if (e->message.getTimeStamp() > 0.0) break;
            if (e->message.isTimeSignatureMetaEvent())
            {
                int num = 0, den = 0;
                e->message.getTimeSignatureInfo(num, den);
                CHECK(num == inForce->numerator);
                CHECK(den == inForce->denominator);
                signature = true;
            }
            tempo |= e->message.isTempoMetaEvent();
        }
        INFO(r.name);
        CHECK(signature);
        CHECK(tempo);
    }
}

TEST_CASE("Export tempo - every signature marker writes its signature where it sits", "[export][tempo]")
{
    // Repeats included: a marker that restates the signature still starts a measure, and a
    // parser counting bars from signature events needs it.
    const auto p = loadLockslip();
    const double endQN = p.secondsToQN(p.regions.back().endSeconds);
    const auto seq = exportRange(p, 0.0, endQN);

    std::vector<std::tuple<long long, int, int>> written;
    for (const auto* e : seq)
        if (e->message.isTimeSignatureMetaEvent())
        {
            int num = 0, den = 0;
            e->message.getTimeSignatureInfo(num, den);
            written.emplace_back(std::llround(e->message.getTimeStamp()), num, den);
        }

    std::vector<std::tuple<long long, int, int>> expected;
    for (const auto& m : p.markers)
        if (m.setsSignature && m.qn < endQN)
            expected.emplace_back(std::llround(m.qn * kTicksPerQuarter), m.numerator, m.denominator);

    CHECK(written == expected);
}

TEST_CASE("Export tempo - a tempo is written only when it changes", "[export][tempo]")
{
    const auto p = loadLockslip();
    const auto written = tempos(exportRange(p, 0.0, p.secondsToQN(p.regions.back().endSeconds)));
    REQUIRE(written.size() > 1);
    for (size_t i = 1; i < written.size(); ++i)
        CHECK(written[i].microseconds != written[i - 1].microseconds);
}

TEST_CASE("Export tempo - a cut-short bar keeps its signature where it sits", "[export][tempo]")
{
    // The map before its cut-short bars were fixed: two 4/4 markers repeated mid-bar at 18:16.785
    // and 18:18.032, and a 4/4 at 18:46.419 that cuts the bar before it short. Each starts a
    // measure where it sits, so each is written there, repeats included.
    const auto p = loadLockslip("lockslip_tempo_cut_short.rpp");
    REQUIRE(p.markers.size() == 309);
    const double endQN = p.markers.back().qn + 4.0;
    const auto seq = exportRange(p, 0.0, endQN);

    CHECK(worstMiss(p, 0.0, endQN) < kOnTimeSeconds);

    auto signatureAt = [&seq](long long tick)
    {
        for (const auto* e : seq)
            if (e->message.isTimeSignatureMetaEvent() && std::llround(e->message.getTimeStamp()) == tick)
                return true;
        return false;
    };

    // Each one mid-bar by the bar grid in force, and still written. A repeat leaves the grid
    // where it was, as scripts/fix_tempo_map.py counts them.
    int checked = 0;
    const Marker* barStart = &p.markers.front();
    for (const auto& m : p.markers)
    {
        if (!m.setsSignature || &m == barStart) continue;
        const double bar = 4.0 * barStart->numerator / barStart->denominator;
        const double into = std::fmod(m.qn - barStart->qn, bar);
        const bool midBar = into > 0.01 && bar - into > 0.01;
        if (midBar)
        {
            INFO("signature at " << m.seconds << " s, " << into << " beats into a " << bar << " beat bar");
            CHECK(signatureAt(std::llround(m.qn * kTicksPerQuarter)));
            ++checked;
        }
        const bool repeat = m.numerator == barStart->numerator && m.denominator == barStart->denominator;
        if (!(midBar && repeat)) barStart = &m;
    }
    CHECK(checked == 3);
}

TEST_CASE("Export tempo - REAPER's beats win over a marker's bpm", "[export][tempo]")
{
    // A 4/4 marker 18 beats in by its tempo, mid-bar, where REAPER counts the bar out to 20
    // beats. Writing the marker's 120 bpm would put the marker, and everything after it, late
    // by those two beats; the beats over the seconds keep it at 9.
    const std::vector<std::pair<double, double>> clock { { 0.0, 0.0 }, { 20.0, 9.0 }, { 42.0, 20.0 } };
    auto qnToSeconds = [&clock](double qn)
    {
        size_t i = 0;
        while (i + 2 < clock.size() && qn >= clock[i + 1].first) ++i;
        const auto& [q0, s0] = clock[i];
        const auto& [q1, s1] = clock[i + 1];
        return s0 + (qn - q0) * (s1 - s0) / (q1 - q0);
    };

    const std::vector<TempoTimeSignatureEvent> events {
        { PPQ(0.0),  120.0, 4, 4, true },
        { PPQ(20.0), 120.0, 4, 4, true },
    };
    const auto written = tempos(ChartExportRules::tempoMap(events, { 0.0, 42.0, kTicksPerQuarter }, qnToSeconds));

    CHECK(std::abs(secondsAtTick(written, 20.0 * kTicksPerQuarter) - 9.0) < kOnTimeSeconds);
    CHECK(std::abs(secondsAtTick(written, 42.0 * kTicksPerQuarter) - 20.0) < kOnTimeSeconds);
}
