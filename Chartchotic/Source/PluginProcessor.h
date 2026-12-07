/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <memory>
#include "Midi/MidiProject.h"
#include "Midi/Processing/MidiProcessor.h"
#include "Midi/Providers/REAPER/ReaperMidiProvider.h"
#include "Audio/WaveformSourcePool.h"
#include "Midi/InstrumentSession.h"
#include "Midi/Discovery/PartMapping.h"
#include "Audio/MonitorPlayer.h"
#include "DebugTools/Logger.h"

// Forward declarations
class MidiPipeline;

//==============================================================================
/**
*/
class ChartchoticAudioProcessor  : public juce::AudioProcessor
                            #if JucePlugin_Enable_ARA
                             , public juce::AudioProcessorARAExtension
                            #endif
{
public:
    ChartchoticAudioProcessor();
    ~ChartchoticAudioProcessor() override;

    uint playheadPositionInSamples = 0;
    PPQ playheadPositionInPPQ = 0.0;
    bool isPlaying = false;

    // Cursor position tracking for scrubbing support
    PPQ lastCursorPosition = 0.0;
    bool cursorPositionChanged = false;

    float latencyInSeconds = 0.5;
    uint latencyInSamples = 0;
    void setLatencyInSeconds(float latencyInSeconds);

    // MIDI data access — all goes through MidiProject
    MidiProject& getMidiProject() { return midiProject; }
    NoteStateMapArray& getNoteStateMapArray() { return midiProject.primaryTrack().notes; }
    juce::CriticalSection& getNoteStateMapLock() { return midiProject.primaryTrack().notesLock; }
    TempoTimeSignatureMap& getTempoTimeSignatureMap() { return midiProject.tempoTimeSignatures; }
    juce::CriticalSection& getTempoLock() { return midiProject.tempoLock; }

    // Set visual window bounds for conservative cleanup during tempo changes
    void setMidiProcessorVisualWindowBounds(PPQ startPPQ, PPQ endPPQ) { midiProcessor.setVisualWindowBounds(startPPQ, endPPQ); }
    void invalidateReaperCache();  // Clear cache and force re-fetch (for track changes)
    void pollReaperMidiHash();     // Main-thread: hash-check and refetch if MIDI changed
    void applyTrackNumberChange(int trackNumberZeroBased);  // Auto-apply track number from VST3 detection

    // Debug
    juce::String debugText;
    void print(const juce::String &line) { debugText += line + "\n"; }
    void clearDebugText() { debugText.clear(); }

    // Overrides
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

   // Stock JUCE
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
#endif

    // VST2 REAPER Integration
    juce::VST2ClientExtensions* getVST2ClientExtensions() override;

    // VST3 REAPER Integration
    juce::VST3ClientExtensions* getVST3ClientExtensions() override;

    // Track info (generic, from any DAW via JUCE or VST3)
    std::atomic<int> detectedTrackNumber{-1};  // 1-based track index from VST3, -1 = unknown
    juce::String getDetectedTrackName() const { const juce::ScopedLock l(trackNameLock); return detectedTrackName; }
    void setDetectedTrackName(const juce::String& name) { const juce::ScopedLock l(trackNameLock); detectedTrackName = name; }
    void updateTrackProperties(const TrackProperties& properties) override;

    // REAPER API function pointers (populated via VST2 or VST3)
    void* (*reaperGetFunc)(const char*) = nullptr;
    bool isReaperHost = false;
    bool attemptReaperConnection();
    void* getReaperApi(const char* funcname);
    std::string getHostInfo();

    // REAPER MIDI timeline access
    ReaperMidiProvider reaperMidiProvider;
    ReaperMidiProvider& getReaperMidiProvider() { return reaperMidiProvider; }

    // Beside the MIDI provider rather than in the editor: the peak caches cost real time to
    // build, and an editor-owned pool would throw them away and rebuild every time the window
    // closes and reopens.
    WaveformSourcePool& getWaveformPool() { return waveformPool; }

    // Process REAPER timeline MIDI for a specific window (called from editor)
    void processReaperTimelineMidi(PPQ startPPQ, PPQ endPPQ, double bpm, uint timeSignatureNumerator, uint timeSignatureDenominator);

    // Get the current MIDI pipeline
    MidiPipeline* getMidiPipeline() { return midiPipeline.get(); }

    // Multi-instrument session (REAPER Global mode + standalone debug)
    InstrumentSession* getInstrumentSession() { return instrumentSession.get(); }
    void createInstrumentSession();

    // Which REAPER track feeds which part. Lives here, not in the editor, because discovery
    // reads it and has to keep working with the window closed.
    PartMapping::Map& getPartMap() { return partMap; }
    // Re-run discovery against the map as it stands now. Called when a pin changes, so the
    // highways follow the menu instead of waiting for the next reload.
    void rediscoverParts();
    void destroyInstrumentSession() { instrumentSession.reset(); }


    // Set display window size (called from editor)
    void setDisplayWindowSize(PPQ size) { displayWindowSize = size; }
    PPQ getDisplayWindowSize() const { return displayWindowSize; }

    // Update prompt state (persists across editor rebuilds)
    bool updatePromptDismissed = false;

    // Public state access for pipelines
    juce::ValueTree& getState() { return state; }

    // Public midiProcessor access for pipelines
    MidiProcessor& getMidiProcessor() { return midiProcessor; }

    // Debug logger access
    DebugTools::Logger& getDebugLogger() { return debugLogger; }

    // Timeline position control for scroll wheel seeking
    void requestTimelinePositionChange(PPQ newPosition);

    // Metronome and note samples. Fed by the editor, played in processBlock.
    MonitorPlayer& getMonitor() { return monitor; }

  private:
    MonitorPlayer monitor;
    // Audio thread only: the last block's start and length, to measure the real beat rate.
    double monitorLastPPQ = 0.0;
    int    monitorLastSamples = 0;
    bool   monitorWasPlaying = false;
    juce::ValueTree state;
    MidiProject midiProject;
    MidiProcessor midiProcessor;
    DebugTools::Logger debugLogger;

    // Track name from host (guarded -- written from VST3 thread, read from GUI)
    mutable juce::CriticalSection trackNameLock;
    juce::String detectedTrackName;

    // MIDI processing pipeline (created based on host)
    std::unique_ptr<MidiPipeline> midiPipeline;

    // Multi-instrument session (owns discovery + provider)
    std::unique_ptr<InstrumentSession> instrumentSession;
    PartMapping::Map partMap;
    WaveformSourcePool waveformPool;

    // Display window size (set by editor, used by pipeline)
    PPQ displayWindowSize = PPQ(4.0);

    // Track REAPER connection state per-instance (not static!)
    bool lastReaperConnected = false;
    bool hasLoggedSuccessfulReaperConnection = false;

    void initializeDefaultState();

    // VST2 extensions instance (forward declared in .cpp)
    std::unique_ptr<juce::VST2ClientExtensions> vst2Extensions;

    // VST3 extensions instance (forward declared in .cpp)
    std::unique_ptr<juce::VST3ClientExtensions> vst3Extensions;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChartchoticAudioProcessor)
};
