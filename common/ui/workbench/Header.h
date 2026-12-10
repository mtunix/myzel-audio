#pragma once

#include "common/ui/workbench/Controller.h"
#include "common/ui/workbench/Widgets.h"

namespace myzel::workbench
{

/**
    The workbench's header (common/DESIGN.md, Workbench): the cube and the plugin's name and version
    (brand()); the preset browser centred (category / name, a dot when modified, ‹ › to step); A/B; undo
    and redo; the latency read-out where the plugin gives one; Bypass in the caution colour; ⚙. The
    editor builds the preset and settings menus.
*/
class Header final : public juce::Component
{
public:
    Header (Controller&, const char* bypassId);

    std::function<void()> onPresetMenu, onSettingsMenu, onLatencyMenu, onAbMenu;

    /** The latency read-out's text, read on every update(); without it the header shows no latency. */
    void setLatencyText (std::function<juce::String()>);

    void update();

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::Button& getPresetName() noexcept { return presetName; }
    juce::Button& getPrevious() noexcept { return previous; }
    juce::Button& getNext() noexcept { return next; }
    Segmented& getAb() noexcept { return ab; }
    ToolButton& getUndo() noexcept { return undo; }
    ToolButton& getRedo() noexcept { return redo; }
    ToolButton& getLatency() noexcept { return latency; }
    ToolButton& getBypass() noexcept { return bypass; }
    ToolButton& getSettings() noexcept { return settings; }

    /** The preset field (‹ name ›), for the layout checks. */
    juce::Rectangle<int> presetArea() const noexcept { return presetBox; }

private:
    class PresetName final : public HelpedButton
    {
    public:
        PresetName() : HelpedButton ("Preset") {}
        juce::String category, name;
        bool modified = false;
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

    Controller& controller;
    const char* bypassId;
    juce::SharedResourcePointer<Fonts> fonts;

    PresetName presetName;
    ToolButton previous { "Previous preset", Icon::chevronLeft }, next { "Next preset", Icon::chevronRight };
    Segmented ab { "A/B", { "A", "B" } };
    ToolButton undo { "Undo", Icon::undo }, redo { "Redo", Icon::redo };
    // Laid out at this width until the read-out's first update and the next layout after it.
    ToolButton latency { "Latency", Icon::none, "10.7 ms" };
    ToolButton bypass { "Bypass", Icon::none, "Bypass" };
    ToolButton settings { "Settings", Icon::gear };

    std::function<juce::String()> latencyText;
    juce::Rectangle<int> presetBox;
    bool showVersion = true;
};

} // namespace myzel::workbench
