// The session a host saves on a thread of its own (issue #84): whole whatever the message thread is editing, and at
// rest the bytes the live tree gives.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace halite;
using namespace halite::testing;

namespace
{
    /** The format, written straight from the live tree: its own properties, the latency mode, the version last. */
    juce::MemoryBlock writtenAtRest (HaliteProcessor& p)
    {
        auto state = p.getState().copyState();
        state.removeProperty (myzel::plugin::sessionState::versionId, nullptr);
        state.setProperty (sessionKeys::latencyMode, static_cast<int> (p.getLatencyMode()), nullptr);
        state.setProperty (myzel::plugin::sessionState::versionId, HaliteProcessor::stateVersion, nullptr);
        return save (state);
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    myzel::testing::ScratchPresets scratch;
    HaliteProcessor p;
    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::threshold, 3.3f);
    setParam (p, params::shape, 1.0f);
    p.setLatencyMode (LatencyMode::live);
    p.getUiState().setProperty ("timelineZoom", 4.5f, nullptr);
    CHECK (stateOf (p) == writtenAtRest (p));

    // A user preset's values arrive as text.
    REQUIRE (p.getPresets().saveUserPreset ("Text values").wasOk());
    p.getPresets().load (0);
    for (int i = 0; i < (int) p.getPresets().getEntries().size(); ++i)
        if (p.getPresets().getEntries()[(size_t) i].name == "Text values")
            p.getPresets().load (i);
    CHECK (stateOf (p) == writtenAtRest (p));

    p.getUndoManager().undo();
    const auto saved = stateOf (p);
    CHECK (saved == writtenAtRest (p));

    HaliteProcessor q;
    restore (q, saved);
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    HaliteProcessor p;
    myzel::testing::checkSaveLeavesTheTree (p, params::output, 3.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    myzel::testing::ScratchPresets scratch;
    HaliteProcessor p;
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
            case 4: p.getUiState().setProperty ("timelineZoom", (float) (2 + i % 9), nullptr); break;
            case 5: p.setLatencyMode (i % 2 == 0 ? LatencyMode::normal : LatencyMode::live); break;
            default: setParam (p, params::threshold, (float) (i % 10)); break;
        }
    });
    CHECK (stateOf (p) == writtenAtRest (p));
}
