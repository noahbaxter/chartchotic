// editor_render: the real plugin window, rendered offscreen to a PNG.
//
// Builds the shipping PluginProcessor and PluginEditor from the plugin's own sources and assets
// (cmake/ChartchoticSources.cmake), runs it as the standalone build does with no host, loads a
// chart from assets/midi, applies the requested state, steps the editor's frame loop and saves
// the whole window. What it draws is what the plugin draws.
//
//   editor_render <out.png> [options]
//     --size W H          window size in points (default 1200 760)
//     --scale S           pixels per point (default 2, as on a Retina display)
//     --chart NAME        file stem in assets/midi, or an absolute path to a .mid (default: the
//                         first chart, as standalone opens)
//     --parts A,B         only these parts' highways, by display name (Drums, Guitar, Bass...)
//     --as-part NAME      one highway of a part the chart lacks (E-Drums...), no notes, for its UI
//     --beat QN           playhead, in quarter notes from the start (default 0)
//     --write             write mode on
//     --edit              edit (select) submode instead of draw
//     --flam              the flam tool armed (elite drums)
//     --reaper            as if hosted in REAPER: Export, the waveform layer and footer button,
//                         and a sample project's tracks on the Tracks page and part menu
//     --audio FILE        with --reaper, the waveform layer on and drawn from FILE (wav, flac,
//                         ogg, mp3, aiff) starting at the chart's time 0, laid out through the
//                         chart's tempo map so hits sit under their notes, since standalone
//                         plays the whole chart at its first tempo
//     --mapped A,B        with --reaper, only these parts mapped on the Tracks page; the rest
//                         are offered to add
//     --view V           notes | phrase | sections | tempo
//     --strip 0|1         utility strip shown (default 1)
//     --strip-view S N    the strip's view starting at QN S and spanning N QN, follow off
//     --strip-follow      with --strip-view, follow stays on
//     --song NAME         one song over the whole chart, named as a REAPER EVENTS item would be
//     --set KEY=VALUE     a property on the plugin's state tree before the editor opens (repeatable);
//                         CHILD/KEY=VALUE sets it on a child tree (view/beatLines.strip=0)
//     --frames N          frames stepped before the snapshot (default 4)
//     --play QN           play from QN before --beat up to it and snapshot mid-playback, so hit
//                         animations are live
//     --picker-parts A,B  the header's part picker in multi-select, as REAPER discovery fills it
//     --picker-on A,B     which of those are switched on (default: all)
//     --picker-diffs XH   the difficulty picker in multi-select, these difficulties on
//     --open WHICH        open a menu: parts, layers, look, tracks, settings, keys, audio
//                         (layers:GROUP picks a group, e.g. layers:timing), or waveform, the
//                         footer's panel (needs --reaper). With --reaper the part menu
//                         and the waveform panel show a sample project's tracks
//     --hover NAME        a control's footer help, as hovering it shows: metronome, speed,
//                         calibration, discovery, hopo, waveform, focus, gain, mode, bar,
//                         division, tuplet, flam, or keys:COLUMN:ROW for a command on the Keys
//                         page (with --open keys)
//     --speed RATE       REAPER's playrate as the header shows it (REAPER-only, so faked here)
//     --no-keep-pitch     with --speed, keep pitch off

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

class EditorRenderHarness
{
public:
    static inline double loadedLengthQN = 0.0;
    static inline SongList song;
    static inline bool haveSong = false;

    // One song over the whole chart, as a REAPER EVENTS item names it. Standalone hands the strip
    // no songs each frame, so this is handed again after every frame.
    static void setSong(const juce::String& name)
    {
        if (name.isEmpty()) return;
        song.buildFromSpans({ { 0.0, loadedLengthQN, name } });
        haveSong = true;
    }

    static void applySong(ChartchoticAudioProcessorEditor& ed)
    {
        if (haveSong) ed.utilityStrip.setSongs(&song);
    }

    // Loads as the standalone chart picker does, then keeps only the named parts' highways, in
    // the order given. An empty list keeps every part the file has. Hands back the chart's tempo
    // map, which standalone itself ignores, for laying audio out under the notes.
    static void loadChart(ChartchoticAudioProcessorEditor& ed, const juce::String& name,
                          const juce::StringArray& parts, const juce::String& asPart,
                          TempoTimeSignatureMap& tempoOut)
    {
        auto& d = ed.debug;
        // A path to a .mid anywhere joins the picker's list, as if it were bundled.
        juce::String stem = name;
        if (juce::File::isAbsolutePath(name) && juce::File(name).existsAsFile())
        {
            const juce::File file(name);
            stem = file.getFileNameWithoutExtension();
            d.chartEntries.push_back({ stem, file });
        }
        for (int i = 1; i < (int)d.chartEntries.size(); ++i)
        {
            const auto& file = d.chartEntries[(size_t)i].file;
            if (!file.getFileNameWithoutExtension().equalsIgnoreCase(stem)) continue;

            d.playbackController.setChartIndex(i);
            d.loadDebugChart(i);

            juce::MemoryBlock data;
            file.loadFileAsData(data);
            auto chart = DebugMidiFilePlayer::loadMidiFile((const char*)data.getData(), (int)data.getSize());
            tempoOut = chart.tempoMap;
            loadedLengthQN = chart.lengthInBeats;

            juce::StringArray found;
            for (auto p : chart.foundParts) found.add(getPartDisplayName(p));
            std::cout << name << ": parts " << found.joinIntoString(", ") << "\n";

            // A part the chart lacks, as one highway with no notes: the header and write row as
            // that part gets them.
            if (!asPart.isEmpty())
            {
                for (int p = (int)Part::GUITAR; p <= (int)Part::EVENTS; ++p)
                    if (getPartDisplayName((Part)p).equalsIgnoreCase(asPart))
                    {
                        chart.foundParts = { (Part)p };
                        ed.state.setProperty("part", p, nullptr);
                        ed.rebuildSlots(chart);
                        return;
                    }
                std::cerr << "unknown part " << asPart << "\n";
                std::exit(2);
            }

            if (!parts.isEmpty())
            {
                std::vector<Part> keep;
                for (const auto& want : parts)
                    for (auto p : chart.foundParts)
                        if (getPartDisplayName(p).equalsIgnoreCase(want)) keep.push_back(p);
                if (keep.empty()) { std::cerr << "none of the requested parts are in " << name << "\n"; std::exit(2); }
                chart.foundParts = keep;
                // The selector and the write bar follow the state's part, as they would after
                // picking it in the instrument menu.
                ed.state.setProperty("part", (int)keep.front(), nullptr);
                ed.rebuildSlots(chart);
            }
            return;
        }
        std::cerr << "no chart named '" << name << "' in " << CHARTCHOTIC_MIDI_ASSET_DIR << "\n";
        std::exit(2);
    }

    static void setBeat(ChartchoticAudioProcessorEditor& ed, double qn)
    {
        auto& pc = ed.debug.playbackController;
        pc.nudgePlayhead(qn - pc.getCurrentPPQ().toDouble());
    }

    static void setWrite(ChartchoticAudioProcessorEditor& ed, bool write, bool edit, const juce::String& view)
    {
        auto& ic = ed.interactionController;
        ic.setWriteModeActive(write);
        if (edit) ic.setSubMode(SubMode::Edit);
        if (view == "phrase")   ic.setView(EditorView::Phrase);
        if (view == "sections") ic.setView(EditorView::Sections);
        if (view == "tempo")    ic.setView(EditorView::Tempo);
        if (ic.onStateChanged) ic.onStateChanged();
    }

    static void setStrip(ChartchoticAudioProcessorEditor& ed, bool on) { ed.setUtilityStripVisible(on); }

    // Where the strip's view sits and how much it spans, in QN, as scrolling and zooming it
    // would leave it. A span of 0 leaves the view as it opens.
    static void setStripView(ChartchoticAudioProcessorEditor& ed, double startQN, double spanQN, bool follow)
    {
        if (spanQN <= 0.0) return;
        auto& strip = ed.utilityStrip;
        strip.followSetting = follow;
        strip.viewSpanQN = spanQN;
        strip.viewStartQN = startQN;
    }

    // The header's part and difficulty pickers as REAPER mode drives them: what discovery found,
    // what is switched on. Only the pickers change; the highways stay as loaded.
    static void setPickers(ChartchoticAudioProcessorEditor& ed, const juce::StringArray& found,
                           const juce::StringArray& on, const juce::String& diffs)
    {
        auto byName = [](const juce::String& n) -> std::optional<Part> {
            for (int i = (int)Part::GUITAR; i <= (int)Part::EVENTS; ++i)
                if (getPartDisplayName((Part)i).equalsIgnoreCase(n)) return (Part)i;
            std::cerr << "unknown part " << n << "\n";
            std::exit(2);
        };
        if (!found.isEmpty())
        {
            std::vector<Part> parts;
            for (const auto& n : found) parts.push_back(*byName(n));
            ed.toolbar.setDiscoveredParts(parts);
            std::set<Part> enabled;
            for (const auto& n : (on.isEmpty() ? found : on)) enabled.insert(*byName(n));
            ed.toolbar.setEnabledParts(enabled);
        }
        if (diffs.isNotEmpty())
        {
            std::set<SkillLevel> skills;
            for (auto c : diffs)
                skills.insert(c == 'X' ? SkillLevel::EXPERT : c == 'H' ? SkillLevel::HARD
                            : c == 'M' ? SkillLevel::MEDIUM : SkillLevel::EASY);
            ed.toolbar.setEnabledDifficulties(skills);
        }
    }

    // Opens a header menu, as a click would: layers, look, settings (the menu on that page),
    // or audio (the metronome button's panel).
    static void openMenu(ChartchoticAudioProcessorEditor& ed, const juce::String& which)
    {
        if (which.isEmpty()) return;
        auto& tb = ed.toolbar;
        if (which == "audio") { tb.metronomeButton.showPanel(); return; }
        if (which == "parts") { tb.partPicker.showPanel(); return; }
        if (which == "waveform") { ed.footer.waveformButton.showPanel(); return; }
        const auto page = which == "look" ? MenuRail::Page::Look
                        : which == "tracks" ? MenuRail::Page::Tracks
                        : which == "settings" ? MenuRail::Page::Settings
                        : which == "keys" ? MenuRail::Page::Keys : MenuRail::Page::Layers;
        // layers:GROUP picks that group's layers, by its label.
        const auto group = which.fromFirstOccurrenceOf(":", false, false);
        for (int g = 0; g < ViewLayers::groupCount; ++g)
            if (group.equalsIgnoreCase(ViewLayers::groupLabels[g]))
                tb.layersPanel.picked = (ViewLayers::Group)g;
        tb.menuRail.setPage(page);
        tb.menuButton.showPanel();
    }

    // Shows a control's footer help as hovering it would. There is no pointer offscreen, so the
    // control's own hover help is fired directly.
    static void hover(ChartchoticAudioProcessorEditor& ed, const juce::String& which)
    {
        if (which.isEmpty()) return;
        auto& tb = ed.toolbar;
        auto& ws = tb.getWriteSubToolbar();
        // keys:COLUMN:ROW, a command on the open Keys page.
        if (which.startsWith("keys:"))
        {
            auto parts = juce::StringArray::fromTokens(which, ":", {});
            tb.keysPanel.setHovered({ parts[1].getIntValue(), parts[2].getIntValue() });
            return;
        }
        const std::map<juce::String, juce::Component*> targets {
            { "metronome", &tb.metronomeButton }, { "speed", &tb.speedSlider },
            { "calibration", &tb.syncOffsetStepper }, { "discovery", &tb.trackDiscoveryToggle },
            { "hopo", &tb.hopoThresholdStepper }, { "waveform", &ed.footer.waveformButton },
            { "focus", &ed.footer.focusToggle }, { "gain", &ed.footer.waveformGain },
            { "mode", &ws.modeButtons }, { "bar", &ws.barToggle }, { "division", &ws.divisionDropdown },
            { "tuplet", &ws.tupletDropdown }, { "flam", &ws.flamToggle },
        };
        const auto it = targets.find(which);
        if (it == targets.end()) { std::cerr << "unknown --hover " << which << "\n"; return; }
        for (auto* list : { &tb.hoverHelp, &ws.hoverZones, &ed.footer.hoverHelp })
            for (auto& h : *list)
                if (h->isFor(*it->second)) { h->show(); return; }
        std::cerr << "no hover help on " << which << "\n";
    }

    // REAPER's playrate as the editor would read it back each frame, for the metronome button
    // and its panel. Applied after the last frame, which in standalone reports no playrate.
    static void setSpeed(ChartchoticAudioProcessorEditor& ed, double rate, bool keepPitch)
    {
        if (rate <= 0.0) return;
        ed.toolbar.setPlaybackSpeed(rate, keepPitch, true, true);
    }

    // What the editor turns on once it finds REAPER: Export in the menu, the waveform layer and
    // the footer's waveform button. The chart still comes from the file, as in standalone.
    static void setReaperUi(ChartchoticAudioProcessorEditor& ed, bool on, const juce::StringArray& mapped)
    {
        if (!on) return;
        ed.toolbar.setReaperMode(true);
        ed.toolbar.updateVisibility();
        ed.toolbar.setWaveformAvailable(true);
        ed.footer.setWaveformAvailable(true);

        // The part menu's track lines over a REAPER project's tracks as test2 lays them out,
        // since standalone has no tracks to read: guitar picked by hand, the rest found by name,
        // and the parts no track claims offered to add.
        std::vector<ToolbarComponent::TrackChoice> tracks;
        int i = 0;
        for (auto* name : { "song", "PART GUITAR", "PART DRUMS", "PART ELITE DRUMS", "PART BASS",
                            "PART VOCALS", "EVENTS", "VENUE", "drums stem", "bass stem" })
        {
            const bool audio = i == 0 || i >= 8;
            tracks.push_back({ i, name, i == 2, audio });
            ++i;
        }
        std::map<Part, ToolbarComponent::PartSource> sources {
            { Part::GUITAR,      { 1, "PART GUITAR", false } },
            { Part::DRUMS,       { 2, "PART DRUMS", true } },
            { Part::ELITE_DRUMS, { 3, "PART ELITE DRUMS", true } },
            { Part::BASS,        { 4, "PART BASS", true } },
            { Part::EVENTS,      { 6, "EVENTS", true } },
        };
        if (!mapped.isEmpty())
            for (auto it = sources.begin(); it != sources.end(); )
                it = it->first == Part::EVENTS || mapped.contains(getPartDisplayName(it->first), true)
                   ? std::next(it) : sources.erase(it);
        std::vector<Part> addable;
        for (auto p : PartMapping::columnParts())
            if (!isUtilityPart(p) && sources.count(p) == 0) addable.push_back(p);
        // The song left to its guess; drums against its stem summed with the song, bass its stem.
        ToolbarComponent::AudioSources audio;
        audio.guessed = 0;
        audio.own[Part::DRUMS] = { 8, 0 };
        audio.own[Part::BASS] = { 9 };
        ed.toolbar.setTrackSources(std::move(tracks), std::move(sources), std::move(addable), std::move(audio));
        ed.resized();
    }

    // Where a quarter note falls in the song's own seconds, by the chart's tempo map.
    static double songSeconds(const TempoTimeSignatureMap& tempo, double qn, double fallbackBpm)
    {
        double seconds = 0.0, at = 0.0, bpm = tempo.empty() ? fallbackBpm : tempo.begin()->second.bpm;
        for (const auto& [ppq, ev] : tempo)
        {
            const double pos = ppq.toDouble();
            if (pos >= qn) break;
            seconds += (pos - at) * 60.0 / bpm;
            at = pos;
            bpm = ev.bpm;
        }
        return seconds + (qn - at) * 60.0 / bpm;
    }

    // A file's audio reduced to the peaks REAPER's accessor would have given the pool: resampled
    // to the read rate, folded to two channels, and run through the same band splitter. Laid out
    // on standalone's clock, which holds the chart's first tempo throughout, rather than the
    // song's, so a hit lands under its note.
    static bool loadPeaks(ChartchoticAudioProcessorEditor& ed, const juce::File& file,
                          const TempoTimeSignatureMap& tempo, Waveform::Peaks& peaks)
    {
        const double standaloneBpm = ed.debug.playbackController.getBPM();
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr) return false;

        const int inChannels = (int)reader->numChannels;
        juce::AudioBuffer<float> in(inChannels, (int)reader->lengthInSamples);
        reader->read(&in, 0, in.getNumSamples(), 0, true, true);

        const double ratio = reader->sampleRate / Waveform::READ_SAMPLE_RATE;
        const int frames = (int)(in.getNumSamples() / ratio);
        juce::AudioBuffer<float> out(Waveform::MAX_CHANNELS, frames);
        for (int c = 0; c < Waveform::MAX_CHANNELS; ++c)
        {
            juce::LagrangeInterpolator resampler;
            resampler.process(ratio, in.getReadPointer(juce::jmin(c, inChannels - 1)),
                              out.getWritePointer(c), frames);
        }

        // Standalone seconds to song samples: a bucket spans whatever stretch of audio its beats
        // cover in the song, more than a bucket's worth where the song is faster than standalone.
        auto sampleAt = [&](double standaloneSeconds)
        {
            const double qn = standaloneSeconds * standaloneBpm / 60.0;
            return juce::jlimit(0, frames, (int)std::llround(songSeconds(tempo, qn, standaloneBpm)
                                                             * Waveform::READ_SAMPLE_RATE));
        };
        int buckets = 0;
        while (sampleAt((buckets + 1) * Waveform::SECONDS_PER_PEAK) < frames) ++buckets;

        peaks.reset(inChannels, 0.0);
        peaks.allocateSeconds(buckets * Waveform::SECONDS_PER_PEAK);
        Waveform::BandSplitter bands;
        bands.reset();
        for (int b = 0; b < buckets; ++b)
        {
            const int from = sampleAt(b * Waveform::SECONDS_PER_PEAK);
            const int count = juce::jmax(1, sampleAt((b + 1) * Waveform::SECONDS_PER_PEAK) - from);
            Waveform::Peak frame[Waveform::MAX_CHANNELS];
            for (int c = 0; c < Waveform::MAX_CHANNELS; ++c)
            {
                const float* s = out.getReadPointer(c, from);
                float lo = 0.0f, hi = 0.0f;
                double sumSquares = 0.0;
                for (int i = 0; i < count; ++i)
                {
                    lo = juce::jmin(lo, s[i]);
                    hi = juce::jmax(hi, s[i]);
                    sumSquares += (double)s[i] * (double)s[i];
                }
                frame[c] = { lo, hi, (float)std::sqrt(sumSquares / count) };
            }
            for (int i = 0; i < count; ++i)
                bands.push(0.5f * (out.getSample(0, from + i) + out.getSample(1, from + i)));
            peaks.writeFrame(b, frame, bands.take());
        }
        return true;
    }

    // The waveform layer on, as the layers menu would switch it, so the footer button follows.
    static void setWaveformLayer(ChartchoticAudioProcessorEditor& ed)
    {
        ed.views[ed.viewMode].set(ViewLayers::Layer::Waveform, ViewLayers::Surface::Highway, true);
        ed.applyView();
    }

    // Every highway pointed at the peaks. After the last frame, because each frame re-points
    // them at the pool, which outside REAPER has nothing.
    static void setWaveformPeaks(ChartchoticAudioProcessorEditor& ed, const Waveform::Peaks& peaks)
    {
        for (int i = 0; i < ed.activeSlotCount; ++i)
            ed.slots[(size_t)i].highway->setWaveformPeaks(&peaks);
    }

    // The flam tool armed, as clicking the write row's Flam key does.
    static void setFlam(ChartchoticAudioProcessorEditor& ed, bool on)
    {
        if (!on) return;
        ed.interactionController.setFlamMode(true);
        ed.toolbar.refreshFromWriteController();
    }

    static void step(ChartchoticAudioProcessorEditor& ed, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            ed.onFrame();
            applySong(ed);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        }
    }

    // Real-time playback, so notes cross the strikeline and fire their hit animations.
    // Peaks are re-handed after every frame, since the editor repoints them at REAPER's empty pool.
    static void playUpTo(ChartchoticAudioProcessorEditor& ed, double qn, double leadQN,
                         const Waveform::Peaks* peaks)
    {
        if (leadQN <= 0.0) return;
        auto& pc = ed.debug.playbackController;
        setBeat(ed, qn - leadQN);
        pc.setPlaying(true);
        ed.audioProcessor.isPlaying = true;
        while (pc.getCurrentPPQ().toDouble() < qn)
        {
            ed.onFrame();
            applySong(ed);
            if (peaks != nullptr) setWaveformPeaks(ed, *peaks);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        }
    }
};

static juce::var parseValue(const juce::String& v)
{
    if (v == "true")  return true;
    if (v == "false") return false;
    if (v.containsOnly("-0123456789")) return v.getIntValue();
    if (v.containsOnly("-0123456789.")) return v.getDoubleValue();
    return v;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::String outPath, chart, view = "notes";
    juce::StringArray parts, pickerFound, pickerOn, mapped;
    juce::String pickerDiffs, openWhich, hoverWhich, asPart;
    double speed = 0.0;
    bool keepPitch = true;
    int w = 1200, h = 760, frames = 4;
    float scale = 2.0f;
    double beat = 0.0, stripStart = 0.0, stripSpan = 0.0, playLead = 0.0;
    bool write = false, edit = false, strip = true, flam = false, reaperUi = false, stripFollow = false;
    juce::String songName;
    juce::String audioPath;
    std::vector<std::pair<juce::String, juce::String>> sets;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a(argv[i]);
        auto next = [&]() { return i + 1 < argc ? juce::String(argv[++i]) : juce::String(); };
        if      (a == "--size")   { w = next().getIntValue(); h = next().getIntValue(); }
        else if (a == "--scale")  scale = next().getFloatValue();
        else if (a == "--chart")  chart = next();
        else if (a == "--parts")  parts.addTokens(next(), ",", "");
        else if (a == "--as-part") asPart = next();
        else if (a == "--beat")   beat = next().getDoubleValue();
        else if (a == "--write")  write = true;
        else if (a == "--edit")   edit = true;
        else if (a == "--flam")   flam = true;
        else if (a == "--reaper") reaperUi = true;
        else if (a == "--audio")  audioPath = next();
        else if (a == "--mapped")    mapped.addTokens(next(), ",", "");
        else if (a == "--strip-view") { stripStart = next().getDoubleValue(); stripSpan = next().getDoubleValue(); }
        else if (a == "--view")   view = next();
        else if (a == "--strip")  strip = next().getIntValue() != 0;
        else if (a == "--frames") frames = next().getIntValue();
        else if (a == "--play")   playLead = next().getDoubleValue();
        else if (a == "--strip-follow") stripFollow = true;
        else if (a == "--song")   songName = next();
        else if (a == "--picker-parts") pickerFound.addTokens(next(), ",", "");
        else if (a == "--picker-on")    pickerOn.addTokens(next(), ",", "");
        else if (a == "--picker-diffs") pickerDiffs = next();
        else if (a == "--open")         openWhich = next();
        else if (a == "--hover")        hoverWhich = next();
        else if (a == "--speed")        speed = next().getDoubleValue();
        else if (a == "--no-keep-pitch") keepPitch = false;        else if (a == "--set")
        {
            const auto kv = next();
            sets.push_back({ kv.upToFirstOccurrenceOf("=", false, false),
                             kv.fromFirstOccurrenceOf("=", false, false) });
        }
        else if (!a.startsWith("--")) outPath = a;
        else { std::cerr << "unknown option " << a << "\n"; return 2; }
    }
    if (outPath.isEmpty()) { std::cerr << "usage: editor_render <out.png> [options]\n"; return 2; }

    // What the standalone wrapper sets before it builds the processor. The editor reads it to
    // decide it has no host, which is what turns on chart loading from assets/midi.
    juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;

    auto processor = std::make_unique<ChartchoticAudioProcessor>();
    for (const auto& [k, v] : sets)
    {
        auto tree = processor->getState();
        auto key = k;
        if (k.contains("/"))
        {
            tree = tree.getOrCreateChildWithName(juce::Identifier(k.upToFirstOccurrenceOf("/", false, false)), nullptr);
            key = k.fromFirstOccurrenceOf("/", false, false);
        }
        tree.setProperty(juce::Identifier(key), parseValue(v), nullptr);
    }

    std::unique_ptr<ChartchoticAudioProcessorEditor> editor(
        dynamic_cast<ChartchoticAudioProcessorEditor*>(processor->createEditor()));
    editor->setSize(w, h);

    TempoTimeSignatureMap tempo;
    if (chart.isNotEmpty()) EditorRenderHarness::loadChart(*editor, chart, parts, asPart, tempo);
    EditorRenderHarness::setBeat(*editor, beat);
    EditorRenderHarness::setStrip(*editor, strip);
    EditorRenderHarness::setSong(songName);
    EditorRenderHarness::setStripView(*editor, stripStart, stripSpan, stripFollow);
    EditorRenderHarness::setWrite(*editor, write, edit, view);
    EditorRenderHarness::setPickers(*editor, pickerFound, pickerOn, pickerDiffs);
    EditorRenderHarness::setFlam(*editor, flam);
    EditorRenderHarness::setReaperUi(*editor, reaperUi, mapped);
    Waveform::Peaks peaks;
    if (audioPath.isNotEmpty())
    {
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(audioPath);
        if (!reaperUi) { std::cerr << "--audio needs --reaper\n"; return 2; }
        if (!EditorRenderHarness::loadPeaks(*editor, file, tempo, peaks)) { std::cerr << "could not read " << audioPath << "\n"; return 2; }
        EditorRenderHarness::setWaveformLayer(*editor);
    }
    EditorRenderHarness::step(*editor, frames);
    if (audioPath.isNotEmpty()) EditorRenderHarness::setWaveformPeaks(*editor, peaks);
    EditorRenderHarness::playUpTo(*editor, beat, playLead, audioPath.isNotEmpty() ? &peaks : nullptr);
    EditorRenderHarness::setSpeed(*editor, speed, keepPitch);
    EditorRenderHarness::openMenu(*editor, openWhich);
    EditorRenderHarness::hover(*editor, hoverWhich);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(20);

    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);

    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(outPath);
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat png;
    if (!os.openedOk() || !png.writeImageToStream(image, os)) { std::cerr << "could not write " << outPath << "\n"; return 1; }
    os.flush();
    std::cout << "wrote " << out.getFullPathName() << " (" << image.getWidth() << "x" << image.getHeight() << ")\n";

    editor.reset();
    return 0;
}
