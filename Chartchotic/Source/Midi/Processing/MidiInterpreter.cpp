/*
  ==============================================================================

    MidiInterpreter.cpp
    Created: 15 Jun 2024 3:57:52pm
    Author:  Noah Baxter

  ==============================================================================
*/

#include "MidiInterpreter.h"
#include "ResolverConfig.h"
#include "../../Visual/Geometry/PositionMath.h"

MidiInterpreter::MidiInterpreter(juce::ValueTree &state, NoteStateMapArray &noteStateMapArray, juce::CriticalSection &noteStateMapLock)
    : noteStateMapArray(noteStateMapArray),
      noteStateMapLock(noteStateMapLock),
      state(state)
{
    instrumentPart = getPartFromState(state);
}

MidiInterpreter::MidiInterpreter(Part part, juce::ValueTree &state, NoteStateMapArray &noteStateMapArray, juce::CriticalSection &noteStateMapLock)
    : instrumentPart(part),
      noteStateMapArray(noteStateMapArray),
      noteStateMapLock(noteStateMapLock),
      state(state)
{
}

MidiInterpreter::~MidiInterpreter()
{
}

//================================================================================
// resolveAllDifficulties, one lock, one pass, all 4 difficulties
//================================================================================

PartWindow MidiInterpreter::resolveAllDifficulties(PPQ windowStart, PPQ windowEnd, PPQ latencyEnd)
{
    const auto cfg = resolverConfigFrom(state, instrumentPart, discoFlip, strictHatPedal);

    // Extract under one lock
    SharedWindow shared;
    {
        const juce::ScopedLock lock(noteStateMapLock);
        bool isElite = getRenderType(cfg.part) == RenderType::ELITE_DRUMS;
        shared = TrackResolver::extract(noteStateMapArray, windowStart, windowEnd, latencyEnd, cfg.bemaniMode, isElite);
    }

    // Before resolve, so star power reaches both the band and the gems that sit inside it.
    if (phraseOverride.active)
    {
        shared.modifiers.starPower = phraseOverride.starPower;
        shared.modifiers.solo      = phraseOverride.solo;
        shared.modifiers.fill      = phraseOverride.fill;
        shared.modifiers.bre       = phraseOverride.bre;
    }

    // Resolve on local data, no locks
    return TrackResolver::resolve(shared, cfg);
}
