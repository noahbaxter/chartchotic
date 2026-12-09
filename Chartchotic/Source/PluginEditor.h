/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <unordered_map>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "Visual/HighwaySlot.h"
#include "Visual/TrackImageCache.h"
#include "Visual/UtilityStripComponent.h"
#include "Visual/Managers/GridlineGenerator.h"
#include "Utils/ChartTypes.h"
#include "Midi/Utils/TimeConverter.h"
#include "Visual/Utils/LatencySmoother.h"
#include "Visual/Utils/WaveformTuning.h"
#include "UI/UpdateChecker.h"
#include "UI/LookAndFeel/ChartchoticLookAndFeel.h"
#include "UI/ToolbarComponent.h"
#include "UI/Controls/StripTab.h"
#include "UI/UpdateBannerComponent.h"
#include "UI/FooterComponent.h"
#include "UI/TextPrompt.h"
#include "Export/ChartExporter.h"
#include "Export/ExportWindow.h"
#include "Export/ChartSettings.h"
#include "UI/PalettePicker.h"
#include "Editor/AssetController.h"
#include "Editor/Shortcuts.h"
#include "Host/ReaperPlayRate.h"
#include "Editor/SessionController.h"
#include "Editor/FrameDataBuilder.h"
#include "Editor/InteractionController.h"
#ifdef DEBUG
#include "DebugTools/DebugEditorController.h"
#endif

//==============================================================================

class ChartchoticAudioProcessorEditor  :
    public juce::AudioProcessorEditor
{
public:
    ChartchoticAudioProcessorEditor (ChartchoticAudioProcessor&, juce::ValueTree &state);
    ~ChartchoticAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

    // Resizable constraints
    juce::ComponentBoundsConstrainer* getConstrainer();
    void parentSizeChanged() override;

    //==============================================================================
    // UI Callbacks

    bool keyPressed(const juce::KeyPress& key) override
    {
        // Ahead of the write-mode keys: the strip and the monitor are editor chrome, not
        // authoring tools, so they work whether or not write mode is on.
        switch (Shortcuts::get().resolve(interactionController.writeModeActive(), key))
        {
            case WriteCommand::ToggleUtilityStrip: toggleUtilityStrip(); return true;
            case WriteCommand::ToggleWaveform:     toggleWaveform();     return true;
            case WriteCommand::ToggleStripZoom:
                if (!utilityStripVisible) break;
                utilityStrip.toggleZoom();
                return true;
            case WriteCommand::PreviousChart:
                if (!utilityStripVisible) break;
                utilityStrip.gotoAdjacentChart(-1);
                return true;
            case WriteCommand::NextChart:
                if (!utilityStripVisible) break;
                utilityStrip.gotoAdjacentChart(1);
                return true;
            case WriteCommand::ToggleMonitorClick: toggleStateFlag("monitorClick"); return true;
            case WriteCommand::ToggleMonitorNotes: toggleStateFlag("monitorNotes"); return true;
            default: break;
        }

        if (interactionController.onKeyPress(key))
            return true;

#ifdef DEBUG
        if (debug.keyPressed(key))
            return true;
#endif

        if (forwardToReaper(key))
            return true;

        return false;
    }

    /*
        REAPER's edit cursor in quarter notes, asked of REAPER directly, while its transport is
        stopped. The host playhead only refreshes when REAPER runs our audio processing, and
        REAPER closes the audio device when stopped in the background ("Close audio device when
        stopped and application is inactive", on by default). Read from the playhead, a scroll
        moved the cursor and the board never followed. Empty while playing, or outside REAPER.
        Paused, it is where playback paused rather than the edit cursor.
    */
    std::optional<double> stoppedReaperCursorPPQ()
    {
        auto& provider = audioProcessor.getReaperMidiProvider();
        if (!audioProcessor.isReaperHost || !provider.isReaperApiAvailable()) return std::nullopt;
        if (provider.isPlaying()) return std::nullopt;
        const double seconds = provider.isPaused() ? provider.getCurrentPlayPosition()
                                                   : provider.getCurrentCursorPosition();
        return provider.timeToPpq(seconds);
    }

    void handleHighwayScroll(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
    {
        // Alt+wheel owns the write grid unconditionally. It never falls through
        // to seeking: moving the playhead when you meant to change the grid is
        // worse than doing nothing, so this consumes the event either way.
        // Sits ahead of the debug playhead nudge so it works in standalone too.
        // Ctrl is deliberately unused: macOS takes Ctrl+wheel for system zoom.
        if (event.mods.isAltDown())
        {
            double wheelDelta = wheel.deltaY != 0.0 ? wheel.deltaY : wheel.deltaX;
            if (wheelDelta != 0.0)
            {
                int div = interactionController.stepDivision();
                // Up is finer, matching ']'. setStepDivision clamps to 1..64.
                interactionController.setStepDivision(wheelDelta > 0 ? div * 2
                                                                     : div / 2);
            }
            return;
        }

#ifdef DEBUG
        if (debug.mouseWheelMove(wheel, event.mods.isShiftDown(),
                                            SCROLL_NORMAL_BEATS, SCROLL_SHIFT_BEATS))
            return;
#endif

        if (event.mods.isCommandDown())
        {
            double wheelDelta = wheel.deltaY != 0.0 ? wheel.deltaY : wheel.deltaX;
            int noteSpeed = state.hasProperty("noteSpeed") ? (int)state["noteSpeed"] : NOTE_SPEED_DEFAULT;
            toolbar.setNoteSpeed(noteSpeed + (wheelDelta > 0 ? 1 : -1));
            noteSpeed = toolbar.getNoteSpeed();
            state.setProperty("noteSpeed", noteSpeed, nullptr);
            if (toolbar.onNoteSpeedChanged) toolbar.onNoteSpeedChanged(noteSpeed);
            return;
        }

        if (auto* playHead = audioProcessor.getPlayHead())
        {
            auto positionInfo = playHead->getPosition();
            if (positionInfo.hasValue())
            {
                // From REAPER itself when stopped, so scrolls in a row each start where the last
                // one put the cursor, in the background too.
                double currentPPQ = stoppedReaperCursorPPQ().value_or(
                                        positionInfo->getPpqPosition().orFallback(0.0));
                double jumpBeats = event.mods.isShiftDown() ? SCROLL_SHIFT_BEATS : SCROLL_NORMAL_BEATS;

                double wheelDelta = wheel.deltaY != 0.0 ? wheel.deltaY : wheel.deltaX;
                double jumpAmount = wheelDelta * jumpBeats;

                double newPPQ = currentPPQ + jumpAmount;
                newPPQ = std::max(0.0, newPPQ);

                audioProcessor.requestTimelinePositionChange(PPQ(newPPQ));
            }
        }
    }

    bool forwardToReaper(const juce::KeyPress& key)
    {
        auto& apis = audioProcessor.getReaperMidiProvider().getAPIs();
        if (!apis.Main_OnCommand) return false;

        int code = key.getKeyCode();
        bool cmd = key.getModifiers().isCommandDown();
        bool shift = key.getModifiers().isShiftDown();

        // Transport
        if (code == juce::KeyPress::spaceKey)
            { apis.Main_OnCommand(40044, 0); return true; }

        if (!cmd) return false;

        // Undo / redo
        if (code == 'Z' && !shift)
            { apis.Main_OnCommand(40029, 0); interactionController.clearEditSelection(); return true; }
        if (code == 'Z' && shift)
            { apis.Main_OnCommand(40030, 0); interactionController.clearEditSelection(); return true; }

        // Save
        if (code == 'S')
            { apis.Main_OnCommand(40026, 0); return true; }

        return false;
    }

    // The monitor pills own these flags; a shortcut flips the flag and the pill follows.
    // A monitor sound turned on from the keyboard is meant to be heard, so it brings the
    // metronome button's master back on too.
    void toggleStateFlag(const juce::Identifier& name)
    {
        const bool on = !(bool)state.getProperty(name, false);
        state.setProperty(name, on, nullptr);
        if (on) state.setProperty("monitorOn", true, nullptr);
        toolbar.syncMonitorToggles();
    }

private:
    // tests/render_harness/editor_main.cpp: drives a real editor offscreen for 1:1 renders.
    friend class EditorRenderHarness;

    juce::ValueTree& state;

    ChartchoticAudioProcessor& audioProcessor;
    AssetManager assetManager;

    static constexpr int MAX_HIGHWAY_SLOTS = 4;
    std::array<HighwaySlot, MAX_HIGHWAY_SLOTS> slots;
    int activeSlotCount = 0;

    // The highway the mouse is working in. Authoring and the ghost both follow
    // it, so a multi-highway layout edits one chart at a time.
    int focusedSlot = 0;
    void focusSlot(int index);
    // Layout changes can retire the focused slot, so every read clamps.
    int effectiveFocusSlot() const
    { return juce::jlimit(0, juce::jmax(0, activeSlotCount - 1), focusedSlot); }

    // The slot the cursor is over, which is where the ghost is drawn and which lanes a hover is
    // read against. Separate from focus so moving across highways previews on each without the
    // write bar rewriting itself under the cursor: focus follows a click, or a hover that stays.
    // Only ever set from a pointer MOVE, which JUCE does not send while a button is down, so a
    // drag wandering over a neighbour cannot retarget the stroke halfway through.
    int hoveredSlot = -1;
    void setHoveredSlot(int index);

    // A cursor that settles on one highway and stays there is asking for that highway, so the
    // write bar stops describing one the mouse left. Crossing a highway on the way to the
    // toolbar never gets there, because leaving drops the hover and the clock with it, and the
    // dwell has to be served on one slot without a break. Both modes: an idle cursor is not
    // mid-edit, and a press is its own claim on the highway without waiting.
    static constexpr juce::uint32 hoverFocusDwellMs = 1200;
    // When the current hover began, or 0 for a hover that can no longer earn focus.
    juce::uint32 hoverDwellStartMs = 0;
    void updateHoverFocusDwell();
    // Which slot the controller is currently resolving points against. Only the draw ghost
    // follows the cursor: an edit-mode selection is held against one part's tracks, so pointing
    // the controller at a neighbouring highway mid-selection would aim it at the wrong notes.
    int pointerContextSlot() const
    {
        if (interactionController.subMode() != SubMode::Draw) return effectiveFocusSlot();
        return hoveredSlot >= 0 && hoveredSlot < activeSlotCount ? hoveredSlot : effectiveFocusSlot();
    }

    // Shared track image cache (guitar + drums baked once at full resolution)
    TrackImageCache trackImageCache;
    std::unique_ptr<TrackRenderer> cacheRenderer;
    void requestAsyncRebake();
    std::vector<TrackImageCache::BakeSize> collectBakeSizes();

    HighwayComponent& primaryHighway() { return *slots[0].highway; }
    MidiInterpreter& primaryInterpreter() { return *slots[0].interpreter; }

    template <typename Fn>
    void forEachHighway(Fn&& fn)
    {
        for (int i = 0; i < activeSlotCount; i++)
            fn(*slots[i].highway);
    }

    template <typename Fn>
    void forEachActiveSlot(Fn&& fn)
    {
        for (int i = 0; i < activeSlotCount; i++)
            fn(slots[i]);
    }

    // Iterate ALL pooled highways (including inactive/hidden ones).
    // Use for texture/asset operations that must be set on all slots upfront.
    template <typename Fn>
    void forAllHighways(Fn&& fn)
    {
        for (int i = 0; i < MAX_HIGHWAY_SLOTS; i++)
            fn(*slots[i].highway);
    }

    // Every pooled highway of this instance shares the bemani flag, so slot 0 speaks for all.
    bool bemaniView() const { return slots[0].highway->getViewGeometry().bemani; }

    void applyBemaniMode(bool on)
    {
        forAllHighways([on](auto& hw) {
            auto v = hw.getViewGeometry();
            v.bemani = on;
            v.bemaniHwyScale = ViewGeometry::DEFAULT_BEMANI_HWY_SCALE;
            hw.setViewGeometry(v);
        });
    }

    void propagateToSlots(const juce::Identifier& prop, const juce::var& value)
    {
        for (int i = 0; i < activeSlotCount; i++)
            if (slots[i].ownedState)
                slots[i].ownedState->setProperty(prop, value, nullptr);
    }

    // Custom look and feel
    ChartchoticLookAndFeel chartPreviewLnF;

    // Interaction controller (must be declared before toolbar — toolbar holds a reference)
    InteractionController interactionController;

    // UI Components
    ToolbarComponent toolbar;
    // Nothing in the app displayed a tooltip before this: the controls stored them and no window
    // existed to show them. Owned by the editor so every control under it is covered.
    juce::TooltipWindow tooltipWindow { this, TOOLTIP_DELAY_MS };

    // Song-scoped time axis beside the highways. Toggleable, so the grid reflows for it
    // rather than reserving space.
    UtilityStripComponent utilityStrip;
    bool utilityStripVisible = true;
    StripTab stripTab;
    static constexpr float stripTabWidthRatio = 0.28f;    // of the toolbar strip's height
    static constexpr float stripTabHeightRatio = 1.1f;
    static constexpr float stripTabGapRatio = 0.25f;      // space between the header and the tab
    static constexpr int utilityStripMargin = 6;

    // The strip is a unit with a shape of its own, not a fixed slab. Width takes a share of
    // the editor and everything the strip draws is sized off it, but the aspect bounds hold
    // that share to a column: a short wide window gets no stubby fat ruler, a tall narrow
    // one no hairline. Same fit-it-into-the-space move the toolbar and the bemani highways
    // make, run on both ends.
    static constexpr double utilityStripWidthRatio = 0.14;
    static constexpr double utilityStripMinAspect = 0.16;  // width:height, floor
    static constexpr double utilityStripMaxAspect = 0.38;  // width:height, ceiling
    // The aspect floor pushes width up on a tall window, which is the one direction it can
    // eat the highway, so the share it may take of the editor caps it either way.
    static constexpr double utilityStripMaxShare = 0.22;
    static constexpr int utilityStripMinWidth = 170;
    static constexpr int utilityStripMaxWidth = 420;

    // Resolved in resized() before any geometry derives from it.
    int utilityStripWidth = utilityStripMinWidth;

    int computeUtilityStripWidth() const
    {
        double byAspect = juce::jlimit(getHeight() * utilityStripMinAspect,
                                       getHeight() * utilityStripMaxAspect,
                                       getWidth() * utilityStripWidthRatio);
        double capped = std::min(byAspect, getWidth() * utilityStripMaxShare);
        return juce::jlimit(utilityStripMinWidth, utilityStripMaxWidth,
                            juce::roundToInt(capped));
    }

    void toggleUtilityStrip() { setUtilityStripVisible(!utilityStripVisible); }

    void setUtilityStripVisible(bool on)
    {
        utilityStripVisible = on;
        state.setProperty("showUtilityStrip", utilityStripVisible, nullptr);
        stripTab.setOpen(on);
        resized();
    }

    // What every highway and the strip draw: each mode's own layers, and a copy of the one on
    // screen. Owned here, edited by the menu's Layers page, and handed to every pooled highway
    // rather than just the visible ones, so a highway that comes into view later is already
    // showing the right thing.
    ViewSet views;
    ViewLayers::Mode viewMode = ViewLayers::Mode::Read;
    ViewOptions view = ViewOptions::defaults();

    // Read with write mode off, Write in the notes view, Mark in any marking view.
    ViewLayers::Mode currentViewMode() const
    {
        if (!interactionController.writeModeActive()) return ViewLayers::Mode::Read;
        return interactionController.view() == EditorView::Notes ? ViewLayers::Mode::Write
                                                                 : ViewLayers::Mode::Mark;
    }

    void applyView()
    {
        using L = ViewLayers::Layer;
        using S = ViewLayers::Surface;

        view = views[viewMode];
        views.writeTo(state, viewMode);
        // The interpreter reads its slot's own copy of state, and star power decides what it
        // resolves.
        propagateToSlots("starPower", view.has(L::StarPower, S::Highway));

        forAllHighways([this](auto& hw) { hw.applyView(view); });
        utilityStrip.applyView(view);
        toolbar.setViews(views, viewMode);

        waveformVisible = view.has(L::Waveform, S::Highway);
        footer.setWaveformOn(waveformVisible);
        bannerSongVisible = view.has(L::ChartNames, S::Highway);
        sectionBannerVisible = view.has(L::Sections, S::Highway);
        resized();
        repaint();
    }

    // Mirrors the Waveform layer. Off by default: the peak cache costs real time to build, and
    // it builds only while the layer is on.
    bool waveformVisible = false;
    // Nothing reads the waveform_* properties an old tuning session may have saved: the drawing
    // comes from the DrawingConstants.h defaults plus the footer's gain.

    // No track to read: either the project has no audio yet, or REAPER is not answering.
    static constexpr int WAVEFORM_TRACK_NONE = -1;

    bool trackListChanged();
    std::vector<void*> lastTrackList;
    bool trackListSeen = false;

    // The name-guess fallback, cached because the scan walks every track's items. Separate from
    // the resolution below so a part that named its own audio never pays for the scan.
    int guessWaveformTrack();
    std::vector<int> resolveAudioSources(Part part);
    int cachedWaveformTrack = WAVEFORM_TRACK_NONE;
    double lastWaveformScanMs = 0.0;
    // Long enough that the scan is invisible, short enough that importing the song mid-session
    // lights the waveform up on its own rather than needing a reload.
    static constexpr double waveformScanIntervalMs = 3000.0;

    // How much of a frame the peak cache may take while it fills. A frame at 60fps has 16.6ms
    // and this one is already spending most of it, so the cache gets a sliver and takes a
    // second or two rather than a stall. Checked between chunks, so a single slow read of the
    // master can still overrun it.
    static constexpr double waveformBuildBudgetMs = 1.5;

    // The waveform's gain, opacity and focus view, live for this instance's highways. Each is
    // mirrored into state on change and read back from it on open, so it saves with the project.
    Waveform::Tuning waveformTuning;
    void initWaveformGain();
    void initWaveformFocus();

    void toggleWaveform()
    {
        using L = ViewLayers::Layer;
        using S = ViewLayers::Surface;
        // The group too, or a switched-off group keeps it hidden.
        auto& v = views[viewMode];
        const bool on = !v.has(L::Waveform, S::Highway);
        v.set(L::Waveform, S::Highway, on);
        if (on) v.setGroup(ViewLayers::Group::Scene, S::Highway, true);
        applyView();
    }

    // The chart and the section the playhead is inside, spelled over the highway the way the
    // games title it. Each line mirrors its own Scene layer on the highway (Chart name, Section
    // name), and both ride on the strip: no strip and they are gone.
    bool bannerSongVisible = true;
    bool sectionBannerVisible = true;

    bool sectionBannerShown() const
    { return (bannerSongVisible || sectionBannerVisible) && utilityStripVisible; }
    float sectionBannerSize() const
    { return std::max(sectionBannerMinPt, getHeight() * sectionBannerHeightRatio); }

    // Height the banner covers below the toolbar, song and section lines both. Reserved
    // whether or not either name is set right now, so the grid does not jump as you play.
    int sectionBannerReserve() const
    {
        return juce::roundToInt(sectionBannerSize()
                                * (sectionBannerTopGap + songBannerScale * bannerLineGap
                                   + bannerLineGap));
    }

    // The two strips of editor chrome that actually change while playing. onFrame repaints
    // these rather than the whole window, which used to drag the background, toolbar, footer
    // and strip through the rasteriser on every vblank for nothing.
    juce::Rectangle<int> sectionBannerBounds() const
    {
        return { utilityStripWidth, toolbar.getHeight(),
                 getWidth() - utilityStripWidth,
                 sectionBannerReserve() + sectionBannerShadowPx + sectionBannerRepaintSlackPx };
    }

    juce::Rectangle<int> fpsOverlayBounds() const
    {
        float s = (float)getHeight() / (float)defaultHeight;
        int tbHeight = std::min(juce::roundToInt(getHeight() * ToolbarComponent::toolbarRatio),
                                ToolbarComponent::maxToolbarHeight);
        int pad = juce::roundToInt(8.0f * s);
        return { pad, tbHeight + pad, juce::roundToInt(80.0f * s), juce::roundToInt(16.0f * s) };
    }

    // A visible background has to show through the highway's letterbox, so a highway can only
    // claim opacity (and so spare the editor a full repaint underneath it every frame) when
    // there is no background to show.
    void applyBackgroundVisibility(bool on)
    {
        assets.setBackgroundVisible(on);
        forAllHighways([on](auto& hw) { hw.setOpaque(!on); });
    }

    void drawSectionBanner(juce::Graphics& g);
    int drawBannerLine(juce::Graphics& g, const juce::String& name, float size, int left, int y);

    // A child sitting just above the highways rather than paintOverChildren, so the toolbar's
    // panels, added to the editor when they open, cover the banner instead of under it.
    struct SectionBannerOverlay : juce::Component
    {
        explicit SectionBannerOverlay(ChartchoticAudioProcessorEditor& e) : editor(e)
        {
            setInterceptsMouseClicks(false, false);
        }
        void paint(juce::Graphics& g) override { editor.drawSectionBanner(g); }
        ChartchoticAudioProcessorEditor& editor;
    };
    SectionBannerOverlay sectionBannerOverlay { *this };

    static constexpr float sectionBannerHeightRatio = 0.034f;
    static constexpr float sectionBannerMinPt = 13.0f;
    static constexpr float sectionBannerTopGap = 0.5f;    // of its own text height
    static constexpr int sectionBannerShadowPx = 2;
    static constexpr int sectionBannerRepaintSlackPx = 2;   // antialiased edge below the shadow
    static constexpr int fpsOverlayRepaintSlackPx = 8;      // the rounded pill drawn outside the text rect
    static constexpr float minTrackBakeScale = 0.1f;
    // Enough below the section to read as its heading rather than as a second title.
    static constexpr float songBannerScale = 0.62f;
    static constexpr float bannerLineGap = 1.15f;         // of the line's own text height
    // The white the logo sets CHART in, over the shadow it needs to stay readable on
    // whatever background art is loaded.
    inline static const juce::Colour sectionBannerText = juce::Colour(Theme::textWhite);
    inline static const juce::Colour sectionBannerShadow = juce::Colour(0x99000000);

    //==============================================================================
    // UI Elements
    static constexpr int defaultWidth = 600;
    static constexpr int defaultHeight = 600;
    static constexpr int minWidth = 200;
    static constexpr int minHeight = 200;
    static constexpr double sceneAspectRatio = 4.0 / 3.0;
    static constexpr int highwayGridPadding = 4;        // px between highways and window edges in multi-slot grid
    static constexpr double bemaniMinAspect = 1.0 / 2.0; // minimum width:height ratio for Bemani highways

    // Virtual scene dimensions (maintain internal 4:3 ratio)
    int sceneWidth = defaultWidth;
    int sceneHeight = defaultHeight;

    // Asset management (backgrounds, textures, logos)
    AssetController assets;

    // Session/slot management (multi-highway, instrument/difficulty selection)
    SessionController session;

    UpdateBannerComponent updateBanner;
    FooterComponent footer { updateBanner };

    TextPrompt textPrompt;
    // Opened from a part's track list in the part menu. Its own window, like the prompt.
    PalettePicker palettePicker;
    void createTrackForPart(Part part);

    // Scrolling on the plugin takes keyboard focus within REAPER, so shortcuts work straight
    // after without a click. Never pulls REAPER forward from another app: scrolling has to work
    // with REAPER left in the background. Focus inside is left alone, such as a text field's.
    struct FocusOnWheel : juce::MouseListener
    {
        explicit FocusOnWheel(juce::Component& e) : editor(e) {}
        void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override
        {
            if (!juce::Process::isForegroundProcess()) return;
            if (editor.hasKeyboardFocus(true)) return;
            if (auto* peer = editor.getPeer(); peer != nullptr && !peer->isFocused())
                peer->grabFocus();
            editor.grabKeyboardFocus();
        }
        juce::Component& editor;
    };
    FocusOnWheel focusOnWheel { *this };
    // Each part's track and the parts the project could add, for the part menu. The map itself
    // lives on the processor, since discovery reads it and has to keep working with the window
    // shut; this only shows it.
    void refreshTrackSources();
    // REAPER changes tracks out from under the open menu, so the answer is re-read while it is
    // on screen rather than only when it opens. Throttled: reading it walks every track's
    // items, far more than a frame's worth of work for an answer that rarely moves.
    void pollTrackSources();
    static constexpr double trackSourcePollIntervalMs = 250.0;
    double lastTrackSourcePollMs = 0.0;
    juce::String lastTrackSourceSignature;
    void commitPartPins();
    UpdateChecker updateChecker;

    //==============================================================================

    void initToolbarCallbacks();
    void initBottomBar();
    void loadState();
    void updateFooterHelpText()
    {
        if (!interactionController.writeModeActive())
        {
            footer.setDefaultHelpText(makeHelp({
                key("Scroll"), dim("navigate"),
                key("Cmd+Scroll"), dim("adjust speed")
            }));
            return;
        }

        bool drawMode = interactionController.subMode() == SubMode::Draw;

        bool stamp = drawMode && interactionController.hasStamp();
        bool bar = interactionController.barMode();
        HelpText h;

        if (drawMode)
        {
            if (stamp)
                h = makeHelp({
                    key("Click"), dim("place stamp"),
                    key("Shift+drag"), dim("paint"),
                    key("Left/Right"), dim("shift lanes"),
                    key("Esc"), dim("clear stamp")
                });
            else
                h = makeHelp({
                    key("Click"), dim("place note"),
                    key("Shift+drag"), dim("paint"),
                    key("Right-click"), dim("erase")
                });
        }
        else
        {
            h = makeHelp({
                key("Click"), dim("select"),
                key("Drag"), dim("marquee"),
                key("Double-click"), dim("create/delete"),
                key("Arrows"), dim("move")
            });
        }

        if (bar)
        {
            h.push_back(key("B"));
            h.push_back(dim("exit bar mode"));
        }

        footer.setDefaultHelpText(h);
    }
    // The loaded chart's notes for the strip, which outside REAPER has no session to read. Only a
    // debug build loads charts, so a release build keeps this empty, but the strip reads it either way.
    std::map<juce::String, std::vector<MidiCache::CachedNote>> standaloneTrackNotes;
    SongSections standaloneSections;   // off the chart's EVENTS track, as the session builds them
#ifdef DEBUG
    void rebuildSlots(const DebugMidiFilePlayer::LoadedChart& chart);
#endif
    void updateDisplaySizeFromSpeedSlider();

    /** Opens the export window, or brings it forward when already open. */
    void showExportDialog();
    std::unique_ptr<ExportWindow> exportWindow;
    // Read fresh each call: the project keeps being edited while the window is open.
    ChartExporter liveExporter() { return ChartExporter(audioProcessor.getReaperMidiProvider()); }
    void rememberExportState(const juce::ValueTree& remembered);
    void applyLatencySetting(int latencyValue);

    FrameContext buildFrameContext();
    WriteGridConfig buildGridConfig() const;

    float computeScrollOffset();

    float latencyInSeconds = 0.0;

    // Resize constraints
    juce::ComponentBoundsConstrainer constrainer;

    // Position tracking for cursor vs playhead separation
    PPQ lastKnownPosition = 0.0;
    bool lastPlayingState = false;

    PPQ displaySizeInPPQ = 1.5; // Only used for MIDI window fetching
    double displayWindowTimeSeconds = 1.0; // Actual render window time in seconds

    // Compute farFadeEnd from user slider value × per-instrument scale
    float computeFarFadeEnd(float userLength) const
    {
        bool drums = activeSlotCount == 0 ? isDrumLike(getPartFromState(state))
                                          : isDrumLike(slots[0].part);
        return userLength * getHwyScale(drums);
    }

    // VBlank-synced rendering
    juce::VBlankAttachment vblankAttachment;
    double targetFrameInterval = 0.0;  // 0 = native (no throttle), otherwise seconds between frames
    juce::int64 lastFrameTicks = 0;
    void onFrame();

    // FPS counter
    bool showFps = false;
    // Last banner text pushed to screen, so onFrame can tell a section change from a repeat.
    juce::String lastBannerSong, lastBannerSection;
    static constexpr int FPS_RING_SIZE = 60;
    double fpsRing[FPS_RING_SIZE] = {};
    int fpsRingIndex = 0;
    double lastFrameTimestamp = 0.0;
    void drawFpsOverlay(juce::Graphics& g);

    // Cache invalidation throttling (for REAPER MIDI edit detection while paused)
    juce::int64 lastCacheInvalidationTicks = 0;

    // Audio monitor: rebuilt from the focused highway's chart a few times a second, or at once
    // when what it plays changes.
    void updateMonitor();

    // REAPER's master playrate, driven by the toolbar's speed control.
    ReaperPlayRate playRate { audioProcessor.getReaperMidiProvider().getAPIs() };
    void updatePlaybackSpeed();
    juce::String lastMonitorKey;

    // Scroll wheel timeline control
    static constexpr double SCROLL_NORMAL_BEATS = 2.0;
    static constexpr double SCROLL_SHIFT_BEATS  = 8.0;   // Shift+scroll: 4x normal

#ifdef DEBUG
    DebugEditorController debug;
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChartchoticAudioProcessorEditor)

    // Latency tracking
    PPQ defaultLatencyInPPQ = 0.0;
    double defaultBPM = 120.0;

    PPQ latencyInPPQ()
    {
        auto* playHead = audioProcessor.getPlayHead();
        if (playHead == nullptr) return defaultLatencyInPPQ;

        auto positionInfo = playHead->getPosition();
        if (!positionInfo.hasValue()) return defaultLatencyInPPQ;

        double bpm = positionInfo->getBpm().orFallback(defaultBPM);
        return PPQ(audioProcessor.latencyInSeconds * (bpm / 60.0));
    }

    // Multi-buffer latency smoothing
    LatencySmoother latencySmoother;
    PPQ smoothedLatencyInPPQ()
    {
        return latencySmoother.smooth(latencyInPPQ());
    }

    //==============================================================================
    // Prints

    void printCallback()
    {
        if (!audioProcessor.debugText.isEmpty())
            audioProcessor.debugText.clear();
    }
};
