#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>
#include <vector>

// The Mod view's words and numbers (src/ui/DESIGN.md, Mod): the sources' and targets' names, a slot's amount in its
// target's unit, the amount's travel, and menus whose items run an action when chosen.

namespace agate::ui::mod
{

/** "Velocity", "Env 2", "CC 74", "Macro 1 · Brightness" (a macro's own name where it has one). */
juce::String sourceName (engine::ModSource, int number, const engine::Instrument&);

/** "Filter 1 cutoff", "Env 2 attack", "LFO 1 rate". */
juce::String targetName (engine::ModTarget);

/** The unit a slot's amount reads in, as the read-out spells it ("st", "ct", "%", "dB", "×", "vel", "loops", "L/R"). */
juce::String unitName (engine::ModTarget);

/** An amount in its target's unit: "+24.0 st", "+50 ct", "×2.00", "+35 %", "−6.0 dB", "R 50", "+12 vel", "+0.25 loops". */
juce::String amountText (engine::ModTarget, float amount);

/** Typed text as an amount in the target's unit (a number, with or without the unit; ct, ×, L and R understood). */
std::optional<float> parseAmount (engine::ModTarget, const juce::String&);

/** The amount's limit (the target's), at least 1 so a slot without a target still has a travel. */
float amountLimit (engine::ModTarget);

/** An amount as travel 0 … 1, 0.5 at none: a square law, so small amounts get most of the travel. */
float amountToTravel (engine::ModTarget, float amount);
float travelToAmount (engine::ModTarget, float travel);

/** The same share of the new target's limit: a slot keeps its depth when its target changes unit. */
float carryAmount (engine::ModTarget from, engine::ModTarget to, float amount);

juce::String curveName (engine::CurvePreset);
juce::String shapeName (engine::LfoShape);

/** "1/8T", "1/4.", "1 bar", "8 bars". */
juce::String noteValueText (const engine::NoteValue&);

/** Every note value from the longest to the shortest, straight, dotted and triplet. */
const std::vector<engine::NoteValue>& noteValues();

/** A source's value over its range (x 0 … 1, or −1 … 1 for a bipolar one) after the slot's curve and invert. */
float shapedSource (const engine::MatrixSlot::Source&, float x);

/** A menu whose items each run an action; show `menu` and pass the chosen ID to `run`. */
struct ActionMenu
{
    juce::PopupMenu menu;

    int add (juce::PopupMenu& into, const juce::String& text, std::function<void()> action, bool enabled = true, bool ticked = false);
    void run (int itemId) const;

    std::vector<std::function<void()>> actions;
};

/** The sources a slot can choose, into a menu: `choose (source, number)` runs on a choice; `current` is ticked. */
void addSourceItems (ActionMenu&, juce::PopupMenu& into, const engine::Instrument&, engine::ModSource current, int currentNumber,
                     const std::function<void (engine::ModSource, int)>& choose);

/** The targets, in submenus by what they move. */
void addTargetItems (ActionMenu&, juce::PopupMenu& into, engine::ModTarget current, const std::function<void (engine::ModTarget)>& choose);

} // namespace agate::ui::mod
