// The session a host saves on a thread of its own (issue #84): whole whatever the message thread is editing, and at
// rest the bytes the live tree gives.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace inkcap;
using namespace inkcap::testing;

namespace
{
    juce::MemoryBlock writtenAtRest (InkcapProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), InkcapProcessor::stateVersion, m);
        return m;
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresetFolder scratch;
    InkcapProcessor p;
    CHECK (saveState (p) == writtenAtRest (p));

    automate (p, params::damage, 73.3f);
    automate (p, params::crushType, (float) CrushType::fuzz);
    p.getSeeds().paste ("thrift");
    p.setSeedLocked (true);
    CHECK (saveState (p) == writtenAtRest (p));
    p.setSeedLocked (false);

    // A user preset's values and seed arrive as text.
    REQUIRE (p.getPresets().saveUserPreset ("Text values").wasOk());
    p.getPresets().load (0);
    p.getPresets().load (indexOf (p.getPresets(), "Text values"));
    CHECK (saveState (p) == writtenAtRest (p));

    p.getUndoManager().undo();
    const auto saved = saveState (p);
    CHECK (saved == writtenAtRest (p));

    InkcapProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (saveState (q) == saved);
    CHECK (saveState (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    InkcapProcessor p;
    myzel::testing::checkSaveLeavesTheTree (p, params::output, 3.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresetFolder scratch;
    InkcapProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkSavesWhileEditing (p, [&] (int i)
    {
        switch (i % 7)
        {
            case 0: p.getPresets().load ((i / 7) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUndoManager().redo(); break;
            case 4: p.getUiState().setProperty ("page", i % 5, nullptr); break;
            case 5: p.getSeeds().set ((uint32_t) i, i % 2 == 0 ? "word" : "", "Seed"); break;
            default: automate (p, params::damage, (float) (i % 100)); break;
        }
    });
    CHECK (saveState (p) == writtenAtRest (p));
}
