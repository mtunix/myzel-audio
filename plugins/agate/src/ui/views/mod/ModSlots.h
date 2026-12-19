#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/EditorModel.h"
#include "ui/views/mod/ModText.h"

// The matrix's slots as the Mod view edits them (src/ui/DESIGN.md, Mod): found by their IDs in the instrument, every
// change one undo step through EditorModel::edit, a drag one gesture.

namespace agate::ui::mod
{

const engine::MatrixSlot* findSlot (const engine::Instrument&, const juce::String& id);
engine::MatrixSlot* findSlot (engine::Instrument&, const juce::String& id);
int slotIndex (const engine::Instrument&, const juce::String& id);

/** Changes one slot as one undo step; false where the slot is gone or nothing changed. */
bool editSlot (EditorModel&, const juce::String& id, const juce::String& stepName, const std::function<void (engine::MatrixSlot&)>&);

/** A new empty slot at the end (no source, no target) or a copy of one after it: one step; its ID, empty when full. */
juce::String addSlot (EditorModel&, const engine::MatrixSlot* copyOf = nullptr, const juce::String& stepName = "Add modulation slot");

/** Removes a slot: one step. */
bool clearSlot (EditorModel&, const juce::String& id);

/** How many slots use a source (as source or Via), bypassed ones included. */
int slotsUsing (const engine::Instrument&, engine::ModSource);

/**
    A slot's amount, or its amount at Via's minimum, as a control's value: travel on a square law about 0
    (amountToTravel), read and typed in the target's unit. A drag is one gesture; typed entry and a reset one edit each.
*/
class SlotAmountBinding final : public myzel::workbench::ValueBinding
{
public:
    SlotAmountBinding (EditorModel&, juce::String slotId, bool atViaMin);

    const juce::String& slot() const noexcept { return id; }
    engine::ModTarget target() const;
    float amount() const;

    myzel::workbench::HelpText help() const override;
    float position() const override;
    float defaultPosition() const override { return 0.5f; }
    void begin() override;
    void setPosition (float travel) override;
    void end() override;
    juce::String text() const override;
    void setFromText (const juce::String&) override;
    float step() const override { return 1.0f / 80.0f; }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    void write (float amount);

    EditorModel& model;
    juce::String id;
    bool viaMin;
};

/**
    A value of the instrument's voice (an envelope's or an LFO's) as a control's value: read from the instrument, written
    as one edit, a drag as one gesture, typed text read by its own parser (a curve's "Fast 40", a sensitivity's "40 %").
*/
class VoiceValueBinding final : public myzel::workbench::ValueBinding
{
public:
    struct Spec
    {
        juce::String helpId, editName;
        juce::NormalisableRange<float> range;
        float defaultValue = 0.0f;
        float stepSize = 1.0f / 40.0f;
        std::function<float (const engine::Instrument&)> get;
        std::function<void (engine::Instrument&, float)> set;
        std::function<juce::String (float)> format;
        std::function<std::optional<float> (const juce::String&)> parse;
    };

    VoiceValueBinding (EditorModel&, Spec);

    float value() const { return spec.get (model.instrument()); }

    myzel::workbench::HelpText help() const override;
    float position() const override;
    float defaultPosition() const override { return spec.range.convertTo0to1 (spec.defaultValue); }
    void begin() override { model.beginGesture (spec.editName); }
    void setPosition (float travel) override;
    void end() override { model.endGesture(); }
    juce::String text() const override { return spec.format (value()); }
    void setFromText (const juce::String&) override;
    float step() const override { return spec.stepSize; }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    void write (float);

    EditorModel& model;
    Spec spec;
};

/** Shows a menu of actions under a component through the editor (EditorShell::showMenu); the choice is dropped once the
    component is gone. */
void showActionMenu (juce::Component& at, std::shared_ptr<ActionMenu>);

/** Typed text as seconds ("640 ms", "1.2 s", "1.2"), a percentage ("40 %", "40") as 0 … 1, a curve ("Fast 40", "slow 20",
    "linear", "-0.4") as −1 … 1. */
std::optional<float> parseSeconds (const juce::String&);
std::optional<float> parsePercent (const juce::String&);
std::optional<float> parseCurve (const juce::String&);

/** "Linear", "Fast 40 %", "Slow 20 %". */
juce::String curveText (float c);

} // namespace agate::ui::mod
