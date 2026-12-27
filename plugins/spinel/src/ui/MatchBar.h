#pragma once

#include "ui/TimingView.h"

namespace spinel::ui
{

/** The row over the timing display: what is chosen in words, what can be done with it, and the zoom. */
class MatchBar final : public juce::Component
{
public:
    MatchBar (SpinelController&, TimingView&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    // The self-test.
    wb::ToolButton& getKeep() noexcept { return keep; }
    wb::ToolButton& getRemove() noexcept { return remove; }
    wb::ToolButton& getAlone() noexcept { return alone; }
    wb::ToolButton& getClear() noexcept { return clear; }

private:
    SpinelController& controller;
    TimingView& timing;
    juce::SharedResourcePointer<wb::Fonts> fonts;
    wb::ToolButton back { "Match before", wb::Icon::chevronLeft }, next { "Match after", wb::Icon::chevronRight };
    wb::ToolButton keep { "Keep", wb::Icon::none, "Keep" }, remove { "Remove", wb::Icon::none, "Remove" }, alone { "Leave alone", wb::Icon::none, "Leave alone" };
    wb::ToolButton clear { "Clear edits", wb::Icon::none, "Clear edits" };
    wb::ToolButton out { "Zoom out", wb::Icon::none, juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) }, in { "Zoom in", wb::Icon::none, "+" }, all { "Whole song", wb::Icon::none, "Whole song" };
    juce::Rectangle<int> wordsArea;
    juce::String words;
    bool strong = false;
};

} // namespace spinel::ui
