#include "ui/Help.h"

namespace agate::ui
{

// The Mod view's help (src/ui/DESIGN.md, Help texts): a name and one sentence each.
static const HelpTable modHelp { "mod", {
    { "modSlotBypass",      "Slot on", "Switches the slot off and on without losing its settings; a hollow dot is bypassed." },
    { "modSource",          "Source", "What moves the target: a note's velocity or key, an envelope, an LFO, a wheel, a macro; click to choose, the picture shows its curve." },
    { "modTarget",          "Target", "What the slot moves, for every voice or for one group; click to choose." },
    { "modAmount",          "Amount", "How far the source moves the target at its full value, in the target's unit, either way from the middle; drag, scroll or type it." },
    { "modVia",             "Via", "Scales the slot's amount by a second source, between the amount at its minimum and the full amount at its maximum; click to choose." },
    { "modViaAmount",       "Amount at Via minimum", "The slot's amount while Via is at its lowest; Via moves it towards the full amount as it rises." },
    { "modSlotMenu",        "Slot", "Inverts the source or Via, shapes the source's curve, limits the slot to one group, duplicates or clears it." },
    { "modAddSlot",         "Add slot", "Adds an empty slot to the matrix, up to 24; choose its source and target next." },
    { "modSlotList",        "Slots", "How many of the 24 slots the matrix uses; choose one to jump to it, or add a slot." },
    { "modPanelTabs",       "Envelopes and LFOs", "Chooses which of the three envelopes or four LFOs the panel shows and edits." },
    { "modEnvGraph",        "Envelope", "Drag the handles to set the times and the sustain level, drag a segment's dot to bend its curve, double-click a handle to reset it." },
    { "modEnvDelay",        "Delay", "How long the envelope waits after the note starts before its attack." },
    { "modEnvAttack",       "Attack", "How long the envelope takes to rise to its peak." },
    { "modEnvHold",         "Hold", "How long the envelope stays at its peak before the decay." },
    { "modEnvDecay",        "Decay", "How long the envelope takes to fall from its peak to the sustain level." },
    { "modEnvSustain",      "Sustain", "The level the envelope holds while the key is down." },
    { "modEnvRelease",      "Release", "How long the envelope takes to fall to nothing after the key is let go." },
    { "modEnvVelocity",     "Velocity", "How much softer notes lower the envelope: 0 % ignores velocity, 100 % follows it fully." },
    { "modEnvAttackCurve",  "Attack curve", "Fast rises early and eases into the peak, Slow starts gently and speeds up, Linear is a straight line." },
    { "modEnvDecayCurve",   "Decay curve", "Fast falls early and eases into the sustain, Slow starts gently, Linear is a straight line." },
    { "modEnvReleaseCurve", "Release curve", "Fast falls early and fades out gently, Slow holds on longer, Linear is a straight line." },
    { "modVelocityCurve",   "Velocity curve", "How the instrument turns a note's velocity into its level; Square is the usual MIDI curve." },
    { "modLfoGraph",        "LFO", "The LFO from the note's start: its delay, its fade and two cycles of its shape; right-click to modulate its rate or depth." },
    { "modLfoRate",         "Rate", "How fast the LFO cycles, in hertz, or as a note value at the host's tempo when synced." },
    { "modLfoDelay",        "Delay", "How long the LFO stays silent after a note starts." },
    { "modLfoFade",         "Fade", "How long the LFO takes to grow to full depth after its delay." },
    { "modLfoPhase",        "Phase", "Where in its cycle the LFO starts at each note, in degrees." },
    { "modLfoShape",        "Shape", "The LFO's wave: sine, triangle, saw up or down, square, sample and hold or smooth random." },
    { "modLfoSync",         "Rate mode", "Free runs at a rate in hertz; Sync follows the host's tempo in note values." },
    { "modLfoMode",         "Runs", "Per voice starts a new LFO with every note; Global runs one for the whole instrument." },
    { "modLfoStart",        "Start", "Phase starts each note's LFO at the set phase; Random starts it anywhere in its cycle." },
} };

} // namespace agate::ui
