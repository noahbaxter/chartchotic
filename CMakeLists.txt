cmake_minimum_required(VERSION 3.22)

# Read version from VERSION file (may contain prerelease suffix like 1.3.0-beta.1)
file(READ "${CMAKE_SOURCE_DIR}/VERSION" CHARTCHOTIC_VERSION_RAW)
string(STRIP "${CHARTCHOTIC_VERSION_RAW}" CHARTCHOTIC_VERSION_RAW)
string(REGEX REPLACE "-.*$" "" CHARTCHOTIC_VERSION "${CHARTCHOTIC_VERSION_RAW}")

project(Chartchotic VERSION ${CHARTCHOTIC_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build channel: DEV, BETA, or RELEASE (passed via -DBUILD_CHANNEL=...)
if(NOT DEFINED BUILD_CHANNEL)
    set(BUILD_CHANNEL "DEV")
endif()

# Version string: full version including prerelease suffix (passed via -DVERSION_STRING=...)
# For local dev builds, generate a timestamped version automatically
if(NOT DEFINED VERSION_STRING)
    if(BUILD_CHANNEL STREQUAL "DEV")
        # Timestamp and hash are written to a header at build time so they
        # refresh on every build, not just on CMake configure.
        set(_gen_script "${CMAKE_BINARY_DIR}/gen_build_info.cmake")
        set(_build_info_h "${CMAKE_BINARY_DIR}/generated/BuildInfo.h")
        set(_script_content [=[
string(TIMESTAMP _ts "%b%d-%Hh%M")
execute_process(COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "@_SRC_DIR@"
    OUTPUT_VARIABLE _sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(_sha STREQUAL "")
    set(_sha "local")
endif()
file(WRITE "@_OUT_FILE@"
    "#pragma once\n"
    "#define CHARTCHOTIC_BUILD_TIMESTAMP \"${_ts}\"\n"
    "#define CHARTCHOTIC_BUILD_SHA \"${_sha}\"\n")
]=])
        string(REPLACE "@_SRC_DIR@" "${CMAKE_SOURCE_DIR}" _script_content "${_script_content}")
        string(REPLACE "@_OUT_FILE@" "${_build_info_h}" _script_content "${_script_content}")
        file(WRITE "${_gen_script}" "${_script_content}")
        add_custom_target(BuildInfo ALL
            COMMAND ${CMAKE_COMMAND} -P "${_gen_script}"
            BYPRODUCTS "${_build_info_h}"
            COMMENT "Generating build timestamp"
            VERBATIM
        )
        set(VERSION_STRING "${CHARTCHOTIC_VERSION}-dev")
    else()
        set(VERSION_STRING "${CHARTCHOTIC_VERSION_RAW}")
    endif()
endif()

# Stage the vendored REAPER VST3 interface header into the (gitignored) SDK path
# so the build is self-contained on any checkout. CI used to copy this by hand;
# doing it at configure time keeps the generic release hub working too.
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/.ci/reaper-headers/reaper_vst3_interfaces.h"
     DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/third_party/reaper-sdk/sdk")

# Suppress warnings from JUCE (third-party code)
set(_saved_cxx_flags "${CMAKE_CXX_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -w")
add_subdirectory(third_party/JUCE)
set(CMAKE_CXX_FLAGS "${_saved_cxx_flags}")

# Plugin definition
juce_add_plugin(Chartchotic
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Dichotic Studios"
    BUNDLE_ID "com.dichoticstudios.chartchotic"
    PLUGIN_MANUFACTURER_CODE Dich
    PLUGIN_CODE ChPv
    FORMATS VST3 AU LV2 Standalone
    PRODUCT_NAME "Chartchotic"
    PLUGIN_DESC "A tool for visualizing midi as guitar/drum game charts"

    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_CURL TRUE

    VST3_CATEGORIES Tools
    LV2URI https://dichoticstudios.com/plugins/chartchotic
)

juce_generate_juce_header(Chartchotic)

# Source files and assets: listed in cmake/ChartchoticSources.cmake, shared with the editor render harness.
include(cmake/ChartchoticSources.cmake)
target_sources(Chartchotic PRIVATE ${CHARTCHOTIC_SOURCES})

juce_add_binary_data(ChartchoticData
    NAMESPACE BinaryData
    SOURCES ${CHARTCHOTIC_ASSETS}
)

# REAPER SDK header path
target_include_directories(Chartchotic
    PRIVATE
        ${CMAKE_SOURCE_DIR}/third_party/reaper-sdk/sdk
        ${CMAKE_BINARY_DIR}/generated
)
if(TARGET BuildInfo)
    add_dependencies(Chartchotic BuildInfo)
endif()

# Compile definitions
target_compile_definitions(Chartchotic
    PUBLIC
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
    PRIVATE
        CHARTCHOTIC_BUILD_CHANNEL="${BUILD_CHANNEL}"
        CHARTCHOTIC_VERSION_STRING="${VERSION_STRING}"
        CHARTCHOTIC_MIDI_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets/midi"
)

# Link libraries
target_link_libraries(Chartchotic
    PRIVATE
        ChartchoticData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

# Platform-specific flags
if(APPLE)
    target_compile_options(Chartchotic PRIVATE
        -Wno-deprecated-declarations
    )
endif()

# --- Standard (non-REAPER) variant for local dev testing only ---
if(BUILD_STD)
juce_add_plugin(ChartchoticStd
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Dichotic Studios"
    BUNDLE_ID "com.dichoticstudios.chartchotic-std"
    PLUGIN_MANUFACTURER_CODE Dich
    PLUGIN_CODE ChSt
    FORMATS VST3 AU
    PRODUCT_NAME "Chartchotic Std"
    PLUGIN_DESC "Chartchotic — standard DAW mode (no REAPER integration)"

    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_CURL TRUE

    VST3_CATEGORIES Tools
)

juce_generate_juce_header(ChartchoticStd)

# Reuse the same source files
get_target_property(_chartchotic_sources Chartchotic SOURCES)
target_sources(ChartchoticStd PRIVATE ${_chartchotic_sources})

target_include_directories(ChartchoticStd
    PRIVATE
        ${CMAKE_SOURCE_DIR}/third_party/reaper-sdk/sdk
        ${CMAKE_BINARY_DIR}/generated
)
if(TARGET BuildInfo)
    add_dependencies(ChartchoticStd BuildInfo)
endif()

target_compile_definitions(ChartchoticStd
    PUBLIC
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
    PRIVATE
        CHARTCHOTIC_BUILD_CHANNEL="${BUILD_CHANNEL}"
        CHARTCHOTIC_VERSION_STRING="${VERSION_STRING}"
        CHARTCHOTIC_MIDI_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets/midi"
        CHARTCHOTIC_DISABLE_REAPER=1
)

target_link_libraries(ChartchoticStd
    PRIVATE
        ChartchoticData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

if(APPLE)
    target_compile_options(ChartchoticStd PRIVATE
        -Wno-deprecated-declarations
    )
endif()
endif() # BUILD_STD
