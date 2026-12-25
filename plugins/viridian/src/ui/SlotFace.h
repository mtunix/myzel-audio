#pragma once

#include "common/ui/Knob.h"
#include "common/ui/Tip.h"
#include "dsp/ModelInfo.h"
#include "ui/Theme.h"

namespace viridian::ui
{

/**
    What a slot control looks like and says on a model: its printed scale, legend and tip, built
    from ModelInfo's table alone, so the panel, the studio view and the tests read one source.
*/
namespace slotface
{
    /** "HIGH-PASS", "LOW", "LOW-MID", "HIGH-MID", "HIGH", "LOW-PASS". */
    juce::String slotName (Slot);

    /** The node's letters in the studio graph: "HP", "L", "LM", "HM", "H", "LP". */
    juce::String slotLetters (Slot);

    /** The control's place where the model lacks it, so its legend stays readable: "FREQ", "GAIN", "Q". */
    juce::String placeName (Control);

    /** The printed legend: the model's, a fixed control's value ("12 kHz"), or the place of a missing one. */
    juce::String legend (Model, bool altOn, Control);

    /** The panel knob's scale: detents or round numbers, whichever the control has. */
    KnobStyle knobStyle (Model, bool altOn, Control);

    /** True while the model lacks the control or has it at one value: the knob dims and is off. */
    bool isUnused (const ControlInfo&) noexcept;

    /** The position double-click and Delete return to: the control's flat point, or its default. */
    float resetPosition (Model, Control) noexcept;

    /** The model has nothing in this slot. */
    bool isMissing (Model, bool altOn, Slot) noexcept;

    /** True for a gain knob with 0 dB in the middle. */
    bool isBipolar (const ControlInfo&) noexcept;

    myzel::ui::Tip controlTip (Model, bool altOn, Control);
    myzel::ui::Tip modelTip (Model);
    myzel::ui::Tip altTip (Model);
}

} // namespace viridian::ui
