/*
    ==============================================================================

        LaneMath.h
        Author: Noah Baxter

    ==============================================================================
*/

#pragma once

#include "AuthoringConfig.h"
#include "../Midi/Utils/GridMath.h"
#include <cstddef>

//==============================================================================
// Roll / trill lane rules, as the .mid specs state them.
//
// Two shapes exist, and they are not variations on each other:
//
//   Shared markers (5-fret guitar, 4- and 5-lane drums) are one pair of pitches for the
//   whole track: 126 is a 1-lane roll / tremolo, 127 a 2-lane roll / trill. The marker
//   carries no column. The game reads the columns off the notes underneath it, excluding
//   kicks, so where the lane lands is not ours to say.
//
//   Elite drums has one roll-lane pitch per pad (108-118) and supports arbitrary combinations
//   of them. The column IS the pitch, there is no
//   1-vs-2 variant, and the drag's own column is the whole answer.
//
// TrackResolver::resolveLanes is the read-side twin of this: it derives the drawn columns
// the same way. Keep the two honest with each other.
//
// Neither spec states a minimum length, a snap requirement, or any rule against lanes
// overlapping or abutting, so nothing here enforces one.

namespace LaneMath
{
    // Any two distinct note positions, not the sustain minimum: rolls are charted far finer.
    inline bool isWritableLength(double startQN, double endQN)
    {
        return GridMath::after(endQN, startQN);
    }

    // How many columns a marker of this kind reaches across once written, which is what the
    // preview draws and what TrackResolver reads back.
    inline size_t reachOf(PhraseTarget target)
    {
        return target == PhraseTarget::Lane2 ? 2u : 1u;
    }
}
