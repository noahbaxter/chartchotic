#pragma once

#include <JuceHeader.h>

// Every hover and help string the user reads, in one place.
namespace Help
{

// --- Header ---
inline constexpr const char* menu = "Menu";
inline constexpr const char* partPicker = "Part and difficulty";
inline constexpr const char* noteSpeed = "Note Speed. Below 2 it steps out to overviews of 8 to 60 seconds";
inline constexpr const char* highwayLength = "Highway Length";

// --- Metronome menu ---
inline constexpr const char* metronomeButton = "Metronome, note audio and playback speed (scroll to change speed). "
                                               "The bar along the bottom turns the sound on or off";
inline constexpr const char* playbackSpeed = "Playback speed (REAPER playrate). Tempo and markers are untouched";
inline constexpr const char* keepPitch = "Keep pitch: the audio stays in tune when the speed changes (REAPER's preserve pitch)";
inline constexpr const char* metronome = "Metronome";
inline constexpr const char* noteSounds = "Play a sample for every note in the focused chart";
inline constexpr const char* metronomeLevel = "Metronome level";
inline constexpr const char* noteSoundsLevel = "Note audio level";
inline constexpr const char* levelResetSuffix = " (double-click for 0 dB)";

// --- Menu pages ---
inline constexpr const char* showBackground = "Show background";
inline constexpr const char* openShortcutsFolder = "Show shortcuts.ini";

inline constexpr const char* trackDiscovery =
    "Controls how the plugin finds MIDI to display.\n\n"
    "On: scans the project for tracks named PART GUITAR, "
    "PART DRUMS, etc. and populates the instrument selector.\n\n"
    "Off: reads MIDI from whatever track the plugin is placed on. "
    "You pick guitar or drums.";

inline constexpr const char* calibration =
    "Fine-tune the visual sync to match your audio interface latency. "
    "Most setups won't need to change this.";

inline constexpr const char* latency =
    "How far ahead the plugin requests MIDI from the DAW. "
    "Higher values give more visible scroll time at the cost of "
    "added latency. Your note speed and highway length affect "
    "how much lookahead you need.\n\n"
    "Try 500ms to start.";

// --- Part menu ---
inline constexpr const char* hopoThresholdName = "HOPO Threshold";

inline constexpr const char* discoFlip =
    "Swap red and yellow cymbal positions during disco flip sections. "
    "Matches how Rock Band charts encode hand-swap patterns for pro drums.";

inline constexpr const char* hopoThreshold =
    "Max note distance for auto hammer-on/pull-off detection. "
    "Default (170 ticks) matches Guitar Hero, Rock Band, Clone Hero, "
    "and YARG. You almost never need to change this.\n\n"
    "Tight: 120 ticks (1/16th note). Fewer auto HOPOs.\n"
    "Default: 170 ticks. The standard across all major games.\n"
    "Loose: 240 ticks (1/8th note). For charts using eighthnote_hopo.";

// --- Footer ---
inline constexpr const char* waveformButton = "Waveform: the bar turns it on or off (Shift+V), the rest opens its "
                                              "settings. Scroll to change its gain.";
inline constexpr const char* waveformFocus = "Colours the waveform by drum: kick red, snare orange, cymbals yellow";
inline constexpr const char* waveformGain = "Waveform gain (double-click for 0 dB, or scroll over the waveform button)";
inline constexpr const char* waveformOpacity = "Waveform opacity (double-click for the default)";
inline juce::String updateAvailable(const juce::String& version) { return "Update " + version + " available"; }

// --- Footer, mode help ---
inline constexpr const char* readNavigate = "navigate";
inline constexpr const char* readAdjustSpeed = "adjust speed";
inline constexpr const char* drawPlaceStamp = "place stamp";
inline constexpr const char* drawPaint = "paint";
inline constexpr const char* drawShiftLanes = "shift lanes";
inline constexpr const char* drawClearStamp = "clear stamp";
inline constexpr const char* drawPlaceNote = "place note";
inline constexpr const char* drawErase = "erase";
inline constexpr const char* selectSelect = "select";
inline constexpr const char* selectMarquee = "marquee";
inline constexpr const char* selectCreateDelete = "create/delete";
inline constexpr const char* selectMove = "move";
inline constexpr const char* exitBarMode = "exit bar mode";

// --- Write bar ---
inline constexpr const char* drawSelect = "draw places notes, select picks & modifies";
inline constexpr const char* phraseKinds = "which phrase a drag writes, section: click to add, rename or right click to delete a section";
inline constexpr const char* openOnly = "only interact with open notes";
inline constexpr const char* kickOnly = "only interact with kick notes";
inline constexpr const char* roll = "drag writes a roll on one lane";
inline constexpr const char* trill = "drag writes a roll alternating between two lanes";
inline constexpr const char* snap = "lock note placement to grid";
inline constexpr const char* gridDivision = "grid spacing (1/4, 1/8, 1/16...)";
inline constexpr const char* tuplet = "tuplet on/off, shift steps through 3 to 19";
inline constexpr const char* guitarForce = "force HOPO, strum, or tap (overrides auto)";
inline constexpr const char* drumDynamics = "ghost (soft) or accent (loud) hit";
inline constexpr const char* tomCymbal = "tom or cymbal (PRO drums)";
inline constexpr const char* flam = "flam: grace note before the hit, kicks place 1x + 2x";

// --- Write mode, footer messages ---
inline constexpr const char* sectionAlreadyThere = "There is already a section there";
inline constexpr const char* sectionsNotWritten = "Could not write the sections to the EVENTS track";
inline constexpr const char* notesCannotCarryLane = "Those notes cannot carry a lane";
inline constexpr const char* kicksCannotCarryLane = "Kicks cannot carry a lane on this kit";
inline constexpr const char* opensCannotCarryLane = "Open notes cannot carry a lane";
inline constexpr const char* laneNeedsNotes = "A lane needs notes to sit on";
inline constexpr const char* noPartForBre = "No part in this song can carry a BRE";
inline constexpr const char* breOutsideChart = "A BRE has to sit inside a chart";
inline constexpr const char* breNotWritten = "Could not write the BRE markers";
inline constexpr const char* breWithoutCoda = "Wrote the BRE markers, but no [coda] on EVENTS, so they read as a fill";
inline constexpr const char* noTrackForPart = "No track for this part to write to";
inline juce::String partHasNoPhrase(const juce::String& phrase) { return "This part has no " + phrase + " phrase"; }
inline constexpr const char* phraseNotWritten = "Could not write the phrase to this track";

// --- shortcuts.ini, footer messages ---
inline juce::String shortcutsFileError(const juce::String& first, int more)
{
    auto summary = "shortcuts.ini " + first;
    if (more > 0)
        summary << " (and " << more << " more)";
    return summary;
}
inline juce::String shortcutsLineError(int line, const juce::String& why) { return "line " + juce::String(line) + ": " + why; }
inline constexpr const char* shortcutsExpectedEquals = "expected command = key";
inline juce::String shortcutsUnknownCommand(const juce::String& id) { return "unknown command '" + id + "'"; }
inline juce::String shortcutsUnknownKey(const juce::String& key) { return "unknown key '" + key + "'"; }

// --- Shortcuts, also written into shortcuts.ini ---
inline constexpr const char* cmdToggleWriteMode = "Write mode on and off";
inline constexpr const char* cmdToggleEditMode = "Switch between draw and edit";
inline constexpr const char* cmdToggleLaneTool = "Lane tool, or put a lane on the selection";
inline constexpr const char* cmdToggleSnap = "Snap to grid on and off";
inline constexpr const char* cmdToggleTuplet = "Tuplet grid on and off";
inline constexpr const char* cmdCycleTuplet = "Step the tuplet through the odd values 3 to 19";
inline constexpr const char* cmdNoteType1 = "First note type on the write bar";
inline constexpr const char* cmdNoteType2 = "Second note type";
inline constexpr const char* cmdNoteType3 = "Third note type";
inline constexpr const char* cmdNoteType4 = "Fourth note type";
inline constexpr const char* cmdNoteType5 = "Fifth note type";
inline constexpr const char* cmdToggleBarMode = "Write bar (kick and open) notes";
inline constexpr const char* cmdCaptureStamp = "Copy a stamp from the hovered notes or the selection";
inline constexpr const char* cmdRecallStamp = "Bring back the last stamp copied";
inline constexpr const char* cmdGridCoarser = "Halve the grid division";
inline constexpr const char* cmdGridFiner = "Double the grid division";
inline constexpr const char* cmdDeleteSelection = "Delete the selected notes";
inline constexpr const char* cmdDeselect = "Clear the selection or the stamp";
inline constexpr const char* cmdToggleUtilityStrip = "Show and hide the utility strip";
inline constexpr const char* cmdToggleWaveform = "Show and hide the track audio waveform";
inline constexpr const char* cmdToggleStripZoom = "Zoom the utility strip";
inline constexpr const char* cmdPreviousChart = "Jump to the previous song";
inline constexpr const char* cmdNextChart = "Jump to the next song";
inline constexpr const char* cmdToggleMetronome = "Metronome click on and off";
inline constexpr const char* cmdToggleNoteSounds = "Note samples on and off";
inline constexpr const char* writeModeSuffix = " (write mode)";

// --- Export window ---
inline constexpr const char* exportProDrums = "Forces pro drums even when the chart has no tom markers.";
inline constexpr const char* exportFiveLane = "Forces Guitar Hero style 5-lane drums: a fifth lane for "
                                              "green, and no cymbals.";
inline constexpr const char* applyToAll = "Give this to every selected song";

} // namespace Help
