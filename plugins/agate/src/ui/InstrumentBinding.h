#pragma once

#include "common/ui/workbench/Bindings.h"
#include "ui/EditorModel.h"
#include "ui/Help.h"

namespace agate::ui
{

/**
    A value in the instrument's data as a knob's or a field's (a zone's Fine, the groups' cutoff offset, the voice's
    Drive): read from the focus, written to every selected item as one instrument edit (EditorModel::edit), a drag as one
    gesture. `get` reads, `set` writes one value into a copy of the instrument, for every target the scope selects.
*/
class InstrumentBinding final : public myzel::workbench::ValueBinding
{
public:
    struct Spec
    {
        juce::String helpId;                            // the help table's ID
        juce::String editName;                          // the undo step's name ("Set zone fine tune")
        juce::NormalisableRange<float> range;
        float defaultValue = 0.0f;
        float stepSize = 0.01f;                         // a keyboard step or a wheel notch, in travel
        std::function<std::optional<float> (const EditorModel&)> get;   // none: nothing to edit (the control dims)
        std::function<void (EditorModel&, engine::Instrument&, float)> set;
        std::function<juce::String (float)> format;
        std::function<juce::String (float)> shortFormat = {};           // the knob's read-out; none: format
        std::function<std::optional<float> (const juce::String&)> parse = {};   // typed text; none: the number in the read-out's unit
    };

    InstrumentBinding (EditorModel&, Spec);

    bool available() const { return spec.get (model).has_value(); }
    float value() const;

    HelpText help() const override;
    float position() const override;
    float defaultPosition() const override;
    void begin() override;
    void setPosition (float travel) override;
    void end() override;
    juce::String text() const override;
    juce::String shortText() const override;
    void setFromText (const juce::String&) override;
    float step() const override { return spec.stepSize; }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    float valueAt (float travel) const;

    EditorModel& model;
    Spec spec;
};

/**
    One control that edits the instrument's parameter at Instrument scope and an instrument value at Group and Zone
    scope (src/ui/DESIGN.md, Control bar): whichever the model's scope picks; none at a scope dims the control there,
    and it shows the instrument's value.
*/
class ScopedBinding final : public myzel::workbench::ValueBinding
{
public:
    ScopedBinding (EditorModel&, ValueBinding* instrument, ValueBinding* group, ValueBinding* zone);

    /** The binding the scope edits now, and whether the scope has one. */
    ValueBinding& active() const;
    bool editsAtScope() const;

    HelpText help() const override { return active().help(); }
    float position() const override { return active().position(); }
    float defaultPosition() const override { return active().defaultPosition(); }
    void begin() override { active().begin(); }
    void setPosition (float t) override { active().setPosition (t); }
    void end() override { active().end(); }
    juce::String text() const override { return active().text(); }
    juce::String shortText() const override { return active().shortText(); }
    void setFromText (const juce::String& t) override { active().setFromText (t); }
    float step() const override { return active().step(); }
    float stepFrom (float position, float travel) const override { return active().stepFrom (position, travel); }
    juce::StringArray parameterIds() const override { return active().parameterIds(); }

private:
    ValueBinding* forScope() const;

    EditorModel& model;
    ValueBinding *instrumentBinding, *groupBinding, *zoneBinding;
};

/** The groups or zones the scope edits: every selected one, the focus first; at Group scope with none, the focus group. */
std::vector<engine::Group*> scopeGroups (EditorModel&, engine::Instrument&);
std::vector<engine::Zone*> scopeZones (EditorModel&, engine::Instrument&);

/** "+3.0 st", "−0.25", "+120 ms": a signed offset with its unit, the minus typeset. */
juce::String signedText (float value, int decimals, const juce::String& unit);

/** "12 ms", "1.20 s". */
juce::String secondsText (float seconds);

/**
    A keyboard step or a wheel notch that shows (src/ui/DESIGN.md, Controls): the travel doubles until the read-out at
    the new position differs from the one at `position`, so a fine step or one near a skewed range's centre never rounds
    back to the value it left. `textAt` is the read-out at a travel.
*/
float visibleStep (float position, float travel, const std::function<juce::String (float)>& textAt);

/** Typed text with no unit, given the read-out's time unit (" ms" or " s") when it shows one: a bare number is read
    in the unit the field shows now, so typing back what it shows keeps the value. */
juce::String withShownUnit (const juce::String& typed, const juce::String& shown);

} // namespace agate::ui
