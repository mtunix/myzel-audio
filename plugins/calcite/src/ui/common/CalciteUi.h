#pragma once

#include "common/plugin/PresetManager.h"
#include "common/ui/workbench/Widgets.h"

#include <span>

namespace calcite::ui
{

namespace wb = myzel::workbench;

/** Shared by every open Calcite editor in the process, Tap's and Switch's: a theme change in one restyles them all. */
struct ThemeEvents final : juce::ChangeBroadcaster {};

/** ⚙ › Theme: stores the user's choice and restyles every open editor. */
void setThemeChoice (wb::ThemeChoice);

/**
    What the kit's controller asks of a processor. Calcite keeps no presets, A/B or undo history
    (PLAN.md, Decisions), so the editor holds an empty set of each over the processor's parameters.
*/
class KitHost final : public myzel::plugin::PresetHost
{
public:
    explicit KitHost (juce::AudioProcessorValueTreeState&);

    juce::AudioProcessorValueTreeState& getState() noexcept override { return state; }
    juce::UndoManager& getUndoManager() noexcept override { return undo; }
    juce::ValueTree getUiState() override { return uiState; }

    myzel::plugin::PresetManager& getPresets() noexcept { return presets; }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::UndoManager undo;
    juce::ValueTree uiState { "CalciteUi" };
    myzel::plugin::PresetManager presets;

    JUCE_DECLARE_NON_COPYABLE (KitHost)
};

struct WindowSize
{
    const char* name;
    int width, height;
};

/** ⚙'s menu: Theme, Window size (ticked at the editor's size), and Help where the editor has a dialog. */
juce::PopupMenu settingsMenu (std::span<const WindowSize>, juce::Rectangle<int> current, bool withHelp);
inline constexpr int themeItem = 200, sizeItem = 300, helpItem = 400;

/**
    The header of a window too small for the kit's: the lane's cube, "Calcite" and the plugin's role,
    then Bypass (Switch only; the host's parameter) and ⚙ (src/ui/DESIGN.md, Header).
*/
class MiniHeader final : public juce::Component
{
public:
    MiniHeader (const juce::String& role, bool withBypass);

    wb::ToolButton& getBypass() noexcept { return bypass; }
    wb::ToolButton& getSettings() noexcept { return settings; }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int buttonHeight = 24;

private:
    juce::SharedResourcePointer<wb::Fonts> fonts;
    juce::String role;
    wb::ToolButton bypass { "Bypass", wb::Icon::none, "Bypass" };
    wb::ToolButton settings { "Settings", wb::Icon::gear };
};

/** The link lamp: lit in the accent's ink while linked, else a hollow ring in `secondary`. */
void drawLamp (juce::Graphics&, juce::Point<float> centre, float diameter, bool lit);

/** A part title in tracked capitals (REFERENCE, MATCH, TRIM). */
void drawCaps (juce::Graphics&, const wb::Fonts&, const juce::String&, juce::Rectangle<float>, juce::Colour);

} // namespace calcite::ui
