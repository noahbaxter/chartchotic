#pragma once

#include <array>
#include <set>
#include <JuceHeader.h>
#include "ChartchoticLogo.h"
#include "Controls/HoverHelp.h"
#include "Controls/ValueStepper.h"
#include "Controls/SegmentedButtons.h"
#include "Controls/PanelSectionHeader.h"
#include "Controls/PopupMenuButton.h"
#include "Controls/WriteSubToolbar.h"
#include "Controls/MetronomeButton.h"
#include "Controls/NotchSlider.h"
#include "Controls/IconMenuButton.h"
#include "Controls/ModeSwitch.h"
#include "Controls/MenuRail.h"
#include "Controls/SlideToggle.h"
#include "Controls/IconLabel.h"
#include "Controls/LevelScale.h"
#include "Controls/PartPickerButton.h"
#include "PartMenuGrid.h"
#include "LookAndFeel/MenuLookAndFeel.h"
#include <map>
#include "MenuGroup.h"
#include "LayersPanel.h"
#include "TracksPanel.h"
#include "KeysPanel.h"
#include "Controls/WaveformTrackList.h"
#include <optional>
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

    // The header menus are specced in the mock's CSS px. A menu's scale is the header's height
    // over this, the header's height at the default window size, where the menus come out at the
    // mock's own px; they grow and shrink with the header from there.
    static constexpr float menuSpecHeaderPx = 68.0f;
    // Rows shared by every menu.
    static constexpr float menuRowPx = 28.0f;            // a switch row
    static constexpr float menuValueRowPx = 26.0f;       // a stepper row
    static constexpr float menuHeaderTopPx = 10.0f;      // above a section header
    static constexpr float menuHeaderPx = 13.0f;
    static constexpr float menuHeaderBottomPx = 6.0f;
    static constexpr float menuDividerTopPx = 10.0f;     // a hairline above a section
    // The hamburger menu: a page and the icon column.
    static constexpr float menuPageWidthPx = 360.0f;
    static constexpr float menuLayersWidthPx = 520.0f;
    static constexpr int menuPanelInitialH = 300;        // a starting size: the layout sets the real one
    static constexpr float menuRailWidthPx = 55.0f;
    static constexpr int audioListWidthPx = 280;         // a part's audio checklist, in its dropdown
    static constexpr float menuPadTopPx = 12.0f;
    static constexpr float menuPadSidePx = 14.0f;
    static constexpr float menuPadBottomPx = 14.0f;
    static constexpr float menuMinHeightPx = 200.0f;     // three pages, the divider and Export
    static constexpr float menuSwitchGapPx = 12.0f;      // a stepper to the switch beside it
    static constexpr float framerateRowPx = 30.0f;
    static constexpr float framerateSegWPx = 170.0f;
    static constexpr float framerateSegHPx = 28.0f;
    static constexpr float menuSegFontPx = 12.0f;
    static constexpr float menuSegCornerPx = 5.0f;
    // The part menu.
    static constexpr int partMenuWidthPx = 340;
    static constexpr int partMenuInitialH = 300;         // a starting size: the layout sets the real one
    static constexpr float partMenuPadPx = 10.0f;
    // The metronome's Audio menu. The height is a starting size: the layout sets the real one.
    static constexpr int metronomePanelW = 400;
    static constexpr int metronomePanelInitialH = 200;
    static constexpr float metronomeMarginPx = 12.0f;
    static constexpr float metronomeRowHPx = 34.0f;
    static constexpr float metronomeGapPx = 8.0f;
    static constexpr float metronomeNameWPx = 84.0f;
    static constexpr float metronomeReadoutWPx = 40.0f;
    static constexpr float metronomeSwitchGapPx = 4.0f;  // extra room before a row's switch
    static constexpr float metronomeSpeedRowPx = 22.0f;
    static constexpr float metronomeSpeedReadoutWPx = 46.0f;
    static constexpr float metronomeSpeedFontPx = 15.0f;
    static constexpr float metronomeReadoutFontPx = 12.0f;
    static constexpr float metronomeScaleHPx = 12.0f;
    static constexpr float metronomeScaleBottomPx = 2.0f;
    static constexpr float speedTrackPx = 8.0f, speedThumbPx = 18.0f;
    static constexpr float levelTrackPx = 3.0f, levelThumbPx = 12.0f;
    static constexpr float subToolbarHeightRatio = SUBTOOLBAR_HEIGHT_RATIO;

    // Total height the toolbar reports to its parent. Equals baseStripHeight
    // when write mode is off; baseStripHeight + sub-row when on. PluginEditor
    // calls this in resized() to compute the toolbar bounds and reflow the
    // highway below.
    int getReportedHeight(int baseStripHeight) const;

    // Strip-only height (top row). When the sub-toolbar is visible, this is
    // less than getHeight(); when off, it equals getHeight().
    int getStripHeight() const;
    // The header menus' scale, for panels elsewhere that should match them.
    float getMenuScale() const { return menuButton.getScale(); }
    // The metronome button, owned here with its panel, for the footer to place.
    PopupMenuButton& getMetronomeButton() { return metronomeButton; }

    ToolbarComponent(juce::ValueTree& state, InteractionController& interactionController);
    ~ToolbarComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void lookAndFeelChanged() override;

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
    void setPanelTopMargin(int m) { menuButton.setPanelTopMargin(m); }
    void setPanelBottomMargin(int m)
    {
        menuButton.setPanelBottomMargin(m);
        partPicker.setPanelBottomMargin(m);
    }

    // REAPER only: where each part comes from, for the menu's Tracks page. The editor resolves
    // pins and guesses against the project's tracks and hands over the answer; the page shows
    // it and asks for changes.
    struct TrackChoice { int index; juce::String name; bool hostsPlugin; bool hasAudio; };
    struct PartSource  { int trackIndex; juce::String trackName; bool guessed; };
    // The audio side: each part's own tracks, the song's (every part without its own reads
    // these), and the track the song falls back to while none are picked.
    struct AudioSources { std::map<Part, std::vector<int>> own; std::vector<int> song; int guessed = -1; };
    void setTrackSources(std::vector<TrackChoice> tracks, std::map<Part, PartSource> sources,
                         std::vector<Part> addable, AudioSources audio);
    std::function<void(Part, int trackIndex)> onPinPart;
    std::function<void(Part)> onClearPart;
    std::function<void(Part)> onCreateTrackForPart;
    std::function<void(Part)> onEditColours;
    // No part means the song's audio.
    std::function<void(std::optional<Part>, int trackIndex)> onToggleAudio;
    bool isTracksPageShowing() const { return menuButton.isPanelVisible() && menuRail.getPage() == MenuRail::Page::Tracks; }
    void dismissPartMenu() { partPicker.dismissPanel(); }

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

    //==============================================================================
    // Callbacks, the editor wires these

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
    std::function<void(ViewLayers::Mode, const ViewOptions&)> onViewChanged;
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
    // Help for the hovered control, shown in the footer.
    HelpSink helpSink;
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

    // The editor owns the layers; the menu shows them and reports edits back through onViewChanged.
    void setViews(const ViewSet& set, ViewLayers::Mode onScreen) { layersPanel.setViews(set, onScreen); }
    void setWaveformAvailable(bool on) { layersPanel.setWaveformAvailable(on); }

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

    // Read, Write or Mark, as clicking it in the header does. Mark returns to its last view.
    void chooseMode(ModeSwitch::Mode m);

    // Re-read write-mode state from WriteController and refresh the
    // sub-toolbar. Wired to WriteController::onStateChanged in PluginEditor.
    // Returns true if the toolbar's reported height changed (i.e. write-mode
    // visibility flipped) so the caller can trigger a parent re-layout to
    // reclaim/yield highway space.
    bool refreshFromWriteController();
    void refreshSelectionKinds() { writeSubToolbar.refreshSelectionKinds(); }

    // Back-compat alias, equivalent to refreshFromWriteController() but
    // discards the height-changed return.
    void repaintModePill() { refreshFromWriteController(); }

private:
    friend class EditorRenderHarness;   // tests/render_harness opens the menus to render them

    juce::ValueTree& state;
    InteractionController& interactionController;
    bool reaperMode = false;
    bool multiInstrumentMode = false;
    int subToolbarLeftInset = 0;

    //==============================================================================
    // Top bar, always visible

    ChartchoticLogo logo;

    // Read is write mode off; Write is the notes view; Mark is whichever marking view was last
    // used (phrases, sections, tempo), so coming back to Mark lands where you left it.
    ModeSwitch modeSwitch;
    EditorView lastMarkView = EditorView::Phrase;
    ModeSwitch::Mode modeFromController() const;

    // The part and difficulty circles, opening the part menu: the grid, then the rules for the
    // kinds of part on screen.
    PartPickerButton partPicker;
    PartMenuGrid partGrid;
    // REAPER's tracks and what each part reads, from the editor, for the Tracks page.
    std::vector<TrackChoice> trackChoices;
    std::map<Part, PartSource> partSources;
    std::vector<Part> addableParts;
    AudioSources audioSources;
    MenuLookAndFeel trackMenuLook;
    void showTrackMenu(Part part, juce::Rectangle<int> screenArea);
    void showAudioMenu(std::optional<Part> part, juce::Rectangle<int> screenArea);
    void refreshTracksPanel();
    juce::String trackNames(const std::vector<int>& indices) const;
    PanelSectionHeader drumRulesHeader{"Drum rules"};
    PanelSectionHeader guitarRulesHeader{"Guitar rules"};
    MenuDivider drumRulesDivider, guitarRulesDivider;
    std::set<SkillLevel> enabledDifficulties;
    std::vector<Part> partRows() const;          // discovered parts in REAPER, the manual three elsewhere
    std::set<Part> partsOn() const;
    std::set<SkillLevel> difficultiesOn() const;
    void initPartPicker();
    void refreshPartPicker();
    void layoutPartMenu(juce::Component* panel);
    void partCellClicked(Part part, SkillLevel skill, bool shift);
    ValueStepper noteSpeedStepper{"Speed"};

    // Second toolbar row, only visible while write mode is active.
    WriteSubToolbar writeSubToolbar { interactionController };

    // REAPER's discovered parts and which are on. Outside REAPER the picker offers the manual
    // three and shows one part at one difficulty.
    std::vector<Part> discoveredParts;
    std::set<Part> enabledParts;
    bool showMultiInstrument = false;

    //==============================================================================
    // The menu: one button, an icon column down the panel's right edge picking the page
    // beside it (Layers, Look, Settings), and Export at the column's foot.

    MenuRail menuRail;
    LayersPanel layersPanel;
    TracksPanel tracksPanel;
    KeysPanel keysPanel;

    // Metronome menu: playback speed when the host has one, then the audio monitor. Every row
    // is icon, name, control, switch at the right end.
    MetronomeButton metronomeButton;
    PanelSectionHeader speedHeader{"Playback speed"};
    NotchSlider speedSlider{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label speedReadout;
    IconLabel keepPitchLabel{ BinaryData::icon_tuning_fork_svg, BinaryData::icon_tuning_fork_svgSize, "Keep pitch" };
    SlideToggle keepPitchToggle{ {} };
    bool speedAvailable = false;
    bool pitchToggleKnown = false;

    PanelSectionHeader monitorHeader{"Monitor"};
    LevelScale levelScale;
    IconLabel clickLabel{ BinaryData::icon_metronome_svg, BinaryData::icon_metronome_svgSize, "Metronome" };
    IconLabel notesLabel{ BinaryData::icon_note_sounds_svg, BinaryData::icon_note_sounds_svgSize, "Note sounds" };
    NotchSlider monitorClickLevel{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    NotchSlider monitorNotesLevel{ juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label clickReadout, notesReadout;
    SlideToggle monitorClickToggle{ {} };
    SlideToggle monitorNotesToggle{ {} };

    void layoutMetronomePanel(juce::Component* panel);
    void refreshMetronomeButton();
    void refreshAudioReadouts();

    // Rules, under the part grid. Pro drums is the PRO chip on the Drums row.
    SlideToggle autoHopoToggle{"Auto HOPO"};
    SlideToggle dynamicsToggle{"Dynamics"};
    SlideToggle kick2xToggle{"Kick 2x"};
    SlideToggle discoFlipToggle{"Disco flip"};
    bool drumsPro = false;
    ValueStepper hopoThresholdStepper{"Threshold"};
    int hopoThresholdIndex = HOPO_THRESHOLD_DEFAULT;
    std::array<SlideToggle*, 3> drumRules {{ &dynamicsToggle, &kick2xToggle, &discoFlipToggle }};

    //==============================================================================
    // Look page: what the scene looks like. Settings page: rules, sync, performance.

    PanelSectionHeader backgroundHeader{"Background"};
    PanelSectionHeader highwayHeader{"Highway"};
    PanelSectionHeader notesHeader{"Notes"};
    ValueStepper highwayLengthStepper{"Length", "%"};
    ValueStepper backgroundStepper{"Background"};
    ValueStepper highwayTextureStepper{"Texture"};
    ValueStepper textureScaleStepper{"Scale", "%"};
    ValueStepper textureOpacityStepper{"Opacity", "%"};
    ValueStepper gemScaleStepper{"Gem size", "%"};
    ValueStepper barScaleStepper{"Bar size", "%"};
    SlideToggle showBackgroundToggle{"Show background"};
    SlideToggle stretchToggle{"Stretch to fill"};
    SlideToggle bemaniModeToggle{juce::CharPointer_UTF8("\xe3\x83\x93\xe3\x83\xbc\xe3\x83\x9e\xe3\x83\x8b"), "Bemani mode"}; // ビーマニ

    PanelSectionHeader syncHeader{"Sync"};
    ValueStepper syncOffsetStepper{"Calibration", " ms"};
    int syncOffsetMs = CALIBRATION_DEFAULT;
    int syncOffsetMin = CALIBRATION_MIN_MS;
    int syncOffsetMax = CALIBRATION_MAX_MS;
    ValueStepper latencyStepper{"Lookahead"};
    int latencyIndex = LATENCY_DEFAULT - 1; // state is 1-based
    PanelSectionHeader performanceHeader{"Performance"};
    SegmentedButtons framerateButtons;
    juce::Label framerateLabel{ {}, "Framerate" };
    SlideToggle showFpsToggle{"Show FPS"};
    SlideToggle trackDiscoveryToggle{"Track discovery"};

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

    IconMenuButton menuButton{ BinaryData::icon_menu_svg, BinaryData::icon_menu_svgSize };

    // Last, so each lets go of its control before the control goes.
    std::vector<std::unique_ptr<HoverHelp>> hoverHelp;
    void addHoverHelp(juce::Component& c, std::function<HelpText()> make)
    {
        hoverHelp.push_back(std::make_unique<HoverHelp>(c, helpSink, std::move(make)));
    }
    void addHoverHelp(juce::Component& c, const char* text)
    {
        addHoverHelp(c, [text]() { return HelpText{ dim(text) }; });
    }

    //==============================================================================

    void initTopBar();
    void initMenu();
    void initLookAndSettings();
    void showMenuPage(MenuRail::Page page);
    void relayoutMenu() { if (menuButton.isPanelVisible()) menuButton.relayoutPanel(); }
    void layoutMenuPanel(juce::Component* panel);
    // Each lays its page out from (x, y) at width w and answers with the bottom it reached.
    int layoutLayersPage(int x, int y, int w, float s);
    int layoutLookPage(int x, int y, int w, float s);
    int layoutTracksPage(int x, int y, int w, float s);
    int layoutSettingsPage(int x, int y, int w, float s);
    int layoutKeysPage(int x, int y, int w, float s);
    void menuHeader(PanelSectionHeader& h, int x, int& y, int w, float s);
    void menuRow(juce::Component& c, int x, int& y, int w, float rowPx, float s);
    std::vector<juce::Component*> pageChildren(MenuRail::Page page);
    static constexpr MenuRail::Page menuPages[] = { MenuRail::Page::Layers, MenuRail::Page::Look, MenuRail::Page::Tracks,
                                                    MenuRail::Page::Settings, MenuRail::Page::Keys };

    // This editor's ThemeMetrics are scaled off the header buttons' height.
    float controlHeight = 0.0f;
    void applyThemeMetrics();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ToolbarComponent)
};
