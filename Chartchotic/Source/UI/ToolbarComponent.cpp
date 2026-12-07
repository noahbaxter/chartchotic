#include "ToolbarComponent.h"
#include "../DebugTools/Perf.h"
#include "TooltipStrings.h"
#include "../Audio/MonitorPlayer.h"
#include "../Editor/InteractionController.h"

static const juce::StringArray framerateLabels = { "15 FPS", "30 FPS", "60 FPS", "Native" };
static const juce::StringArray latencyLabels = { "0ms", "250ms", "500ms", "750ms", "1000ms", "1500ms" };
static const juce::StringArray hopoThresholdLabels = { "Tight", "Default", "Loose" };

ToolbarComponent::ToolbarComponent(juce::ValueTree& state, InteractionController& interactionController)
    : state(state), interactionController(interactionController)
{
    initTopBar();
    initChartPanel();
    initSettingsPanel();
}

ToolbarComponent::~ToolbarComponent()
{
    instrumentSelector.dismissPanel();
    difficultySelector.dismissPanel();
    chartButton.dismissPanel();
    settingsButton.dismissPanel();
    metronomeButton.dismissPanel();
}

//==============================================================================
// Top bar controls

void ToolbarComponent::initTopBar()
{
    // Menu groups — circle selectors and square buttons each get mutual exclusion
    circleMenuGroup.add(&instrumentSelector, [this]() { instrumentSelector.dismissPanel(); });
    circleMenuGroup.add(&difficultySelector, [this]() { difficultySelector.dismissPanel(); });
    instrumentSelector.setMenuGroup(&circleMenuGroup);
    difficultySelector.setMenuGroup(&circleMenuGroup);

    // Logo
    addAndMakeVisible(logo);

    // Audio monitor. The editor reads these each frame, so the toolbar only records them.
    monitorClickToggle.setTooltip("Metronome");
    monitorNotesToggle.setTooltip("Play a sample for every note in the focused chart");
    monitorClickToggle.onClick = [this]()
    {
        state.setProperty("monitorClick", monitorClickToggle.getToggleState(), nullptr);
        refreshMetronomeButton();
    };
    monitorNotesToggle.onClick = [this]()
    {
        state.setProperty("monitorNotes", monitorNotesToggle.getToggleState(), nullptr);
        refreshMetronomeButton();
    };

    // A level under each toggle, in dB. The editor hands the saved values to the monitor.
    for (auto [slider, key, tip] : { std::tuple{ &monitorClickLevel, "monitorClickDb", "Metronome level" },
                                     std::tuple{ &monitorNotesLevel, "monitorNotesDb", "Note audio level" } })
    {
        slider->setTooltip(juce::String(tip) + " (double-click for 0 dB)");
        slider->setRange(MonitorPlayer::LEVEL_MIN_DB, MonitorPlayer::LEVEL_MAX_DB,
                         MonitorPlayer::LEVEL_INTERVAL_DB);
        slider->setDoubleClickReturnValue(true, MonitorPlayer::LEVEL_DEFAULT_DB);
        slider->setWheelStep(MonitorPlayer::LEVEL_DB_PER_NOTCH);
        slider->setTextValueSuffix(" dB");
        slider->setNumDecimalPlacesToDisplay(MonitorPlayer::LEVEL_DISPLAY_DECIMALS);
        slider->setValue(MonitorPlayer::LEVEL_DEFAULT_DB, juce::dontSendNotification);
        // Init-captures: C++17 cannot capture a structured binding by name.
        slider->onValueChange = [this, s = slider, id = juce::Identifier(key)]()
        {
            state.setProperty(id, s->getValue(), nullptr);
        };
    }

    // Playback speed. Skewed so 1x sits mid-track: the slow half is where detail work happens
    // and would otherwise be squeezed into a quarter of the throw. Double-click returns to 1x.
    speedSlider.setTooltip("Playback speed (REAPER playrate). Tempo and markers are untouched");
    speedSlider.setRange(PlayRateMath::kMin, PlayRateMath::kMax, PlayRateMath::kStep);
    speedSlider.setSkewFactorFromMidPoint(1.0);
    speedSlider.setDoubleClickReturnValue(true, 1.0);
    speedSlider.setWheelStep(PlayRateMath::kStep);
    speedSlider.setNumDecimalPlacesToDisplay(PlayRateMath::kDisplayDecimals);
    speedSlider.setTextValueSuffix("x");
    speedSlider.setValue(1.0, juce::dontSendNotification);
    speedSlider.onValueChange = [this]()
    {
        if (onPlaybackSpeedChanged) onPlaybackSpeedChanged(speedSlider.getValue());
    };
    keepPitchToggle.setTooltip("Keep pitch: the audio stays in tune when the speed changes (REAPER's preserve pitch)");
    keepPitchToggle.setIcon(juce::Drawable::createFromImageData(
        BinaryData::icon_tuning_fork_svg, BinaryData::icon_tuning_fork_svgSize));
    // The pill flips itself on click, but what it shows after that is what REAPER reports:
    // setPlaybackSpeed corrects it the next frame, so a toggle that did not take never sticks.
    keepPitchToggle.onClick = [this]() { if (onKeepPitchToggled) onKeepPitchToggled(); };
    metronomeButton.setTooltip("Metronome, note audio and playback speed (scroll to change speed)");
    metronomeButton.onSpeedWheel = [this](int steps)
    {
        if (!speedAvailable) return;
        const double next = PlayRateMath::snap(speedSlider.getValue() + steps * PlayRateMath::kStep);
        speedSlider.setValue(next, juce::sendNotificationSync);
    };
    metronomeButton.addPanelChild(&monitorClickToggle);
    metronomeButton.addPanelChild(&monitorNotesToggle);
    metronomeButton.addPanelChild(&monitorClickLevel);
    metronomeButton.addPanelChild(&monitorNotesLevel);
    metronomeButton.addPanelChild(&speedHeader);
    metronomeButton.addPanelChild(&speedSlider);
    metronomeButton.addPanelChild(&keepPitchToggle);
    metronomeButton.setPanelSize(metronomePanelW, metronomePanelInitialH);
    metronomeButton.onLayoutPanel = [this](juce::Component* panel) { layoutMetronomePanel(panel); };
    metronomeButton.setMenuGroup(&squareMenuGroup);
    squareMenuGroup.add(&metronomeButton, [this]() { metronomeButton.dismissPanel(); });
    addAndMakeVisible(metronomeButton);

    initManualInstrumentSelector();
    addAndMakeVisible(instrumentSelector);

    // Difficulty selector (text circles: X H M E)
    difficultySelector.setItems({
        { "X", {}, juce::Colour(Theme::red),    "Expert" },
        { "H", {}, juce::Colour(Theme::orange), "Hard" },
        { "M", {}, juce::Colour(Theme::yellow), "Medium" },
        { "E", {}, juce::Colour(Theme::green),  "Easy" }
    });
    difficultySelector.onSelectionChanged = [this](int index) {
        // Single-select mode (non-REAPER): 0=X(4), 1=H(3), 2=M(2), 3=E(1)
        if (onSkillChanged) onSkillChanged(4 - index);
    };
    difficultySelector.onMultiSelectionChanged = [this](int index, bool modifierHeld) {
        if (index == -1)
        {
            // "All" clicked
            if (onAllDifficultiesClicked) onAllDifficultiesClicked();
        }
        else
        {
            // Map index to SkillLevel: 0=Expert(4), 1=Hard(3), 2=Medium(2), 3=Easy(1)
            static const SkillLevel indexToSkill[] = { SkillLevel::EXPERT, SkillLevel::HARD,
                                                       SkillLevel::MEDIUM, SkillLevel::EASY };
            if (index >= 0 && index < 4)
            {
                if (onDifficultyClicked) onDifficultyClicked(indexToSkill[index], modifierHeld);
            }
        }
    };
    addAndMakeVisible(difficultySelector);

    // Note Speed stepper (no label — tooltip on hover)
    noteSpeedStepper.setDisplayValue(noteSpeedLabel(noteSpeed));
    noteSpeedStepper.setLabelRatio(0.0f);
    noteSpeedStepper.setTooltip("Note Speed. Below 2 it steps out to overviews of 8 to 60 seconds");
    noteSpeedStepper.onStep = [this](int delta) {
        setNoteSpeed(noteSpeed + delta);
        if (onNoteSpeedChanged) onNoteSpeedChanged(noteSpeed);
    };
    noteSpeedStepper.onValueEdited = [this](const juce::String& text) {
        setNoteSpeed(text.getIntValue());
        if (onNoteSpeedChanged) onNoteSpeedChanged(noteSpeed);
    };
    addAndMakeVisible(noteSpeedStepper);

    // Highway Length stepper (no label — tooltip on hover, % suffix)
    highwayLengthStepper.setLabelRatio(0.0f);
    highwayLengthStepper.setTooltip("Highway Length");
    addAndMakeVisible(highwayLengthStepper);

    // Sub-toolbar — only shown while write mode is active. PluginEditor's
    // resized() reads getReportedHeight() to give the row its space and
    // reflow the highway accordingly.
    writeSubToolbar.setVisible(interactionController.writeModeActive());
    addChildComponent(writeSubToolbar);

    writeSubToolbar.wireCallbacks();

    writeSubToolbar.onSubModeChanged = [this](SubMode mode) {
        interactionController.setSubMode(mode);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onViewChanged = [this](EditorView view) {
        interactionController.setView(view);
    };

    writeSubToolbar.onPhraseKindChanged = [this](PhraseMath::Kind kind) {
        interactionController.setPhraseKind(kind);
    };

    writeSubToolbar.onSnapChanged = [this](bool on) {
        interactionController.setSnapEnabled(on);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onLaneToolChanged = [this](bool on) {
        // With a selection up, LANE applies to it rather than arming a tool, the same way the
        // note types do. Arming the draw tool there would drop the selection to do nothing.
        if (on && interactionController.subMode() == SubMode::Edit
               && interactionController.hasEditSelection())
        {
            interactionController.applyLaneToSelection();
            if (interactionController.onStateChanged) interactionController.onStateChanged();
            return;
        }

        interactionController.setLaneTool(on);
        if (onLaneToolActive) onLaneToolActive(on);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onLaneKindClicked = [this](PhraseTarget t) {
        const bool overSelection = interactionController.subMode() == SubMode::Edit
                                && interactionController.hasEditSelection();

        if (overSelection)
        {
            // Clicking the kind already on the notes takes it off; clicking the other retypes
            // to it. Each button behaves as the lane it draws, rather than as a shared setting.
            const auto onNotes = interactionController.selectionLaneKind();
            if (onNotes.has_value() && *onNotes == t) interactionController.applyLaneToSelection();
            else                                      interactionController.setLaneTypeOnSelection(t);

            if (interactionController.onStateChanged) interactionController.onStateChanged();
            return;
        }

        // Clicking the armed kind puts the tool away, so each button toggles its own lane.
        const bool alreadyArmed = interactionController.laneTool()
                               && interactionController.laneType() == t;
        interactionController.setLaneType(t);
        interactionController.setLaneTool(!alreadyArmed);
        if (onLaneToolActive) onLaneToolActive(!alreadyArmed);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onStepDivisionChanged = [this](int division) {
        interactionController.setStepDivision(division);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onTupletChanged = [this](int tuplet) {
        interactionController.setTuplet(tuplet);
        if (interactionController.onStateChanged) interactionController.onStateChanged();
    };

    writeSubToolbar.onBarModeChanged = [this](bool on) {
        interactionController.setBarMode(on);
    };

    writeSubToolbar.onGuitarForceChanged = [this](GuitarForce f) {
        interactionController.setGuitarForce(f);
        if (interactionController.subMode() == SubMode::Edit)
            interactionController.applyGuitarForceToSelection(f);
    };

    writeSubToolbar.onDrumDynamicChanged = [this](DrumDynamic d) {
        interactionController.setDrumDynamic(d);
        if (interactionController.subMode() == SubMode::Edit)
            interactionController.applyDrumDynamicToSelection(d);
    };

    writeSubToolbar.onCymbalModeChanged = [this](bool on) {
        interactionController.setCymbalMode(on);
        if (interactionController.subMode() == SubMode::Edit)
            interactionController.applyCymbalModeToSelection(on);
    };

    writeSubToolbar.onFlamModeChanged = [this](bool on) {
        interactionController.setFlamMode(on);
        if (interactionController.subMode() == SubMode::Edit)
            interactionController.applyFlamModeToSelection(on);
    };
}

//==============================================================================
// View panel: layers, then chart rules

void ToolbarComponent::initChartPanel()
{
    viewMenu.onViewChanged = [this](const ViewOptions& v) { if (onViewChanged) onViewChanged(v); };
    viewMenu.onUtilityStripToggled = [this](bool on) { if (onUtilityStripToggled) onUtilityStripToggled(on); };
    viewMenu.onLayoutChanged = [this]() {
        if (chartButton.isPanelVisible())
            chartButton.relayoutPanel();
    };

    // --- Chart rules ---

    // Auto HOPO toggle + threshold (guitar only)
    autoHopoToggle.setToggleState(DEFAULT_AUTO_HOPO);
    autoHopoToggle.onClick = [this]() {
        bool on = autoHopoToggle.getToggleState();
        if (onAutoHopoChanged) onAutoHopoChanged(on);
        // Relayout to show/hide threshold
        if (chartButton.isPanelVisible())
            chartButton.relayoutPanel();
    };

    hopoThresholdStepper.setLabelRatio(0.0f);
    hopoThresholdStepper.setTooltip("HOPO Threshold");
    hopoThresholdStepper.setDisplayValue(hopoThresholdLabels[hopoThresholdIndex]);
    hopoThresholdStepper.onStep = [this](int delta) {
        int count = hopoThresholdLabels.size();
        hopoThresholdIndex = juce::jlimit(0, count - 1, hopoThresholdIndex + delta);
        hopoThresholdStepper.setDisplayValue(hopoThresholdLabels[hopoThresholdIndex]);
        if (onHopoThresholdChanged) onHopoThresholdChanged(hopoThresholdIndex);
    };

    // Drum modifiers
    dynamicsToggle.onClick = [this]() {
        if (onDynamicsChanged) onDynamicsChanged(dynamicsToggle.getToggleState());
    };

    kick2xToggle.onClick = [this]() {
        if (onKick2xChanged) onKick2xChanged(kick2xToggle.getToggleState());
    };

    exportButton.onClick = [this]() {
        // Momentary: exporting is an action, not a state to sit in.
        exportButton.setToggleState(false, juce::dontSendNotification);
        // The settings panel would otherwise sit on top of the dialog it just
        // opened, over the part of it you need to read.
        settingsButton.dismissPanel();
        if (onExportChart) onExportChart();
    };

    cymbalsToggle.onClick = [this]() {
        // Cymbals ON = Pro (id 2), OFF = Normal (id 1)
        if (onDrumTypeChanged) onDrumTypeChanged(cymbalsToggle.getToggleState() ? 2 : 1);
        // Relayout to update disco flip disabled state
        if (chartButton.isPanelVisible())
            chartButton.relayoutPanel();
    };

    discoFlipToggle.onClick = [this]() {
        if (onDiscoFlipChanged) onDiscoFlipChanged(discoFlipToggle.getToggleState());
    };

    discoFlipTooltip.setText(TooltipStrings::discoFlip);
    discoFlipTooltip.attachTo(discoFlipToggle);

    hopoThresholdTooltip.setText(TooltipStrings::hopoThreshold);
    hopoThresholdTooltip.attachTo(hopoThresholdStepper);

    // Register all children
    chartButton.addPanelChild(&viewMenu);
    chartButton.addPanelChild(&autoHopoToggle);
    chartButton.addPanelChild(&hopoThresholdStepper);
    chartButton.addPanelChild(&dynamicsToggle);
    chartButton.addPanelChild(&kick2xToggle);
    chartButton.addPanelChild(&cymbalsToggle);
    chartButton.addPanelChild(&discoFlipToggle);
    chartButton.setTooltip("View");
    chartButton.setPanelSize(200, 372);
    chartButton.onLayoutPanel = [this](juce::Component* panel) { layoutChartPanel(panel); };
    chartButton.setMenuGroup(&squareMenuGroup);
    squareMenuGroup.add(&chartButton, [this]() { chartButton.dismissPanel(); });
    addAndMakeVisible(chartButton);
}

//==============================================================================
// Settings panel (gear) — Style, Playback, Sync

void ToolbarComponent::initSettingsPanel()
{
    // --- Style ---

    backgroundStepper.setDisplayValue("n/a");
    backgroundStepper.setFolderIconVisible(true);
    backgroundStepper.setValueClickable(true);
    backgroundStepper.onFolderClick = [this]() {
        if (onOpenBackgroundFolder) onOpenBackgroundFolder();
    };
    backgroundStepper.onStep = [this](int delta) {
        int count = backgroundNames.size();
        if (count == 0) return;

        backgroundIndex += delta;
        if (backgroundIndex < 0) backgroundIndex = count - 1;
        if (backgroundIndex >= count) backgroundIndex = 0;

        backgroundStepper.setDisplayValue(backgroundNames[backgroundIndex]);
        if (onBackgroundChanged) onBackgroundChanged(backgroundNames[backgroundIndex]);
    };

    gemScaleStepper.setDisplayValue(gemScalePct);
    gemScaleStepper.onStep = [this](int delta) {
        int snapped = (int)std::round(gemScalePct / (double)GEM_SCALE_STEP_PCT) * GEM_SCALE_STEP_PCT;
        gemScalePct = juce::jlimit(GEM_SCALE_MIN_PCT, GEM_SCALE_MAX_PCT, snapped + delta * GEM_SCALE_STEP_PCT);
        gemScaleStepper.setDisplayValue(gemScalePct);
        if (onGemScaleChanged) onGemScaleChanged(gemScalePct / 100.0f);
    };
    gemScaleStepper.onValueEdited = [this](const juce::String& text) {
        gemScalePct = juce::jlimit(GEM_SCALE_MIN_PCT, GEM_SCALE_MAX_PCT, text.getIntValue());
        gemScaleStepper.setDisplayValue(gemScalePct);
        if (onGemScaleChanged) onGemScaleChanged(gemScalePct / 100.0f);
    };

    barScaleStepper.setDisplayValue(barScalePct);
    barScaleStepper.onStep = [this](int delta) {
        int snapped = (int)std::round(barScalePct / (double)BAR_SCALE_STEP_PCT) * BAR_SCALE_STEP_PCT;
        barScalePct = juce::jlimit(BAR_SCALE_MIN_PCT, BAR_SCALE_MAX_PCT, snapped + delta * BAR_SCALE_STEP_PCT);
        barScaleStepper.setDisplayValue(barScalePct);
        if (onBarScaleChanged) onBarScaleChanged(barScalePct / 100.0f);
    };
    barScaleStepper.onValueEdited = [this](const juce::String& text) {
        barScalePct = juce::jlimit(BAR_SCALE_MIN_PCT, BAR_SCALE_MAX_PCT, text.getIntValue());
        barScaleStepper.setDisplayValue(barScalePct);
        if (onBarScaleChanged) onBarScaleChanged(barScalePct / 100.0f);
    };

    highwayTextureStepper.setDisplayValue("n/a");
    highwayTextureStepper.setFolderIconVisible(true);
    highwayTextureStepper.setValueClickable(true);
    highwayTextureStepper.onFolderClick = [this]() {
        if (onOpenTextureFolder) onOpenTextureFolder();
    };
    highwayTextureStepper.onStep = [this](int delta) {
        int count = highwayTextureNames.size();
        if (count == 0) return;

        highwayTextureIndex += delta;
        if (highwayTextureIndex < 0) highwayTextureIndex = count - 1;
        if (highwayTextureIndex >= count) highwayTextureIndex = 0;

        highwayTextureStepper.setDisplayValue(highwayTextureNames[highwayTextureIndex]);
        highwayTextureStepper.setValueClickable(false);
        if (onHighwayTextureChanged) onHighwayTextureChanged(highwayTextureNames[highwayTextureIndex]);
    };

    textureScaleLabel.setText("Scale", juce::dontSendNotification);
    textureScaleLabel.setFont(Theme::getUIFont(Theme::fontSize));
    textureScaleLabel.setColour(juce::Label::textColourId, juce::Colour(Theme::textDim));
    textureScaleLabel.setJustificationType(juce::Justification::centred);

    textureOpacityLabel.setText("Opacity", juce::dontSendNotification);
    textureOpacityLabel.setFont(Theme::getUIFont(Theme::fontSize));
    textureOpacityLabel.setColour(juce::Label::textColourId, juce::Colour(Theme::textDim));
    textureOpacityLabel.setJustificationType(juce::Justification::centred);

    textureScaleStepper.setLabelRatio(0.0f);
    textureScaleStepper.setDisplayValue(texScalePct);
    textureScaleStepper.onStep = [this](int delta) {
        int snapped = (int)std::round(texScalePct / (double)TEX_SCALE_STEP_PCT) * TEX_SCALE_STEP_PCT;
        texScalePct = juce::jlimit(TEX_SCALE_MIN_PCT, TEX_SCALE_MAX_PCT, snapped + delta * TEX_SCALE_STEP_PCT);
        textureScaleStepper.setDisplayValue(texScalePct);
        if (onTextureScaleChanged) onTextureScaleChanged(texScalePct / 100.0f);
    };
    textureScaleStepper.onValueEdited = [this](const juce::String& text) {
        texScalePct = juce::jlimit(TEX_SCALE_MIN_PCT, TEX_SCALE_MAX_PCT, text.getIntValue());
        textureScaleStepper.setDisplayValue(texScalePct);
        if (onTextureScaleChanged) onTextureScaleChanged(texScalePct / 100.0f);
    };

    textureOpacityStepper.setLabelRatio(0.0f);
    textureOpacityStepper.setDisplayValue(textureOpacityPct);
    textureOpacityStepper.onStep = [this](int delta) {
        int snapped = (int)std::round(textureOpacityPct / (double)TEX_OPACITY_STEP) * TEX_OPACITY_STEP;
        textureOpacityPct = juce::jlimit(TEX_OPACITY_MIN, TEX_OPACITY_MAX, snapped + delta * TEX_OPACITY_STEP);
        textureOpacityStepper.setDisplayValue(textureOpacityPct);
        if (onTextureOpacityChanged) onTextureOpacityChanged(textureOpacityPct / 100.0f);
    };
    textureOpacityStepper.onValueEdited = [this](const juce::String& text) {
        textureOpacityPct = juce::jlimit(TEX_OPACITY_MIN, TEX_OPACITY_MAX, text.getIntValue());
        textureOpacityStepper.setDisplayValue(textureOpacityPct);
        if (onTextureOpacityChanged) onTextureOpacityChanged(textureOpacityPct / 100.0f);
    };

    // --- Playback ---

    highwayLengthStepper.setDisplayValue(highwayLengthPct);
    highwayLengthStepper.onStep = [this](int delta) {
        int step = highwayLengthPct < 100 ? 5 : (highwayLengthPct < 200 ? 10 : 25);
        int snapped = (int)std::round(highwayLengthPct / (double)step) * step;
        highwayLengthPct = juce::jlimit(HWY_LENGTH_MIN_PCT, HWY_LENGTH_MAX_PCT,
            snapped + delta * step);
        highwayLengthStepper.setDisplayValue(highwayLengthPct);
        highwayLengthStepper.setAtMin(highwayLengthPct <= HWY_LENGTH_MIN_PCT);
        highwayLengthStepper.setAtMax(highwayLengthPct >= HWY_LENGTH_MAX_PCT);
        if (onHighwayLengthChanged) onHighwayLengthChanged(highwayLengthPct / 100.0f);
    };
    highwayLengthStepper.onValueEdited = [this](const juce::String& text) {
        highwayLengthPct = juce::jlimit(HWY_LENGTH_MIN_PCT, HWY_LENGTH_MAX_PCT, text.getIntValue());
        highwayLengthStepper.setDisplayValue(highwayLengthPct);
        highwayLengthStepper.setAtMin(highwayLengthPct <= HWY_LENGTH_MIN_PCT);
        highwayLengthStepper.setAtMax(highwayLengthPct >= HWY_LENGTH_MAX_PCT);
        if (onHighwayLengthChanged) onHighwayLengthChanged(highwayLengthPct / 100.0f);
    };

    framerateButtons.setItems(framerateLabels);
    framerateButtons.setSelectedIndex(FRAMERATE_DEFAULT - 1);
    framerateButtons.onSelectionChanged = [this](int index) {
        if (onFramerateChanged) onFramerateChanged(index + 1);
    };

    showBackgroundToggle.setToggleState(state.hasProperty("showBackground") && (bool)state["showBackground"]);
    showBackgroundToggle.onClick = [this]() {
        bool on = showBackgroundToggle.getToggleState();
        state.setProperty("showBackground", on, nullptr);
        if (onShowBackgroundChanged) onShowBackgroundChanged(on);
    };

    showFpsToggle.setToggleState(DEFAULT_SHOW_FPS);
    showFpsToggle.onClick = [this]() {
        bool on = showFpsToggle.getToggleState();
        state.setProperty("showFps", on, nullptr);
        if (onShowFpsChanged) onShowFpsChanged(on);
    };

    stretchToggle.setToggleState(false);
    stretchToggle.onClick = [this]() {
        bool on = stretchToggle.getToggleState();
        state.setProperty("stretchToFill", on, nullptr);
        if (onStretchChanged) onStretchChanged(on);
    };

    trackDiscoveryToggle.setToggleState(!state.hasProperty("trackDiscovery") || (bool)state["trackDiscovery"]);
    trackDiscoveryToggle.onClick = [this]() {
        bool on = trackDiscoveryToggle.getToggleState();
        state.setProperty("trackDiscovery", on, nullptr);
        if (onTrackDiscoveryChanged) onTrackDiscoveryChanged(on);
    };
    trackDiscoveryTooltip.setText(TooltipStrings::trackDiscovery);
    trackDiscoveryTooltip.attachTo(trackDiscoveryToggle);

    bemaniModeToggle.setToggleState(false);
    bemaniModeToggle.onClick = [this]() {
        bool on = bemaniModeToggle.getToggleState();
        state.setProperty("bemaniMode", on, nullptr);
        // Hide stretch in Bemani mode and relayout
        stretchToggle.setVisible(!on);
        resized();
        // Speed stays the same — internal ratio handles the visual equivalence
        if (onNoteSpeedChanged) onNoteSpeedChanged(noteSpeed);
        if (onBemaniModeChanged) onBemaniModeChanged(on);
    };

    // --- Sync ---

    latencyStepper.setDisplayValue(latencyLabels[LATENCY_DEFAULT - 1]);
    latencyStepper.onStep = [this](int delta) {
        int count = latencyLabels.size();
        latencyIndex = juce::jlimit(0, count - 1, latencyIndex + delta);
        latencyStepper.setDisplayValue(latencyLabels[latencyIndex]);
        if (onLatencyChanged) onLatencyChanged(latencyIndex + 1);
    };

    syncOffsetStepper.setDisplayValue(syncOffsetMs);
    syncOffsetStepper.onStep = [this](int delta) {
        int snapped = (int)std::round(syncOffsetMs / (double)CALIBRATION_STEP_MS) * CALIBRATION_STEP_MS;
        syncOffsetMs = juce::jlimit(syncOffsetMin, syncOffsetMax, snapped + delta * CALIBRATION_STEP_MS);
        syncOffsetStepper.setDisplayValue(syncOffsetMs);
        state.setProperty("latencyOffsetMs", syncOffsetMs, nullptr);
        if (onLatencyOffsetChanged) onLatencyOffsetChanged(syncOffsetMs);
    };
    syncOffsetStepper.onValueEdited = [this](const juce::String& text) {
        syncOffsetMs = juce::jlimit(syncOffsetMin, syncOffsetMax, text.getIntValue());
        syncOffsetStepper.setDisplayValue(syncOffsetMs);
        state.setProperty("latencyOffsetMs", syncOffsetMs, nullptr);
        if (onLatencyOffsetChanged) onLatencyOffsetChanged(syncOffsetMs);
    };

    calibrationTooltip.setText(TooltipStrings::calibration);
    calibrationTooltip.attachTo(syncOffsetStepper);

    latencyTooltip.setText(TooltipStrings::latency);
    latencyTooltip.attachTo(latencyStepper);

    // Register all children
    settingsButton.addPanelChild(&displayHeader);
    settingsButton.addPanelChild(&framerateButtons);
    settingsButton.addPanelChild(&showFpsToggle);
    settingsButton.addPanelChild(&showBackgroundToggle);
    settingsButton.addPanelChild(&highwayHeader);
    settingsButton.addPanelChild(&highwayTextureStepper);
    settingsButton.addPanelChild(&textureScaleLabel);
    settingsButton.addPanelChild(&textureOpacityLabel);
    settingsButton.addPanelChild(&textureScaleStepper);
    settingsButton.addPanelChild(&textureOpacityStepper);
    settingsButton.addPanelChild(&stretchToggle);
    settingsButton.addPanelChild(&bemaniModeToggle);
    settingsButton.addPanelChild(&trackDiscoveryToggle);
    settingsButton.addPanelChild(&backgroundStepper);
    settingsButton.addPanelChild(&gemScaleStepper);
    settingsButton.addPanelChild(&barScaleStepper);
    settingsButton.addPanelChild(&exportHeader);
    settingsButton.addPanelChild(&exportButton);
    settingsButton.addPanelChild(&syncHeader);
    settingsButton.addPanelChild(&syncOffsetStepper);
    settingsButton.addPanelChild(&latencyStepper);
    settingsButton.setPanelSize(240, 356);
    settingsButton.onLayoutPanel = [this](juce::Component* panel) { layoutSettingsPanel(panel); };
    settingsButton.setMenuGroup(&squareMenuGroup);
    squareMenuGroup.add(&settingsButton, [this]() { settingsButton.dismissPanel(); });
    addAndMakeVisible(settingsButton);
}

//==============================================================================
// Paint & Layout

void ToolbarComponent::paint(juce::Graphics& g)
{
    PERF_SCOPE("paint/toolbar");
    g.setColour(juce::Colour(Theme::toolbarBg));
    g.fillRect(getLocalBounds());
}

void ToolbarComponent::resized()
{
    if (getHeight() == 0) return;
    int stripH = getStripHeight();
    float scale = (float)stripH / (float)referenceHeight;

    // Sub-toolbar at the bottom (only when write mode is active). Lay it out
    // first so the strip code below uses stripH (top-row only) cleanly.
    if (interactionController.writeModeActive())
    {
        int subH = getHeight() - stripH;
        int subX = juce::jlimit(0, getWidth(), subToolbarLeftInset);
        writeSubToolbar.setVisible(true);
        writeSubToolbar.setBounds(subX, stripH, getWidth() - subX, subH);
    }
    else
    {
        writeSubToolbar.setVisible(false);
        writeSubToolbar.setBounds(0, stripH, getWidth(), 0);
    }

    int h = juce::roundToInt(28.0f * scale);
    Theme::setControlHeight((float)h);
    int gap = juce::roundToInt(6.0f * scale);
    int y = (stripH - h) / 2;

    int margin = juce::roundToInt(6.0f * scale);
    int x = margin;

    // Instrument circle — fixed width in multi-select (fits up to 5 stacked)
    {
        int instW = h;
        if (showMultiInstrument)
            instW = h + juce::roundToInt(h * CircleIconSelector::multiStackOffset * 4.0f); // room for 5 stacked
        instrumentSelector.setBounds(x, y, instW, h);
        // Tighter than the toolbar's gap: the two circles read as one control.
        x += instW + juce::roundToInt((float)gap * selectorPairGapShare);
    }

    // Difficulty circle — fixed width in multi-select (fits up to 4 stacked)
    {
        int diffW = h;
        if (showMultiDifficulty)
            diffW = h + juce::roundToInt(h * CircleIconSelector::multiStackOffset * 3.0f);
        difficultySelector.setBounds(x, y, diffW, h);
        x += diffW + gap;
    }

    // Flyouts hang from the header strip, never covering it.
    instrumentSelector.setPanelTopMargin(stripH);
    difficultySelector.setPanelTopMargin(stripH);

    // Right side: popup buttons (compute positions first for centering)
    int rx = getWidth() - margin;

    chartButton.setPanelTopMargin(getHeight());
    settingsButton.setPanelTopMargin(getHeight());
    chartButton.setScale(scale);
    settingsButton.setScale(scale);

    // Metronome, View and Settings are all h-square, so the three read as one set.
    rx -= h;
    settingsButton.setBounds(rx, y, h, h);
    rx -= (gap + h);
    chartButton.setBounds(rx, y, h, h);

    metronomeButton.setScale(scale);
    metronomeButton.setPanelTopMargin(getHeight());
    rx -= (gap + h);
    metronomeButton.setBounds(rx, y, h, h);

    // Note Speed + Highway Length steppers (Bemani hides length)
    int stepW = juce::roundToInt(66.0f * scale);
    int stepGap = juce::roundToInt(4.0f * scale);
    bool bemani = bemaniModeToggle.getToggleState();
    highwayLengthStepper.setVisible(!bemani);
    int stepsW = bemani ? stepW : stepW * 2 + stepGap;

    // The logo takes what the controls leave: full size when it fits, shrunk when it nearly
    // does, gone when it would be too small to read. Never under the steppers.
    const float fullFont = (float)stripH * logoFontRatio;
    logo.setFontSize(fullFont);
    const int logoPad = juce::roundToInt(logoPadPx * scale);
    const int logoRoom = rx - gap - stepsW - gap - x;
    const float idealW = logo.getIdealWidth() + (float)logoPad;
    const float fit = idealW > 0.0f ? juce::jmin(1.0f, (float)logoRoom / idealW) : 0.0f;
    const bool showLogo = fit >= logoMinShrink;
    logo.setVisible(showLogo);
    int leftEdge = x;
    if (showLogo)
    {
        logo.setFontSize(fullFont * fit);
        int logoW = (int)std::ceil(logo.getIdealWidth()) + logoPad;
        logo.setBounds(x, 0, logoW, stripH);
        leftEdge = logo.getRight();
    }

    // Centered in the space between, pushed off either side rather than overlapping it.
    int cx = leftEdge + (rx - leftEdge - stepsW) / 2;
    cx = juce::jmax(leftEdge + (showLogo ? 0 : gap), juce::jmin(cx, rx - gap - stepsW));
    noteSpeedStepper.setBounds(cx, y, stepW, h);
    if (!bemani)
        highwayLengthStepper.setBounds(cx + stepW + stepGap, y, stepW, h);
}

//==============================================================================
// State

void ToolbarComponent::setPlaybackSpeed(double rate, bool keepPitch, bool pitchToggleKnown, bool available)
{
    if (speedAvailable != available)
    {
        speedAvailable = available;
        metronomeButton.relayoutPanel();
    }

    // "0.5x", "1.25x": as many places as the rate needs, never trailing zeros. Nothing at 1x.
    juce::String label;
    if (available && !PlayRateMath::same(rate, 1.0))
    {
        label = juce::String(PlayRateMath::snap(rate), PlayRateMath::kDisplayDecimals);
        while (label.containsChar('.') && (label.endsWithChar('0') || label.endsWithChar('.')))
            label = label.dropLastCharacters(1);
        label += "x";
    }
    metronomeButton.setRateBadge(label);
    if (!available) return;

    // Not while dragging, or the read-back would fight the thumb.
    if (!speedSlider.isMouseButtonDown() && !PlayRateMath::same(speedSlider.getValue(), rate))
        speedSlider.setValue(rate, juce::dontSendNotification);

    keepPitchToggle.setVisible(pitchToggleKnown);
    keepPitchToggle.setToggleState(keepPitch);
}

void ToolbarComponent::layoutMetronomePanel(juce::Component* panel)
{
    const float s = metronomeButton.getScale();
    const int margin = juce::roundToInt(metronomeMarginPx * s);
    const int rowH = juce::roundToInt(metronomeRowHPx * s);
    const int gap = juce::roundToInt(metronomeGapPx * s);
    const int w = panel->getWidth() - margin * 2;

    int y = margin;
    const int pillW = (w - gap) / 2;
    monitorClickToggle.setBounds(margin, y, pillW, rowH);
    monitorNotesToggle.setBounds(margin + pillW + gap, y, w - pillW - gap, rowH);
    y += rowH;

    // Each level right under its own toggle, so which is which needs no label.
    const int levelH = juce::roundToInt(rowH * metronomeLevelRowShare);
    for (auto* level : { &monitorClickLevel, &monitorNotesLevel })
        level->setPopupDisplayEnabled(true, true, panel);
    monitorClickLevel.setBounds(margin, y, pillW, levelH);
    monitorNotesLevel.setBounds(margin + pillW + gap, y, w - pillW - gap, levelH);
    y += levelH;

    // Speed is the host's playrate, so outside REAPER there is nothing to set.
    for (auto* c : std::initializer_list<juce::Component*>{ &speedHeader, &speedSlider })
        c->setVisible(speedAvailable);
    if (!speedAvailable)
        keepPitchToggle.setVisible(false);

    if (speedAvailable)
    {
        y += gap;
        speedHeader.setBounds(margin, y, w, rowH);
        y += rowH;

        // Keep pitch shares the slider's row: a square at the right end.
        const int pitchW = rowH;
        // No value box: the rate shows in a bubble while dragging, and on the metronome button
        // whenever it is off 1x. Hung off the panel, which sits above everything else.
        speedSlider.setPopupDisplayEnabled(true, true, panel);
        speedSlider.setBounds(margin, y, w - pitchW - gap, rowH);
        keepPitchToggle.setBounds(margin + w - pitchW, y, pitchW, rowH);
        // A rounded square like the toolbar's buttons, not a pill.
        keepPitchToggle.setCornerRadius(Theme::cornerRadius);
        y += rowH;
    }

    panel->setSize(panel->getWidth(), y + margin);
}

void ToolbarComponent::refreshMetronomeButton()
{
    metronomeButton.setMonitoring(monitorClickToggle.getToggleState() || monitorNotesToggle.getToggleState());
}

void ToolbarComponent::syncMonitorToggles()
{
    monitorClickToggle.setToggleState((bool)state.getProperty("monitorClick", false));
    monitorNotesToggle.setToggleState((bool)state.getProperty("monitorNotes", false));
    monitorClickLevel.setValue((double)state.getProperty("monitorClickDb", MonitorPlayer::LEVEL_DEFAULT_DB),
                               juce::dontSendNotification);
    monitorNotesLevel.setValue((double)state.getProperty("monitorNotesDb", MonitorPlayer::LEVEL_DEFAULT_DB),
                               juce::dontSendNotification);
    refreshMetronomeButton();
}

void ToolbarComponent::loadState()
{
    // Difficulty (1-based skill → reversed index: 1=Easy→3, 4=Expert→0)
    // In multi-select mode, skip — enabledDifficulties controls display
    if (!showMultiDifficulty)
    {
        int skill = (int)state["skillLevel"];
        if (skill >= 1 && skill <= 4)
            difficultySelector.setSelectedIndex(4 - skill);
    }

    // Part — only applies in manual (non-discovery) mode
    if (!showMultiInstrument)
    {
        int part = (int)state["part"];
        if (part == (int)Part::ELITE_DRUMS)
            instrumentSelector.setSelectedIndex(2);
        else if (part == (int)Part::DRUMS)
            instrumentSelector.setSelectedIndex(1);
        else if (part == (int)Part::GUITAR)
            instrumentSelector.setSelectedIndex(0);
    }

    // Note speed
    setNoteSpeed(state.hasProperty("noteSpeed") ? (int)state["noteSpeed"] : NOTE_SPEED_DEFAULT);

    // Drum type → cymbals toggle (Pro = 2 = on)
    int drumType = (int)state["drumType"];
    cymbalsToggle.setToggleState(drumType == 2);

    // Auto HOPO
    {
        bool hopoOn = state.hasProperty("autoHopo") ? (bool)state["autoHopo"] : DEFAULT_AUTO_HOPO;
        autoHopoToggle.setToggleState(hopoOn);

        if (state.hasProperty("hopoThresh"))
        {
            hopoThresholdIndex = juce::jlimit(0, hopoThresholdLabels.size() - 1, (int)state["hopoThresh"]);
            hopoThresholdStepper.setDisplayValue(hopoThresholdLabels[hopoThresholdIndex]);
        }
    }

    // Chart rules
    kick2xToggle.setToggleState(!state.hasProperty("kick2x") || (bool)state["kick2x"]);
    syncMonitorToggles();
    dynamicsToggle.setToggleState(!state.hasProperty("dynamics") || (bool)state["dynamics"]);
    discoFlipToggle.setToggleState(!state.hasProperty("discoFlip") || (bool)state["discoFlip"]);
    trackDiscoveryToggle.setToggleState(!state.hasProperty("trackDiscovery") || (bool)state["trackDiscovery"]);

    // Bemani mode (restore before stretch so we can hide it if needed)
    bool bemaniOn = state.hasProperty("bemaniMode") && (bool)state["bemaniMode"];
    bemaniModeToggle.setToggleState(bemaniOn);

    // Stretch to fill (hidden in Bemani mode)
    stretchToggle.setVisible(!bemaniOn);
    stretchToggle.setToggleState(state.hasProperty("stretchToFill") && (bool)state["stretchToFill"]);

    // Background
    if (backgroundNames.isEmpty())
    {
        backgroundStepper.setDisplayValue("n/a");
        backgroundStepper.setValueClickable(true);
    }
    else
    {
        juce::String savedBg = state.getProperty("background").toString();
        backgroundIndex = savedBg.isNotEmpty() ? backgroundNames.indexOf(savedBg) : 0;
        if (backgroundIndex < 0) backgroundIndex = 0;
        backgroundStepper.setDisplayValue(backgroundNames[backgroundIndex]);
        backgroundStepper.setValueClickable(false);
    }

    // Framerate (1-based → 0-based)
    int savedFramerate = (int)state["framerate"];
    if (savedFramerate < 1 || savedFramerate > 4) savedFramerate = 4;
    framerateButtons.setSelectedIndex(savedFramerate - 1);

    if (state.hasProperty("showFps"))
        showFpsToggle.setToggleState((bool)state["showFps"]);

    // Latency (1-based → 0-based)
    int savedLatency = (int)state["latency"];
    if (savedLatency >= 1 && savedLatency <= latencyLabels.size())
    {
        latencyIndex = savedLatency - 1;
        latencyStepper.setDisplayValue(latencyLabels[latencyIndex]);
    }

    // Sync offset
    syncOffsetMs = juce::jlimit(syncOffsetMin, syncOffsetMax, (int)state["latencyOffsetMs"]);
    syncOffsetStepper.setDisplayValue(syncOffsetMs);

    // Gem scale
    float savedGemScale = state.hasProperty("gemScale") ? (float)state["gemScale"] : GEM_SCALE_DEFAULT_PCT / 100.0f;
    gemScalePct = juce::jlimit(GEM_SCALE_MIN_PCT, GEM_SCALE_MAX_PCT, juce::roundToInt(savedGemScale * 100.0f));
    gemScaleStepper.setDisplayValue(gemScalePct);

    // Bar scale
    float savedBarScale = state.hasProperty("barScale") ? (float)state["barScale"] : BAR_SCALE_DEFAULT_PCT / 100.0f;
    barScalePct = juce::jlimit(BAR_SCALE_MIN_PCT, BAR_SCALE_MAX_PCT, juce::roundToInt(savedBarScale * 100.0f));
    barScaleStepper.setDisplayValue(barScalePct);

    // Highway length
    if (state.hasProperty("highwayLength"))
    {
        int savedPct = juce::roundToInt((float)state["highwayLength"] * 100.0f);
        highwayLengthPct = juce::jlimit(HWY_LENGTH_MIN_PCT, HWY_LENGTH_MAX_PCT, savedPct);
        highwayLengthStepper.setDisplayValue(highwayLengthPct);
        highwayLengthStepper.setAtMin(highwayLengthPct <= HWY_LENGTH_MIN_PCT);
        highwayLengthStepper.setAtMax(highwayLengthPct >= HWY_LENGTH_MAX_PCT);
    }

    // Texture scale
    if (state.hasProperty("textureScale"))
    {
        int savedPct = juce::roundToInt((float)state["textureScale"] * 100.0f);
        texScalePct = juce::jlimit(TEX_SCALE_MIN_PCT, TEX_SCALE_MAX_PCT, savedPct);
        textureScaleStepper.setDisplayValue(texScalePct);
    }

    // Texture opacity
    if (state.hasProperty("textureOpacity"))
    {
        textureOpacityPct = juce::jlimit(TEX_OPACITY_MIN, TEX_OPACITY_MAX, juce::roundToInt((float)state["textureOpacity"] * 100.0f));
        textureOpacityStepper.setDisplayValue(textureOpacityPct);
    }

    // Highway texture
    if (highwayTextureNames.isEmpty())
    {
        highwayTextureStepper.setDisplayValue("n/a");
        highwayTextureStepper.setValueClickable(true);
    }
    else
    {
        juce::String savedTexture = state.getProperty("highwayTexture").toString();
        highwayTextureIndex = savedTexture.isNotEmpty() ? highwayTextureNames.indexOf(savedTexture) : 0;
        if (highwayTextureIndex < 0) highwayTextureIndex = 0;
        highwayTextureStepper.setDisplayValue(highwayTextureNames[highwayTextureIndex]);
        highwayTextureStepper.setValueClickable(false);
    }

    updateVisibility();
}

void ToolbarComponent::updateVisibility()
{
    // No top-bar visibility changes needed anymore — drum type moved to chart panel
}

void ToolbarComponent::setReaperMode(bool isReaper)
{
    reaperMode = isReaper;
}

int ToolbarComponent::getStripHeight() const
{
    // When the sub-toolbar is visible, the strip is the top portion only.
    if (interactionController.writeModeActive())
    {
        int subH = juce::roundToInt((float)getHeight()
            * (subToolbarHeightRatio / (1.0f + subToolbarHeightRatio)));
        return juce::jmax(0, getHeight() - subH);
    }
    return getHeight();
}

int ToolbarComponent::getReportedHeight(int baseStripHeight) const
{
    if (!interactionController.writeModeActive())
        return baseStripHeight;

    int subH = juce::roundToInt((float)baseStripHeight * subToolbarHeightRatio);
    return baseStripHeight + subH;
}

bool ToolbarComponent::refreshFromWriteController()
{
    writeSubToolbar.refreshFromController();

    bool nowVisible = interactionController.writeModeActive();
    if (writeSubToolbar.isVisible() != nowVisible)
    {
        // Visibility flipped — relayout the toolbar internally and signal
        // the caller so the parent (PluginEditor) reflows the highway.
        resized();
        return true;
    }

    // Visibility didn't change, but content might have — make sure the row
    // is laid out and repainted.
    resized();
    return false;
}

//==============================================================================
// Panel layouts

void ToolbarComponent::layoutChartPanel(juce::Component* panel)
{
    float s = chartButton.getScale();
    int margin = juce::roundToInt(12.0f * s);
    int pillH = juce::roundToInt(26.0f * s);
    int stepperH = juce::roundToInt(24.0f * s);
    int gap = juce::roundToInt(5.0f * s);
    int y = margin;
    int w = panel->getWidth() - margin * 2;
    int col2 = w / 2;
    int pillW = col2 - juce::roundToInt(2.0f * s);

    viewMenu.setScale(s);
    viewMenu.setBounds(margin, y, w, viewMenu.preferredHeight());
    y += viewMenu.getHeight();

    const bool rulesOpen = viewMenu.rulesExpanded();
    if (!rulesOpen)
    {
        for (auto& mod : modToggles) mod.pill->setVisible(false);
        hopoThresholdStepper.setVisible(false);
        panel->setSize(panel->getWidth(), y + margin);
        return;
    }
    y += gap;

    // Show toggles based on what's currently visible
    bool hasDrums = false, hasGuitar = false;
    if (enabledParts.empty())
    {
        // Non-REAPER fallback: use selected part
        Part current = getPartFromState(state);
        hasDrums = isDrumLike(current);
        hasGuitar = isGuitarLike(current);
    }
    else
    {
        for (auto p : enabledParts)
        {
            if (isDrumLike(p)) hasDrums = true;
            if (isGuitarLike(p)) hasGuitar = true;
        }
    }

    // Flow modifier pills left-to-right in 2-column rows
    int col = 0;
    for (auto& mod : modToggles)
    {
        bool visible = (mod.scope == ModScope::ALL)
                     || (mod.scope == ModScope::GUITAR && hasGuitar)
                     || (mod.scope == ModScope::DRUMS && hasDrums);
        mod.pill->setVisible(visible);
        if (!visible) continue;

        mod.pill->setBounds(margin + col * col2, y, pillW, pillH);
        col++;
        if (col >= 2) { col = 0; y += pillH + gap; }
    }
    if (col > 0) y += pillH + gap;

    if (hasDrums)
        discoFlipToggle.setDisabled(!cymbalsToggle.getToggleState());

    if (hasGuitar && autoHopoToggle.getToggleState())
    {
        hopoThresholdStepper.setBounds(margin, y, w, stepperH);
        hopoThresholdStepper.setVisible(true);
        y += stepperH + gap;
    }
    else
    {
        hopoThresholdStepper.setVisible(false);
    }

    panel->setSize(panel->getWidth(), y - gap + margin);
}

void ToolbarComponent::layoutSettingsPanel(juce::Component* panel)
{
    float s = settingsButton.getScale();
    int margin = juce::roundToInt(10.0f * s);
    int stepperH = juce::roundToInt(22.0f * s);
    int headerH = juce::roundToInt(16.0f * s);
    int gap = juce::roundToInt(4.0f * s);
    int sectionGap = juce::roundToInt(6.0f * s);
    int y = margin;
    int w = panel->getWidth() - margin * 2;

    // --- Display ---
    displayHeader.setBounds(margin, y, w, headerH);
    y += headerH + gap;

    framerateButtons.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    showFpsToggle.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    showBackgroundToggle.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    backgroundStepper.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    gemScaleStepper.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    barScaleStepper.setBounds(margin, y, w, stepperH);
    y += stepperH + sectionGap;

    // --- Highway ---
    highwayHeader.setBounds(margin, y, w, headerH);
    y += headerH + gap;

    highwayTextureStepper.setBounds(margin, y, w, stepperH);
    y += stepperH + gap;

    // Scale + Opacity: labels above, value-only steppers below, two columns
    {
        int colW = (w - gap) / 2;
        int labelH = juce::roundToInt(14.0f * s);
        textureScaleLabel.setFont(Theme::getUIFont(Theme::fontSize));
        textureOpacityLabel.setFont(Theme::getUIFont(Theme::fontSize));
        textureScaleLabel.setBounds(margin, y, colW, labelH);
        textureOpacityLabel.setBounds(margin + colW + gap, y, colW, labelH);
        y += labelH + juce::roundToInt(1.0f * s);
        textureScaleStepper.setBounds(margin, y, colW, stepperH);
        textureOpacityStepper.setBounds(margin + colW + gap, y, colW, stepperH);
        y += stepperH + gap;
    }

    {
        bool bemaniOn = bemaniModeToggle.getToggleState();
        stretchToggle.setVisible(!bemaniOn);
        if (!bemaniOn)
        {
            int halfW = (w - gap) / 2;
            bemaniModeToggle.setBounds(margin, y, halfW, stepperH);
            stretchToggle.setBounds(margin + halfW + gap, y, halfW, stepperH);
        }
        else
        {
            bemaniModeToggle.setBounds(margin, y, w, stepperH);
        }
        y += stepperH + gap;
    }

    trackDiscoveryToggle.setVisible(reaperMode);
    if (reaperMode)
    {
        trackDiscoveryToggle.setBounds(margin, y, w, stepperH);
        y += stepperH + sectionGap;
    }
    else
    {
        y += sectionGap - gap;
    }

    // --- Export ---
    // Only REAPER can render the audio, so the section is meaningless without it.
    exportHeader.setVisible(reaperMode);
    exportButton.setVisible(reaperMode);
    if (reaperMode)
    {
        exportHeader.setBounds(margin, y, w, headerH);
        y += headerH + gap;
        exportButton.setBounds(margin, y, w, stepperH);
        y += stepperH + sectionGap;
    }

    // --- Sync ---
    syncHeader.setBounds(margin, y, w, headerH);
    y += headerH + gap;

    syncOffsetStepper.setBounds(margin, y, w, stepperH);

    if (!reaperMode)
    {
        y += stepperH + gap;
        latencyStepper.setBounds(margin, y, w, stepperH);
        latencyStepper.setVisible(true);
    }
    else
    {
        latencyStepper.setVisible(false);
    }

    y += stepperH;
    panel->setSize(panel->getWidth(), y + margin);
}

void ToolbarComponent::initManualInstrumentSelector()
{
    auto guitarImg = juce::ImageCache::getFromMemory(BinaryData::icon_guitar_png, BinaryData::icon_guitar_pngSize);
    auto drumsImg  = juce::ImageCache::getFromMemory(BinaryData::icon_drums_png, BinaryData::icon_drums_pngSize);
    auto eliteImg  = juce::ImageCache::getFromMemory(BinaryData::icon_drums_png, BinaryData::icon_drums_pngSize);  // reuse drums icon until elite has its own
    instrumentSelector.setMultiSelectMode(false);
    instrumentSelector.setItems({
        { "Guitar", guitarImg },
        { "Drums",  drumsImg },
        { "Elite Drums", eliteImg }
    });
    instrumentSelector.onSelectionChanged = [this](int index) {
        static constexpr int selectorToPart[] = { (int)Part::GUITAR, (int)Part::DRUMS, (int)Part::ELITE_DRUMS };
        if (onPartChanged && index >= 0 && index < 3)
            onPartChanged(selectorToPart[index]);
        updateVisibility();
        if (chartButton.isPanelVisible())
        {
            chartButton.dismissPanel();
            chartButton.showPanel();
        }
    };
}

void ToolbarComponent::resetToManualMode()
{
    showMultiInstrument = false;
    discoveredParts.clear();
    enabledParts.clear();

    initManualInstrumentSelector();

    // Set selector to match current state
    int part = (int)state["part"];
    if (part == (int)Part::ELITE_DRUMS)
        instrumentSelector.setSelectedIndex(2);
    else if (part == (int)Part::DRUMS)
        instrumentSelector.setSelectedIndex(1);
    else
        instrumentSelector.setSelectedIndex(0);

    resized();
}

void ToolbarComponent::setDiscoveredParts(const std::vector<Part>& parts)
{
    discoveredParts = parts;
    showMultiInstrument = true;

    // Composite icons, badge included, so Rhythm and Co-op are not three identical guitars
    // in a row. Same renderer the parts menu uses.
    std::vector<CircleItem> circleItems;
    for (auto part : parts)
    {
        CircleItem item;
        item.tooltip = getPartDisplayName(part);
        item.image = PartIcon::get(part, partIconRenderSize);
        circleItems.push_back(std::move(item));
    }

    instrumentSelector.setItems(std::move(circleItems));
    // "All" sits as a row in the expanded panel rather than as another circle in the stack, so
    // it reads as a choice in a list instead of a fifteenth instrument, and it is the way back
    // to everything after scrolling down to one. It only earns that row when there is more
    // than one thing to be all of: with a single instrument it presses the same button twice.
    instrumentSelector.setMultiSelectMode(true, parts.size() > 1);

    // Wire multi-select callback
    instrumentSelector.onMultiSelectionChanged = [this](int index, bool modifierHeld) {
        if (index == -1)
        {
            // "All" clicked
            if (onAllInstrumentsClicked) onAllInstrumentsClicked();
            return;
        }
        if (index >= 0 && index < (int)discoveredParts.size())
        {
            if (onInstrumentClicked)
                onInstrumentClicked(discoveredParts[index], modifierHeld);
        }
    };

    // Default: all selected
    std::set<int> allIndices;
    for (int i = 0; i < (int)parts.size(); ++i)
        allIndices.insert(i);
    instrumentSelector.setMultiSelectedIndices(allIndices);

    resized();
}

void ToolbarComponent::setEnabledParts(const std::set<Part>& enabled)
{
    enabledParts = enabled;

    // Update multi-select indices on instrumentSelector
    std::set<int> indices;
    for (int i = 0; i < (int)discoveredParts.size(); ++i)
        if (enabled.count(discoveredParts[i]) > 0)
            indices.insert(i);
    instrumentSelector.setMultiSelectedIndices(indices);
    if (chartButton.isPanelVisible())
        chartButton.relayoutPanel();
    resized(); // stacking width may change
}

void ToolbarComponent::setEnabledDifficulties(const std::set<SkillLevel>& diffs)
{
    // Map SkillLevel to index: Expert→0, Hard→1, Medium→2, Easy→3
    std::set<int> indices;
    for (auto s : diffs)
    {
        switch (s)
        {
            case SkillLevel::EXPERT: indices.insert(0); break;
            case SkillLevel::HARD:   indices.insert(1); break;
            case SkillLevel::MEDIUM: indices.insert(2); break;
            case SkillLevel::EASY:   indices.insert(3); break;
        }
    }
    difficultySelector.setMultiSelectedIndices(indices);
    resized(); // stacking width may change
}

void ToolbarComponent::enableMultiDifficultyMode(bool enabled)
{
    showMultiDifficulty = enabled;
    difficultySelector.setMultiSelectMode(enabled, enabled); // with "All" option
    resized();
}

void ToolbarComponent::setLatencyOffsetRange(int minMs, int maxMs)
{
    syncOffsetMin = minMs;
    syncOffsetMax = maxMs;
    syncOffsetMs = juce::jlimit(minMs, maxMs, syncOffsetMs);
    syncOffsetStepper.setDisplayValue(syncOffsetMs);
}
