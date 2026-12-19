#pragma once

#include "common/plugin/PresetManager.h"

namespace myzel::plugin
{

/**
    A/B compare: two snapshots kept in the session's UI state, the parameters and, for document
    presets, the document child with the preset's file and baseline.

    The active slot is always the live sound; switching stores the live sound into the active
    slot and recalls the other one (an undoable step). The first switch to an empty slot simply
    clones the current sound.
*/
class AbCompare
{
public:
    AbCompare (PresetHost& host, PresetManager& presets);

    int getActiveSlot() const;
    void selectSlot (int slot);
    void copyActiveToOther();

private:
    juce::ValueTree slotTree (int slot) const;
    void storeInto (int slot);

    PresetHost& host;
    PresetManager& presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbCompare)
};

} // namespace myzel::plugin
