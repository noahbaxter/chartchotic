/*
    ==============================================================================

        ViewLayers.h
        Author: Noah Baxter

        What the highways and the utility strip draw. One table defines every
        layer: the View menu builds its rows from it, defaults come from it, and
        state is saved and loaded by walking it. Adding a layer is one row.

    ==============================================================================
*/

#pragma once

#include <array>
#include <bitset>
#include <juce_data_structures/juce_data_structures.h>
#include "Utils/DrawingConstants.h"

namespace ViewLayers
{
    // In menu order. Saved state goes by each row's key, never by this order.
    enum class Layer
    {
        Gems, Sustains, Bars, Lanes,
        StarPower, Solos, Fills, Activation, Bre,
        BeatLines, MeasureNumbers,
        SectionGates, TimeSigGates, TempoGates, DiscoGates,
        ChartNames, Sections, Hits, Surface, SideRails, LaneLines, Strikeline, Waveform,
        Count
    };
    inline constexpr int layerCount = (int)Layer::Count;

    enum class Surface { Highway, Strip };
    inline constexpr int surfaceCount = 2;

    // Markings are what Mark mode places; Scene is everything the notes sit in.
    enum class Group { Notes, Markings, Timing, Gates, Scene };
    inline constexpr int groupCount = 5;

    struct LayerInfo
    {
        Layer id;
        Group group;
        const char* label;
        const char* key;        // under the `view` child, suffixed .highway / .strip
        bool onHighway, onStrip;
        bool defaultOn;
        // The pre-2.0 flag the highway surface still writes, so renderers that read state
        // directly keep working and a 1.3 project migrates from it. Empty for new layers.
        const char* legacyKey;
    };

    inline constexpr std::array<LayerInfo, layerCount> table {{
        { Layer::Gems,           Group::Notes,    "Gems",               "gems",           true,  true,  true,  "showGems" },
        { Layer::Sustains,       Group::Notes,    "Sustains",           "sustains",       true,  false, true,  "showSustains" },
        { Layer::Bars,           Group::Notes,    "Bars",               "bars",           true,  false, true,  "showBars" },
        { Layer::Lanes,          Group::Notes,    "Rolls / trills",     "lanes",          true,  false, true,  "showLanes" },
        { Layer::StarPower,      Group::Markings, "Star power",         "starPower",      true,  true,  true,  "starPower" },
        { Layer::Solos,          Group::Markings, "Solos",              "solos",          true,  true,  true,  "" },
        { Layer::Fills,          Group::Markings, "Fills",              "fills",          true,  true,  DEFAULT_SHOW_FILLS, "showFills" },
        { Layer::Activation,     Group::Markings, "Activation",         "activation",     true,  false, DEFAULT_SHOW_ACTIVATION, "showActivation" },
        { Layer::Bre,            Group::Markings, "BRE",                "bre",            true,  true,  DEFAULT_SHOW_BRE, "showBre" },
        { Layer::BeatLines,      Group::Timing,   "Beat lines",         "beatLines",      true,  true,  true,  "showGridlines" },
        { Layer::MeasureNumbers, Group::Timing,   "Measure numbers",    "measureNumbers", true,  true,  true,  "" },
        { Layer::SectionGates,   Group::Gates,    "Section",            "sectionGates",   true,  false, false, "" },
        { Layer::TimeSigGates,   Group::Gates,    "Time signature",     "timeSigGates",   true,  false, false, "" },
        { Layer::TempoGates,     Group::Gates,    "Tempo",              "tempoGates",     true,  false, false, "" },
        { Layer::DiscoGates,     Group::Gates,    "Disco flip",         "discoGates",     true,  false, true,  "" },
        { Layer::ChartNames,     Group::Scene,    "Chart name",         "chartNames",     true,  true,  true,  "" },
        { Layer::Sections,       Group::Scene,    "Section name",       "sections",       true,  true,  true,  "showSectionBanner" },
        { Layer::Hits,           Group::Scene,    "Hit animations",     "hits",           true,  false, true,  "hitIndicators" },
        { Layer::Surface,        Group::Scene,    "Surface",            "surface",        true,  false, true,  "showHighway" },
        { Layer::SideRails,      Group::Scene,    "Side rails",         "sideRails",      true,  false, true,  "showTrack" },
        { Layer::LaneLines,      Group::Scene,    "Lane lines",         "laneLines",      true,  false, true,  "showLaneSeparators" },
        { Layer::Strikeline,     Group::Scene,    "Strikeline",         "strikeline",     true,  false, true,  "showStrikeline" },
        { Layer::Waveform,       Group::Scene,    "Waveform",           "waveform",       true,  false, false, "showWaveform" },
    }};

    // Keys stay as they were saved before the groups were renamed, so old projects read back.
    inline constexpr const char* groupLabels[groupCount] = { "Notes", "Markings", "Timing", "Gates", "Scene" };
    inline constexpr const char* groupKeys[groupCount]   = { "notes", "phrases", "timing", "gates", "board" };

    inline const LayerInfo& info(Layer l) { return table[(size_t)l]; }

    // The layer behind each GateKind, in that enum's order.
    inline constexpr std::array<Layer, GATE_KIND_COUNT> gateLayers {
        Layer::SectionGates, Layer::TimeSigGates, Layer::TempoGates, Layer::DiscoGates };

    inline constexpr std::array<bool, GATE_KIND_COUNT> gateDefaults()
    {
        std::array<bool, GATE_KIND_COUNT> on {};
        for (size_t k = 0; k < on.size(); ++k)
            on[k] = table[(size_t)gateLayers[k]].defaultOn;
        return on;
    }

    inline bool applies(Layer l, Surface s)
    {
        return s == Surface::Highway ? info(l).onHighway : info(l).onStrip;
    }

    inline const juce::Identifier viewTreeId { "view" };

    // Each mode keeps its own layers. Read keeps the original `view` child, so a project from
    // before the split opens with its layers as they were.
    enum class Mode { Read, Write, Mark };
    inline constexpr int modeCount = 3;
    inline const juce::Identifier modeTreeIds[modeCount] { "view", "viewWrite", "viewMark" };

    inline juce::String propertyName(Layer l, Surface s)
    {
        return juce::String(info(l).key) + (s == Surface::Highway ? ".highway" : ".strip");
    }

    inline juce::String groupPropertyName(Group g, Surface s)
    {
        return juce::String("group.") + groupKeys[(int)g] + (s == Surface::Highway ? ".highway" : ".strip");
    }
}

// Which layers are on, per surface, and which groups. A group is a switch over its layers, not
// a shortcut for setting them: turning one off hides its layers and keeps each one's own
// setting for when it comes back on. A layer that does not exist on a surface is never on there.
class ViewOptions
{
public:
    using Layer = ViewLayers::Layer;
    using Surface = ViewLayers::Surface;
    using Group = ViewLayers::Group;

    static ViewOptions defaults()
    {
        ViewOptions v;
        for (const auto& row : ViewLayers::table)
        {
            v.set(row.id, Surface::Highway, row.defaultOn);
            v.set(row.id, Surface::Strip, row.defaultOn);
        }
        v.set(Layer::Fills, Surface::Strip, DEFAULT_SHOW_FILLS_STRIP);
        // Watching keeps the board as the game draws it.
        v.set(Layer::MeasureNumbers, Surface::Highway, false);
        v.set(Layer::MeasureNumbers, Surface::Strip, false);
        v.groups.set();
        return v;
    }

    // Whether it draws: its own setting and its group's both on. What every renderer asks.
    bool has(Layer l, Surface s) const { return bits[index(l, s)] && groupOn(ViewLayers::info(l).group, s); }

    // Its own setting alone, whatever its group says. What the menu's layer checkboxes show.
    bool layerOn(Layer l, Surface s) const { return bits[index(l, s)]; }

    void set(Layer l, Surface s, bool on)
    {
        bits[index(l, s)] = on && ViewLayers::applies(l, s);
    }

    bool groupOn(Group g, Surface s) const { return groups[groupIndex(g, s)]; }
    void setGroup(Group g, Surface s, bool on) { groups[groupIndex(g, s)] = on; }

    bool operator==(const ViewOptions& o) const { return bits == o.bits && groups == o.groups; }
    bool operator!=(const ViewOptions& o) const { return !(*this == o); }

    // A project from before the `view` child is read from the old per-flag keys. A key it
    // never saved takes the table default, not "on", which is what used to turn fills on.
    static ViewOptions fromState(const juce::ValueTree& state,
                                 const juce::Identifier& treeId = ViewLayers::viewTreeId)
    {
        auto v = defaults();
        const auto tree = state.getChildWithName(treeId);

        for (const auto& row : ViewLayers::table)
        {
            for (auto s : { Surface::Highway, Surface::Strip })
            {
                if (!ViewLayers::applies(row.id, s)) continue;
                const auto name = ViewLayers::propertyName(row.id, s);

                if (tree.isValid() && tree.hasProperty(name))
                    v.set(row.id, s, (bool)tree[name]);
                else if (!tree.isValid() && juce::String(row.legacyKey).isNotEmpty()
                         && state.hasProperty(row.legacyKey))
                {
                    // A flag still at its default was never touched, and every new project
                    // writes them, so it says nothing about the strip's own default.
                    const bool flag = state[row.legacyKey];
                    if (s == Surface::Highway || flag != row.defaultOn) v.set(row.id, s, flag);
                }
            }
        }

        if (tree.isValid())
            for (int gi = 0; gi < ViewLayers::groupCount; ++gi)
                for (auto s : { Surface::Highway, Surface::Strip })
                {
                    const auto name = ViewLayers::groupPropertyName((Group)gi, s);
                    if (tree.hasProperty(name)) v.setGroup((Group)gi, s, (bool)tree[name]);
                }
        return v;
    }

    // The legacy keys are written too, for the view on screen: several renderers and the
    // interpreter still read them, and an older build opening the project sees the same view.
    void writeTo(juce::ValueTree& state, const juce::Identifier& treeId = ViewLayers::viewTreeId,
                 bool writeLegacyKeys = true) const
    {
        auto tree = state.getOrCreateChildWithName(treeId, nullptr);

        for (const auto& row : ViewLayers::table)
        {
            for (auto s : { Surface::Highway, Surface::Strip })
                if (ViewLayers::applies(row.id, s))
                    tree.setProperty(ViewLayers::propertyName(row.id, s), layerOn(row.id, s), nullptr);

            // What draws, group included, since the readers of these keys know nothing of groups.
            if (writeLegacyKeys && juce::String(row.legacyKey).isNotEmpty())
                state.setProperty(row.legacyKey, has(row.id, Surface::Highway), nullptr);
        }

        for (int gi = 0; gi < ViewLayers::groupCount; ++gi)
            for (auto s : { Surface::Highway, Surface::Strip })
                tree.setProperty(ViewLayers::groupPropertyName((Group)gi, s), groupOn((Group)gi, s), nullptr);
    }

private:
    static size_t index(Layer l, Surface s)
    {
        return (size_t)l * ViewLayers::surfaceCount + (s == Surface::Strip ? 1 : 0);
    }
    static size_t groupIndex(Group g, Surface s)
    {
        return (size_t)g * ViewLayers::surfaceCount + (s == Surface::Strip ? 1 : 0);
    }

    std::bitset<(size_t)ViewLayers::layerCount * ViewLayers::surfaceCount> bits;
    std::bitset<(size_t)ViewLayers::groupCount * ViewLayers::surfaceCount> groups;
};

// The three modes' layers. Write and Mark start as copies of Read the first time a project
// meets them, with the few layers that differ by mode set as each mode wants them.
class ViewSet
{
public:
    using Mode = ViewLayers::Mode;
    using Layer = ViewLayers::Layer;
    using Surface = ViewLayers::Surface;

    ViewOptions& operator[](Mode m)             { return modes[(size_t)m]; }
    const ViewOptions& operator[](Mode m) const { return modes[(size_t)m]; }

    static ViewSet fromState(const juce::ValueTree& state)
    {
        ViewSet set;
        set[Mode::Read] = ViewOptions::fromState(state);
        for (auto m : { Mode::Write, Mode::Mark })
        {
            const auto& id = ViewLayers::modeTreeIds[(int)m];
            if (state.getChildWithName(id).isValid())
                set[m] = ViewOptions::fromState(state, id);
            else
                set[m] = firstLook(set[Mode::Read], m);
        }
        return set;
    }

    // Every mode's own child; the legacy keys follow the one on screen.
    void writeTo(juce::ValueTree& state, Mode onScreen) const
    {
        for (int i = 0; i < ViewLayers::modeCount; ++i)
            modes[(size_t)i].writeTo(state, ViewLayers::modeTreeIds[i], (Mode)i == onScreen);
    }

private:
    std::array<ViewOptions, ViewLayers::modeCount> modes { ViewOptions::defaults(),
                                                           firstLook(ViewOptions::defaults(), Mode::Write),
                                                           firstLook(ViewOptions::defaults(), Mode::Mark) };

    // Authoring wants the bar numbers to place by and the fills it writes around. Hit animations
    // are for watching. Mark also gets the section, tempo and time signature gates it places.
    static ViewOptions firstLook(ViewOptions v, Mode m)
    {
        v.set(Layer::Hits, Surface::Highway, false);
        for (auto l : { Layer::MeasureNumbers, Layer::Fills })
            v.set(l, Surface::Highway, true);
        v.set(Layer::MeasureNumbers, Surface::Strip, true);
        if (m == Mode::Mark)
            for (auto l : { Layer::SectionGates, Layer::TimeSigGates, Layer::TempoGates })
                v.set(l, Surface::Highway, true);
        return v;
    }
};
