#include "PhraseWriter.h"
#include "../Midi/ChartCoda.h"

using namespace PhraseMath;

namespace
{
    constexpr int FILL_REFERENCE_PITCH = (int)MidiPitchDefinitions::Guitar::BRE_5;
}

int PhraseWriter::writerTrack() const
{
    for (const auto& info : session.getTracks())
        if (info.part == part) return info.sourceTrackIndex;
    return -1;
}

int PhraseWriter::sessionTrack() const
{
    const auto& tracks = session.getTracks();
    for (int i = 0; i < (int)tracks.size(); ++i)
        if (tracks[i].part == part) return i;
    return -1;
}

void PhraseWriter::invalidatePart()
{
    if (int idx = sessionTrack(); idx >= 0) session.invalidateTrack(idx);
}

// The coda lives on EVENTS, so nothing sees a moved one until that track is re-read.
void PhraseWriter::invalidateEvents()
{
    const auto& tracks = session.getTracks();
    for (int i = 0; i < (int)tracks.size(); ++i)
        if (tracks[i].part == Part::EVENTS)
        {
            session.invalidateTrack(i);
            return;
        }
}

std::optional<double> PhraseWriter::codaQN(double qn) const
{
    return ChartCoda::codaAt(session.getSongSections(), session.getSongs(), qn);
}

//==============================================================================
// BRE: one song-global phrase, written across every part that can carry one.

std::vector<PhraseWriter::BreTrack> PhraseWriter::breTracks() const
{
    std::vector<BreTrack> out;
    const auto& tracks = session.getTracks();
    for (int i = 0; i < (int)tracks.size(); ++i)
    {
        auto kindPitches = pitches(Kind::Bre, tracks[i].part);
        if (kindPitches.empty()) continue;
        out.push_back({ i, tracks[i].sourceTrackIndex, tracks[i].part, std::move(kindPitches) });
    }
    return out;
}

// The song's BRE, if it has one: the 120 span that STARTS at the coda. Everything else past the
// coda is a drum fill that reads as a BRE only because the coda sits in front of it, so treating
// the whole tail as "the BRE" made writing or deleting one wipe every fill after it.
std::optional<PhraseSpan> PhraseWriter::existingBre(const BreTrack& t, double qn) const
{
    const auto coda = codaQN(qn);
    if (!coda.has_value()) return std::nullopt;

    for (const auto& s : rangesOf(session.getNotes(t.sessionIdx), FILL_REFERENCE_PITCH))
        if (GridMath::same(s.startQN, *coda)) return s;
    return std::nullopt;
}

void PhraseWriter::eraseBreNotes(const BreTrack& t, double startQN)
{
    for (int pitch : t.pitches)
    {
        auto note = writer.findNote(t.writerIdx, startQN, pitch);
        if (note.noteIndex >= 0 && GridMath::same(note.startQN, startQN))
            writer.batchDeleteNote(t.writerIdx, note.noteIndex, startQN);
    }
}

juce::String PhraseWriter::writeBre(double startQN, double endQN)
{
    const auto targets = breTracks();
    if (targets.empty()) return "No part in this song can carry a BRE";

    const auto chart = ChartCoda::chartAt(session.getSongs(), startQN);
    if (!chart) return "A BRE has to sit inside a chart";

    const bool replacing = std::any_of(targets.begin(), targets.end(), [this, startQN](const BreTrack& t)
                                       { return existingBre(t, startQN).has_value(); });

    writer.beginBatch("Chartchotic: Set BRE");

    bool wrote = true;
    for (const auto& t : targets)
    {
        // Only the BRE this one replaces. Fills charted past the old coda stay put.
        if (auto old = existingBre(t, startQN)) eraseBreNotes(t, old->startQN);
        for (int pitch : t.pitches)
            wrote &= writer.batchInsertNote(t.writerIdx, startQN, endQN, PHRASE_CHANNEL, pitch,
                                            PHRASE_VELOCITY);
    }

    // The coda is what makes these markers a BRE rather than a drum fill, so it moves with them
    // inside the same batch: undoing the BRE must undo the coda too. Without it the markers are
    // still written, but every one of them reads back as a fill, so this is worth saying out loud.
    const bool codaOk = writer.setCoda(startQN, chart->startQN, chart->endQN);

    writer.endBatch();

    for (const auto& t : targets) session.invalidateTrack(t.sessionIdx);
    invalidateEvents();

    if (!wrote)  return "Could not write the BRE markers";
    if (!codaOk) return "Wrote the BRE markers, but no [coda] on EVENTS, so they read as a fill";
    return replacing ? "BRE moved; replaced the one already in this song" : juce::String();
}

void PhraseWriter::eraseBre(double startQN)
{
    const auto targets = breTracks();

    writer.beginBatch("Chartchotic: Delete BRE");
    // Just the span that was clicked, on every part that carries it.
    for (const auto& t : targets)
        eraseBreNotes(t, startQN);

    // Without a BRE the coda is a trap: the next drum fill charted past it would read as one.
    // Clearing it is also what hands the fills after it back their own look.
    if (const auto chart = ChartCoda::chartAt(session.getSongs(), startQN))
        writer.setCoda(std::nullopt, chart->startQN, chart->endQN);
    writer.endBatch();

    for (const auto& t : targets) session.invalidateTrack(t.sessionIdx);
    invalidateEvents();
}

//==============================================================================

std::vector<PhraseSpan> PhraseWriter::existingSpans(Kind kind) const
{
    int idx = sessionTrack();
    auto kindPitches = pitches(kind, part);
    if (idx < 0 || kindPitches.empty()) return {};

    auto spans = rangesOf(session.getNotes(idx), kindPitches.front());

    // Fill and BRE are both written on 120, so a fill must not merge with the song's BRE.
    if (kind == Kind::Fill)
    {
        spans.erase(std::remove_if(spans.begin(), spans.end(),
                                   [this](const PhraseSpan& s) { return isBre(s.startQN, codaQN(s.startQN)); }),
                    spans.end());
    }
    return spans;
}

void PhraseWriter::eraseSpans(int track, Kind kind, const std::vector<PhraseSpan>& spans)
{
    // Found again before every delete: a batch write goes to the take the last lookup landed on.
    for (const auto& span : spans)
        for (int pitch : pitches(kind, part))
        {
            auto note = writer.findNote(track, span.startQN, pitch);
            if (note.noteIndex >= 0 && GridMath::same(note.startQN, span.startQN))
                writer.batchDeleteNote(track, note.noteIndex, span.startQN);
        }
}

juce::String PhraseWriter::assertSpan(Kind kind, double startQN, double endQN,
                                      std::optional<double> replacing)
{
    int track = writerTrack();
    if (track < 0 || !writer.isAvailable()) return "No track for this part to write to";

    auto kindPitches = pitches(kind, part);
    if (kindPitches.empty())
        return "This part has no " + juce::String(phraseLabel(kind, part)) + " phrase";

    auto existing = existingSpans(kind);
    if (replacing.has_value())
        existing.erase(std::remove_if(existing.begin(), existing.end(),
                                      [&replacing](const PhraseSpan& s) {
                                          return GridMath::same(s.startQN, *replacing); }),
                       existing.end());

    const auto merged = mergeSpan({ startQN, endQN }, existing);
    auto absorbed = spansWithin(merged, existing);
    if (replacing.has_value()) absorbed.push_back({ *replacing, *replacing });

    writer.beginBatch(kind == Kind::Fill ? "Chartchotic: Add fill"
                    : kind == Kind::Solo ? "Chartchotic: Add solo"
                                         : "Chartchotic: Add star power");

    eraseSpans(track, kind, absorbed);

    // A refused insert used to be indistinguishable from a successful one, which made a write
    // that never landed look like a rendering bug.
    bool wrote = true;
    for (int pitch : kindPitches)
        wrote &= writer.batchInsertNote(track, merged.startQN, merged.endQN,
                                        PHRASE_CHANNEL, pitch, PHRASE_VELOCITY);

    writer.endBatch();
    invalidatePart();

    if (!wrote) return "Could not write the phrase to this track";
    return {};
}

juce::String PhraseWriter::create(Kind kind, double startQN, double endQN)
{
    if (kind == Kind::Bre) return writeBre(startQN, endQN);
    return assertSpan(kind, startQN, endQN, std::nullopt);
}

juce::String PhraseWriter::resize(Kind kind, double startQN, double endQN)
{
    if (kind == Kind::Bre) return writeBre(startQN, endQN);
    // The phrase being resized leaves the merge first, or dragging its end shorter would just
    // re-absorb the span it is shrinking from and never move.
    return assertSpan(kind, startQN, endQN, startQN);
}

void PhraseWriter::erase(Kind kind, double startQN)
{
    if (kind == Kind::Bre) { eraseBre(startQN); return; }

    int track = writerTrack();
    if (track < 0 || !writer.isAvailable()) return;

    writer.beginBatch("Chartchotic: Delete phrase");

    for (int pitch : pitches(kind, part))
    {
        auto note = writer.findNote(track, startQN, pitch);
        if (note.noteIndex >= 0 && GridMath::same(note.startQN, startQN))
            writer.batchDeleteNote(track, note.noteIndex, startQN);
    }

    writer.endBatch();
    invalidatePart();
}
