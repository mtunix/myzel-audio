#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/AgateController.h"
#include "ui/InstrumentBinding.h"

namespace agate::ui
{

/**
    The row More opens over the control bar (src/ui/DESIGN.md, Advanced row): Level and Pan at the scope, Polyphony,
    Voice mode, Quality, Preload, Output (the scope's) and MPE. Each a parameter gesture, an instrument edit or (Preload)
    the user's setting.
*/
class AdvancedRow final : public juce::Component
{
public:
    AdvancedRow (AgateController&, EditorModel&);
    ~AdvancedRow() override;

    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;

    static constexpr int height = 40;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::PopupMenu preloadMenu() const;
    void performPreloadItem (int itemId);
    juce::PopupMenu outputMenu() const;
    void performOutputItem (int itemId);
    juce::PopupMenu mpeMenu() const;
    void performMpeItem (int itemId);

    static juce::String preloadText (std::int64_t frames);
    static juce::String outputText (int output);

    myzel::workbench::ValueField& getLevel() noexcept { return *level; }
    myzel::workbench::ValueField& getPan() noexcept { return *pan; }
    myzel::workbench::ValueField& getPolyphony() noexcept { return *polyphony; }
    myzel::workbench::Segmented& getVoiceMode() noexcept { return voiceMode; }
    myzel::workbench::Segmented& getQuality() noexcept { return quality; }
    myzel::workbench::MenuButton& getPreload() noexcept { return preload; }
    myzel::workbench::MenuButton& getOutput() noexcept { return output; }
    myzel::workbench::MenuButton& getMpe() noexcept { return mpe; }

private:
    AgateController& controller;
    EditorModel& model;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;

    std::vector<std::unique_ptr<myzel::workbench::ValueBinding>> owned;
    ScopedBinding* levelBinding = nullptr;
    ScopedBinding* panBinding = nullptr;

    std::unique_ptr<myzel::workbench::ValueField> level, pan, polyphony;
    myzel::workbench::Segmented voiceMode { "Voice mode", { "Poly", "Mono", "Legato" } };
    myzel::workbench::Segmented quality { "Quality", { "Draft", "Standard", "High" } };
    myzel::workbench::MenuButton preload { "Preload" }, output { "Output" }, mpe { "MPE" };
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> labels;
    std::tuple<int, std::uint64_t, std::vector<juce::String>, std::vector<juce::String>> scopeKey { -1, 0, {}, {} };
};

} // namespace agate::ui
