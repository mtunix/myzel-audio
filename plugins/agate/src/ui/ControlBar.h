#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/AgateController.h"
#include "ui/InstrumentBinding.h"

namespace agate::ui
{

/** The Edit-at chip: the scope's swatch (a group's tint), the group's or zone's name and one line on what the bar edits. */
class ScopeChip final : public myzel::workbench::Control
{
public:
    explicit ScopeChip (EditorModel&);

    void update() override;
    void paint (juce::Graphics&) override;

    const juce::String& getName() const noexcept { return name; }
    const juce::String& getNote() const noexcept { return note; }

private:
    EditorModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    juce::String name, note;
    int tint = -1;
};

/** The amp envelope's picture: attack, decay, sustain and release with the scope's offsets, redrawn only when they change. */
class EnvelopeGraph final : public myzel::workbench::Control
{
public:
    EnvelopeGraph();

    void setShape (float attack, float decay, float sustain, float release);
    void paint (juce::Graphics&) override;

private:
    float a = 0.0f, d = 0.0f, s = 1.0f, r = 0.0f;
};

/**
    The bar under the display (src/ui/DESIGN.md, Control bar): Edit at (Instrument · Group · Zone) and its chip; Pitch,
    Filter, Amp envelope, Macros, More. At Instrument scope the controls are the host parameters (one gesture each, one
    undo step); at Group and Zone scope the same controls edit the selection's offsets as instrument edits; a control
    the scope has nothing for is dimmed and shows the instrument's value.
*/
class ControlBar final : public juce::Component
{
public:
    ControlBar (AgateController&, EditorModel&);
    ~ControlBar() override;

    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;

    void setCompact (bool c);
    int preferredHeight() const noexcept { return compact ? 112 : 128; }

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    /** The filter type menu and what its items do (the self-test drives both). */
    juce::PopupMenu filterTypeMenu() const;
    void performFilterTypeItem (int itemId);
    static juce::String filterTypeText (const engine::FilterSettings&);

    myzel::workbench::Segmented& getEditAt() noexcept { return editAt; }
    ScopeChip& getChip() noexcept { return chip; }
    myzel::workbench::RingKnob& getPitch() noexcept { return *pitchKnob; }
    myzel::workbench::RingKnob& getGlide() noexcept { return *glideKnob; }
    myzel::workbench::Segmented& getFilterSelect() noexcept { return filterSelect; }
    int getSelectedFilter() const noexcept { return selectedFilter; }
    myzel::workbench::MenuButton& getFilterType() noexcept { return filterType; }
    myzel::workbench::RingKnob& getCutoff() noexcept { return *cutoffKnob; }
    myzel::workbench::RingKnob& getResonance() noexcept { return *resonanceKnob; }
    myzel::workbench::RingKnob& getDrive() noexcept { return *driveKnob; }
    EnvelopeGraph& getEnvelope() noexcept { return envelope; }
    myzel::workbench::ValueField& getEnvField (int i) noexcept { return *envFields[(size_t) i]; }
    myzel::workbench::RingKnob& getMacro (int i) noexcept { return *macroKnobs[(size_t) i]; }
    int visibleMacros() const noexcept { return shownMacros; }
    myzel::workbench::ToolButton& getMore() noexcept { return more; }

    /** Every value control, for the self-test's checks of help and scope. */
    std::vector<myzel::workbench::ValueControl*> valueControls();

private:
    struct Section
    {
        juce::String title;
        juce::Rectangle<int> area;
    };

    template <typename B, typename... Args>
    B* own (Args&&... args)
    {
        owned.push_back (std::make_unique<B> (std::forward<Args> (args)...));
        return static_cast<B*> (owned.back().get());
    }

    void makeBindings();
    std::unique_ptr<myzel::workbench::RingKnob> knob (myzel::workbench::ValueBinding&, const juce::String& label);

    AgateController& controller;
    EditorModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    bool compact = false;

    // The bindings first: the controls refer to them.
    std::vector<std::unique_ptr<myzel::workbench::ValueBinding>> owned;
    ScopedBinding* pitchBinding = nullptr;
    ScopedBinding* glideBinding = nullptr;
    ScopedBinding* cutoffBinding = nullptr;
    ScopedBinding* resonanceBinding = nullptr;
    ScopedBinding* driveBinding = nullptr;
    std::array<ScopedBinding*, 4> envBindings {};
    std::array<myzel::workbench::ParameterBinding*, 8> macroBindings {};

    myzel::workbench::Segmented editAt { "Edit at", { "Instrument", "Group", "Zone" } };
    ScopeChip chip;
    std::unique_ptr<myzel::workbench::RingKnob> pitchKnob, glideKnob;
    myzel::workbench::Segmented filterSelect { "Filter", { "1", "2" } };
    myzel::workbench::MenuButton filterType { "Filter type" };
    std::unique_ptr<myzel::workbench::RingKnob> cutoffKnob, resonanceKnob, driveKnob;
    EnvelopeGraph envelope;
    std::array<std::unique_ptr<myzel::workbench::ValueField>, 4> envFields;
    std::array<std::unique_ptr<myzel::workbench::RingKnob>, 8> macroKnobs;
    myzel::workbench::ToolButton more { "More", myzel::workbench::Icon::caretDown, "More" };

    std::vector<Section> sections;
    int shownMacros = 0;
    int selectedFilter = 0;
    std::tuple<int, std::uint64_t, std::vector<juce::String>, std::vector<juce::String>, int> scopeKey { -1, 0, {}, {}, -1 };
};

} // namespace agate::ui
