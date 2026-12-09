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

# Source files
target_sources(Chartchotic
    PRIVATE
        Chartchotic/Source/PluginProcessor.cpp
        Chartchotic/Source/PluginProcessor.h
        Chartchotic/Source/PluginEditor.cpp
        Chartchotic/Source/PluginEditor.h
        # Audio monitor (metronome and note samples)
        Chartchotic/Source/Audio/MonitorPlayer.cpp
        Chartchotic/Source/Audio/MonitorPlayer.h
        Chartchotic/Source/Audio/MonitorTriggers.h
        # Editor (PluginEditor delegates)
        Chartchotic/Source/Editor/AssetController.cpp
        Chartchotic/Source/Editor/AssetController.h
        Chartchotic/Source/Editor/FrameDataBuilder.cpp
        Chartchotic/Source/Editor/FrameDataBuilder.h
        Chartchotic/Source/Editor/SessionController.cpp
        Chartchotic/Source/Editor/SessionController.h
        Chartchotic/Source/Editor/AuthoringConfig.cpp
        Chartchotic/Source/Editor/AuthoringConfig.h
        Chartchotic/Source/Editor/AuthoringControllerBase.h
        Chartchotic/Source/Editor/AuthoringTypes.h
        Chartchotic/Source/Editor/AuthoringUtils.h
        Chartchotic/Source/Editor/WriteController.cpp
        Chartchotic/Source/Editor/WriteController.h
        Chartchotic/Source/Editor/CommandMapper.cpp
        Chartchotic/Source/Editor/CommandMapper.h
        Chartchotic/Source/Editor/SelectionMath.h
        Chartchotic/Source/Editor/Shortcuts.cpp
        Chartchotic/Source/Editor/Shortcuts.h
        Chartchotic/Source/Editor/LaneMath.h
        Chartchotic/Source/Editor/ModifierSlots.h
        Chartchotic/Source/Editor/EditController.cpp
        Chartchotic/Source/Editor/EditController.h
        Chartchotic/Source/Editor/InteractionController.cpp
        Chartchotic/Source/Editor/InteractionController.h
        Chartchotic/Source/Editor/NoteEditor.cpp
        Chartchotic/Source/Editor/NoteEditor.h
        Chartchotic/Source/Editor/PhraseWriter.cpp
        Chartchotic/Source/Editor/PhraseWriter.h
        Chartchotic/Source/Export/BackgroundGenerator.cpp
        Chartchotic/Source/Export/BackgroundGenerator.h
        Chartchotic/Source/Export/ChartExporter.cpp
        Chartchotic/Source/Export/ChartExporter.h
        Chartchotic/Source/Export/ChartMidiWriter.cpp
        Chartchotic/Source/Export/ChartMidiWriter.h
        Chartchotic/Source/Export/ChartSettings.h
        Chartchotic/Source/Export/ExportDialogComponent.cpp
        Chartchotic/Source/Export/ExportWindow.h
        Chartchotic/Source/Export/IconPreview.cpp
        Chartchotic/Source/Export/IconPreview.h
        Chartchotic/Source/Export/ExportDialogComponent.h
        Chartchotic/Source/Export/SngPacker.cpp
        Chartchotic/Source/Export/SngPacker.h
        Chartchotic/Source/Host/ReaperVST3.h
        # DebugTools
        Chartchotic/Source/DebugTools/DebugEditorController.cpp
        Chartchotic/Source/DebugTools/DebugEditorController.h
        Chartchotic/Source/DebugTools/FrameProfileLogger.h
        Chartchotic/Source/DebugTools/DebugMidiFilePlayer.h
        Chartchotic/Source/DebugTools/DebugPlaybackController.h
        Chartchotic/Source/DebugTools/Logger.h
        Chartchotic/Source/DebugTools/DataGenerators.h
        # Midi
        Chartchotic/Source/Midi/ChartTextEvent.h
        Chartchotic/Source/Midi/InstrumentSlot.h
        Chartchotic/Source/Midi/InstrumentSession.cpp
        Chartchotic/Source/Midi/InstrumentSession.h
        Chartchotic/Source/Midi/ChartCoda.h
        # Midi / Discovery
        Chartchotic/Source/Midi/Discovery/TrackDiscovery.h
        Chartchotic/Source/Midi/Discovery/ReaperGlobalDiscovery.h
        Chartchotic/Source/Midi/Discovery/ReaperLocalDiscovery.h
        Chartchotic/Source/Midi/Discovery/ManualDiscovery.h
        # Midi / Providers (DAW-agnostic)
        Chartchotic/Source/Midi/Providers/TrackNoteProvider.h
        Chartchotic/Source/Midi/Providers/ReaperTrackNoteProvider.h
        Chartchotic/Source/Midi/Providers/MidiFileNoteProvider.h
        # Midi / Processing
        Chartchotic/Source/Midi/Processing/MidiInterpreter.cpp
        Chartchotic/Source/Midi/Processing/MidiInterpreter.h
        Chartchotic/Source/Midi/Processing/MidiProcessor.cpp
        Chartchotic/Source/Midi/Processing/MidiProcessor.h
        Chartchotic/Source/Midi/Processing/NoteProcessor.cpp
        Chartchotic/Source/Midi/Processing/NoteProcessor.h
        Chartchotic/Source/Midi/Processing/SharedTrackData.h
        Chartchotic/Source/Midi/Processing/TrackResolver.cpp
        Chartchotic/Source/Midi/Processing/TrackResolver.h
        # Midi / Providers / REAPER
        Chartchotic/Source/Midi/Providers/REAPER/MidiCache.cpp
        Chartchotic/Source/Midi/Providers/REAPER/MidiCache.h
        Chartchotic/Source/Midi/Providers/REAPER/ReaperApiHelpers.h
        Chartchotic/Source/Midi/Providers/REAPER/ReaperMidiProvider.cpp
        Chartchotic/Source/Midi/Providers/REAPER/ReaperMidiProvider.h
        Chartchotic/Source/Midi/Providers/REAPER/ReaperMidiWriter.cpp
        Chartchotic/Source/Midi/Providers/REAPER/ReaperMidiWriter.h
        Chartchotic/Source/Midi/Providers/REAPER/ReaperItemManager.cpp
        Chartchotic/Source/Midi/Providers/REAPER/ReaperItemManager.h
        Chartchotic/Source/Midi/Providers/REAPER/ReaperNoteFetcher.cpp
        Chartchotic/Source/Midi/Providers/REAPER/ReaperNoteFetcher.h
        # Midi / Providers
        Chartchotic/Source/Midi/Providers/MidiWriter.h
        # Midi / Pipelines
        Chartchotic/Source/Midi/Pipelines/MidiPipeline.h
        Chartchotic/Source/Midi/Pipelines/MidiPipelineFactory.cpp
        Chartchotic/Source/Midi/Pipelines/MidiPipelineFactory.h
        Chartchotic/Source/Midi/Pipelines/ReaperMidiPipeline.cpp
        Chartchotic/Source/Midi/Pipelines/ReaperMidiPipeline.h
        Chartchotic/Source/Midi/Pipelines/StandardMidiPipeline.cpp
        Chartchotic/Source/Midi/Pipelines/StandardMidiPipeline.h
        # Midi / Utils
        Chartchotic/Source/Midi/Utils/GemCalculator.cpp
        Chartchotic/Source/Midi/Utils/GemCalculator.h
        Chartchotic/Source/Midi/Utils/InstrumentMapper.h
        Chartchotic/Source/Midi/Utils/MidiConstants.h
        Chartchotic/Source/Midi/Utils/MidiTypes.h
        Chartchotic/Source/Midi/Utils/PPQ.h
        Chartchotic/Source/Midi/Utils/TempoTimeSignatureEventHelper.h
        Chartchotic/Source/Midi/Utils/TimeConverter.h
        Chartchotic/Source/DebugTools/ClipReadLog.h
        Chartchotic/Source/Visual/Utils/WaveformTuning.h
        Chartchotic/Source/Visual/ViewLayers.h
        Chartchotic/Source/UI/ViewMenuPanel.h
        # Audio (waveform view)
        Chartchotic/Source/Audio/WaveformPeaks.h
        Chartchotic/Source/Audio/WaveformBands.h
        Chartchotic/Source/Audio/ReaperWaveformProvider.cpp
        Chartchotic/Source/Audio/ReaperWaveformProvider.h
        Chartchotic/Source/Audio/WaveformSourcePool.h
        # Host (REAPER integration)
        Chartchotic/Source/Host/ReaperIntegration.cpp
        Chartchotic/Source/Host/ReaperIntegration.h
        Chartchotic/Source/Host/ReaperTrackDetector.cpp
        Chartchotic/Source/Host/ReaperTrackDetector.h
        Chartchotic/Source/Host/PlayRateMath.h
        Chartchotic/Source/Host/ReaperPlayRate.h
        Chartchotic/Source/Host/ReaperVST2Extensions.cpp
        Chartchotic/Source/Host/ReaperVST2Extensions.h
        Chartchotic/Source/Host/ReaperVST3Extensions.cpp
        Chartchotic/Source/Host/ReaperVST3Extensions.h
        Chartchotic/Source/Host/TrackInfoListener.cpp
        Chartchotic/Source/Host/TrackInfoListener.h
        # Visual / Renderers
        Chartchotic/Source/Visual/Renderers/AnimationRenderer.cpp
        Chartchotic/Source/Visual/Renderers/AnimationRenderer.h
        Chartchotic/Source/Visual/Renderers/SceneRenderer.cpp
        Chartchotic/Source/Visual/Renderers/SceneRenderer.h
        Chartchotic/Source/Visual/Renderers/GridlineRenderer.cpp
        Chartchotic/Source/Visual/Renderers/GridlineRenderer.h
        Chartchotic/Source/Visual/Renderers/TextEventRenderer.cpp
        Chartchotic/Source/Visual/Renderers/TextEventRenderer.h
        Chartchotic/Source/Visual/Renderers/WaveformRenderer.cpp
        Chartchotic/Source/Visual/Renderers/WaveformRenderer.h
        Chartchotic/Source/Visual/Art/TrackRenderer.cpp

        Chartchotic/Source/Visual/Art/ProceduralTrackArt.cpp
        Chartchotic/Source/Visual/Art/BarGemArt.cpp
        Chartchotic/Source/Visual/Art/BarGemArt.h
        Chartchotic/Source/Visual/Art/GemIconArt.h
        Chartchotic/Source/Visual/Art/TrackRenderer.h
        Chartchotic/Source/Visual/HighwayComponent.cpp
        Chartchotic/Source/Visual/HighwayComponent.h
        Chartchotic/Source/Visual/HighwaySlot.h
        Chartchotic/Source/Visual/PhraseMath.h
        Chartchotic/Source/Visual/UtilityStripComponent.cpp
        Chartchotic/Source/Visual/UtilityStripComponent.h
        Chartchotic/Source/Visual/TrackImageCache.h
        Chartchotic/Source/Visual/Renderers/NoteRenderer.cpp
        Chartchotic/Source/Visual/Renderers/NoteRenderer.h
        Chartchotic/Source/Visual/Renderers/SustainRenderer.cpp
        Chartchotic/Source/Visual/Renderers/SustainRenderer.h
        # Visual / Utils
        Chartchotic/Source/Visual/Utils/DrawingConstants.h
        Chartchotic/Source/Visual/Utils/Frame.h
        Chartchotic/Source/Visual/Utils/GemLookup.h
        Chartchotic/Source/Visual/Utils/FrameRenderer.cpp
        Chartchotic/Source/Visual/Utils/FrameRenderer.h
        Chartchotic/Source/Visual/Geometry/PositionConstants.h
        Chartchotic/Source/Visual/Geometry/HitTestMapper.cpp
        Chartchotic/Source/Visual/Geometry/HitTestMapper.h
        Chartchotic/Source/Visual/Geometry/PositionMath.cpp
        Chartchotic/Source/Visual/Geometry/PositionMath.h
        Chartchotic/Source/Visual/Geometry/RenderTypeConfig.cpp
        Chartchotic/Source/Visual/Geometry/RenderTypeConfig.h
        Chartchotic/Source/Visual/Utils/RenderTiming.h
        Chartchotic/Source/Visual/Art/TrackFade.h
        # Visual / Managers
        Chartchotic/Source/Visual/Managers/AnimationManager.h
        Chartchotic/Source/Visual/Managers/AssetManager.cpp
        Chartchotic/Source/Visual/Managers/AssetManager.h
        Chartchotic/Source/Visual/Managers/GridlineGenerator.h
        # UI - Controls
        Chartchotic/Source/UI/Controls/CheckboxToggle.h
        Chartchotic/Source/UI/Controls/DropdownButton.h
        Chartchotic/Source/UI/Controls/PanelSectionHeader.h
        Chartchotic/Source/UI/Controls/PillToggle.h
        Chartchotic/Source/UI/Controls/PopupMenuButton.h
        Chartchotic/Source/UI/Controls/CircleIconSelector.h
        Chartchotic/Source/UI/Controls/SegmentedButtons.h
        Chartchotic/Source/UI/Controls/ValueStepper.h
        Chartchotic/Source/UI/Controls/WriteModeIcon.h
        Chartchotic/Source/UI/Controls/WriteSubToolbar.h
        Chartchotic/Source/UI/Controls/TintedIcon.h
        Chartchotic/Source/UI/Controls/IconToggle.h
        Chartchotic/Source/UI/Controls/IconMenuButton.h
        Chartchotic/Source/UI/Controls/MetronomeButton.h
        Chartchotic/Source/UI/Controls/WheelNotches.h
        Chartchotic/Source/UI/Controls/NotchSlider.h
        Chartchotic/Source/UI/Controls/WaveformButton.h
        Chartchotic/Source/UI/Controls/StripTab.h
        # UI - LookAndFeel
        Chartchotic/Source/UI/LookAndFeel/ChartchoticLookAndFeel.cpp
        Chartchotic/Source/UI/LookAndFeel/ChartchoticLookAndFeel.h
        # UI - Core
        Chartchotic/Source/UI/ChartchoticLogo.h
        Chartchotic/Source/UI/Theme.h
        Chartchotic/Source/UI/MenuGroup.h
        Chartchotic/Source/UI/SectionHeader.h
        Chartchotic/Source/UI/ControlConstants.h
        Chartchotic/Source/UI/FooterComponent.h
        Chartchotic/Source/UI/StatusBarComponent.h
        Chartchotic/Source/UI/TooltipStrings.h
        Chartchotic/Source/UI/ToolbarComponent.cpp
        Chartchotic/Source/UI/ToolbarComponent.h
        Chartchotic/Source/UI/UpdateChecker.cpp
        Chartchotic/Source/UI/UpdateChecker.h
        # Utils
        Chartchotic/Source/Visual/Utils/LatencySmoother.h
        Chartchotic/Source/Utils/ChartTypes.h
)

# Binary data (images + SVG)
# Generated assets come from assets/generated/<category>/ (via convert_assets.sh)
# Static assets (no PDF source) come from assets/static/
# MIDI test files come from assets/midi/
set(CHARTCHOTIC_ASSETS
        # Fonts
        assets/static/fonts/TurretRoad-Bold.ttf
        assets/static/fonts/TurretRoad-Medium.ttf
        assets/static/fonts/RussoOne-Regular.ttf
        assets/static/fonts/ChakraPetch-Medium.ttf
        # UI / branding
        assets/static/backgrounds/background.png
        assets/static/backgrounds/background_red.jpg
        assets/static/icons/icon_guitar.png
        assets/static/icons/icon_bass.png
        assets/static/icons/icon_keys.png
        assets/static/icons/icon_vocals.png
        assets/static/icons/icon_drums.png
        assets/static/icons/icon_snap_magnet.svg
        assets/static/icons/icon_cursor.svg
        assets/static/icons/icon_metronome.svg
        assets/static/icons/icon_tuning_fork.svg
        assets/static/icons/icon_waveform.svg
        assets/static/icons/icon_palette.svg
        assets/static/icons/icon_chevron_right.svg
        assets/static/icons/icon_eye.svg
        assets/static/icons/discoball.jpg
        # Default highway textures
        assets/static/highways/kanaizo_amber.png
        assets/static/highways/kanaizo_darkwood.png
        assets/static/highways/gothic_default.png
        assets/static/highways/kanaizo_ornate.png
        assets/static/highways/kanaizo_BlueCaustic.png
        assets/static/highways/kanaizo_FretWood.png
        assets/static/highways/kanaizo_BlueMagentaHex.png


        assets/static/highways/kanaizo_IcyMetal.png
        assets/static/highways/kanaizo_BrightRadiated.png
        assets/static/highways/kanaizo_ModernHueistic.png
        assets/static/highways/kanaizo_RedCaustic.png
        assets/static/highways/kanaizo_ScratchedRegular.png
        # Notes (generated from PDFs)
        assets/generated/notes/note_blue.png
        assets/generated/notes/note_green.png
        assets/generated/notes/note_orange.png
        assets/generated/notes/note_red.png
        assets/generated/notes/note_white.png
        assets/generated/notes/note_yellow.png
        assets/generated/notes/hopo_blue.png
        assets/generated/notes/hopo_green.png
        assets/generated/notes/hopo_orange.png
        assets/generated/notes/hopo_red.png
        assets/generated/notes/hopo_white.png
        assets/generated/notes/hopo_yellow.png
        assets/generated/notes/cym_blue.png
        assets/generated/notes/cym_green.png
        assets/generated/notes/cym_red.png
        assets/generated/notes/cym_white.png
        assets/generated/notes/cym_yellow.png
        # Elite hi-hat cymbals (extracted gold art, used as-is)
        assets/generated/cymbals/cym_hihat_closed.png
        assets/generated/cymbals/cym_hihat_open.png
        # Ghost cursor templates (write-mode hover preview)
        assets/generated/templates/note_blank.png
        assets/generated/templates/hopo_blank.png
        assets/generated/templates/cym_blank.png
        assets/generated/templates/bar_blank.png
        # Bars (generated from PDFs)
        assets/generated/bars/bar_kick.png
        assets/generated/bars/bar_kick_2x.png
        assets/generated/bars/bar_open.png
        assets/generated/bars/bar_white.png
        # Overlays (generated from PDFs)
        assets/generated/overlays/overlay_note_ghost.png
        assets/generated/overlays/overlay_cym_ghost.png
        assets/generated/overlays/overlay_note_tap.png
        assets/generated/overlays/overlay_cym_accent.png
        assets/generated/overlays/overlay_note_accent.png
        # Sustains (generated from PDFs)
        assets/generated/sustains/sustain_open.png
        assets/generated/sustains/sustain_open_white.png
        # Lanes (generated from PDFs)
        assets/generated/lanes/lane_end.png
        assets/generated/lanes/lane_mid.png
        assets/generated/lanes/lane_start.png
        # Track layers (generated from PDFs)
        assets/generated/ui/lane_lines_guitar.png
        assets/generated/ui/lane_lines_drums.png
        assets/generated/ui/strikeline_connectors.png
        assets/generated/ui/kick_smashers.png
        # Hit animations — flares (generated from PDFs)
        assets/generated/hits/hit_flare_blue.png
        assets/generated/hits/hit_flare_green.png
        assets/generated/hits/hit_flare_orange.png
        assets/generated/hits/hit_flare_red.png
        assets/generated/hits/hit_flare_yellow.png
        assets/generated/hits/hit_flare_white.png
        # Hit animations — flash frames (generated from PDFs)
        assets/generated/hits/hit_flash_1.png
        assets/generated/hits/hit_flash_2.png
        assets/generated/hits/hit_flash_3.png
        assets/generated/hits/hit_flash_4.png
        assets/generated/hits/hit_flash_5.png
        # Hit animations — kick frames (static)
        assets/static/hits/hit_kick_1.png
        assets/static/hits/hit_kick_2.png
        assets/static/hits/hit_kick_3.png
        assets/static/hits/hit_kick_4.png
        assets/static/hits/hit_kick_5.png
        assets/static/hits/hit_kick_6.png
        assets/static/hits/hit_kick_7.png
        # Hit animations — open frames (static)
        assets/static/hits/hit_open_1.png
        assets/static/hits/hit_open_2.png
        assets/static/hits/hit_open_3.png
        assets/static/hits/hit_open_4.png
        assets/static/hits/hit_open_5.png
        assets/static/hits/hit_open_6.png
        assets/static/hits/hit_open_7.png
        # Monitor samples: metronome, guitar click, drum kit
        assets/static/samples/bar.wav
        assets/static/samples/quarter.wav
        assets/static/samples/sixteenth.wav
        assets/static/samples/KICK.wav
        assets/static/samples/SNARE.wav
        assets/static/samples/HAT.wav
        assets/static/samples/HH_o.wav
        assets/static/samples/TOM1.wav
        assets/static/samples/TOM2.wav
        assets/static/samples/TOM3.wav
        assets/static/samples/CRASH2.wav
        assets/static/samples/RIDE.wav
        assets/static/samples/RIDE_BELL.wav
        # MIDI test files loaded from disk at runtime (see CHARTCHOTIC_MIDI_ASSET_DIR)
)

# A relative path that does not exist when CMake configures is silently treated
# as a generated file under the build dir, so one missing asset yields a ninja
# graph no reconfigure can repair. Fail here instead, naming what is missing.
set(_missing_assets "")
foreach(asset IN LISTS CHARTCHOTIC_ASSETS)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${asset}")
        list(APPEND _missing_assets "  ${asset}")
    endif()
endforeach()
if(_missing_assets)
    string(JOIN "\n" _missing_list ${_missing_assets})
    message(FATAL_ERROR
        "Missing binary data assets. Is the assets submodule on the right commit?\n${_missing_list}")
endif()
list(TRANSFORM CHARTCHOTIC_ASSETS PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")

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
