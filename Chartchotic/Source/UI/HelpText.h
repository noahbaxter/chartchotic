#pragma once

#include <JuceHeader.h>
#include "HelpTypes.h"

// Every hover and help string the user reads, in one place. Help on how to use a control goes
// to the footer while it is hovered; hover popups only name icon-only buttons and sliders.
namespace Help
{

// --- Hover names ---
inline constexpr const char* menu = "Menu";
inline constexpr const char* partPicker = "Part and difficulty";
inline constexpr const char* metronome = "Metronome";
inline constexpr const char* playbackSpeed = "Playback speed";
inline constexpr const char* metronomeLevel = "Metronome level";
inline constexpr const char* noteSoundsLevel = "Note sounds level";
inline constexpr const char* showBackground = "Show background";
inline constexpr const char* waveform = "Waveform";
inline constexpr const char* drawOrSelect = "Draw or select";
inline constexpr const char* snapName = "Snap";
inline juce::String updateAvailable(const juce::String& version) { return "Update " + version + " available"; }

// --- Footer, while hovered ---
inline HelpText metronomeButton() { return { key("Click bar"), dim("sound on/off"), key("Scroll"), dim("playback speed") }; }
inline HelpText resetTo(const juce::String& value) { return { key("Double-click"), dim("reset to " + value) }; }
inline constexpr const char* keepPitch = "Maintain pitch while time stretching";
inline constexpr const char* noteSounds = "Plays a hit sound for every note, useful for checking your note timing";
inline constexpr const char* trackDiscovery = "On: reads PART MIDI from any track in this REAPER project. "
                                              "Off: reads only MIDI from the track this plugin is on";
inline constexpr const char* calibration = "Shifts the playhead to align with your audio";
inline constexpr const char* latency = "How far ahead to read MIDI notes. Try 500 ms";
inline constexpr const char* discoFlip = "Swaps red and yellow cymbals in disco flip sections";
inline constexpr const char* hopoThreshold = "Max spacing for an auto HOPO. Tight 1/16, Default 170 ticks, Loose 1/8";
inline HelpText waveformButton() { return { key("Click bar"), key("Shift+V"), dim("on/off"), key("Scroll"), dim("gain") }; }
inline constexpr const char* waveformFocus = "Splits lows, mids and highs into colors to make kicks and snares stand out";

// --- Footer, mode help ---
inline constexpr const char* readNavigate = "move";
// JUCE reads Ctrl as Command off the Mac, so the same gesture is named for each.
#if JUCE_MAC
inline constexpr const char* speedScrollKey = "Cmd+Scroll";
#else
inline constexpr const char* speedScrollKey = "Ctrl+Scroll";
#endif
inline constexpr const char* readAdjustSpeed = "note speed";
inline constexpr const char* drawPlaceStamp = "stamp";
inline constexpr const char* drawPaint = "paint";
inline constexpr const char* drawShiftLanes = "shift lanes";
inline constexpr const char* drawClearStamp = "clear stamp";
inline constexpr const char* drawPlaceNote = "place";
inline constexpr const char* drawErase = "erase";
inline constexpr const char* selectSelect = "select";
inline constexpr const char* selectMarquee = "box select";
inline constexpr const char* selectCreateDelete = "add/remove";
inline constexpr const char* selectMove = "move";
inline constexpr const char* exitBarMode = "leave bar mode";

// --- Footer, write bar ---
inline constexpr const char* drawSelect = "Draw places notes, Select edits them";
inline constexpr const char* phraseKinds = "Pick a phrase, then drag across the notes. Sections: click adds, right-click deletes";
inline constexpr const char* openOnly = "Only interact with open notes";
inline constexpr const char* kickOnly = "Only interact with kick notes";
inline constexpr const char* roll = "Drag writes a roll on one lane starting at the first note";
inline constexpr const char* trill = "Drag writes a trill across two lanes starting at the first note";
inline constexpr const char* snap = "Snap to grid";
inline constexpr const char* gridDivision = "Grid size";
inline constexpr const char* gridScroll = "Alt+Scroll";
inline constexpr const char* tuplet = "Tuplet on/off, then step up or down from 3 to 19";
inline constexpr const char* guitarForce = "Force HOPO, strum or tap";
inline constexpr const char* drumDynamics = "Ghost or accent hit";
inline constexpr const char* tomCymbal = "Tom or cymbal (PRO drums)";
inline constexpr const char* flam = "Adds a flam marker (ELITE drums)";

// --- Footer, write mode messages ---
inline constexpr const char* sectionAlreadyThere = "Section already there";
inline constexpr const char* sectionsNotWritten = "Couldn't write sections to EVENTS";
inline constexpr const char* notesCannotCarryLane = "These notes can't take a lane";
inline constexpr const char* kicksCannotCarryLane = "Kicks can't take a lane on this kit";
inline constexpr const char* opensCannotCarryLane = "Open notes can't take a lane";
inline constexpr const char* laneNeedsNotes = "A lane must go over existing notes";
inline constexpr const char* noPartForBre = "No part here can take a BRE";
inline constexpr const char* breOutsideChart = "A BRE must sit inside the chart";
inline constexpr const char* breNotWritten = "Couldn't write BRE markers";
inline constexpr const char* breWithoutCoda = "Couldn't place the coda on EVENTS, so this BRE reads as a fill";
inline constexpr const char* breMoved = "BRE moved from its old spot";
inline constexpr const char* noTrackForPart = "No track to write this part to";
inline juce::String partHasNoPhrase(const juce::String& phrase) { return "This part has no " + phrase; }
inline constexpr const char* phraseNotWritten = "Couldn't write the phrase";

// --- Footer, shortcuts.ini errors ---
inline juce::String shortcutsFileError(const juce::String& first, int more)
{
    auto summary = "shortcuts.ini " + first;
    if (more > 0)
        summary << " (+" << more << " more)";
    return summary;
}
inline juce::String shortcutsLineError(int line, const juce::String& why) { return "line " + juce::String(line) + ": " + why; }
inline constexpr const char* shortcutsExpectedEquals = "expected command = key";
inline juce::String shortcutsUnknownCommand(const juce::String& id) { return "unknown command '" + id + "'"; }
inline juce::String shortcutsUnknownKey(const juce::String& key) { return "unknown key '" + key + "'"; }

// --- Keys page ---
inline HelpText keysRow(const juce::String& id, const juce::String& keys)
{
    return { dim("In shortcuts.ini"), key(id + " = " + keys) };
}

// --- Shortcuts, on the Keys page and in shortcuts.ini ---
inline constexpr const char* cmdToggleWriteMode = "Write mode on/off";
inline constexpr const char* cmdToggleEditMode = "Draw or select";
inline constexpr const char* cmdToggleLaneTool = "Lane tool";
inline constexpr const char* cmdToggleSnap = "Snap";
inline constexpr const char* cmdToggleTuplet = "Tuplet";
inline constexpr const char* cmdCycleTuplet = "Next tuplet";
inline constexpr const char* cmdPreviousTuplet = "Previous tuplet";
inline constexpr const char* cmdModeRead = "Go to Read";
inline constexpr const char* cmdModeWrite = "Go to Write";
inline constexpr const char* cmdModeMark = "Go to Mark";
inline constexpr const char* cmdNoteType1 = "Note type 1";
inline constexpr const char* cmdNoteType2 = "Note type 2";
inline constexpr const char* cmdNoteType3 = "Note type 3";
inline constexpr const char* cmdNoteType4 = "Note type 4";
inline constexpr const char* cmdNoteType5 = "Note type 5";
inline constexpr const char* cmdToggleBarMode = "Kick or open only";
inline constexpr const char* cmdCaptureStamp = "Copy stamp";
inline constexpr const char* cmdRecallStamp = "Paste stamp";
inline constexpr const char* cmdGridCoarser = "Coarser grid";
inline constexpr const char* cmdGridFiner = "Finer grid";
inline constexpr const char* cmdDeleteSelection = "Delete notes";
inline constexpr const char* cmdDeselect = "Deselect";
inline constexpr const char* cmdToggleUtilityStrip = "Utility strip";
inline constexpr const char* cmdToggleWaveform = "Waveform";
inline constexpr const char* cmdToggleStripZoom = "Zoom strip";
inline constexpr const char* cmdPreviousChart = "Previous song";
inline constexpr const char* cmdNextChart = "Next song";
inline constexpr const char* cmdToggleMetronome = "Metronome";
inline constexpr const char* cmdToggleNoteSounds = "Note sounds";

// --- Export window, popups ---
inline constexpr const char* exportProDrums = "Forces PRO drums, even with no tom markers";
inline constexpr const char* exportFiveLane = "Forces Guitar Hero style 5-lane drums";
inline constexpr const char* applyToAll = "Apply to all selected";

} // namespace Help
