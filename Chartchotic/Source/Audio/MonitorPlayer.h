#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <memory>
#include "MonitorTriggers.h"

// Plays the chart back as sound: a metronome, and a sample per note. The trigger lists are
// built on the message thread and handed over whole; the audio thread only reads them.
class MonitorPlayer
{
public:
    MonitorPlayer();

    void prepare(double sampleRate);

    // Message thread. The old list is released here, never on the audio thread.
    void publish(std::shared_ptr<const MonitorTriggers> triggers);

    void setClickEnabled(bool on) { clickEnabled.store(on); }
    void setNotesEnabled(bool on) { notesEnabled.store(on); }

    // Each list's own level, in dB. Taken when a hit fires, so a hit already ringing keeps
    // the level it started at.
    static constexpr float LEVEL_MIN_DB = -24.0f;
    static constexpr float LEVEL_MAX_DB = 24.0f;   // symmetric with the floor, so 0 dB sits mid-track
    static constexpr float LEVEL_DB_PER_NOTCH = 1.0f;
    static constexpr float LEVEL_DEFAULT_DB = 0.0f;
    static constexpr float LEVEL_INTERVAL_DB = 0.5f;
    static constexpr int   LEVEL_DISPLAY_DECIMALS = 1;
    void setClickLevelDb(float db) { clickLevel.store(juce::Decibels::decibelsToGain(db)); }
    void setNotesLevelDb(float db) { notesLevel.store(juce::Decibels::decibelsToGain(db)); }

    // Audio thread. `ppqStart` is the block's first sample and `ppqPerSample` how far each
    // sample moves; while stopped nothing new fires but ringing hits finish.
    void render(juce::AudioBuffer<float>& buffer, double ppqStart, double ppqPerSample, bool playing);

private:
    // The ride sample's attack sits about 11 dB under the bell, hat and crash and vanished in a
    // groove. Lifted to just under the bell, so an accent to the bell still reads as one; the
    // sample peaks at -9.7 dBFS, so this leaves it short of full scale.
    static constexpr float RIDE_TRIM_DB = 9.0f;

    static constexpr size_t VOICE_COUNT = 32;
    static constexpr double FALLBACK_SAMPLE_RATE = 44100.0;

    struct Sample
    {
        juce::AudioBuffer<float> data;
        double sourceRate = FALLBACK_SAMPLE_RATE;
    };

    struct Voice
    {
        const Sample* sample = nullptr;
        double position = 0.0;   // in source samples
        double step = 1.0;       // source samples per output sample
        float gain = 0.0f;
        int startOffset = 0;     // output samples to wait before sounding, this block only
    };

    void trigger(const MonitorTrigger& t, int offset, float level);
    // Fires what sits in [from, ppqEnd), placed against the block's own start.
    void fire(const std::vector<MonitorTrigger>& list, double from, double ppqEnd,
              double ppqStart, double ppqPerSample, int numSamples, float level);

    MonitorFireWindow window;

    std::array<Sample, (size_t)MonitorSample::Count> samples;
    std::array<Voice, VOICE_COUNT> voices;
    size_t nextVoice = 0;
    double outputRate = FALLBACK_SAMPLE_RATE;

    juce::SpinLock triggersLock;
    std::shared_ptr<const MonitorTriggers> triggers;

    std::atomic<bool> clickEnabled { false };
    std::atomic<bool> notesEnabled { false };
    std::atomic<float> clickLevel { 1.0f };
    std::atomic<float> notesLevel { 1.0f };
};
