#pragma once

#include <JuceHeader.h>
#include "../Midi/InstrumentSession.h"
#include "../Midi/Providers/MidiWriter.h"
#include "../Visual/PhraseMath.h"

// Writes what a phrase gesture asked for. Star power, solo and fill land on the one part that
// took the gesture. A BRE does not: it is a single song-global moment written across every part
// at once, plus the [coda] that makes those markers a BRE rather than a drum fill, so writing one
// replaces whatever BRE the song already had.
class PhraseWriter
{
public:
    PhraseWriter(MidiWriter& writer, InstrumentSession& session, Part part)
        : writer(writer), session(session), part(part) {}

    // Empty on success, otherwise what happened: either the reason nothing was written, or a note
    // that a BRE elsewhere in the song was replaced.
    juce::String create(PhraseMath::Kind kind, double startQN, double endQN);

    // A phrase keeps its start; only where it ends moves, the way a sustain's tail does. A BRE is
    // rewritten wholesale instead, since it spans every part.
    juce::String resize(PhraseMath::Kind kind, double startQN, double endQN);

    void erase(PhraseMath::Kind kind, double startQN);

private:
    static constexpr int PHRASE_CHANNEL = 0;
    static constexpr int PHRASE_VELOCITY = 100;

    // One part that can carry a BRE, with both index spaces it needs: the session's for reading
    // notes, the backend's for writing them. Mixing the two fails silently.
    struct BreTrack
    {
        int sessionIdx = -1;
        int writerIdx = -1;
        Part part = Part::GUITAR;
        std::vector<int> pitches;
    };

    // Phrases of one kind are a set of ranges, so one drawn over another is the same phrase
    // extended rather than a conflict. Writes the union of the requested range and everything
    // it touches, in their place. `replacing` names a span to drop from the merge first, so a
    // resize can shrink instead of re-absorbing the phrase it is shrinking.
    juce::String assertSpan(PhraseMath::Kind kind, double startQN, double endQN,
                            std::optional<double> replacing);

    // Existing phrases of this kind on this part, as the merge sees them.
    std::vector<PhraseMath::PhraseSpan> existingSpans(PhraseMath::Kind kind) const;
    void eraseSpans(int track, PhraseMath::Kind kind,
                    const std::vector<PhraseMath::PhraseSpan>& spans);

    int writerTrack() const;
    int sessionTrack() const;
    // A batch delete of the note starting exactly at qn, never one whose body merely covers it.
    void deleteNoteStartingAt(int track, double qn, int pitch);

    std::optional<double> codaQN(double qn) const;

    std::vector<BreTrack> breTracks() const;
    std::optional<PhraseMath::PhraseSpan> existingBre(const BreTrack& t, double qn) const;
    void eraseBreNotes(const BreTrack& t, double startQN);
    juce::String writeBre(double startQN, double endQN);
    void eraseBre(double startQN);

    MidiWriter& writer;
    InstrumentSession& session;
    Part part;
};
