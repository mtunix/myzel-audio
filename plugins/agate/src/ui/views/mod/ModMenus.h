#pragma once

#include "ui/EditorModel.h"

// "Add modulation" for every part (src/ui/DESIGN.md, Mod): a control's right-click menu offers it, and choosing it adds a
// matrix slot aimed at what the control moves, selects the slot and shows the Mod view. Message thread only.

namespace agate::ui
{

/** The matrix target a control moves, by its parameter or help ID ("filter1Cutoff", "ampAttack", "tune", "offsetDrive");
    none where it moves none. */
engine::ModTarget modTargetFor (const juce::String& controlId);

/** The same for a control in its place: the Mod panel's envelope and LFO controls move the page's own envelope or LFO. */
engine::ModTarget modTargetFor (const juce::String& controlId, const juce::Component& control);

/**
    Adds a slot that modulates `target` (from `source`, or none yet for the user to choose), as one undo step; then selects
    it (`modSlot`) and shows the Mod view. False, with a message in the status line, when the matrix holds its 24 slots
    already or a document loads.
*/
bool addModulation (EditorModel&, engine::ModTarget target, engine::ModSource source = engine::ModSource::none, int sourceNumber = 0,
                    const juce::String& scopeGroupId = {});

/** The group a control's Add modulation applies to: the focus group at Group and Zone scope (a slot applies to every
    voice or to one group, never to one zone), else none. */
juce::String modulationScopeGroup (const EditorModel&);

/** "Add modulation to <target>" ("… in <group>" when scoped to one), greyed when the matrix is full; no action. */
juce::PopupMenu::Item modulationItem (const EditorModel&, engine::ModTarget, const juce::String& scopeGroupId, int itemId);

/** Appends modulationItem at Instrument scope as item `itemId`; the menu's callback calls addModulation when it gets
    `itemId`. Nothing is added for ModTarget::none. */
void addModulationItem (juce::PopupMenu&, const EditorModel&, engine::ModTarget, int itemId);

} // namespace agate::ui
