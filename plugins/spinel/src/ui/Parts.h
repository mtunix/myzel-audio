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

/** The lead's window: one row for each double that follows it. */
class DoublesList final : public wb::Control
{
public:
    explicit DoublesList (SpinelController&);

    struct Row
    {
        juce::String name;
        std::uint32_t status = 0;
        bool operator== (const Row&) const = default;
    };
    void show (std::vector<Row>);
    const std::vector<Row>& rows() const noexcept { return shown; }
    int preferredHeight() const noexcept { return std::max (1, static_cast<int> (shown.size())) * rowHeight; }

    void paint (juce::Graphics&) override;

    static constexpr int rowHeight = 34;

private:
    std::vector<Row> shown;
};

} // namespace spinel::ui
