#include <catch2/catch_test_macros.hpp>

#include "Visual/ViewLayers.h"

using L = ViewLayers::Layer;
using S = ViewLayers::Surface;

TEST_CASE("ViewLayers - the table is indexed by its own enum", "[view]")
{
    for (int i = 0; i < ViewLayers::layerCount; ++i)
        REQUIRE((int)ViewLayers::table[(size_t)i].id == i);
}

TEST_CASE("ViewOptions - a layer is never on where it does not exist", "[view]")
{
    auto v = ViewOptions::defaults();
    v.set(L::Waveform, S::Strip, true);
    v.set(L::Strikeline, S::Strip, true);

    REQUIRE_FALSE(v.has(L::Waveform, S::Strip));
    REQUIRE_FALSE(v.has(L::Strikeline, S::Strip));
}

TEST_CASE("ViewOptions - defaults come from the table", "[view]")
{
    const auto v = ViewOptions::defaults();

    REQUIRE(v.has(L::Gems, S::Highway));
    REQUIRE(v.has(L::Gems, S::Strip));
    REQUIRE(v.has(L::Fills, S::Highway) == DEFAULT_SHOW_FILLS);
    REQUIRE_FALSE(v.has(L::Waveform, S::Highway));
}

TEST_CASE("ViewOptions - a 1.3 project migrates from its flag keys", "[view]")
{
    juce::ValueTree state("state");
    state.setProperty("showGems", false, nullptr);
    state.setProperty("showStrikeline", false, nullptr);

    const auto v = ViewOptions::fromState(state);

    REQUIRE_FALSE(v.has(L::Gems, S::Highway));
    REQUIRE_FALSE(v.has(L::Gems, S::Strip));
    REQUIRE_FALSE(v.has(L::Strikeline, S::Highway));
    REQUIRE(v.has(L::Bars, S::Highway));
}

TEST_CASE("ViewOptions - a flag an old project never saved takes the default, not on", "[view]")
{
    // Fills used to come back on for any project saved before showFills existed.
    const auto v = ViewOptions::fromState(juce::ValueTree("state"));
    REQUIRE(v.has(L::Fills, S::Highway) == DEFAULT_SHOW_FILLS);
}

TEST_CASE("ViewOptions - round trips through state, surfaces kept apart", "[view]")
{
    auto v = ViewOptions::defaults();
    v.set(L::Fills, S::Highway, false);
    v.set(L::Fills, S::Strip, true);
    v.set(L::Waveform, S::Highway, true);
    v.set(L::MeasureNumbers, S::Strip, false);

    juce::ValueTree state("state");
    v.writeTo(state);

    REQUIRE(ViewOptions::fromState(state) == v);
    // The legacy key follows the highway, for renderers and older builds that still read it.
    REQUIRE_FALSE((bool)state["showFills"]);
    REQUIRE((bool)state["showWaveform"]);
}

TEST_CASE("ViewOptions - the view child wins over stale legacy keys", "[view]")
{
    auto v = ViewOptions::defaults();
    v.set(L::Gems, S::Highway, false);

    juce::ValueTree state("state");
    v.writeTo(state);
    state.setProperty("showGems", true, nullptr);

    REQUIRE_FALSE(ViewOptions::fromState(state).has(L::Gems, S::Highway));
}

TEST_CASE("ViewOptions - a group off hides its layers and keeps their settings", "[view]")
{
    using G = ViewLayers::Group;
    auto v = ViewOptions::defaults();
    v.set(L::Fills, S::Highway, true);
    v.set(L::Bre, S::Highway, false);

    v.setGroup(G::Markings, S::Highway, false);
    REQUIRE_FALSE(v.has(L::Fills, S::Highway));
    REQUIRE(v.layerOn(L::Fills, S::Highway));
    REQUIRE_FALSE(v.layerOn(L::Bre, S::Highway));
    // Per surface: the strip's phrases still draw.
    REQUIRE(v.has(L::StarPower, S::Strip));

    v.setGroup(G::Markings, S::Highway, true);
    REQUIRE(v.has(L::Fills, S::Highway));
    REQUIRE_FALSE(v.has(L::Bre, S::Highway));
}

TEST_CASE("ViewOptions - group switches round trip, and legacy keys follow what draws", "[view]")
{
    using G = ViewLayers::Group;
    auto v = ViewOptions::defaults();
    v.setGroup(G::Scene, S::Highway, false);

    juce::ValueTree state("state");
    v.writeTo(state);

    const auto back = ViewOptions::fromState(state);
    REQUIRE(back == v);
    REQUIRE(back.layerOn(L::Strikeline, S::Highway));
    REQUIRE_FALSE((bool)state["showStrikeline"]);
}
