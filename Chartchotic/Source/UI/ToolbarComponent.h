#pragma once

#include <array>
#include <set>
#include <JuceHeader.h>
#include "ChartchoticLogo.h"
#include "Controls/CircleIconSelector.h"
#include "Controls/PillToggle.h"
#include "Controls/CheckboxToggle.h"
#include "Controls/InfoTooltip.h"
#include "Controls/ValueStepper.h"
#include "Controls/SegmentedButtons.h"
#include "Controls/PanelSectionHeader.h"
#include "Controls/PopupMenuButton.h"
#include "Controls/WriteSubToolbar.h"
#include "Controls/MetronomeButton.h"
#include "Controls/NotchSlider.h"
#include "Controls/IconMenuButton.h"
#include "MenuGroup.h"
#include "ViewMenuPanel.h"
#include "../Utils/ChartTypes.h"
#include "../Visual/Utils/DrawingConstants.h"
#include "ControlConstants.h"
#include "PartIcon.h"
#include "../Host/PlayRateMath.h"

class InteractionController;

class ToolbarComponent : public juce::Component
{
public:
    static constexpr float toolbarRatio = TOOLBAR_RATIO;
    static constexpr int maxToolbarHeight = TOOLBAR_MAX_HEIGHT;
    static constexpr int referenceHeight = 36;
    // Baked once at a size that still looks right scaled up on a large window, rather than
    // re-rendered every time the toolbar resizes.
    static constexpr int partIconRenderSize = 64;
    static constexpr float stripFraction = 1.0f;
    static constexpr float logoFontRatio = 0.90f;
    static constexpr float logoMinShrink = 0.6f;   // below this share of full size the logo hides
    static constexpr float logoPadPx = 8.0f;
    // Metronome menu, in unscaled px. The height is a starting size: the layout sets the real one.
    static constexpr int metronomePanelW = 240;
    static constexpr int metronomePanelInitialH = 130;
    static constexpr float metronomeMarginPx = 12.0f;
    static constexpr float metronomeRowHPx = 24.0f;
    static constexpr float metronomeGapPx = 8.0f;
    static constexpr float metronomeLevelRowShare = 0.75f;   // a level slider's height, of a row
    static constexpr float selectorPairGapShare = 0.33f;   // instrument-to-difficulty, of the gap
    static constexpr float subToolbarHeightRatio = SUBTOOLBAR_HEIGHT_RATIO;

    // Total height the toolbar reports to its parent. Equals baseStripHeight
    // when write mode is off; baseStripHeight + sub-row when on. PluginEditor
    // calls this in resized() to compute the toolbar bounds and reflow the
    // highway below.
    int getReportedHeight(int baseStripHeight) const;

    // Strip-only height (top row). When the sub-toolbar is visible, this is
    // less than getHeight(); when off, it equals getHeight().
    int getStripHeight() const;

    ToolbarComponent(juce::ValueTree& state, InteractionController& interactionController);
    ~ToolbarComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void loadState();
    // The monitor pills follow their state flags, wherever those were flipped from.
    void syncMonitorToggles();

    // The host's playback speed, which the editor reads back every frame so the control
    // follows REAPER's own slider too. `available` hides the control outside REAPER.
    void setPlaybackSpeed(double rate, bool keepPitch, bool pitchToggleKnown, bool available);
    std::function<void(double rate)> onPlaybackSpeedChanged;
    std::function<void()> onKeepPitchToggled;
    void updateVisibility();
    void setReaperMode(bool isReaper);
    bool isReaperModeActive() const { return reaperMode; }
    void setMultiInstrumentMode(bool multi) { multiInstrumentMode = multi; }
    void setPanelTopMargin(int m) { chartButton.setPanelTopMargin(m); settingsButton.setPanelTopMargin(m); }
    void setPanelBottomMargin(int m) { chartButton.setPanelBottomMargin(m); settingsButton.setPanelBottomMargin(m); }

    // Keeps the sub-toolbar row clear of the utility strip below it, so the strip can run
    // the full height of the window instead of being pushed down every time write mode
    // comes on. The editor owns the strip's width, so it is the one that sets this.
    void setSubToolbarLeftInset(int px)
    {
        if (subToolbarLeftInset == px) return;
        subToolbarLeftInset = px;
        resized();
    }

    // Reset instrument selector to simple Guitar/Drums (for discovery-off mode)
    void resetToManualMode();

    // Multi-select instrument/difficulty (Global mode)
    void setDiscoveredParts(const std::vector<Part>& parts);
    void setEnabledParts(const std::set<Part>& parts);
    void setEnabledDifficulties(const std::set<SkillLevel>& diffs);
    void enableMultiDifficultyMode(bool enabled);

    //==============================================================================
    // Callbacks — the editor wires these

    std::function<void(Part part, bool modifierHeld)> onInstrumentClicked;
    std::function<void()> onAllInstrumentsClicked;
    std::function<void(SkillLevel skill, bool modifierHeld)> onDifficultyClicked;
    std::function<void()> onAllDifficultiesClicked;
    std::function<void(int skillId)> onSkillChanged;
    std::function<void(int partId)> onPartChanged;
    std::function<void(int drumTypeId)> onDrumTypeChanged;
    std::function<void(bool enabled)> onAutoHopoChanged;
    std::function<void(int thresholdIndex)> onHopoThresholdChanged;
    // Lane mode dims the gems on every highway, so the editor hears about it the same way the
    // render toggles do rather than each highway polling the controller.
    std::function<void(bool)> onLaneToolActive;
    std::function<void(const ViewOptions&)> onViewChanged;
    std::function<void(bool)> onUtilityStripToggled;
    std::function<void(bool)> onKick2xChanged;
    std::function<void()> onExportChart;
    std::function<void(bool)> onDiscoFlipChanged;
    std::function<void(bool)> onDynamicsChanged;
    std::function<void(int noteSpeed)> onNoteSpeedChanged;
    std::function<void(int framerateId)> onFramerateChanged;
    std::function<void(int latencyId)> onLatencyChanged;
    std::function<void(int offsetMs)> onLatencyOffsetChanged;
    std::function<void(const juce::String& bgName)> onBackgroundChanged;
    std::function<void(const juce::String& textureName)> onHighwayTextureChanged;
    std::function<void(float scale)> onTextureScaleChanged;
    std::function<void(float opacity)> onTextureOpacityChanged;
    std::function<void(float scale)> onGemScaleChanged;
    std::function<void(float scale)> onBarScaleChanged;
    std::function<void(float length)> onHighwayLengthChanged;
    std::function<void(bool)> onStretchChanged;
    std::function<void(bool)> onBemaniModeChanged;
    std::function<void(bool)> onShowFpsChanged;
    std::function<void(bool)> onShowBackgroundChanged;
    std::function<void(bool)> onTrackDiscoveryChanged;
    std::function<void()> onOpenBackgroundFolder;
    std::function<void()> onOpenTextureFolder;

    void setHighwayTextureList(const juce::StringArray& names)
    {
        highwayTextureNames = names;
        if (names.isEmpty())
        {
            highwayTextureIndex = 0;
            highwayTextureStepper.setDisplayValue("n/a");
            highwayTextureStepper.setValueClickable(true);
        }
    }

    void setBackgroundList(const juce::StringArray& names)
    {
        backgroundNames = names;
        if (names.isEmpty())
        {
            backgroundIndex = 0;
            backgroundStepper.setDisplayValue("n/a");
            backgroundStepper.setValueClickable(true);
        }
    }

    void setLatencyOffsetRange(int minMs, int maxMs);

    // The editor owns the view; the menu shows it and reports edits back through onViewChanged.
    void setView(const ViewOptions& v) { viewMenu.setView(v); }
    void setUtilityStripVisible(bool on) { viewMenu.setUtilityStripVisible(on); }
    void setWaveformAvailable(bool on) { viewMenu.setWaveformAvailable(on); }

    void setHighwayLengthPct(int pct)
    {
        highwayLengthPct = juce::jlimit(HWY_LENGTH_MIN_PCT, HWY_LENGTH_MAX_PCT, pct);
        highwayLengthStepper.setDisplayValue(highwayLengthPct);
    }

    // Clamps to the full range, overview levels included, and updates the stepper. Does not
    // fire onNoteSpeedChanged, so the caller decides whether anything else needs to hear it.
    void setNoteSpeed(int speed)
    {
        noteSpeed = juce::jlimit(NOTE_SPEED_LOWEST, NOTE_SPEED_MAX, speed);
        noteSpeedStepper.setDisplayValue(noteSpeedLabel(noteSpeed));
        noteSpeedStepper.setAtMin(noteSpeed <= NOTE_SPEED_LOWEST);
        noteSpeedStepper.setAtMax(noteSpeed >= NOTE_SPEED_MAX);
    }
    int getNoteSpeed() const { return noteSpeed; }
    ChartchoticLogo& getLogo() { return logo; }

    // View, metronome and Settings share it, and the editor adds its own menus so only one of
    // them is ever open.
    MenuGroup& getMenuGroup() { return squareMenuGroup; }
    WriteSubToolbar& getWriteSubToolbar() { return writeSubToolbar; }

    // Re-read write-mode state from WriteController and refresh the
    // sub-toolbar. Wired to WriteController::onStateChanged in PluginEditor.
    // Returns true if the toolbar's reported height changed (i.e. write-mode
    // visibility flipped) so the caller can trigger a parent re-layout to
    // reclaim/yield highway space.
    bool refreshFromWriteController();
    void refreshSelectionKinds() { writeSubToolbar.refreshSelectionKinds(); }

    // Back-compat alias — equivalent to refreshFromWriteController() but
    // discards the height-changed return.
    void repaintModePill() { refreshFromWriteController(); }

private:
    juce::ValueTree& state;
    InteractionController& interactionController;
    bool reaperMode = false;
    bool multiInstrumentMode = false;
    int subToolbarLeftInset = 0;

    //==============================================================================
    // Top bar — always visible

    ChartchoticLogo logo;
    CircleIconSelector instrumentSelector;
    CircleIconSelector difficultySelector;
    ValueStepper noteSpeedStepper{"Speed"};

    // Second toolbar row — only visible while write mode is active.
    WriteSubToolbar writeSubToolbar { interactionController };

    // Multi-select instrument state (Global mode with 2+ parts)
    std::vector<Part> discoveredParts;
    std::set<Part> enabledParts;
    bool showMultiInstrument = false;
    bool showMultiDifficulty = false;

    //==============================================================================
    // View panel: the layer list, then the chart rules it opens onto

    ViewMenuPanel viewMenu;

    // Metronome menu: the audio monitor, then playback speed when the host has one.
    MetronomeButton metronomeButton;
    PillToggle monitorClickToggle{"Click"};
    PillToggle monitorNotesToggle{"Notes"};
    NotchSlider monitorClickLevel{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    NotchSlider monitorNotesLevel{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    PanelSectionHeader speedHeader{"Speed"};
    NotchSlider speedSlider{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    PillToggle keepPitchToggle{"Keep pitch"};
    bool speedAvailable = false;
    void layoutMetronomePanel(juce::Component* panel);
    void refreshMetronomeButton();

    PillToggle autoHopoToggle{"Auto HOPO"};
    PillToggle dynamicsToggle{"Dynamics"};
    PillToggle kick2xToggle{"Kick 2x"};
    PillToggle cymbalsToggle{"Cymbals"};
    PillToggle discoFlipToggle{"Disco Flip"};
    ValueStepper hopoThresholdStepper{"Threshold"};
    int hopoThresholdIndex = HOPO_THRESHOLD_DEFAULT;

    // Modifier visibility: which instrument type each toggle requires
    enum class ModScope { ALL, GUITAR, DRUMS };
    struct ModToggle { PillToggle* pill; ModScope scope; };
    // Order here = display order in the chart panel (flows left-to-right, 2 per row)
    std::array<ModToggle, 5> modToggles {{
        { &cymbalsToggle,    ModScope::DRUMS },
        { &dynamicsToggle,   ModScope::DRUMS },
        { &kick2xToggle,     ModScope::DRUMS },
        { &discoFlipToggle,  ModScope::DRUMS },
        { &autoHopoToggle,   ModScope::GUITAR },
    }};

    //==============================================================================
    // Settings panel (gear icon) — Display, Highway, Sync

    PanelSectionHeader displayHeader{"Display"};
    PanelSectionHeader highwayHeader{"Highway"};
    ValueStepper highwayLengthStepper{"Length", "%"};
    ValueStepper backgroundStepper{"Background"};
    ValueStepper highwayTextureStepper{"Texture"};
    juce::Label textureScaleLabel;
    juce::Label textureOpacityLabel;
    ValueStepper textureScaleStepper{"Scale", "%"};
    ValueStepper textureOpacityStepper{"Opacity", "%"};
    ValueStepper gemScaleStepper{"Gem Size", "%"};
    ValueStepper barScaleStepper{"Bar Size", "%"};


    PanelSectionHeader exportHeader{"Export"};
    // Momentary, not a mode: the pill resets itself on click.
    PillToggle exportButton{"Export Chart"};

    PanelSectionHeader syncHeader{"Sync"};
    ValueStepper syncOffsetStepper{"Calibration", " ms"};
    int syncOffsetMs = CALIBRATION_DEFAULT;
    int syncOffsetMin = CALIBRATION_MIN_MS;
    int syncOffsetMax = CALIBRATION_MAX_MS;
    ValueStepper latencyStepper{"Latency"};
    int latencyIndex = LATENCY_DEFAULT - 1; // state is 1-based
    SegmentedButtons framerateButtons;
    CheckboxToggle stretchToggle{"Stretch"};
    CheckboxToggle bemaniModeToggle{juce::CharPointer_UTF8("\xe3\x83\x93\xe3\x83\xbc\xe3\x83\x9e\xe3\x83\x8b"), "Bemani Mode"}; // ビーマニ
    CheckboxToggle showFpsToggle{"Show FPS"};
    CheckboxToggle showBackgroundToggle{"Background"};
    CheckboxToggle trackDiscoveryToggle{"Track Discovery"};
    InfoTooltip trackDiscoveryTooltip;
    InfoTooltip calibrationTooltip;
    InfoTooltip latencyTooltip;
    InfoTooltip discoFlipTooltip;
    InfoTooltip hopoThresholdTooltip;

    //==============================================================================
    // Value data
    int noteSpeed = NOTE_SPEED_DEFAULT;
    int backgroundIndex = 0;
    int highwayTextureIndex = 0;
    int textureOpacityPct = TEX_OPACITY_DEFAULT;
    int gemScalePct = GEM_SCALE_DEFAULT_PCT;
    int barScalePct = BAR_SCALE_DEFAULT_PCT;
    int highwayLengthPct = HWY_LENGTH_DEFAULT_PCT;

    juce::StringArray backgroundNames;
    juce::StringArray highwayTextureNames;

    int texScalePct = TEX_SCALE_DEFAULT_PCT;

    //==============================================================================
    // Menu groups (must outlive their members)

    MenuGroup circleMenuGroup;
    MenuGroup squareMenuGroup;

    //==============================================================================
    // Popup buttons

    IconMenuButton chartButton{ BinaryData::icon_eye_svg, BinaryData::icon_eye_svgSize };
    PopupMenuButton settingsButton{juce::CharPointer_UTF8("\xe2\x9a\x99")}; // ⚙

    //==============================================================================

    void initTopBar();
    void initManualInstrumentSelector();
    void initChartPanel();
    void initSettingsPanel();
    void layoutChartPanel(juce::Component* panel);
    void layoutSettingsPanel(juce::Component* panel);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ToolbarComponent)
};
