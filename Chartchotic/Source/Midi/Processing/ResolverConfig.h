#pragma once

#include <JuceHeader.h>
#include "TrackResolver.h"
#include "../Utils/MidiConstants.h"
#include "../../UI/ControlConstants.h"

// The auto-HOPO gap for the part menu's Tight / Default / Loose index, buffer included.
inline PPQ hopoThresholdFor(int index)
{
    PPQ gap = index == 0 ? MIDI_HOPO_SIXTEENTH
            : index == 2 ? MIDI_HOPO_EIGHTH
                         : MIDI_HOPO_CLASSIC_170;
    return gap + MIDI_HOPO_THRESHOLD_BUFFER;
}

// The resolver's settings, read off the plugin state once per frame. The flip states belong to
// the interpreter, so they come in alongside.
inline TrackResolver::Config resolverConfigFrom(const juce::ValueTree& state, Part part,
                                                const DiscoFlipState* discoFlipState,
                                                const StrictHatPedalState* strictHatPedalState)
{
    TrackResolver::Config cfg;
    cfg.part = part;
    cfg.autoHopo = (bool)state.getProperty("autoHopo", false);
    cfg.dynamics = (bool)state.getProperty("dynamics");
    cfg.proDrums = (DrumType)((int)state.getProperty("drumType")) == DrumType::PRO;
    cfg.kick2x = (bool)state.getProperty("kick2x");
    cfg.discoFlip = (bool)state.getProperty("discoFlip");
    cfg.starPower = (bool)state.getProperty("starPower");
    cfg.bemaniMode = (bool)state.getProperty("bemaniMode", false);
    cfg.discoFlipState = discoFlipState;
    cfg.strictHatPedalState = strictHatPedalState;
    if (cfg.autoHopo)
        cfg.hopoThreshold = hopoThresholdFor((int)state.getProperty("hopoThresh", HOPO_THRESHOLD_DEFAULT));
    return cfg;
}
