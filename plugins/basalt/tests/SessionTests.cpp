// A session a host restores on a thread of its own (issue #101): whole whatever the message thread is doing.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace basalt;
using namespace basalt::testing;

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("BasaltSessionTests");
    BasaltProcessor p;
    myzel::testing::checkRestoreElsewhere (p, params::threshold, [&p] (int i) { p.getPresets().load (1 + i); });

    // The latency mode, which is no part of the tree.
    p.setLatencyMode (LatencyMode::live);
    const auto session = stateOf (p);
    p.setLatencyMode (LatencyMode::normal);
    CHECK ((myzel::testing::restoreElsewhere (p, session) == session));
    CHECK (p.getLatencyMode() == LatencyMode::live);
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("BasaltSessionTests");
    BasaltProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    myzel::testing::EditorOpener editor (p);
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 5)
        {
            case 0: p.getPresets().load ((i / 5) % presets); break;
            case 1: ab.selectSlot (1 - ab.getActiveSlot()); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUiState().setProperty ("probe", i, nullptr); break;
            default: editor.toggle(); break;
        }
    });
}
