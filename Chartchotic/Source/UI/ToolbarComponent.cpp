#include "ToolbarComponent.h"
#include "../DebugTools/Perf.h"
#include "TooltipStrings.h"
#include "../Audio/MonitorPlayer.h"
#include "../Editor/InteractionController.h"
#include "LookAndFeel/ChartchoticLookAndFeel.h"
#include "../Visual/Utils/PaletteLanes.h"

static const juce::StringArray framerateLabels = { "15", "30", "60", "Native" };
static const juce::StringArray latencyLabels = { "0ms", "250ms", "500ms", "750ms", "1000ms", "1500ms" };
static const juce::StringArray hopoThresholdLabels = { "Tight", "Default", "Loose" };

ToolbarComponent::ToolbarComponent(juce::ValueTree& state, InteractionController& interactionController)
    : state(state), interactionController(interactionController)
{
    initTopBar();
    initLookAndSettings();
    initMenu();
}

ToolbarComponent::~ToolbarComponent()
{
    partPicker.dismissPanel();
    menuButton.dismissPanel();
    metronomeButton.dismissPanel();
}

//==============================================================================
// Top bar controls

void ToolbarComponent::initTopBar()
{
    initPartPicker();

    // Logo
    addAndMakeVisible(logo);

    modeSwitch.setMode(modeFromController());
    modeSwitch.onModeChosen = [this](ModeSwitch::Mode m) {
        if (m == ModeSwitch::Mode::Read)
        {
            interactionController.setWriteModeActive(false);
            return;
        }
        interactionController.setView(m == ModeSwitch::Mode::Write ? EditorView::Notes : lastMarkView);
        interactionController.setWriteModeActive(true);
    };
    addAndMakeVisible(modeSwitch);

    // Audio monitor. The editor reads these each frame, so the toolbar only records them.
    monitorClickToggle.setTooltip("Metronome");
    monitorNotesToggle.setTooltip("Play a sample for every note in the focused chart");
    for (auto* t : { &monitorClickToggle, &monitorNotesToggle, &keepPitchToggle })
        t->setSwitchOnRight(true);
    // A sound switched on here is meant to be heard, so it brings the master back on too.
    monitorClickToggle.onClick = [this]()
    {
        state.setProperty("monitorClick", monitorClickToggle.getToggleState(), nullptr);
        if (monitorClickToggle.getToggleState()) state.setProperty("monitorOn", true, nullptr);
        refreshMetronomeButton();
    };
    monitorNotesToggle.onClick = [this]()
    {
        state.setProperty("monitorNotes", monitorNotesToggle.getToggleState(), nullptr);
        if (monitorNotesToggle.getToggleState()) state.setProperty("monitorOn", true, nullptr);
        refreshMetronomeButton();
    };
    levelScale.setRange(MonitorPlayer::LEVEL_MIN_DB, MonitorPlayer::LEVEL_MAX_DB);
    for (auto* readout : { &speedReadout, &clickReadout, &notesReadout })
    {
        readout->setJustificationType(juce::Justification::centredRight);
        readout->setInterceptsMouseClicks(false, false);
    }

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
        slider->getProperties().set(ChartchoticLookAndFeel::sliderTickProperty, MonitorPlayer::LEVEL_DEFAULT_DB);
        // Init-captures: C++17 cannot capture a structured binding by name.
        slider->onValueChange = [this, s = slider, id = juce::Identifier(key)]()
        {
            state.setProperty(id, s->getValue(), nullptr);
            refreshAudioReadouts();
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
    speedSlider.getProperties().set(ChartchoticLookAndFeel::sliderTickProperty, 1.0);
    speedSlider.onValueChange = [this]()
    {
        refreshAudioReadouts();
        if (onPlaybackSpeedChanged) onPlaybackSpeedChanged(speedSlider.getValue());
    };
    keepPitchToggle.setTooltip("Keep pitch: the audio stays in tune when the speed changes (REAPER's preserve pitch)");
    // The switch flips itself on click, but what it shows after that is what REAPER reports:
    // setPlaybackSpeed corrects it the next frame, so a toggle that did not take never sticks.
    keepPitchToggle.onClick = [this]() { if (onKeepPitchToggled) onKeepPitchToggled(); };
    metronomeButton.setTooltip("Metronome, note audio and playback speed (scroll to change speed). "
                               "The bar along the bottom turns the sound on or off");
    // Lit means sounding. Off with nothing picked to hear, turning it on picks the metronome,
    // so the click always does something audible.
    metronomeButton.onBarClicked = [this]()
    {
        const bool sounding = (bool)state.getProperty("monitorOn", true)
                           && (monitorClickToggle.getToggleState() || monitorNotesToggle.getToggleState());
        state.setProperty("monitorOn", !sounding, nullptr);
        if (!sounding && !monitorClickToggle.getToggleState() && !monitorNotesToggle.getToggleState())
        {
            monitorClickToggle.setToggleState(true);
            state.setProperty("monitorClick", true, nullptr);
        }
        refreshMetronomeButton();
    };
    metronomeButton.onSpeedWheel = [this](int steps)
    {
        if (!speedAvailable) return;
        const double next = PlayRateMath::snap(speedSlider.getValue() + steps * PlayRateMath::kStep);
        speedSlider.setValue(next, juce::sendNotificationSync);
    };
    for (auto* c : std::initializer_list<juce::Component*>{
             &speedHeader, &speedSlider, &speedReadout, &keepPitchLabel, &keepPitchToggle,
             &monitorHeader, &levelScale,
             &clickLabel, &monitorClickLevel, &clickReadout, &monitorClickToggle,
             &notesLabel, &monitorNotesLevel, &notesReadout, &monitorNotesToggle })
        metronomeButton.addPanelChild(c);
    metronomeButton.setPanelSize(metronomePanelW, metronomePanelInitialH);
    metronomeButton.onLayoutPanel = [this](juce::Component* panel) { layoutMetronomePanel(panel); };
    metronomeButton.setMenuGroup(&squareMenuGroup);
    squareMenuGroup.add(&metronomeButton, [this]() { metronomeButton.dismissPanel(); });
    // Its state and panel live here with the monitor's controls, but the footer shows it,
    // beside the waveform, so it opens upward (getMetronomeButton).
    metronomeButton.setOpensUpward(true);


    // Note Speed stepper (no label — tooltip on hover)
    noteSpeedStepper.setDisplayValue(noteSpeedLabel(noteSpeed));
    noteSpeedStepper.setLabelRatio(0.0f);
    noteSpeedStepper.setCaption("NOTE SPEED");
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
    highwayLengthStepper.setCaption("HWY LENGTH");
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
// The menu: Layers, Look and Settings pages beside an icon column, Export at its foot

void ToolbarComponent::initMenu()
{
    layersPanel.onViewChanged = [this](ViewLayers::Mode m, const ViewOptions& v) { if (onViewChanged) onViewChanged(m, v); };
    layersPanel.onLayoutChanged = [this]() { relayoutMenu(); };

    menuRail.onPageChosen = [this](MenuRail::Page p) { showMenuPage(p); };
    menuRail.onExport = [this]() {
        // The menu would otherwise sit over the dialog it just opened.
        menuButton.dismissPanel();
        if (onExportChart) onExportChart();
    };

    // Every page's controls are children of the one panel; the layout shows the page's own.
    menuButton.addPanelChild(&menuRail);
    for (auto page : { MenuRail::Page::Layers, MenuRail::Page::Look, MenuRail::Page::Tracks, MenuRail::Page::Settings })
        for (auto* c : pageChildren(page))
            menuButton.addPanelChild(c);

    // A part's MIDI is one track, picked from a list; its audio is any number, ticked in one
    // that stays open. Adding a part is picking its MIDI.
    tracksPanel.onMidi = [this](Part p, juce::Rectangle<int> area) { showTrackMenu(p, area); };
    tracksPanel.onAddPart = [this](Part p, juce::Rectangle<int> area) { showTrackMenu(p, area); };
    tracksPanel.onAudio = [this](std::optional<Part> p, juce::Rectangle<int> area) { showAudioMenu(p, area); };
    menuButton.setTooltip("Menu");
    menuButton.setPanelSize((int)menuLayersWidthPx, 300);
    menuButton.onLayoutPanel = [this](juce::Component* panel) { layoutMenuPanel(panel); };
    menuButton.setMenuGroup(&squareMenuGroup);
    squareMenuGroup.add(&menuButton, [this]() { menuButton.dismissPanel(); });
    addAndMakeVisible(menuButton);
}

std::vector<juce::Component*> ToolbarComponent::pageChildren(MenuRail::Page page)
{
    switch (page)
    {
        case MenuRail::Page::Layers:
            return { &layersPanel };
        case MenuRail::Page::Look:
            return { &backgroundHeader, &backgroundStepper, &showBackgroundToggle,
                     &highwayHeader, &highwayTextureStepper, &textureScaleStepper, &textureOpacityStepper,
                     &stretchToggle, &bemaniModeToggle,
                     &notesHeader, &gemScaleStepper, &barScaleStepper };
        case MenuRail::Page::Tracks:
            return { &trackDiscoveryToggle, &tracksPanel };
        case MenuRail::Page::Settings:
            return { &syncHeader, &syncOffsetStepper, &latencyStepper,
                     &performanceHeader, &framerateLabel, &framerateButtons, &showFpsToggle };
    }
    return {};
}

void ToolbarComponent::showMenuPage(MenuRail::Page page)
{
    menuRail.setPage(page);
    relayoutMenu();
}

//==============================================================================
// Look and Settings controls

void ToolbarComponent::initLookAndSettings()
{
    for (auto* t : { &showBackgroundToggle, &stretchToggle, &bemaniModeToggle, &showFpsToggle, &trackDiscoveryToggle })
        t->setSwitchOnRight(true);

    // --- Look ---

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

    framerateLabel.setColour(juce::Label::textColourId, juce::Colour(Theme::menuText));
    framerateLabel.setBorderSize({});
    framerateLabel.setInterceptsMouseClicks(false, false);
    showBackgroundToggle.setTooltip("Show background");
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
        relayoutMenu();   // the Tracks page shows its table only while discovery is on
    };
    trackDiscoveryTooltip.setText(TooltipStrings::trackDiscovery);
    trackDiscoveryTooltip.attachTo(trackDiscoveryToggle);

    bemaniModeToggle.setToggleState(false);
    bemaniModeToggle.onClick = [this]() {
        bool on = bemaniModeToggle.getToggleState();
        state.setProperty("bemaniMode", on, nullptr);
        // Bemani has no stretch, and hides the length stepper in the header
        resized();
        relayoutMenu();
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
    const float menuScale = (float)stripH / menuSpecHeaderPx;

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

    int h = juce::roundToInt((float)stripH * HEADER_BUTTON_RATIO);
    Theme::setControlHeight((float)h);
    int gap = juce::roundToInt(6.0f * scale);
    int y = (stripH - h) / 2;

    int margin = juce::roundToInt(6.0f * scale);
    int x = margin;

    // Part and difficulty: grows for a second and third part only, so the rest of the header
    // moves at most twice. Every menu hangs from the header row, over the write row when it shows.
    {
        const int pickerW = partPicker.preferredWidth(h);
        const int pickerH = PartPickerButton::preferredHeight(h);
        partPicker.setBounds(x, y - (pickerH - h) / 2, pickerW, pickerH);
        partPicker.setPanelTopMargin(stripH);
        partPicker.setScale(menuScale);
        x += pickerW + gap;
    }

    // Right side: popup buttons (compute positions first for centering)
    int rx = getWidth() - margin;

    menuButton.setPanelTopMargin(stripH);
    menuButton.setScale(menuScale);

    rx -= h;
    menuButton.setBounds(rx, y, h, h);

    // The metronome sits in the footer beside the waveform, opening up to here at most.
    metronomeButton.setScale(menuScale);
    metronomeButton.setPanelTopMargin(stripH);

    // Note Speed + Highway Length steppers (Bemani hides length)
    int stepW = juce::roundToInt(66.0f * scale);
    int stepGap = juce::roundToInt(4.0f * scale);
    bool bemani = bemaniModeToggle.getToggleState();
    highwayLengthStepper.setVisible(!bemani);
    int stepsW = bemani ? stepW : stepW * 2 + stepGap;

    // Read / Write / Mark, then the two steppers: one group, centred in what the logo leaves.
    const int modeW = ModeSwitch::widthFor(h);
    const int groupGap = gap * 2;
    const int groupW = modeW + groupGap + stepsW;

    // The logo takes what the controls leave: full size when it fits, shrunk when it nearly
    // does, gone when it would be too small to read. Never under the group.
    const float fullFont = (float)stripH * logoFontRatio;
    logo.setFontSize(fullFont);
    const int logoPad = juce::roundToInt(logoPadPx * scale);
    const int logoRoom = rx - gap - groupW - gap - x;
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
    int gx = leftEdge + (rx - leftEdge - groupW) / 2;
    gx = juce::jmax(leftEdge + (showLogo ? 0 : gap), juce::jmin(gx, rx - gap - groupW));
    modeSwitch.setBounds(gx, y, modeW, h);
    int cx = gx + modeW + groupGap;
    noteSpeedStepper.setBounds(cx, y, stepW, h);
    if (!bemani)
        highwayLengthStepper.setBounds(cx + stepW + stepGap, y, stepW, h);
}

//==============================================================================
// State

void ToolbarComponent::setPlaybackSpeed(double rate, bool keepPitch, bool pitchToggleKnown, bool available)
{
    if (speedAvailable != available || this->pitchToggleKnown != pitchToggleKnown)
    {
        speedAvailable = available;
        this->pitchToggleKnown = pitchToggleKnown;
        metronomeButton.relayoutPanel();
    }

    // "0.50x", as the Audio menu shows it. Nothing at 1x.
    juce::String label;
    if (available && !PlayRateMath::same(rate, 1.0))
        label = juce::String(PlayRateMath::snap(rate), PlayRateMath::kDisplayDecimals) + "x";
    metronomeButton.setRateBadge(label);
    if (!available) return;

    // Not while dragging, or the read-back would fight the thumb.
    if (!speedSlider.isMouseButtonDown() && !PlayRateMath::same(speedSlider.getValue(), rate))
    {
        speedSlider.setValue(rate, juce::dontSendNotification);
        refreshAudioReadouts();
    }

    keepPitchToggle.setToggleState(keepPitch);
    keepPitchLabel.setLit(keepPitch);
}

void ToolbarComponent::refreshAudioReadouts()
{
    // Whole dB where the value is whole, one place where it sits on a half.
    auto db = [](double v) {
        const bool whole = std::abs(v - std::round(v)) < 0.01;
        return (v > 0.0 ? "+" : "") + juce::String(v, whole ? 0 : 1) + " dB";
    };
    speedReadout.setText(juce::String(speedSlider.getValue(), 2) + "x", juce::dontSendNotification);
    clickReadout.setText(db(monitorClickLevel.getValue()), juce::dontSendNotification);
    notesReadout.setText(db(monitorNotesLevel.getValue()), juce::dontSendNotification);

    const bool clickOn = monitorClickToggle.getToggleState(), notesOn = monitorNotesToggle.getToggleState();
    clickLabel.setLit(clickOn);
    notesLabel.setLit(notesOn);
    auto ink = [](bool on) { return juce::Colour(on ? Theme::textWhite : Theme::textDim); };
    speedReadout.setColour(juce::Label::textColourId, ink(true));
    clickReadout.setColour(juce::Label::textColourId, ink(clickOn));
    notesReadout.setColour(juce::Label::textColourId, ink(notesOn));
    monitorClickLevel.setAlpha(clickOn ? 1.0f : offLevelAlpha);
    monitorNotesLevel.setAlpha(notesOn ? 1.0f : offLevelAlpha);
}

void ToolbarComponent::layoutMetronomePanel(juce::Component* panel)
{
    const float s = metronomeButton.getScale();
    auto px = [s](float ref) { return juce::roundToInt(ref * s); };
    const int margin = px(metronomeMarginPx);
    const int rowH = px(metronomeRowHPx);
    const int gap = px(metronomeGapPx);
    const int iconCol = px(IconLabel::columnRef);
    const int nameW = px(metronomeNameWPx);
    const int readoutW = px(metronomeReadoutWPx);
    const int switchW = px(SlideToggle::trackWRef);
    const int switchZone = switchW + gap + px(metronomeSwitchGapPx);   // the switch and the gap before it
    const int w = panel->getWidth() - margin * 2;
    speedReadout.setFont(Theme::menuFont(metronomeSpeedFontPx, s));
    for (auto* readout : { &clickReadout, &notesReadout })
        readout->setFont(Theme::menuFont(metronomeReadoutFontPx, s));
    for (auto* readout : { &speedReadout, &clickReadout, &notesReadout })
        readout->setBorderSize({});
    for (auto* t : { &keepPitchToggle, &monitorClickToggle, &monitorNotesToggle })
        t->setScale(s);
    for (auto* l : { &keepPitchLabel, &clickLabel, &notesLabel })
        l->setScale(s);
    for (auto* h : { &speedHeader, &monitorHeader })
        h->setScale(s);
    levelScale.setScale(s);
    auto sliderSize = [s](juce::Slider& slider, float trackPx, float thumbPx)
    {
        slider.getProperties().set(ChartchoticLookAndFeel::sliderTrackPxProperty, trackPx * s);
        slider.getProperties().set(ChartchoticLookAndFeel::sliderThumbPxProperty, thumbPx * s);
    };
    sliderSize(speedSlider, speedTrackPx, speedThumbPx);
    sliderSize(monitorClickLevel, levelTrackPx, levelThumbPx);
    sliderSize(monitorNotesLevel, levelTrackPx, levelThumbPx);

    int y = margin;
    auto header = [&](PanelSectionHeader& h)
    {
        y += px(menuHeaderTopPx);
        h.setBounds(margin, y, w, px(menuHeaderPx));
        y += px(menuHeaderPx) + px(menuHeaderBottomPx);
    };

    // Speed is the host's playrate, so outside REAPER there is nothing to set.
    for (auto* c : std::initializer_list<juce::Component*>{ &speedHeader, &speedSlider, &speedReadout })
        c->setVisible(speedAvailable);
    keepPitchLabel.setVisible(speedAvailable && pitchToggleKnown);
    keepPitchToggle.setVisible(speedAvailable && pitchToggleKnown);
    if (speedAvailable)
    {
        header(speedHeader);

        // The full width, thicker than the levels: speed is the panel's first control. The value
        // sits at the right end; the bubble shows it too while dragging.
        const int speedH = px(metronomeSpeedRowPx);
        const int speedReadoutW = px(metronomeSpeedReadoutWPx);
        speedSlider.setPopupDisplayEnabled(true, true, panel);
        speedSlider.setBounds(margin, y, w - speedReadoutW - gap, speedH);
        speedReadout.setBounds(margin + w - speedReadoutW, y, speedReadoutW, speedH);
        y += speedH;

        if (pitchToggleKnown)
        {
            keepPitchLabel.setBounds(margin, y, w - switchZone, rowH);
            keepPitchToggle.setBounds(margin + w - switchW, y, switchW, rowH);
            y += rowH;
        }
    }

    // Monitor: the scale sits over the level sliders' own column.
    const int sliderX = margin + iconCol + gap + nameW + gap;
    const int sliderW = margin + w - switchZone - readoutW - gap - sliderX;
    const int readoutX = sliderX + sliderW + gap;
    y += px(menuHeaderTopPx);
    const int scaleH = px(metronomeScaleHPx);
    monitorHeader.setBounds(margin, y, w, scaleH);
    levelScale.setBounds(margin, y, w, scaleH);
    levelScale.setColumns({ sliderX - margin, sliderX - margin + sliderW }, { readoutX - margin, readoutX - margin + readoutW });
    y += scaleH + px(metronomeScaleBottomPx);

    auto monitorRow = [&](IconLabel& label, NotchSlider& level, juce::Label& readout, SlideToggle& toggle)
    {
        label.setBounds(margin, y, iconCol + gap + nameW, rowH);
        level.setPopupDisplayEnabled(true, true, panel);
        level.setBounds(sliderX, y, sliderW, rowH);
        readout.setBounds(readoutX, y, readoutW, rowH);
        toggle.setBounds(margin + w - switchW, y, switchW, rowH);
        y += rowH;
    };
    monitorRow(clickLabel, monitorClickLevel, clickReadout, monitorClickToggle);
    monitorRow(notesLabel, monitorNotesLevel, notesReadout, monitorNotesToggle);

    refreshAudioReadouts();
    panel->setSize(panel->getWidth(), y + margin);
}

void ToolbarComponent::refreshMetronomeButton()
{
    const bool master = (bool)state.getProperty("monitorOn", true);
    metronomeButton.setMonitoring(master && (monitorClickToggle.getToggleState() || monitorNotesToggle.getToggleState()));
    refreshAudioReadouts();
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
    // Note speed
    setNoteSpeed(state.hasProperty("noteSpeed") ? (int)state["noteSpeed"] : NOTE_SPEED_DEFAULT);

    // Drum type → the PRO chip on the Drums row (Pro = 2)
    drumsPro = (int)state["drumType"] == 2;
    refreshPartPicker();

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

    // Stretch to fill (the menu hides it in Bemani mode)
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

ModeSwitch::Mode ToolbarComponent::modeFromController() const
{
    if (!interactionController.writeModeActive()) return ModeSwitch::Mode::Read;
    return interactionController.view() == EditorView::Notes ? ModeSwitch::Mode::Write
                                                             : ModeSwitch::Mode::Mark;
}

bool ToolbarComponent::refreshFromWriteController()
{
    writeSubToolbar.refreshFromController();

    if (interactionController.view() != EditorView::Notes)
        lastMarkView = interactionController.view();
    modeSwitch.setMode(modeFromController());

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

void ToolbarComponent::layoutMenuPanel(juce::Component* panel)
{
    const float s = menuButton.getScale();
    auto px = [s](float ref) { return juce::roundToInt(ref * s); };
    // Tracks and Export are REAPER's: outside it there is no project to map or render.
    menuRail.setReaperItemsVisible(reaperMode);
    if (!reaperMode && menuRail.getPage() == MenuRail::Page::Tracks)
        menuRail.setPage(MenuRail::Page::Layers);
    const auto page = menuRail.getPage();
    const bool wide = page == MenuRail::Page::Layers || page == MenuRail::Page::Tracks;
    const int railW = px(menuRailWidthPx);
    const int panelW = px(wide ? menuLayersWidthPx : menuPageWidthPx);
    const int x = px(menuPadSidePx), y = px(menuPadTopPx);
    const int pageW = panelW - railW - x * 2;

    for (auto p : { MenuRail::Page::Layers, MenuRail::Page::Look, MenuRail::Page::Tracks, MenuRail::Page::Settings })
        if (p != page)
            for (auto* c : pageChildren(p)) c->setVisible(false);
    for (auto* c : pageChildren(page)) c->setVisible(true);

    int bottom = 0;
    switch (page)
    {
        case MenuRail::Page::Layers:   bottom = layoutLayersPage(x, y, pageW, s);   break;
        case MenuRail::Page::Look:     bottom = layoutLookPage(x, y, pageW, s);     break;
        case MenuRail::Page::Tracks:   bottom = layoutTracksPage(x, y, pageW, s);   break;
        case MenuRail::Page::Settings: bottom = layoutSettingsPage(x, y, pageW, s); break;
    }

    // Never shorter than the icon column needs, so Export keeps its place at the foot.
    menuRail.setScale(s);
    const int panelH = juce::jmax(bottom + px(menuPadBottomPx), px(menuMinHeightPx), menuRail.preferredHeight());
    panel->setSize(panelW, panelH);
    menuRail.setBounds(panelW - railW, 0, railW, panelH);
}

int ToolbarComponent::layoutLayersPage(int x, int y, int w, float s)
{
    layersPanel.setScale(s);
    layersPanel.setBounds(x, y, w, layersPanel.preferredHeight());
    return layersPanel.getBottom();
}

// Discovery first, since it decides whether there is anything below it to map.
int ToolbarComponent::layoutTracksPage(int x, int y, int w, float s)
{
    trackDiscoveryToggle.setScale(s);
    menuRow(trackDiscoveryToggle, x, y, w, menuRowPx, s);
    y += juce::roundToInt(menuHeaderTopPx * s);

    tracksPanel.setDiscoveryOff(!trackDiscoveryToggle.getToggleState());
    tracksPanel.setScale(s);
    tracksPanel.setBounds(x, y, w, tracksPanel.preferredHeight(w));
    return tracksPanel.getBottom();
}

// A section header with the mock's margins above and below it; y moves past it.
void ToolbarComponent::menuHeader(PanelSectionHeader& h, int x, int& y, int w, float s)
{
    y += juce::roundToInt(menuHeaderTopPx * s);
    h.setScale(s);
    h.setBounds(x, y, w, juce::roundToInt(menuHeaderPx * s));
    y += juce::roundToInt((menuHeaderPx + menuHeaderBottomPx) * s);
}

void ToolbarComponent::menuRow(juce::Component& c, int x, int& y, int w, float rowPx, float s)
{
    const int h = juce::roundToInt(rowPx * s);
    c.setBounds(x, y, w, h);
    y += h;
}

int ToolbarComponent::layoutLookPage(int x, int y, int w, float s)
{
    for (auto* t : { &showBackgroundToggle, &stretchToggle, &bemaniModeToggle })
        t->setScale(s);
    for (auto* v : { &backgroundStepper, &highwayTextureStepper, &textureScaleStepper, &textureOpacityStepper,
                     &gemScaleStepper, &barScaleStepper })
        v->setInline(s);

    // Background: the picker and its on/off switch share one row.
    menuHeader(backgroundHeader, x, y, w, s);
    const int switchW = juce::roundToInt(SlideToggle::trackWRef * s);
    const int rowH = juce::roundToInt(menuRowPx * s);
    backgroundStepper.setBounds(x, y, w - switchW - juce::roundToInt(menuSwitchGapPx * s), rowH);
    showBackgroundToggle.setBounds(x + w - switchW, y, switchW, rowH);
    y += rowH;

    menuHeader(highwayHeader, x, y, w, s);
    menuRow(highwayTextureStepper, x, y, w, menuValueRowPx, s);
    menuRow(textureScaleStepper, x, y, w, menuValueRowPx, s);
    menuRow(textureOpacityStepper, x, y, w, menuValueRowPx, s);
    const bool bemani = bemaniModeToggle.getToggleState();
    stretchToggle.setVisible(!bemani);
    if (!bemani) menuRow(stretchToggle, x, y, w, menuRowPx, s);
    menuRow(bemaniModeToggle, x, y, w, menuRowPx, s);

    menuHeader(notesHeader, x, y, w, s);
    menuRow(gemScaleStepper, x, y, w, menuValueRowPx, s);
    menuRow(barScaleStepper, x, y, w, menuValueRowPx, s);
    return y;
}

int ToolbarComponent::layoutSettingsPage(int x, int y, int w, float s)
{
    showFpsToggle.setScale(s);
    syncOffsetStepper.setInline(s);
    latencyStepper.setInline(s);

    // --- Sync ---
    menuHeader(syncHeader, x, y, w, s);
    menuRow(syncOffsetStepper, x, y, w, menuValueRowPx, s);
    // REAPER hands over MIDI ahead of time; elsewhere the plugin asks for it in advance.
    latencyStepper.setVisible(!reaperMode);
    if (!reaperMode) menuRow(latencyStepper, x, y, w, menuValueRowPx, s);

    // --- Performance ---
    menuHeader(performanceHeader, x, y, w, s);
    const int rowH = juce::roundToInt(framerateRowPx * s);
    const int segW = juce::roundToInt(framerateSegWPx * s), segH = juce::roundToInt(framerateSegHPx * s);
    framerateLabel.setFont(Theme::menuFont(SlideToggle::labelFontRef, s));
    framerateLabel.setBounds(x, y, w - segW, rowH);
    framerateButtons.setMenuStyle(menuSegFontPx, s, menuSegCornerPx);
    framerateButtons.setBounds(x + w - segW, y + (rowH - segH) / 2, segW, segH);
    y += rowH;
    menuRow(showFpsToggle, x, y, w, menuRowPx, s);
    return y;
}

//==============================================================================
// Part picker and part menu

// Grid column for a difficulty: Expert first, Easy last.
static int columnOf(SkillLevel s) { return 4 - (int)s; }
static SkillLevel skillOfColumn(int c) { return (SkillLevel)(4 - c); }

void ToolbarComponent::initPartPicker()
{
    partPicker.setTooltip("Part and difficulty");
    partPicker.setPanelAlignedToButtonLeft(true);
    partPicker.setPanelSize(partMenuWidthPx, 300);
    partPicker.addPanelChild(&partGrid);
    for (auto* c : std::initializer_list<juce::Component*>{ &drumRulesDivider, &drumRulesHeader, &dynamicsToggle,
                                                            &kick2xToggle, &discoFlipToggle, &guitarRulesDivider,
                                                            &guitarRulesHeader, &autoHopoToggle, &hopoThresholdStepper })
        partPicker.addPanelChild(c);
    partPicker.onLayoutPanel = [this](juce::Component* panel) { layoutPartMenu(panel); };
    partPicker.setMenuGroup(&circleMenuGroup);
    circleMenuGroup.add(&partPicker, [this]() { partPicker.dismissPanel(); });
    addAndMakeVisible(partPicker);

    partGrid.onCell = [this](int row, int column, bool shift) {
        const auto rows = partRows();
        if (row < (int)rows.size()) partCellClicked(rows[(size_t)row], skillOfColumn(column), shift);
    };
    // A row tab: that part at every difficulty. A column tab: every part at that difficulty.
    partGrid.onRowTab = [this](int row) {
        const auto rows = partRows();
        if (row >= (int)rows.size()) return;
        if (!showMultiInstrument) { if (onPartChanged) onPartChanged((int)rows[(size_t)row]); refreshPartPicker(); return; }
        if (onInstrumentClicked) onInstrumentClicked(rows[(size_t)row], false);
        if (onAllDifficultiesClicked) onAllDifficultiesClicked();
    };
    partGrid.onColumnTab = [this](int column) {
        if (!showMultiInstrument) { if (onSkillChanged) onSkillChanged((int)skillOfColumn(column)); refreshPartPicker(); return; }
        if (onAllInstrumentsClicked) onAllInstrumentsClicked();
        if (onDifficultyClicked) onDifficultyClicked(skillOfColumn(column), false);
    };
    partGrid.onPro = [this]() {
        drumsPro = !drumsPro;
        if (onDrumTypeChanged) onDrumTypeChanged(drumsPro ? 2 : 1);   // Pro = 2, Normal = 1
        refreshPartPicker();
    };

    for (auto* t : { &dynamicsToggle, &kick2xToggle, &discoFlipToggle, &autoHopoToggle })
        t->setSwitchOnRight(true);

    autoHopoToggle.setToggleState(DEFAULT_AUTO_HOPO);
    autoHopoToggle.onClick = [this]() {
        if (onAutoHopoChanged) onAutoHopoChanged(autoHopoToggle.getToggleState());
        partPicker.relayoutPanel();   // the threshold shows only with Auto HOPO on
    };

    hopoThresholdStepper.setTooltip("HOPO Threshold");
    hopoThresholdStepper.setDisplayValue(hopoThresholdLabels[hopoThresholdIndex]);
    hopoThresholdStepper.onStep = [this](int delta) {
        int count = hopoThresholdLabels.size();
        hopoThresholdIndex = juce::jlimit(0, count - 1, hopoThresholdIndex + delta);
        hopoThresholdStepper.setDisplayValue(hopoThresholdLabels[hopoThresholdIndex]);
        if (onHopoThresholdChanged) onHopoThresholdChanged(hopoThresholdIndex);
    };

    dynamicsToggle.onClick = [this]() { if (onDynamicsChanged) onDynamicsChanged(dynamicsToggle.getToggleState()); };
    kick2xToggle.onClick = [this]() { if (onKick2xChanged) onKick2xChanged(kick2xToggle.getToggleState()); };
    discoFlipToggle.onClick = [this]() { if (onDiscoFlipChanged) onDiscoFlipChanged(discoFlipToggle.getToggleState()); };

    discoFlipTooltip.setText(TooltipStrings::discoFlip);
    discoFlipTooltip.attachTo(discoFlipToggle);
    hopoThresholdTooltip.setText(TooltipStrings::hopoThreshold);
    hopoThresholdTooltip.attachTo(hopoThresholdStepper);
}

std::vector<Part> ToolbarComponent::partRows() const
{
    if (showMultiInstrument) return discoveredParts;
    return { Part::GUITAR, Part::DRUMS, Part::ELITE_DRUMS };
}

std::set<Part> ToolbarComponent::partsOn() const
{
    if (showMultiInstrument) return enabledParts;
    return { getPartFromState(state) };
}

std::set<SkillLevel> ToolbarComponent::difficultiesOn() const
{
    if (showMultiInstrument && !enabledDifficulties.empty()) return enabledDifficulties;
    const int skill = juce::jlimit(1, 4, state.hasProperty("skillLevel") ? (int)state["skillLevel"] : 4);
    return { (SkillLevel)skill };
}

// A click shows just that part at that difficulty. Shift adds or removes: the part when the
// difficulty is already the one showing, the difficulty when the part is the one showing, and
// otherwise everything moves to the clicked difficulty with the part added, since several
// parts at several difficulties is not a view the editor has.
void ToolbarComponent::partCellClicked(Part part, SkillLevel skill, bool shift)
{
    if (!showMultiInstrument)
    {
        if (onPartChanged && part != getPartFromState(state)) onPartChanged((int)part);
        if (onSkillChanged) onSkillChanged((int)skill);
        updateVisibility();
        refreshPartPicker();
        return;
    }

    const auto parts = partsOn();
    const auto skills = difficultiesOn();
    if (!shift)
    {
        if (onInstrumentClicked) onInstrumentClicked(part, false);
        if (onDifficultyClicked) onDifficultyClicked(skill, false);
    }
    else if (skills.size() == 1 && *skills.begin() == skill)
    {
        if (onInstrumentClicked) onInstrumentClicked(part, true);
    }
    else if (parts.size() == 1 && *parts.begin() == part)
    {
        if (onDifficultyClicked) onDifficultyClicked(skill, true);
    }
    else
    {
        if (onDifficultyClicked) onDifficultyClicked(skill, false);
        if (parts.count(part) == 0 && onInstrumentClicked) onInstrumentClicked(part, true);
    }
}

void ToolbarComponent::refreshPartPicker()
{
    const auto rows = partRows();
    const auto parts = partsOn();
    const auto skills = difficultiesOn();

    std::vector<juce::Image> icons;
    std::vector<PartMenuGrid::Row> gridRows;
    std::set<int> lit;
    for (int r = 0; r < (int)rows.size(); ++r)
    {
        const auto part = rows[(size_t)r];
        const auto icon = PartIcon::get(part, partIconRenderSize);
        gridRows.push_back({ getPartDisplayName(part), icon, part == Part::DRUMS });
        if (parts.count(part) == 0) continue;
        icons.push_back(icon);
        for (auto s : skills) lit.insert(r * 4 + columnOf(s));
    }

    std::set<int> columns;
    for (auto s : skills) columns.insert(columnOf(s));
    partPicker.setParts(std::move(icons));
    partPicker.setDifficulties(std::move(columns));
    partGrid.setRows(std::move(gridRows));
    partGrid.setLit(std::move(lit));
    partGrid.setPro(drumsPro);
    partPicker.relayoutPanel();
    resized();   // the stack's width may change
}

void ToolbarComponent::setTrackSources(std::vector<TrackChoice> tracks, std::map<Part, PartSource> sources,
                                       std::vector<Part> addable, AudioSources audio)
{
    trackChoices = std::move(tracks);
    partSources = std::move(sources);
    addableParts = std::move(addable);
    audioSources = std::move(audio);
    refreshTracksPanel();
}

juce::String ToolbarComponent::trackNames(const std::vector<int>& indices) const
{
    juce::StringArray names;
    for (int i : indices)
        for (const auto& t : trackChoices)
            if (t.index == i) names.add(t.name);
    return names.joinIntoString(" + ");
}

// A row for every part with a track or audio of its own, in the app's part order. EVENTS is
// the Song row's MIDI rather than a row of its own: it is the chart's, not an instrument's.
void ToolbarComponent::refreshTracksPanel()
{
    std::set<Part> parts;
    for (const auto& [p, s] : partSources) if (!isUtilityPart(p)) parts.insert(p);
    for (const auto& [p, a] : audioSources.own) if (!isUtilityPart(p)) parts.insert(p);
    std::vector<Part> ordered(parts.begin(), parts.end());
    std::sort(ordered.begin(), ordered.end(), [](Part a, Part b) { return getPartSortOrder(a) < getPartSortOrder(b); });

    std::vector<TracksPanel::Row> rows;
    for (auto p : ordered)
    {
        TracksPanel::Row row { p };
        if (auto s = partSources.find(p); s != partSources.end())
        {
            row.midi = s->second.trackName;
            row.midiGuessed = s->second.guessed;
        }
        if (auto a = audioSources.own.find(p); a != audioSources.own.end())
            row.audio = trackNames(a->second);
        rows.push_back(row);
    }

    TracksPanel::Song song;
    if (auto events = partSources.find(Part::EVENTS); events != partSources.end())
    {
        song.events = events->second.trackName;
        song.eventsGuessed = events->second.guessed;
    }
    const bool songPicked = !audioSources.song.empty();
    song.audio = songPicked ? trackNames(audioSources.song) : trackNames({ audioSources.guessed });
    song.audioGuessed = !songPicked;
    tracksPanel.setContent(std::move(rows), std::move(song), addableParts);
    relayoutMenu();
}

// The tracks a part's waveform reads, or the song's: a checklist that stays open while it is
// ticked, since several can be summed and a menu that shut on every click would make that a
// chore. Each tick goes straight through.
void ToolbarComponent::showAudioMenu(std::optional<Part> part, juce::Rectangle<int> screenArea)
{
    struct AudioList : public juce::PopupMenu::CustomComponent
    {
        AudioList(std::vector<WaveformTrackList::Track> tracks, std::set<int> ticked, int guessed,
                  std::function<void(int)> toggle)
            : juce::PopupMenu::CustomComponent(false), picked(std::move(ticked)), autoTrack(guessed)
        {
            list.onToggle = [this, toggle](int index)
            {
                // Ticked here at once, so the list answers the click before the project does.
                if (!picked.erase(index)) picked.insert(index);
                list.setTracks(all, picked, autoTrack);
                toggle(index);
            };
            all = std::move(tracks);
            list.setTracks(all, picked, autoTrack);
            addAndMakeVisible(list);
        }

        void getIdealSize(int& w, int& h) override { w = audioListWidthPx; h = list.preferredHeight(); }
        void resized() override { list.setBounds(getLocalBounds()); }

        WaveformTrackList list;
        std::vector<WaveformTrackList::Track> all;
        std::set<int> picked;
        int autoTrack;
    };

    std::vector<WaveformTrackList::Track> tracks;
    for (const auto& t : trackChoices) tracks.push_back({ t.index, t.name, t.hasAudio });

    std::set<int> ticked;
    int guessed = -1;
    if (part)
    {
        if (auto a = audioSources.own.find(*part); a != audioSources.own.end())
            ticked.insert(a->second.begin(), a->second.end());
    }
    else
    {
        ticked.insert(audioSources.song.begin(), audioSources.song.end());
        guessed = audioSources.guessed;
    }

    juce::PopupMenu menu;
    menu.setLookAndFeel(&trackMenuLook);
    menu.addSectionHeader(part ? getPartDisplayName(*part) + " waveform" + (ticked.empty() ? " (reads Song)" : "")
                               : juce::String("Song waveform"));
    menu.addCustomItem(1, std::make_unique<AudioList>(std::move(tracks), ticked, guessed,
                                                      [this, part](int index) { if (onToggleAudio) onToggleAudio(part, index); }),
                       nullptr);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screenArea).withMaximumNumColumns(1));
}

// The project's tracks for one part: the one it reads ticked, the plugin's own marked, then
// turning it off, a new track named for it, and its colours.
void ToolbarComponent::showTrackMenu(Part part, juce::Rectangle<int> screenArea)
{
    enum { noTrackId = 1, newTrackId, coloursId, firstTrackId = 100 };

    const auto source = partSources.find(part);
    const bool hasSource = source != partSources.end();

    juce::PopupMenu menu;
    menu.setLookAndFeel(&trackMenuLook);
    menu.addSectionHeader(getPartDisplayName(part) + " from");
    for (int i = 0; i < (int)trackChoices.size(); ++i)
    {
        const auto& t = trackChoices[(size_t)i];
        const auto label = juce::String(t.index + 1) + "\t" + t.name + (t.hostsPlugin ? "  (this track)" : "");
        menu.addItem(firstTrackId + i, label, true, hasSource && source->second.trackIndex == t.index);
    }
    menu.addSeparator();
    if (hasSource) menu.addItem(noTrackId, "No track");
    // A new track takes the part's name and the part moves to it, so with notes already on a
    // track it would leave them behind unread. Offered only while the part has none.
    else if (trackNameFor(part).isNotEmpty()) menu.addItem(newTrackId, "+ New track " + trackNameFor(part));
    if (!PaletteLanes::forPart(part).empty()) menu.addItem(coloursId, "Edit colours...");

    // One column, scrolling when the project is taller than the screen, rather than JUCE's
    // default of spilling into a second column.
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screenArea).withMaximumNumColumns(1),
                       [this, part](int choice)
                       {
                           if (choice >= firstTrackId)
                           {
                               const int i = choice - firstTrackId;
                               if (i < (int)trackChoices.size() && onPinPart)
                                   onPinPart(part, trackChoices[(size_t)i].index);
                           }
                           else if (choice == noTrackId && onClearPart)             onClearPart(part);
                           else if (choice == newTrackId && onCreateTrackForPart)   onCreateTrackForPart(part);
                           else if (choice == coloursId && onEditColours)           onEditColours(part);
                       });
}

void ToolbarComponent::layoutPartMenu(juce::Component* panel)
{
    const float s = partPicker.getScale();
    const int margin = juce::roundToInt(partMenuPadPx * s);
    const int w = panel->getWidth() - margin * 2;
    int y = margin;

    partGrid.setScale(s);
    partGrid.setBounds(margin, y, w, partGrid.preferredHeight());
    y = partGrid.getBottom();

    // The rules for the kinds of part on screen: drums once if any drum part is, guitar if any
    // guitar part is. One switch row each, under a hairline.
    bool hasDrums = false, hasGuitar = false;
    for (auto p : partsOn())
    {
        hasDrums = hasDrums || isDrumLike(p);
        hasGuitar = hasGuitar || isGuitarLike(p);
    }
    auto section = [&](MenuDivider& line, PanelSectionHeader& header)
    {
        y += juce::roundToInt(menuDividerTopPx * s);
        line.setBounds(margin, y, w, 1);
        y += 1;
        menuHeader(header, margin, y, w, s);
    };
    for (auto* t : { &dynamicsToggle, &kick2xToggle, &discoFlipToggle, &autoHopoToggle })
        t->setScale(s);
    hopoThresholdStepper.setInline(s);

    drumRulesDivider.setVisible(hasDrums);
    drumRulesHeader.setVisible(hasDrums);
    for (auto* t : drumRules) t->setVisible(hasDrums);
    if (hasDrums)
    {
        section(drumRulesDivider, drumRulesHeader);
        for (auto* t : drumRules)
            menuRow(*t, margin, y, w, menuRowPx, s);
        // Disco flip swaps the cymbal lanes, so it means nothing without pro drums.
        discoFlipToggle.setEnabled(drumsPro);
        discoFlipToggle.setAlpha(drumsPro ? 1.0f : 0.4f);
    }

    guitarRulesDivider.setVisible(hasGuitar);
    guitarRulesHeader.setVisible(hasGuitar);
    autoHopoToggle.setVisible(hasGuitar);
    const bool threshold = hasGuitar && autoHopoToggle.getToggleState();
    hopoThresholdStepper.setVisible(threshold);
    if (hasGuitar)
    {
        section(guitarRulesDivider, guitarRulesHeader);
        menuRow(autoHopoToggle, margin, y, w, menuRowPx, s);
        if (threshold) menuRow(hopoThresholdStepper, margin, y, w, menuRowPx, s);
    }

    panel->setSize(panel->getWidth(), y + margin);
}

void ToolbarComponent::resetToManualMode()
{
    showMultiInstrument = false;
    discoveredParts.clear();
    enabledParts.clear();
    enabledDifficulties.clear();
    refreshPartPicker();
}

void ToolbarComponent::setDiscoveredParts(const std::vector<Part>& parts)
{
    discoveredParts = parts;
    showMultiInstrument = true;
    enabledParts = std::set<Part>(parts.begin(), parts.end());   // everything shows at first
    refreshPartPicker();
}

void ToolbarComponent::setEnabledParts(const std::set<Part>& enabled)
{
    enabledParts = enabled;
    refreshPartPicker();
}

void ToolbarComponent::setEnabledDifficulties(const std::set<SkillLevel>& diffs)
{
    enabledDifficulties = diffs;
    refreshPartPicker();
}

void ToolbarComponent::setLatencyOffsetRange(int minMs, int maxMs)
{
    syncOffsetMin = minMs;
    syncOffsetMax = maxMs;
    syncOffsetMs = juce::jlimit(minMs, maxMs, syncOffsetMs);
    syncOffsetStepper.setDisplayValue(syncOffsetMs);
}
