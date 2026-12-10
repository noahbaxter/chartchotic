#pragma once

#include <JuceHeader.h>
#include <functional>
#include "../HelpTypes.h"
#include "../../Editor/Shortcuts.h"

// Where hover help goes: the footer, wired up by the editor.
struct HelpSink
{
    std::function<void(const HelpText&)> show;
    std::function<void()> clear;
};

// Shows a control's help in the footer while the pointer is over it. The text is built on each
// hover, so keys read from shortcuts.ini are always the current ones.
class HoverHelp : private juce::MouseListener
{
public:
    HoverHelp(juce::Component& t, HelpSink& s, std::function<HelpText()> make)
        : target(t), sink(s), build(std::move(make))
    {
        target.addMouseListener(this, true);
    }

    ~HoverHelp() override { target.removeMouseListener(this); }

    void show() { if (sink.show) sink.show(build()); }
    bool isFor(const juce::Component& c) const { return &c == &target; }

private:
    juce::Component& target;
    HelpSink& sink;
    std::function<HelpText()> build;

    void mouseEnter(const juce::MouseEvent&) override { show(); }
    void mouseExit(const juce::MouseEvent&) override  { if (sink.clear) sink.clear(); }
};

// A line of help: the keys bound to each command, then what they do.
inline HelpText keysThen(std::initializer_list<WriteCommand> commands, const juce::String& text)
{
    HelpText h;
    for (auto c : commands)
        for (const auto& k : Shortcuts::get().chordsFor(c))
            h.push_back(key(k));
    h.push_back(dim(text));
    return h;
}
