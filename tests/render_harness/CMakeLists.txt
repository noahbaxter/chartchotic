cmake_minimum_required(VERSION 3.22)
project(ChartchoticRenderHarness VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE (submodule in repo)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/JUCE ${CMAKE_BINARY_DIR}/JUCE)

set(REPO_ROOT   ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(SOURCE_ROOT ${REPO_ROOT}/Chartchotic/Source)

# The plugin's own source and asset lists, so neither harness can drift from what ships.
include(${REPO_ROOT}/cmake/ChartchoticSources.cmake)

juce_add_console_app(render_harness PRODUCT_NAME "Chartchotic Render Harness")

# Renderer stack only: no plugin processor, no Midi processing chain, no REAPER. The harness
# drives SceneRenderer itself, so HighwayComponent stays out.
set(RENDER_HARNESS_SOURCES ${CHARTCHOTIC_SOURCES})
list(FILTER RENDER_HARNESS_SOURCES INCLUDE REGEX "/Chartchotic/Source/Visual/.*\\.cpp$")
list(FILTER RENDER_HARNESS_SOURCES EXCLUDE REGEX "/HighwayComponent\\.cpp$")
target_sources(render_harness PRIVATE render_main.cpp ${RENDER_HARNESS_SOURCES})

target_include_directories(render_harness PRIVATE
    ${SOURCE_ROOT}
    ${CMAKE_CURRENT_SOURCE_DIR}
)

juce_generate_juce_header(render_harness)

juce_add_binary_data(RenderHarnessData NAMESPACE BinaryData SOURCES ${CHARTCHOTIC_ASSETS})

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
# Built from the plugin's whole source and asset lists, so it draws exactly what ships.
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
