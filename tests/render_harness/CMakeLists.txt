cmake_minimum_required(VERSION 3.22)
project(ChartchoticRenderHarness VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE (submodule in repo)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/JUCE ${CMAKE_BINARY_DIR}/JUCE)

set(REPO_ROOT   ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(SOURCE_ROOT ${REPO_ROOT}/Chartchotic/Source)
set(ASSET_GEN    ${REPO_ROOT}/assets/generated)
set(ASSET_STATIC ${REPO_ROOT}/assets/static)

juce_add_console_app(render_harness PRODUCT_NAME "Chartchotic Render Harness")

# Renderer stack only — no plugin processor, no Midi processing chain, no REAPER.
target_sources(render_harness PRIVATE
    render_main.cpp
    ${SOURCE_ROOT}/Visual/Renderers/SceneRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/NoteRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/SustainRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/GridlineRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/AnimationRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/TextEventRenderer.cpp
    ${SOURCE_ROOT}/Visual/Renderers/WaveformRenderer.cpp
    ${SOURCE_ROOT}/Visual/Art/TrackRenderer.cpp
    ${SOURCE_ROOT}/Visual/Art/ProceduralTrackArt.cpp
    ${SOURCE_ROOT}/Visual/Art/BarGemArt.cpp
    ${SOURCE_ROOT}/Visual/Managers/AssetManager.cpp
    ${SOURCE_ROOT}/Visual/Geometry/PositionMath.cpp
    ${SOURCE_ROOT}/Visual/Geometry/RenderTypeConfig.cpp
    ${SOURCE_ROOT}/Visual/Geometry/HitTestMapper.cpp
    ${SOURCE_ROOT}/Visual/Utils/FrameRenderer.cpp
    ${SOURCE_ROOT}/Visual/UtilityStripComponent.cpp
)

target_include_directories(render_harness PRIVATE
    ${SOURCE_ROOT}
    ${CMAKE_CURRENT_SOURCE_DIR}
)

juce_generate_juce_header(render_harness)

# Binary data — mirrors the main plugin's ChartchoticData list so every
# BinaryData symbol AssetManager / TrackRenderer reference resolves.
juce_add_binary_data(RenderHarnessData
    NAMESPACE BinaryData
    SOURCES
        # Fonts
        ${ASSET_STATIC}/fonts/TurretRoad-Bold.ttf
        ${ASSET_STATIC}/fonts/TurretRoad-Medium.ttf
        ${ASSET_STATIC}/fonts/RussoOne-Regular.ttf
        ${ASSET_STATIC}/fonts/ChakraPetch-Medium.ttf
        # UI / branding
        ${ASSET_STATIC}/backgrounds/background.png
        ${ASSET_STATIC}/backgrounds/background_red.jpg
        ${ASSET_STATIC}/icons/icon_guitar.png
        ${ASSET_STATIC}/icons/icon_bass.png
        ${ASSET_STATIC}/icons/icon_keys.png
        ${ASSET_STATIC}/icons/icon_vocals.png
        ${ASSET_STATIC}/icons/icon_drums.png
        ${ASSET_STATIC}/icons/icon_snap_magnet.svg
        ${ASSET_STATIC}/icons/icon_cursor.svg
        ${ASSET_STATIC}/icons/icon_metronome.svg
        ${ASSET_STATIC}/icons/icon_tuning_fork.svg
        ${ASSET_STATIC}/icons/icon_waveform.svg
        ${ASSET_STATIC}/icons/icon_palette.svg
        ${ASSET_STATIC}/icons/icon_chevron_right.svg
        ${ASSET_STATIC}/icons/icon_eye.svg
        ${ASSET_STATIC}/icons/discoball.jpg
        # Default highway textures
        ${ASSET_STATIC}/highways/kanaizo_amber.png
        ${ASSET_STATIC}/highways/kanaizo_darkwood.png
        ${ASSET_STATIC}/highways/gothic_default.png
        ${ASSET_STATIC}/highways/kanaizo_ornate.png
        ${ASSET_STATIC}/highways/kanaizo_BlueCaustic.png
        ${ASSET_STATIC}/highways/kanaizo_FretWood.png
        ${ASSET_STATIC}/highways/kanaizo_BlueMagentaHex.png
        ${ASSET_STATIC}/highways/kanaizo_IcyMetal.png
        ${ASSET_STATIC}/highways/kanaizo_BrightRadiated.png
        ${ASSET_STATIC}/highways/kanaizo_ModernHueistic.png
        ${ASSET_STATIC}/highways/kanaizo_RedCaustic.png
        ${ASSET_STATIC}/highways/kanaizo_ScratchedRegular.png
        # Notes (generated from PDFs)
        ${ASSET_GEN}/notes/note_blue.png
        ${ASSET_GEN}/notes/note_green.png
        ${ASSET_GEN}/notes/note_orange.png
        ${ASSET_GEN}/notes/note_red.png
        ${ASSET_GEN}/notes/note_white.png
        ${ASSET_GEN}/notes/note_yellow.png
        ${ASSET_GEN}/notes/hopo_blue.png
        ${ASSET_GEN}/notes/hopo_green.png
        ${ASSET_GEN}/notes/hopo_orange.png
        ${ASSET_GEN}/notes/hopo_red.png
        ${ASSET_GEN}/notes/hopo_white.png
        ${ASSET_GEN}/notes/hopo_yellow.png
        ${ASSET_GEN}/notes/cym_blue.png
        ${ASSET_GEN}/notes/cym_green.png
        ${ASSET_GEN}/notes/cym_red.png
        ${ASSET_GEN}/notes/cym_white.png
        ${ASSET_GEN}/notes/cym_yellow.png
        # Elite hi-hat cymbals (extracted gold art, used as-is)
        ${ASSET_GEN}/cymbals/cym_hihat_closed.png
        ${ASSET_GEN}/cymbals/cym_hihat_open.png
        # Ghost cursor templates
        ${ASSET_GEN}/templates/note_blank.png
        ${ASSET_GEN}/templates/hopo_blank.png
        ${ASSET_GEN}/templates/cym_blank.png
        ${ASSET_GEN}/templates/bar_blank.png
        # Bars
        ${ASSET_GEN}/bars/bar_kick.png
        ${ASSET_GEN}/bars/bar_kick_2x.png
        ${ASSET_GEN}/bars/bar_open.png
        ${ASSET_GEN}/bars/bar_white.png
        # Overlays
        ${ASSET_GEN}/overlays/overlay_note_ghost.png
        ${ASSET_GEN}/overlays/overlay_cym_ghost.png
        ${ASSET_GEN}/overlays/overlay_note_tap.png
        ${ASSET_GEN}/overlays/overlay_cym_accent.png
        ${ASSET_GEN}/overlays/overlay_note_accent.png
        # Sustains
        ${ASSET_GEN}/sustains/sustain_open.png
        ${ASSET_GEN}/sustains/sustain_open_white.png
        # Lanes
        ${ASSET_GEN}/lanes/lane_end.png
        ${ASSET_GEN}/lanes/lane_mid.png
        ${ASSET_GEN}/lanes/lane_start.png
        # Track layers
        ${ASSET_GEN}/ui/sidebars.png
        ${ASSET_GEN}/ui/lane_lines_guitar.png
        ${ASSET_GEN}/ui/lane_lines_drums.png
        ${ASSET_GEN}/ui/strikeline_guitar.png
        ${ASSET_GEN}/ui/strikeline_drums.png
        ${ASSET_GEN}/ui/strikeline_connectors.png
        ${ASSET_GEN}/ui/kick_smashers.png
        # Hit animations — flares
        ${ASSET_GEN}/hits/hit_flare_blue.png
        ${ASSET_GEN}/hits/hit_flare_green.png
        ${ASSET_GEN}/hits/hit_flare_orange.png
        ${ASSET_GEN}/hits/hit_flare_red.png
        ${ASSET_GEN}/hits/hit_flare_yellow.png
        ${ASSET_GEN}/hits/hit_flare_white.png
        # Hit animations — flash frames
        ${ASSET_GEN}/hits/hit_flash_1.png
        ${ASSET_GEN}/hits/hit_flash_2.png
        ${ASSET_GEN}/hits/hit_flash_3.png
        ${ASSET_GEN}/hits/hit_flash_4.png
        ${ASSET_GEN}/hits/hit_flash_5.png
        # Hit animations — kick frames (static)
        ${ASSET_STATIC}/hits/hit_kick_1.png
        ${ASSET_STATIC}/hits/hit_kick_2.png
        ${ASSET_STATIC}/hits/hit_kick_3.png
        ${ASSET_STATIC}/hits/hit_kick_4.png
        ${ASSET_STATIC}/hits/hit_kick_5.png
        ${ASSET_STATIC}/hits/hit_kick_6.png
        ${ASSET_STATIC}/hits/hit_kick_7.png
        # Hit animations — open frames (static)
        ${ASSET_STATIC}/hits/hit_open_1.png
        ${ASSET_STATIC}/hits/hit_open_2.png
        ${ASSET_STATIC}/hits/hit_open_3.png
        ${ASSET_STATIC}/hits/hit_open_4.png
        ${ASSET_STATIC}/hits/hit_open_5.png
        ${ASSET_STATIC}/hits/hit_open_6.png
        ${ASSET_STATIC}/hits/hit_open_7.png
)

target_compile_definitions(render_harness PRIVATE
    JUCE_STANDALONE_APPLICATION=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JucePlugin_Name="Chartchotic"
    JucePlugin_Build_VST3=0
    JucePlugin_Build_AU=0
)

target_link_libraries(render_harness PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_processors
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    RenderHarnessData
)

if(APPLE)
    target_link_libraries(render_harness PRIVATE
        "-framework Foundation"
        "-framework Cocoa"
    )
endif()

# --- editor_render: the real plugin window, rendered offscreen (see editor_main.cpp) ---
# Built from the plugin's own source and asset lists, so it draws exactly what ships.
include(${REPO_ROOT}/cmake/ChartchoticSources.cmake)
file(READ "${REPO_ROOT}/VERSION" EDITOR_RENDER_VERSION)
string(STRIP "${EDITOR_RENDER_VERSION}" EDITOR_RENDER_VERSION)

juce_add_console_app(editor_render PRODUCT_NAME "Chartchotic Editor Render")
target_sources(editor_render PRIVATE editor_main.cpp ${CHARTCHOTIC_SOURCES})
target_include_directories(editor_render PRIVATE
    ${SOURCE_ROOT}
    ${REPO_ROOT}/third_party/reaper-sdk/sdk
)
juce_generate_juce_header(editor_render)

juce_add_binary_data(EditorRenderData NAMESPACE BinaryData SOURCES ${CHARTCHOTIC_ASSETS})

target_compile_definitions(editor_render PRIVATE
    # The plugin's debug build: the standalone chart loader only exists under DEBUG.
    DEBUG=1
    # Lets the harness run the message loop between frames, so async updates land.
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STANDALONE_APPLICATION=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JucePlugin_Name="Chartchotic"
    JucePlugin_VersionString="${EDITOR_RENDER_VERSION}"
    JucePlugin_IsSynth=0
    JucePlugin_IsMidiEffect=0
    JucePlugin_WantsMidiInput=1
    JucePlugin_ProducesMidiOutput=0
    JucePlugin_Enable_ARA=0
    JucePlugin_Build_VST=0
    JucePlugin_Build_VST3=0
    JucePlugin_Build_AU=0
    JucePlugin_Build_LV2=0
    JucePlugin_Build_Standalone=0
    CHARTCHOTIC_BUILD_CHANNEL="DEV"
    CHARTCHOTIC_VERSION_STRING="${EDITOR_RENDER_VERSION}"
    CHARTCHOTIC_MIDI_ASSET_DIR="${REPO_ROOT}/assets/midi"
)
if(APPLE)
    target_compile_options(editor_render PRIVATE -Wno-deprecated-declarations)
endif()

target_link_libraries(editor_render PRIVATE
    EditorRenderData
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)
