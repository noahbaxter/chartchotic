#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "../MenuGroup.h"

// A panel that appears below a button and holds arbitrary child controls.
// Rendered as a child of the top-level component (not a desktop window).
//
// Children live inside an inner "content" component so tall panels can scroll
// without re-laying out. The outer PopupPanel exposes itself to onLayoutPanel
// callbacks (so `panel->setSize` and `panel->getWidth` keep working for
// shrink-fit panels), but children are attached to content for scrolling.
//
// Scroll mechanisms:
//   - Drag the scrollbar (right edge, only visible when content overflows).
//   - Wheel over empty panel space, section headers, or row-label text.
//   - ScrollableLabel consumes wheel over its own cell (value tweak), so
//     scrolling from a value cell requires the scrollbar or empty space.
// Either way, wheel never reaches the underlying highway.
class PopupPanel : public juce::Component,
                   private juce::ScrollBar::Listener
{
public:
    PopupPanel()
        : scrollbar(true)
    {
        setAlwaysOnTop(true);
        addAndMakeVisible(content);
        content.setInterceptsMouseClicks(false, true);

        scrollbar.setAutoHide(false);
        scrollbar.addListener(this);
        addChildComponent(scrollbar);
    }

    juce::Component& getContent() { return content; }

    // Called by PopupMenuButton after it lays out children. Measures the
    // natural content height (max child bottom), updates the scrollbar, and
    // re-applies scroll clamp.
    void onContentLaidOut()
    {
        contentHeight = 0;
        for (auto* child : content.getChildren())
            if (child->isVisible())
                contentHeight = std::max(contentHeight, child->getBottom());

        const bool overflows = contentHeight > getHeight();
        scrollbar.setVisible(overflows);
        if (overflows)
        {
            scrollbar.setRangeLimits(0.0, (double)contentHeight);
            scrollbar.setCurrentRange((double)scrollOffset, (double)getHeight());
        }
        clampScroll();
        updateContentBounds();
    }

    static juce::Colour fillColour() { return juce::Colour(Theme::darkBg).withAlpha(Theme::panelBgAlpha); }
    static juce::Colour edgeColour() { return juce::Colour(Theme::textDim).withAlpha(0.3f); }

    void paint(juce::Graphics& g) override
    {
        const auto shape = outline(getLocalBounds().toFloat().reduced(0.5f));
        g.setColour(fillColour());
        g.fillPath(outline(getLocalBounds().toFloat()));

        if (!outlined) return;
        g.setColour(edgeColour());
        g.strokePath(shape, juce::PathStrokeType(1.0f));
    }

    // Where the button's tab joins the top edge (the bottom one for a panel opening upward), in
    // panel x: the edge stays open between the two, and a corner the tab runs into is squared.
    void setJoin(float x0, float x1, bool atBottom = false)
    {
        joinX0 = x0; joinX1 = x1; joinAtBottom = atBottom;
        repaint();
    }
    void clearJoin() { joinX0 = joinX1 = -1.0f; repaint(); }

    // The edge marks a menu panel. A small list hanging off its own button reads as part
    // of that button, and the edge only makes it shout.
    void setOutlined(bool shouldOutline) { outlined = shouldOutline; repaint(); }

    void resized() override
    {
        // Scrollbar sits on the right edge, overlaying the panel's margin area
        // (panels typically reserve ~12px margin). Content fills the full width
        // so existing layoutPanel callbacks don't need to know about it.
        scrollbar.setBounds(getWidth() - scrollbarWidth - 2, 2,
                            scrollbarWidth, getHeight() - 4);
        updateContentBounds();
    }

    // Outside-click callback — set by PopupMenuButton to dismiss on click-outside
    std::function<void(const juce::MouseEvent&)> onOutsideMouseDown;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this || isParentOf(e.eventComponent))
            return;
        if (onOutsideMouseDown)
            onOutsideMouseDown(e);
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (contentHeight <= getHeight()) return;
        scrollOffset -= juce::roundToInt(wheel.deltaY * scrollPixelsPerWheelUnit);
        clampScroll();
        updateContentBounds();
        scrollbar.setCurrentRangeStart((double)scrollOffset);
    }

private:
    bool hasJoin() const { return joinX1 > joinX0; }

    // Clockwise from the join's right end round to its left end, left open across the join.
    juce::Path outline(juce::Rectangle<float> b) const
    {
        const float r = juce::jmin(Theme::metrics(*this).panelRadius, b.getWidth() * 0.5f, b.getHeight() * 0.5f);
        juce::Path p;
        if (!hasJoin())
        {
            p.addRoundedRectangle(b, r);
            return p;
        }
        const float l = b.getX(), t = b.getY(), rt = b.getRight(), bt = b.getBottom();
        const bool squareL = joinX0 <= l + 1.0f;
        const bool squareR = joinX1 >= rt - 1.0f;
        p.startNewSubPath(squareR ? rt : juce::jmin(joinX1, rt - r), t);
        if (!squareR) { p.lineTo(rt - r, t); p.quadraticTo(rt, t, rt, t + r); }
        p.lineTo(rt, bt - r);
        p.quadraticTo(rt, bt, rt - r, bt);
        p.lineTo(l + r, bt);
        p.quadraticTo(l, bt, l, bt - r);
        if (squareL) p.lineTo(l, t);
        else { p.lineTo(l, t + r); p.quadraticTo(l, t, l + r, t); p.lineTo(juce::jmax(joinX0, l + r), t); }
        // A join on the bottom edge is the same outline upside down.
        if (joinAtBottom)
            p.applyTransform(juce::AffineTransform::verticalFlip((float)getHeight()));
        return p;
    }

    void scrollBarMoved(juce::ScrollBar* sb, double newRangeStart) override
    {
        if (sb != &scrollbar) return;
        scrollOffset = juce::roundToInt((float)newRangeStart);
        updateContentBounds();
    }

    void clampScroll()
    {
        const int maxScroll = std::max(0, contentHeight - getHeight());
        scrollOffset = juce::jlimit(0, maxScroll, scrollOffset);
    }

    void updateContentBounds()
    {
        const int h = std::max(contentHeight, getHeight());
        content.setBounds(0, -scrollOffset, getWidth(), h);
    }

    juce::Component content;
    juce::ScrollBar scrollbar;
    bool outlined = true;
    float joinX0 = -1.0f, joinX1 = -1.0f;
    bool joinAtBottom = false;
    int contentHeight = 0;
    int scrollOffset = 0;
    static constexpr int scrollPixelsPerWheelUnit = 60;
    static constexpr int scrollbarWidth = 6;
};

// The panel's grey run down from an open button to its panel, flaring into the panel's top
// edge, so the menu reads as grown out of the button.
class PopupBridge : public juce::Component
{
public:
    PopupBridge() { setAlwaysOnTop(true); }

    // Tab edges in local x; a flare of 0 runs that side straight into the panel's own side.
    // Upward, the panel is above and the button below, so the whole shape turns over.
    void setTab(float x0, float x1, float flareL, float flareR, bool upward = false)
    {
        tabX0 = x0; tabX1 = x1; flareLeft = flareL; flareRight = flareR; flipped = upward;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        if (flipped)
            g.addTransform(juce::AffineTransform::verticalFlip((float)getHeight()));

        // One row taller than the gap, so the flares' edges meet the panel's top edge line.
        const float h = (float)getHeight() - 1.0f;
        const float rl = juce::jmin(flareLeft, h), rr = juce::jmin(flareRight, h);

        juce::Path fill;
        fill.startNewSubPath(tabX0, 0.0f);
        fill.lineTo(tabX1, 0.0f);
        fill.lineTo(tabX1, h - rr);
        fill.quadraticTo(tabX1, h, tabX1 + rr, h);
        fill.lineTo(tabX0 - rl, h);
        fill.quadraticTo(tabX0, h, tabX0, h - rl);
        fill.closeSubPath();
        g.setColour(PopupPanel::fillColour());
        g.fillPath(fill);

        juce::Path edges;
        edges.startNewSubPath(tabX0 + 0.5f, 0.0f);
        edges.lineTo(tabX0 + 0.5f, h - rl);
        edges.quadraticTo(tabX0 + 0.5f, h + 0.5f, tabX0 - rl, h + 0.5f);
        edges.startNewSubPath(tabX1 - 0.5f, 0.0f);
        edges.lineTo(tabX1 - 0.5f, h - rr);
        edges.quadraticTo(tabX1 - 0.5f, h + 0.5f, tabX1 + rr, h + 0.5f);
        g.setColour(PopupPanel::edgeColour());
        g.strokePath(edges, juce::PathStrokeType(1.0f));
    }

private:
    float tabX0 = 0.0f, tabX1 = 0.0f, flareLeft = 0.0f, flareRight = 0.0f;
    bool flipped = false;
};

// A button that toggles a PopupPanel below itself.
// Click to open, click again or click outside to close.
// Assign to a MenuGroup for mutual exclusion with other menus.
class PopupMenuButton : public juce::TextButton,
                        private juce::ComponentListener
{
public:
    PopupMenuButton(const juce::String& buttonText) : juce::TextButton(buttonText) {}

    ~PopupMenuButton() override
    {
        dismissPanel();
    }

    void setMenuGroup(MenuGroup* group) { menuGroup = group; }

    void addPanelChild(juce::Component* child) { panelChildren.push_back(child); }

    void setPanelSize(int w, int h) { refPanelWidth = w; refPanelHeight = h; }
    void setPanelTopMargin(int offset) { panelTopMargin = offset; }
    void setPanelAlignedToButtonLeft(bool left) { alignToButtonLeft = left; }
    void setPanelBottomMargin(int m) { panelBottomMargin = m; }
    // For a button at the bottom of the window: the panel opens above it.
    void setOpensUpward(bool up) { opensUpward = up; }
    bool getOpensUpward() const { return opensUpward; }

    void setScale(float s)
    {
        requestedScale = s;
        if (panel != nullptr)
            fitAndPositionPanel();
        else
            panelScale = s;
    }

    float getScale() const { return panelScale; }

    bool isPanelVisible() const { return panel != nullptr && panel->isVisible(); }

    // The open button as the top of its panel: the panel's grey, rounded on top, no bottom
    // edge, so it runs on down through the bridge. Upward, the same thing turned over.
    static void paintOpenTab(juce::Graphics& g, juce::Rectangle<float> bounds, float radius, bool upward = false)
    {
        juce::Graphics::ScopedSaveState save(g);
        if (upward)
            g.addTransform(juce::AffineTransform::verticalFlip(bounds.getY() * 2.0f + bounds.getHeight()));
        const auto b = bounds.withTrimmedTop(0.5f);
        const float r = juce::jmin(radius, b.getWidth() * 0.5f, b.getHeight());
        const float l = b.getX() + 0.5f, rt = b.getRight() - 0.5f, t = b.getY(), bt = b.getBottom();
        juce::Path edge;
        edge.startNewSubPath(l, bt);
        edge.lineTo(l, t + r);
        edge.quadraticTo(l, t, l + r, t);
        edge.lineTo(rt - r, t);
        edge.quadraticTo(rt, t, rt, t + r);
        edge.lineTo(rt, bt);
        auto fill = edge;
        fill.closeSubPath();
        g.setColour(PopupPanel::fillColour());
        g.fillPath(fill);
        g.setColour(PopupPanel::edgeColour());
        g.strokePath(edge, juce::PathStrokeType(1.0f));
    }

    void showPanel()
    {
        if (panel != nullptr) { dismissPanel(); return; }
        openPanel();
    }

    void dismissPanel()
    {
        if (menuGroup != nullptr)
            menuGroup->deactivate(this);
        if (panel != nullptr)
        {
            if (auto* topLevel = Theme::getOverlayParent(this))
            {
                topLevel->removeComponentListener(this);
                topLevel->removeMouseListener(panel.get());
            }

            for (auto* child : panelChildren)
                panel->getContent().removeChildComponent(child);
            panel.reset();
            bridge.reset();
            if (onPanelShown) onPanelShown(false);
        }

        setToggleState(false, juce::dontSendNotification);
        repaint();
    }

    // Through the fit rather than a bare layout, so content that grew (an expanded group) is
    // still clamped to the window and scrolls instead of running off it.
    void relayoutPanel()
    {
        if (panel != nullptr && onLayoutPanel)
        {
            fitAndPositionPanel();
            panel->repaint();
        }
    }

    std::function<void(juce::Component* panel)> onLayoutPanel;
    // Told when the panel opens and closes, for whatever has to make way for it.
    std::function<void(bool open)> onPanelShown;

    void clicked() override
    {
        if (panel != nullptr)
            dismissPanel();
        else
            openPanel();
    }

private:
    void openPanel()
    {
        if (panel != nullptr) return;

        if (menuGroup != nullptr)
            menuGroup->activate(this);

        auto* topLevel = Theme::getOverlayParent(this);
        if (topLevel == nullptr) return;

        panel = std::make_unique<PopupPanel>();
        panel->setSize(juce::roundToInt(refPanelWidth * requestedScale), refPanelHeight);

        for (auto* child : panelChildren)
            panel->getContent().addAndMakeVisible(child);

        topLevel->addAndMakeVisible(panel.get());
        bridge = std::make_unique<PopupBridge>();
        topLevel->addAndMakeVisible(bridge.get());
        fitAndPositionPanel();
        topLevel->addComponentListener(this);

        // Click-outside detection
        panel->onOutsideMouseDown = [this](const juce::MouseEvent& e) {
            if (e.eventComponent == this || e.eventComponent == bridge.get()) return;
            dismissPanel();
        };
        topLevel->addMouseListener(panel.get(), true);

        setToggleState(true, juce::dontSendNotification);
        repaint();
        if (onPanelShown) onPanelShown(true);
    }

    // Lay out at requestedScale, then clamp height to the window — overflow
    // scrolls inside the panel instead of shrinking the whole UI unreadably.
    void fitAndPositionPanel()
    {
        if (panel == nullptr) return;
        auto* topLevel = Theme::getOverlayParent(this);
        if (topLevel == nullptr) return;

        int gap = 6;
        // Down from under the header, or up from over the footer: the margins say where the
        // window's bars end.
        const int top = panelTopMargin + gap;
        const int bottom = topLevel->getHeight() - panelBottomMargin - gap;
        int maxH = bottom - top;

        panelScale = requestedScale;
        layoutAtCurrentScale();

        if (maxH > 0 && panel->getHeight() > maxH)
        {
            panel->setSize(panel->getWidth(), maxH);
            panel->onContentLaidOut();
        }
        const int panelY = opensUpward ? bottom - panel->getHeight() : top;

        // Right-hand menus hang from the window's edge; a left-hand one from its own button.
        int panelX = topLevel->getWidth() - panel->getWidth() - gap;
        if (alignToButtonLeft)
            panelX = juce::jlimit(gap, juce::jmax(gap, topLevel->getWidth() - panel->getWidth() - gap),
                                  topLevel->getLocalPoint(this, juce::Point<int>()).x);
        // A panel edge within a corner of the button's runs flush with it instead, one straight side.
        const auto button = topLevel->getLocalArea(this, getLocalBounds());
        const int snap = juce::roundToInt(Theme::metrics(*this).panelRadius * 2.0f);
        if (std::abs(panelX - button.getX()) < snap)
            panelX = button.getX();
        else if (std::abs(panelX + panel->getWidth() - button.getRight()) < snap)
            panelX = button.getRight() - panel->getWidth();
        panel->setTopLeftPosition(panelX, panelY);
        positionBridge(button);
    }

    void positionBridge(juce::Rectangle<int> button)
    {
        if (bridge == nullptr) return;
        const auto body = panel->getBounds();
        const int x0 = juce::jmax(button.getX(), body.getX());
        const int x1 = juce::jmin(button.getRight(), body.getRight());
        // The gap the bridge fills: under the button down to the panel, or over it up to one.
        const int gapTop = opensUpward ? body.getBottom() : button.getBottom();
        const int gapBottom = opensUpward ? button.getY() : body.getY();
        if (x1 <= x0 || gapBottom < gapTop)
        {
            bridge->setVisible(false);
            panel->clearJoin();
            return;
        }
        // A flare only where the tab meets the panel's edge away from its corner.
        const float r = Theme::metrics(*this).panelRadius;
        const float flareL = x0 > body.getX() ? juce::jmin(r, (float)(x0 - body.getX()) - r) : 0.0f;
        const float flareR = x1 < body.getRight() ? juce::jmin(r, (float)(body.getRight() - x1) - r) : 0.0f;
        const int pad = juce::roundToInt(r);
        // One row into the panel, so the flares' edges meet the panel's own edge line.
        bridge->setBounds(x0 - pad, opensUpward ? gapTop - 1 : gapTop, x1 - x0 + pad * 2, gapBottom - gapTop + 1);
        bridge->setTab((float)pad, (float)(pad + x1 - x0), juce::jmax(0.0f, flareL), juce::jmax(0.0f, flareR),
                       opensUpward);
        bridge->setVisible(true);
        bridge->toFront(false);
        panel->setJoin((float)(x0 - body.getX()) - juce::jmax(0.0f, flareL),
                       (float)(x1 - body.getX()) + juce::jmax(0.0f, flareR), opensUpward);
    }

    void layoutAtCurrentScale()
    {
        panel->setSize(juce::roundToInt(refPanelWidth * panelScale), refPanelHeight);
        if (onLayoutPanel)
            onLayoutPanel(panel.get());
        panel->onContentLaidOut();
    }

    void componentMovedOrResized(juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && panel != nullptr)
            fitAndPositionPanel();
    }

    MenuGroup* menuGroup = nullptr;
    std::unique_ptr<PopupPanel> panel;
    std::unique_ptr<PopupBridge> bridge;
    std::vector<juce::Component*> panelChildren;
    int refPanelWidth = 160;
    int refPanelHeight = 200;
    float panelScale = 1.0f;
    float requestedScale = 1.0f;
    int panelTopMargin = 0;
    int panelBottomMargin = 0;
    bool alignToButtonLeft = false;
    bool opensUpward = false;
};
