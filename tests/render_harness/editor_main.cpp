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
//     --chart NAME        file stem in assets/midi (default: the first chart, as standalone opens)
//     --parts A,B         only these parts' highways, by display name (Drums, Guitar, Bass...)
//     --beat QN           playhead, in quarter notes from the start (default 0)
//     --write             write mode on
//     --edit              edit (select) submode instead of draw
//     --view V            notes | phrase | sections | tempo
//     --strip 0|1         utility strip shown (default 1)
//     --set KEY=VALUE     a property on the plugin's state tree before the editor opens (repeatable)
//     --frames N          frames stepped before the snapshot (default 4)
//     --picker-parts A,B  the header's part picker in multi-select, as REAPER discovery fills it
//     --picker-on A,B     which of those are switched on (default: all)
//     --picker-diffs XH   the difficulty picker in multi-select, these difficulties on

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

class EditorRenderHarness
{
public:
    // Loads as the standalone chart picker does, then keeps only the named parts' highways, in
    // the order given. An empty list keeps every part the file has.
    static void loadChart(ChartchoticAudioProcessorEditor& ed, const juce::String& name,
                          const juce::StringArray& parts)
    {
        auto& d = ed.debug;
        for (int i = 1; i < (int)d.chartEntries.size(); ++i)
        {
            const auto& file = d.chartEntries[(size_t)i].file;
            if (!file.getFileNameWithoutExtension().equalsIgnoreCase(name)) continue;

            d.playbackController.setChartIndex(i);
            d.loadDebugChart(i);

            juce::MemoryBlock data;
            file.loadFileAsData(data);
            auto chart = DebugMidiFilePlayer::loadMidiFile((const char*)data.getData(), (int)data.getSize());

            juce::StringArray found;
            for (auto p : chart.foundParts) found.add(getPartDisplayName(p));
            std::cout << name << ": parts " << found.joinIntoString(", ") << "\n";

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
            ed.toolbar.enableMultiDifficultyMode(true);
            ed.toolbar.setEnabledDifficulties(skills);
        }
    }

    static void step(ChartchoticAudioProcessorEditor& ed, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            ed.onFrame();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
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
    juce::StringArray parts, pickerFound, pickerOn;
    juce::String pickerDiffs;
    int w = 1200, h = 760, frames = 4;
    float scale = 2.0f;
    double beat = 0.0;
    bool write = false, edit = false, strip = true;
    std::vector<std::pair<juce::String, juce::String>> sets;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a(argv[i]);
        auto next = [&]() { return i + 1 < argc ? juce::String(argv[++i]) : juce::String(); };
        if      (a == "--size")   { w = next().getIntValue(); h = next().getIntValue(); }
        else if (a == "--scale")  scale = next().getFloatValue();
        else if (a == "--chart")  chart = next();
        else if (a == "--parts")  parts.addTokens(next(), ",", "");
        else if (a == "--beat")   beat = next().getDoubleValue();
        else if (a == "--write")  write = true;
        else if (a == "--edit")   edit = true;
        else if (a == "--view")   view = next();
        else if (a == "--strip")  strip = next().getIntValue() != 0;
        else if (a == "--frames") frames = next().getIntValue();
        else if (a == "--picker-parts") pickerFound.addTokens(next(), ",", "");
        else if (a == "--picker-on")    pickerOn.addTokens(next(), ",", "");
        else if (a == "--picker-diffs") pickerDiffs = next();
        else if (a == "--set")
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
        processor->getState().setProperty(juce::Identifier(k), parseValue(v), nullptr);

    std::unique_ptr<ChartchoticAudioProcessorEditor> editor(
        dynamic_cast<ChartchoticAudioProcessorEditor*>(processor->createEditor()));
    editor->setSize(w, h);

    if (chart.isNotEmpty()) EditorRenderHarness::loadChart(*editor, chart, parts);
    EditorRenderHarness::setBeat(*editor, beat);
    EditorRenderHarness::setStrip(*editor, strip);
    EditorRenderHarness::setWrite(*editor, write, edit, view);
    EditorRenderHarness::setPickers(*editor, pickerFound, pickerOn, pickerDiffs);
    EditorRenderHarness::step(*editor, frames);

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
