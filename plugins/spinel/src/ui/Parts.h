#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/SpinelController.h"

namespace spinel::ui
{

/** The cube and "Spinel"; undo, redo, Bypass and ⚙ (DESIGN.md, Header: no presets, so not the kit's). */
class Header final : public juce::Component
{
public:
    explicit Header (SpinelController&);

    void update();
    /** In the lead, Bypass is every double's. */
    void setLead (bool);
    void paint (juce::Graphics&) override;
    void resized() override;

    wb::ToolButton& getUndo() noexcept { return undo; }
    wb::ToolButton& getRedo() noexcept { return redo; }
    wb::ToolButton& getBypass() noexcept { return bypass; }
    wb::ToolButton& getSettings() noexcept { return settings; }

private:
    SpinelController& controller;
    juce::SharedResourcePointer<wb::Fonts> fonts;
    wb::ToolButton undo { "Undo", wb::Icon::undo }, redo { "Redo", wb::Icon::redo };
    wb::ToolButton bypass { "Bypass", wb::Icon::none, "Bypass" };
    wb::ToolButton settings { "Settings", wb::Icon::gear };
};

/** A state's lamp: filled at work or learned, a ring otherwise (DESIGN.md, Doubles' list). */
void drawLamp (juce::Graphics&, juce::Point<float> centre, const StatusText&);

/** A lamp, a word and what to do about it: the double's state, or the lead's own. */
class StatusLabel final : public juce::Component
{
public:
    StatusLabel();
    void show (const StatusText&);
    const StatusText& shown() const noexcept { return status; }
    void paint (juce::Graphics&) override;

private:
    juce::SharedResourcePointer<wb::Fonts> fonts;
    StatusText status;
};

} // namespace spinel::ui
