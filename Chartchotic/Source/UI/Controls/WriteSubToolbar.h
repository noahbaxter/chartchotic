#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "../HelpTypes.h"
#include "RowKeys.h"
#include "TintedIcon.h"
#include "DropdownButton.h"
#include "../../Editor/InteractionController.h"
#include "../../Visual/Art/GemIconArt.h"

// The write row, under the header in Write and Mark. Write: Draw / Select, then what a click
// writes (kick or open only, the note type, tom or cymbal, rolls and trills). Mark: the phrase
// kinds and sections. Snapping sits at the right end in both. Laid out from the mock in the
// mock's CSS px, scaled by the row's height.
class WriteSubToolbar : public juce::Component
{
public:
    explicit WriteSubToolbar(InteractionController& ic) : interactionController(ic)
    {
        modeButtons.setItems({ "Draw", "Select" });
        modeButtons.setLabelsShown(false);
        modeButtons.setItemIcons({ glyph(pencilIcon, MODE_GLYPH_SHARE), glyph(pointerIcon, MODE_GLYPH_SHARE) });
        addAndMakeVisible(modeButtons);

        snapToggle.setToggleState(ic.snapEnabled());
        snapToggle.setLabelShown(false);
        snapToggle.setArt(glyph(magnetIcon, MAGNET_SHARE));
        addAndMakeVisible(snapToggle);

        juce::StringArray divisionLabels;
        for (int d : STEP_DIVISIONS) divisionLabels.add("1/" + juce::String(d));
        divisionDropdown.setItems(divisionLabels);
        addAndMakeVisible(divisionDropdown);

        juce::StringArray tupletLabels;
        for (int t : TUPLETS) tupletLabels.add(t == 0 ? juce::String("Tuplet") : juce::String(juce::CharPointer_UTF8("\xc3\x97")) + juce::String(t));
        tupletDropdown.setItems(tupletLabels);
        addAndMakeVisible(tupletDropdown);

        for (auto* d : { &divisionDropdown, &tupletDropdown })
            d->setArrowVisible(false);

        guitarForceButtons.setItems({ "Auto", "HOPO", "Strum", "Tap" });
        drumDynamicButtons.setItems({ "Ghost", "Normal", "Accent" });
        tomCymButtons.setItems({ "Tom", "Cymbal" });
        tomCymButtons.setItemIcons({ tomGlyph(), cymbalGlyph() });
        for (auto* c : std::initializer_list<juce::Component*>{ &guitarForceButtons, &drumDynamicButtons,
                                                                &tomCymButtons, &flamToggle, &laneTwoToggle })
            addChildComponent(c);
        for (auto* c : std::initializer_list<juce::Component*>{ &barToggle, &laneOneToggle, &phraseKindButtons })
            addAndMakeVisible(c);

        addHoverZone(modeButtons,        {"Q"},      "draw places notes, select picks & modifies");
        addHoverZone(phraseKindButtons,  {"A", "S", "D", "F"}, "which phrase a drag writes, section: click to add, rename or right click to delete a section");
        // Modifier hints run in the same order as the keys they sit under, matching the home-row
        // slots in ModifierSlots.h.
        barHelpZone = addHoverZone(barToggle, {"B"}, "only interact with open notes");
        addHoverZone(laneOneToggle, {"R", "A"}, "drag writes a roll on one lane");
        addHoverZone(laneTwoToggle, {"S"},      "drag writes a roll alternating between two lanes");
        addHoverZone(snapToggle,         {"E"},                    "lock note placement to grid");
        addHoverZone(divisionDropdown,   {"[", "]", "⌥scroll"},    "grid spacing (1/4, 1/8, 1/16...)");
        addHoverZone(tupletDropdown,     {"T", "⇧T"},              "tuplet on/off, shift steps through 3 to 19");
        addHoverZone(guitarForceButtons, {"A", "S", "D", "F"},     "force HOPO, strum, or tap (overrides auto)");
        addHoverZone(drumDynamicButtons, {"A", "S", "D"},          "ghost (soft) or accent (loud) hit");
        addHoverZone(tomCymButtons,      {"F"},                    "tom or cymbal (PRO drums)");
        addHoverZone(flamToggle,         {"F"},                    "flam: grace note before the hit, kicks place 1x + 2x");
    }

    // Note types, open/kick, lanes and flams are drawn with the chart's own gem art, so the key
    // looks like the note it places. Until art is loaded they show only their words.
    void setAssetManager(AssetManager* am)
    {
        if (am == nullptr) return;
        assetManager = am;
        gemIcons = std::make_unique<GemIconArt>(*am);
        // One colour across the row. The gems' own greens and blues are about where a note sits
        // on the board, which says nothing about what the key does.
        gemIcons->tint = juce::Colour(Theme::controlLaneArt);

        using G = Gem;
        auto guitar = [this](G gem) {
            return [this, gem](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour) {
                return gemIcons->drawGuitarGem(g, gemBox(r), gem);
            };
        };
        // Auto has no gem of its own, and half of one reads as neither, so it is a letter.
        auto autoForce = [](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink) {
            g.setColour(ink);
            g.setFont(Theme::menuFont(AUTO_FONT_REF, r.getHeight() / RowKey::artRef).boldened());
            g.drawText("A", r, juce::Justification::centred, false);
            return true;
        };
        guitarForceButtons.setItemIcons({ autoForce, guitar(G::HOPO_GHOST), guitar(G::NOTE), guitar(G::TAP_ACCENT) });

        // Cymbal art whenever the row shows cymbals, armed or selected; both, split, when a
        // selection holds both.
        auto dynamic = [this](G tomGem, G cymGem) {
            return [this, tomGem, cymGem](juce::Graphics& g, juce::Rectangle<float> area, juce::Colour) {
                const auto r = gemBox(area);
                if (tomCymShown == TomCym::Tom)    return gemIcons->drawDrumGem(g, r, tomGem);
                if (tomCymShown == TomCym::Cymbal) return gemIcons->drawDrumCymbal(g, r, cymGem);
                bool drew = false;
                {
                    juce::Graphics::ScopedSaveState half(g);
                    juce::Path upper;
                    upper.addTriangle(r.getX(), r.getY(), r.getRight(), r.getY(), r.getX(), r.getBottom());
                    g.reduceClipRegion(upper);
                    drew = gemIcons->drawDrumGem(g, r, tomGem);
                }
                {
                    juce::Graphics::ScopedSaveState half(g);
                    juce::Path lower;
                    lower.addTriangle(r.getRight(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom());
                    g.reduceClipRegion(lower);
                    drew = gemIcons->drawDrumCymbal(g, r, cymGem) || drew;
                }
                return drew;
            };
        };
        drumDynamicButtons.setItemIcons({ dynamic(G::HOPO_GHOST, G::CYM_GHOST),
                                          dynamic(G::NOTE,       G::CYM),
                                          dynamic(G::TAP_ACCENT, G::CYM_ACCENT) });

        barToggle.setArt([this](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour) {
            const auto part = interactionController.focusPart();
            auto* bar = part == Part::ELITE_DRUMS ? assetManager->getBarKickEliteImage()
                      : isDrumLike(part)          ? assetManager->getBarKickImage()
                                                  : assetManager->getBarOpenImage();
            // Stretched, not fitted: the bar art is so wide that fitting it leaves a hairline.
            if (bar == nullptr || !bar->isValid()) return false;
            const float u = r.getHeight() / RowKey::artRef;
            g.drawImage(*bar, r.withSizeKeepingCentre(BAR_W_REF * u, BAR_H_REF * u), juce::RectanglePlacement::stretchToFit);
            return true;
        });
        flamToggle.setArt([this](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour) {
            return gemIcons->drawFlam(g, gemBox(r));
        });
        laneOneToggle.setArt([this](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour) {
            return gemIcons->drawLane(g, laneBox(r), juce::Colour(Theme::controlLaneArt), 1, hasTwoLaneKinds());
        });
        laneTwoToggle.setArt([this](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour) {
            return gemIcons->drawLane(g, laneBox(r), juce::Colour(Theme::controlLaneArt), 2);
        });
    }

    std::function<void(EditorView)> onViewChanged;
    std::function<void(PhraseMath::Kind)> onPhraseKindChanged;
    std::function<void(SubMode)> onSubModeChanged;
    std::function<void(bool)> onSnapChanged;
    // The chosen value, not a delta: the dropdown already knows which one was picked, so the
    // handler no longer has to find the current value in a table before it can move off it.
    std::function<void(bool)> onLaneToolChanged;
    // A lane key was pressed. Which kind it was; what that does is the handler's call.
    std::function<void(PhraseTarget)> onLaneKindClicked;
    std::function<void(int division)> onStepDivisionChanged;
    std::function<void(int tuplet)> onTupletChanged;
    std::function<void(bool)> onBarModeChanged;
    std::function<void(GuitarForce)> onGuitarForceChanged;
    std::function<void(DrumDynamic)> onDrumDynamicChanged;
    std::function<void(bool)> onCymbalModeChanged;
    std::function<void(bool)> onFlamModeChanged;

    std::function<void(const HelpText&)> onHoverHelp;
    std::function<void()> onHoverHelpClear;

    void wireCallbacks()
    {
        // Picking what to write is what chooses the view: a phrase kind writes phrases, the last
        // key writes sections.
        phraseKindButtons.onSelectionChanged = [this](int idx) {
            auto kinds = PhraseMath::kindsFor(interactionController.focusPart());
            if (onLaneToolChanged) onLaneToolChanged(false);

            // Section starts the song-wide marks, after the part's phrases and disco flip.
            if (idx == sectionIndex(kinds))
            {
                selectView(EditorView::Sections);
                return;
            }

            if (onPhraseKindChanged && idx >= 0 && idx < (int)kinds.size())
                onPhraseKindChanged(kinds[(size_t)idx]);
            selectView(EditorView::Phrase);
        };

        modeButtons.onSelectionChanged = [this](int idx) {
            if (onSubModeChanged)
                onSubModeChanged(idx == 0 ? SubMode::Draw : SubMode::Edit);
        };

        snapToggle.onClick = [this]() {
            if (onSnapChanged) onSnapChanged(snapToggle.getToggleState());
        };

        divisionDropdown.onSelectionChanged = [this](int idx) {
            if (onStepDivisionChanged && idx >= 0 && idx < (int)std::size(STEP_DIVISIONS))
                onStepDivisionChanged(STEP_DIVISIONS[idx]);
        };

        tupletDropdown.onSelectionChanged = [this](int idx) {
            if (onTupletChanged && idx >= 0 && idx < (int)std::size(TUPLETS))
                onTupletChanged(TUPLETS[idx]);
        };

        barToggle.onClick = [this]() {
            if (onBarModeChanged) onBarModeChanged(barToggle.getToggleState());
        };

        // Each key is a lane in its own right, so it reports which kind it is and the handler
        // decides what that means: arm the tool with it, or put it on the selection.
        laneOneToggle.onClick = [this]() {
            if (onLaneKindClicked) onLaneKindClicked(PhraseTarget::Lane1);
            selectView(EditorView::Notes);
        };
        laneTwoToggle.onClick = [this]() {
            if (onLaneKindClicked) onLaneKindClicked(PhraseTarget::Lane2);
            selectView(EditorView::Notes);
        };

        guitarForceButtons.onSelectionChanged = [this](int idx) {
            static const GuitarForce forces[] = { GuitarForce::None, GuitarForce::Hopo,
                                                   GuitarForce::Strum, GuitarForce::Tap };
            if (onGuitarForceChanged) onGuitarForceChanged(forces[idx]);
            if (onLaneToolChanged) onLaneToolChanged(false);
            selectView(EditorView::Notes);
        };

        drumDynamicButtons.onSelectionChanged = [this](int idx) {
            if (onDrumDynamicChanged) onDrumDynamicChanged(DYNAMIC_ORDER[idx]);
            if (onLaneToolChanged) onLaneToolChanged(false);
            selectView(EditorView::Notes);
        };

        tomCymButtons.onSelectionChanged = [this](int idx) {
            if (onCymbalModeChanged) onCymbalModeChanged(idx == 1);
        };

        flamToggle.onClick = [this]() {
            if (onFlamModeChanged) onFlamModeChanged(flamToggle.getToggleState());
        };

        for (auto& hz : hoverZones)
        {
            hz->onHelp = &onHoverHelp;
            hz->onClear = &onHoverHelpClear;
        }
    }

    // An edit lands back from REAPER as a re-read of the notes, which fires no state change, so
    // the editor asks every frame and the row only redraws when what the selection is has moved.
    void refreshSelectionKinds()
    {
        if (interactionController.selectionKinds() != shownKinds)
            refreshFromController();
    }

    void refreshFromController()
    {
        bool drums = isDrumLike(interactionController.focusPart());
        bool drawMode = interactionController.subMode() == SubMode::Draw;
        bool editMode = !drawMode;
        bool hasSel = editMode && interactionController.hasEditSelection();
        const auto selKinds = interactionController.selectionKinds();
        shownKinds = selKinds;
        const bool phraseView = interactionController.view() == EditorView::Phrase;
        const bool sectionsView = interactionController.view() == EditorView::Sections;
        // Lanes are written on the note highway, so the view alone cannot say whether a note type
        // or the lane tool holds the turn.
        const bool laneMode = interactionController.laneTool();
        const bool noteTypeActive = !markMode() && !laneMode;

        barToggle.setLabel(drums ? "Kick only" : "Open only");
        if (barHelpZone)
            barHelpZone->setDescription({"B"}, drums ? "only interact with kick notes"
                                                     : "only interact with open notes");

        modeButtons.setSelectedIndex(drawMode ? 0 : 1);

        bool snapOn = interactionController.snapEnabled();
        snapToggle.setToggleState(snapOn);

        // The wheel and the [ ] keys can land on a division that is not in the table, so nothing
        // is selected rather than the nearest being shown as exact.
        int div = interactionController.stepDivision();
        divisionDropdown.setSelectedIndex(indexOf(STEP_DIVISIONS, div));
        divisionDropdown.setAlpha(snapOn ? 1.0f : DISABLED_ALPHA);
        divisionDropdown.setInterceptsMouseClicks(snapOn, snapOn);

        int tuplet = interactionController.tuplet();
        tupletDropdown.setSelectedIndex(indexOf(TUPLETS, tuplet));
        tupletDropdown.setLit(tuplet != 0);
        tupletDropdown.setAlpha(snapOn ? 1.0f : DISABLED_ALPHA);
        tupletDropdown.setInterceptsMouseClicks(snapOn, snapOn);

        barToggle.setToggleState(interactionController.barMode());

        // Tom / Cymbal and Flam share one slot; no kit has both.
        const auto* cfg = getAuthoringConfig(interactionController.focusPart());
        const bool showCym  = drums && cfg && cfg->hasCymbalToggle;
        const bool showFlam = drums && cfg && cfg->hasFlamToggle;

        // Mark: the part's phrase kinds and disco flip, then the song-wide marks apart from them.
        // Disco flip, tempo, time signature and events have their keys before they can be
        // written, faded until they can.
        auto kinds = PhraseMath::kindsFor(interactionController.focusPart());
        juce::StringArray kindLabels;
        std::vector<RowKey::Art> kindArt;
        std::vector<bool> notYet;
        auto addKey = [&](const char* label, TintedIcon& icon, bool works) {
            kindLabels.add(label);
            kindArt.push_back(glyph(icon));
            notYet.push_back(!works);
        };
        for (auto k : kinds) addKey(phraseKeyLabel(k), phraseIcon(k), true);
        addKey("Disco flip", discoFlipIcon, false);
        addKey("Section", sectionIcon, true);
        addKey("Tempo", tempoIcon, false);
        addKey("Time sig", timeSigIcon, false);
        addKey("Event", eventIcon, false);
        phraseKindButtons.setItems(kindLabels);
        phraseKindButtons.setItemIcons(kindArt);
        phraseKindButtons.setDisabledIndices(notYet);
        phraseKindButtons.setGapBefore(sectionIndex(kinds));
        if (phraseView)
        {
            phraseKindButtons.setSelectedIndex(-1);
            for (int i = 0; i < (int)kinds.size(); ++i)
                if (kinds[(size_t)i] == interactionController.phraseKind())
                    phraseKindButtons.setSelectedIndex(i);
        }
        else if (sectionsView)
            phraseKindButtons.setSelectedIndex(sectionIndex(kinds));
        else
            phraseKindButtons.setSelectedIndex(-1);

        // Write's tools or Mark's, never both: the header's switch says which you are doing.
        const bool mark = markMode();
        modeButtons.setVisible(!mark);
        barToggle.setVisible(!mark);
        laneOneToggle.setVisible(!mark);
        laneTwoToggle.setVisible(!mark && hasTwoLaneKinds());
        guitarForceButtons.setVisible(!mark && !drums);
        drumDynamicButtons.setVisible(!mark && drums);
        tomCymButtons.setVisible(!mark && showCym);
        flamToggle.setVisible(!mark && showFlam);
        phraseKindButtons.setVisible(mark);

        // Each lane key lights for its own kind. Over a selection that means the kind actually on
        // those notes, so clicking the lit one is visibly how it comes off; otherwise it is
        // whichever kind the tool is armed with.
        const auto onSelection = (editMode && hasSel)
                               ? interactionController.selectionLaneKind()
                               : std::optional<PhraseTarget>{};
        const bool armed = interactionController.laneTool();
        const auto armedKind = interactionController.laneType();

        auto lit = [&](PhraseTarget kind) {
            if (editMode && hasSel) return onSelection.has_value() && *onSelection == kind;
            return armed && armedKind == kind;
        };
        laneOneToggle.setToggleState(lit(PhraseTarget::Lane1));
        laneTwoToggle.setToggleState(lit(PhraseTarget::Lane2));

        bool modifiersEnabled = drawMode || hasSel;
        auto enable = [](juce::Component& c, bool on) {
            c.setAlpha(on ? 1.0f : DISABLED_ALPHA);
            c.setInterceptsMouseClicks(on, on);
        };

        if (drums)
        {
            enable(drumDynamicButtons, modifiersEnabled);
            // Cymbal is only drawable on a plain drum note, so it greys anywhere a click writes
            // something else. Without this it would be settable in a mode that drops it again.
            const bool plainNotes = noteTypeActive && !interactionController.barMode();
            enable(tomCymButtons, modifiersEnabled && plainNotes);
            flamToggle.setDisabled(!modifiersEnabled);

            // Over a selection the row shows what the notes are: one key lit when they agree,
            // every one present half-lit when they do not. Otherwise it shows the armed tool.
            const bool readSelection = selKinds.has_value() && selKinds->dynamicCount() > 0;
            const bool readTomCym = selKinds.has_value() && (selKinds->tom || selKinds->cymbal);

            drumDynamicButtons.setPartialIndices({});
            if (!noteTypeActive) drumDynamicButtons.setSelectedIndex(-1);
            else if (readSelection)
            {
                const bool present[] = { selKinds->ghost, selKinds->normal, selKinds->accent };
                if (selKinds->dynamicCount() == 1)
                {
                    for (int i = 0; i < (int)std::size(present); ++i)
                        if (present[i]) drumDynamicButtons.setSelectedIndex(i);
                }
                else
                {
                    drumDynamicButtons.setSelectedIndex(-1);
                    drumDynamicButtons.setPartialIndices({ present[0], present[1], present[2] });
                }
            }
            else if (modifiersEnabled)
            {
                auto dyn = interactionController.drumDynamic();
                for (int i = 0; i < (int)std::size(DYNAMIC_ORDER); ++i)
                    if (DYNAMIC_ORDER[i] == dyn) drumDynamicButtons.setSelectedIndex(i);
            }

            if (readTomCym)
                tomCymShown = (selKinds->tom && selKinds->cymbal) ? TomCym::Mixed
                            : selKinds->cymbal                    ? TomCym::Cymbal
                                                                  : TomCym::Tom;
            else
                tomCymShown = interactionController.cymbalMode() ? TomCym::Cymbal : TomCym::Tom;
            tomCymButtons.setPartialIndices(tomCymShown == TomCym::Mixed ? std::vector<bool>{ true, true }
                                                                         : std::vector<bool>{});
            tomCymButtons.setSelectedIndex(tomCymShown == TomCym::Mixed ? -1 : tomCymShown == TomCym::Cymbal ? 1 : 0);
            drumDynamicButtons.repaint();
            if (modifiersEnabled) flamToggle.setToggleState(interactionController.flamMode());
        }
        else
        {
            enable(guitarForceButtons, modifiersEnabled);

            if (!noteTypeActive) guitarForceButtons.setSelectedIndex(-1);
            else if (modifiersEnabled)
            {
                auto force = interactionController.guitarForce();
                int forceIdx = 0;
                if (force == GuitarForce::Hopo) forceIdx = 1;
                else if (force == GuitarForce::Strum) forceIdx = 2;
                else if (force == GuitarForce::Tap) forceIdx = 3;
                guitarForceButtons.setSelectedIndex(forceIdx);
            }
        }

        resized();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        // Neutral like the strip's ground: the lit keys already say what is armed.
        g.setColour(juce::Colour(Theme::panelGroupBg));
        g.fillRect(getLocalBounds());

        g.setColour(juce::Colour(Theme::panelNeutralLine));
        g.drawHorizontalLine(0, 0.0f, (float)getWidth());

        // A line between the zones; fainter, shorter ones between the feature groups.
        const float h = (float)getHeight();
        g.setColour(juce::Colour(Theme::rowZoneLine));
        for (int x : zoneLines)
            g.fillRect((float)x, zoneLineInsetPx, 1.0f, h - zoneLineInsetPx * 2.0f);
        g.setColour(juce::Colour(Theme::rowGroupLine));
        for (int x : groupLines)
            g.fillRect((float)x, (h - groupLineHPx) * 0.5f, 1.0f, groupLineHPx);
    }

    void resized() override
    {
        const int h = getHeight();
        if (h <= 0) return;

        // The mock's px at its 62px row; shrunk further if the row does not fit the width.
        float s = (float)h / ROW_REF;
        const float need = rowWidthRef();
        if (need * s > (float)getWidth()) s = (float)getWidth() / need;
        auto px = [s](float ref) { return juce::roundToInt(ref * s); };

        for (auto* t : { &modeButtons, &phraseKindButtons, &guitarForceButtons, &drumDynamicButtons, &tomCymButtons })
            t->setScale(s);
        for (auto* t : { &barToggle, &laneOneToggle, &laneTwoToggle, &flamToggle, &snapToggle })
            t->setScale(s);
        for (auto* d : { &divisionDropdown, &tupletDropdown })
            d->setKeyStyle(s);

        zoneLines.clear();
        groupLines.clear();
        zoneLineInsetPx = ZONE_LINE_INSET_REF * s;
        groupLineHPx = GROUP_LINE_REF * s;

        const int trackH = px(TRACK_KEY_REF), toggleH = px(TOGGLE_KEY_REF);
        auto place = [&](juce::Component& c, int x, int w, int keyH) { c.setBounds(x, (h - keyH) / 2, w, keyH); };

        // Snapping, at the right end.
        const int snapW = px(SNAP_KEY_REF), zonePad = px(ZONE_PAD_REF), zoneGap = px(ZONE_GAP_REF);
        int x = getWidth() - zonePad - snapW;
        place(tupletDropdown, x, snapW, toggleH);
        x -= zoneGap + snapW;
        place(divisionDropdown, x, snapW, toggleH);
        x -= zoneGap + snapW;
        place(snapToggle, x, snapW, toggleH);
        const int snapZoneLeft = x - zonePad;
        zoneLines.push_back(snapZoneLeft);

        // Draw / Select, at the left end, in Write.
        int featuresLeft = 0;
        if (modeButtons.isVisible())
        {
            const int modeW = modeButtons.widthFor(px(MODE_KEY_REF));
            place(modeButtons, zonePad, modeW, trackH);
            featuresLeft = zonePad + modeW + zonePad;
            zoneLines.push_back(featuresLeft);
        }

        // The features, centred between the two, a faint line between each group.
        const int keyW = px(KEY_REF), groupGap = px(GROUP_GAP_REF), laneGap = px(LANE_GAP_REF);
        struct Item { juce::Component* c; int w; int keyH; };
        std::vector<std::vector<Item>> groups;
        if (phraseKindButtons.isVisible())
            groups.push_back({ { &phraseKindButtons, phraseKindButtons.widthFor(keyW), trackH } });
        else
        {
            groups.push_back({ { &barToggle, keyW * BAR_KEYS, toggleH } });
            if (guitarForceButtons.isVisible())
                groups.push_back({ { &guitarForceButtons, guitarForceButtons.widthFor(keyW), trackH } });
            if (drumDynamicButtons.isVisible())
                groups.push_back({ { &drumDynamicButtons, drumDynamicButtons.widthFor(keyW), trackH } });
            if (tomCymButtons.isVisible())
                groups.push_back({ { &tomCymButtons, tomCymButtons.widthFor(keyW), trackH } });
            if (flamToggle.isVisible())
                groups.push_back({ { &flamToggle, keyW, toggleH } });
            std::vector<Item> lanes { { &laneOneToggle, keyW, toggleH } };
            if (laneTwoToggle.isVisible()) lanes.push_back({ &laneTwoToggle, keyW, toggleH });
            groups.push_back(lanes);
        }

        int total = 0;
        for (size_t gi = 0; gi < groups.size(); ++gi)
        {
            for (size_t i = 0; i < groups[gi].size(); ++i)
                total += groups[gi][i].w + (i > 0 ? laneGap : 0);
            if (gi > 0) total += groupGap * 2 + 1;
        }
        x = juce::jmax(featuresLeft + zonePad, (featuresLeft + snapZoneLeft - total) / 2);
        for (size_t gi = 0; gi < groups.size(); ++gi)
        {
            if (gi > 0)
            {
                groupLines.push_back(x + groupGap);
                x += groupGap * 2 + 1;
            }
            for (size_t i = 0; i < groups[gi].size(); ++i)
            {
                if (i > 0) x += laneGap;
                place(*groups[gi][i].c, x, groups[gi][i].w, groups[gi][i].keyH);
                x += groups[gi][i].w;
            }
        }
    }

private:
    // Mark is the header's flag: phrases and sections. Write is the notes.
    bool markMode() const
    {
        const auto v = interactionController.view();
        return v == EditorView::Phrase || v == EditorView::Sections || v == EditorView::StarPower;
    }

    // Whether the kit's lanes come in a 1-vs-2 pair. Elite has one roll-lane pitch per pad and
    // no variant, so the columns a drag reaches are the whole answer: the second key would
    // mean nothing, and neither would a count on the first.
    bool hasTwoLaneKinds() const
    {
        const auto* cfg = getAuthoringConfig(interactionController.focusPart());
        return cfg && cfg->phrasePitch
            && cfg->phrasePitch(PhraseTarget::Lane2, SkillLevel::EXPERT, 0) >= 0;
    }

    // The widest the row gets, in the mock's px: Draw / Select, drums' five feature groups and
    // the snapping zone. Below this the whole row scales down rather than running off the end.
    static float rowWidthRef()
    {
        const float mode = ZONE_PAD_REF * 2.0f + MODE_KEY_REF * 2.0f;
        const float features = KEY_REF * (7.0f + (float)BAR_KEYS) + LANE_GAP_REF + (GROUP_GAP_REF * 2.0f + 1.0f) * 3.0f + ZONE_PAD_REF * 2.0f;
        const float snap = ZONE_PAD_REF * 2.0f + SNAP_KEY_REF * 3.0f + ZONE_GAP_REF * 2.0f;
        return mode + features + snap;
    }

    // The mock's boxes for art, inside a key's art area (RowKey::artRef tall): gems and bars sit
    // in a box narrower than the key, lanes in a square.
    static juce::Rectangle<float> gemBox(juce::Rectangle<float> r)
    {
        return r.withSizeKeepingCentre(GEM_W_REF * r.getHeight() / RowKey::artRef, r.getHeight());
    }
    static juce::Rectangle<float> laneBox(juce::Rectangle<float> r)
    {
        const float side = LANE_BOX_REF * r.getHeight() / RowKey::artRef;
        return r.withSizeKeepingCentre(side, side);
    }

    // A line glyph from the icon set, in the key's ink, at the mock's 24px in its 26px art area.
    static RowKey::Art glyph(TintedIcon& icon, float share = GLYPH_SHARE)
    {
        return [&icon, share](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink) {
            const float side = juce::jmin(r.getWidth(), r.getHeight()) * share;
            icon.draw(g, r.withSizeKeepingCentre(side, side), ink);
            return true;
        };
    }

    // Tom is a flat bar, cymbal a flat cone: the two shapes the board draws, in the key's ink.
    static RowKey::Art tomGlyph()
    {
        return [](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink) {
            const float u = r.getHeight() / GLYPH_BOX_REF;
            g.setColour(ink);
            g.fillRoundedRectangle(juce::Rectangle<float>(26.0f * u, 8.0f * u).withCentre(r.getCentre()), 2.0f * u);
            return true;
        };
    }

    static RowKey::Art cymbalGlyph()
    {
        return [](juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink) {
            const float u = r.getHeight() / GLYPH_BOX_REF;
            const auto c = r.getCentre();
            juce::Path cone;
            cone.addTriangle(c.x - 15.0f * u, c.y + 5.0f * u, c.x, c.y - 5.0f * u, c.x + 15.0f * u, c.y + 5.0f * u);
            g.setColour(ink);
            g.fillPath(cone);
            return true;
        };
    }

    // Section's key: after the part's phrase kinds and disco flip.
    static int sectionIndex(const std::vector<PhraseMath::Kind>& kinds) { return (int)kinds.size() + 1; }

    TintedIcon& phraseIcon(PhraseMath::Kind k)
    {
        switch (k)
        {
            case PhraseMath::Kind::StarPower: return starPowerIcon;
            case PhraseMath::Kind::Solo:      return soloIcon;
            case PhraseMath::Kind::Fill:      return fillIcon;
            case PhraseMath::Kind::Bre:       return breIcon;
        }
        return starPowerIcon;
    }

    static const char* phraseKeyLabel(PhraseMath::Kind k)
    {
        switch (k)
        {
            case PhraseMath::Kind::StarPower: return "Star power";
            case PhraseMath::Kind::Solo:      return "Solo";
            case PhraseMath::Kind::Fill:      return "Fill";
            case PhraseMath::Kind::Bre:       return "BRE";
        }
        return "";
    }

    struct HoverHelpZone : public juce::MouseListener
    {
        juce::Component& target;
        HelpText helpText;
        std::function<void(const HelpText&)>* onHelp = nullptr;
        std::function<void()>* onClear = nullptr;

        HoverHelpZone(juce::Component& t, std::initializer_list<juce::String> keys, const juce::String& desc)
            : target(t)
        {
            for (const auto& k : keys)
                helpText.push_back(key(k));
            helpText.push_back(dim(desc));
            target.addMouseListener(this, false);
        }

        ~HoverHelpZone() override { target.removeMouseListener(this); }

        void setDescription(std::initializer_list<juce::String> newKeys, const juce::String& desc)
        {
            helpText.clear();
            for (const auto& k : newKeys)
                helpText.push_back(key(k));
            helpText.push_back(dim(desc));
        }

        void mouseEnter(const juce::MouseEvent&) override
        {
            if (onHelp && *onHelp) (*onHelp)(helpText);
        }

        void mouseExit(const juce::MouseEvent&) override
        {
            if (onClear && *onClear) (*onClear)();
        }
    };

    HoverHelpZone* addHoverZone(juce::Component& target, std::initializer_list<juce::String> keys, const juce::String& desc)
    {
        auto zone = std::make_unique<HoverHelpZone>(target, keys, desc);
        auto* ptr = zone.get();
        hoverZones.push_back(std::move(zone));

        // The same words the help strip gets, as a tooltip on the control itself.
        if (auto* client = dynamic_cast<juce::SettableTooltipClient*>(&target))
        {
            juce::StringArray shortcuts;
            for (const auto& k : keys) shortcuts.add(k);
            client->setTooltip(shortcuts.isEmpty() ? desc
                                                   : desc + "  (" + shortcuts.joinIntoString(", ") + ")");
        }
        return ptr;
    }

    InteractionController& interactionController;
    AssetManager* assetManager = nullptr;
    std::unique_ptr<GemIconArt> gemIcons;

    TintedIcon pencilIcon    { BinaryData::icon_mode_write_svg, BinaryData::icon_mode_write_svgSize };
    TintedIcon pointerIcon   { BinaryData::icon_select_svg,     BinaryData::icon_select_svgSize };
    TintedIcon magnetIcon    { BinaryData::icon_snap_magnet_svg, BinaryData::icon_snap_magnet_svgSize };
    TintedIcon starPowerIcon { BinaryData::icon_star_power_svg, BinaryData::icon_star_power_svgSize };
    TintedIcon soloIcon      { BinaryData::icon_solo_svg,       BinaryData::icon_solo_svgSize };
    TintedIcon fillIcon      { BinaryData::icon_fill_svg,       BinaryData::icon_fill_svgSize };
    TintedIcon breIcon       { BinaryData::icon_bre_svg,        BinaryData::icon_bre_svgSize };
    TintedIcon sectionIcon   { BinaryData::icon_mode_mark_svg,  BinaryData::icon_mode_mark_svgSize };
    TintedIcon discoFlipIcon { BinaryData::icon_disco_flip_svg, BinaryData::icon_disco_flip_svgSize };
    TintedIcon tempoIcon     { BinaryData::icon_metronome_svg,  BinaryData::icon_metronome_svgSize };
    TintedIcon timeSigIcon   { BinaryData::icon_time_sig_svg,   BinaryData::icon_time_sig_svgSize };
    TintedIcon eventIcon     { BinaryData::icon_event_svg,      BinaryData::icon_event_svgSize };

    // No separate SP view: Phrase shows and writes star power, solo and fill as three lanes.
    // enabledByDefault is whether a key may switch to that view.
    struct ViewItem { EditorView view; const char* label; bool enabledByDefault; };
    static constexpr ViewItem VIEWS[] = {
        { EditorView::Notes,     "Notes",    true  },
        { EditorView::Phrase,    "Phrase",   true  },
        { EditorView::Sections,  "Sections", true  },
        { EditorView::Tempo,     "Tempo",    false },
    };

    std::array<bool, std::size(VIEWS)> viewEnabled = [] {
        std::array<bool, std::size(VIEWS)> a{};
        for (size_t i = 0; i < std::size(VIEWS); ++i) a[i] = VIEWS[i].enabledByDefault;
        return a;
    }();

    // Switch views, but only when that view is enabled and is not already the one showing.
    void selectView(EditorView v)
    {
        for (size_t i = 0; i < std::size(VIEWS); ++i)
            if (VIEWS[i].view == v && !viewEnabled[i]) return;

        if (onViewChanged && v != interactionController.view())
            onViewChanged(v);
    }

    KeyTrack  modeButtons;
    KeyTrack  phraseKindButtons;
    KeyToggle barToggle      {"Kick only"};
    // Two lanes, two keys, because they are two different things to place and not two settings
    // of one. Elite shows only the first: it has one roll-lane pitch per pad.
    KeyToggle laneOneToggle  {"Roll"};
    KeyToggle laneTwoToggle  {"Trill"};

    KeyToggle      snapToggle {"Snap"};
    DropdownButton divisionDropdown;
    DropdownButton tupletDropdown;

    // Values and labels from one table each, so a dropdown's index cannot mean one division here
    // and another where it is applied.
    static constexpr int STEP_DIVISIONS[] = { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64 };
    // Off, then kTuplets.
    static constexpr int TUPLETS[] = { 0, 3, 5, 7, 9, 11, 13, 15, 17, 19 };
    static_assert(std::size(TUPLETS) == std::size(kTuplets) + 1, "TUPLETS is Off followed by kTuplets");

    template <size_t N>
    static int indexOf(const int (&table)[N], int value)
    {
        for (size_t i = 0; i < N; ++i) if (table[i] == value) return (int)i;
        return -1;
    }

    KeyTrack  guitarForceButtons;
    KeyTrack  drumDynamicButtons;
    KeyTrack  tomCymButtons;
    KeyToggle flamToggle {"Flam"};

    std::vector<std::unique_ptr<HoverHelpZone>> hoverZones;
    HoverHelpZone* barHelpZone = nullptr;

    std::vector<int> zoneLines, groupLines;
    float zoneLineInsetPx = 0.0f, groupLineHPx = 0.0f;

    // Soft to loud, the same order as the home-row slots in ModifierSlots.h.
    static constexpr DrumDynamic DYNAMIC_ORDER[] = { DrumDynamic::Ghost, DrumDynamic::Normal,
                                                     DrumDynamic::Accent };

    // The mock's CSS px (its row is 62px tall).
    static constexpr float ROW_REF = 62.0f;
    static constexpr float KEY_REF = 56.0f;              // a feature key's width
    static constexpr float MODE_KEY_REF = 42.0f;         // Draw and Select
    static constexpr float SNAP_KEY_REF = 50.0f;
    static constexpr float TRACK_KEY_REF = 50.0f;        // a key's height in a track
    static constexpr float TOGGLE_KEY_REF = 52.0f;       // a standalone key's height
    static constexpr float ZONE_PAD_REF = 12.0f;
    static constexpr float ZONE_GAP_REF = 10.0f;         // between keys in the snapping zone
    static constexpr float GROUP_GAP_REF = 14.0f;        // either side of a group's line
    static constexpr float LANE_GAP_REF = 4.0f;          // Roll to Trill
    static constexpr float ZONE_LINE_INSET_REF = 12.0f;
    static constexpr float GROUP_LINE_REF = 26.0f;
    static constexpr float GLYPH_BOX_REF = 26.0f;        // the tom and cymbal glyphs' art box
    static constexpr float GLYPH_SHARE = 24.0f / 26.0f;  // a line icon, of the art area
    static constexpr float MODE_GLYPH_SHARE = 20.0f / 26.0f;
    static constexpr float MAGNET_SHARE = 20.0f / 26.0f;
    static constexpr float GEM_W_REF = 32.0f;            // a gem's or bar's box
    static constexpr float BAR_W_REF = 92.0f;            // the kick / open bar, across its two keys
    static constexpr float BAR_H_REF = 12.0f;
    static constexpr int BAR_KEYS = 2;                   // Kick / Open only is two keys wide, like the bar it is
    static constexpr float LANE_BOX_REF = 24.0f;
    static constexpr float AUTO_FONT_REF = 17.0f;
    static constexpr float DISABLED_ALPHA = 0.35f;

    enum class TomCym { Tom, Cymbal, Mixed };
    TomCym tomCymShown = TomCym::Tom;
    // What the row last showed of the selection, so a re-read of the notes only redraws it when
    // they actually changed.
    std::optional<SelectionKinds> shownKinds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WriteSubToolbar)
};
