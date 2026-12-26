// The session a host saves or restores on a thread of its own (issues #84, #101): whole whatever the message thread is
// doing, and at rest the bytes the live tree gives.

#include "plugin/PluginProcessor.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace viridian;
using myzel::testing::restore;
using myzel::testing::setParam;
using myzel::testing::stateOf;

namespace
{
    juce::MemoryBlock writtenAtRest (ViridianProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), ViridianProcessor::stateVersion, m);
        return m;
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    myzel::testing::ScratchPresets scratch;
    ViridianProcessor p;
    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::lowGain, 3.3f);
    setParam (p, params::model, 2.0f);
    p.getUiState().setProperty ("probe", 4.5f, nullptr);
    const auto saved = stateOf (p);
    CHECK (saved == writtenAtRest (p));

    ViridianProcessor q;
    restore (q, saved);
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ViridianProcessor p;
    myzel::testing::checkSaveLeavesTheTree (p, params::lowGain, 3.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    myzel::testing::ScratchPresets scratch;
    ViridianProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkSavesWhileEditing (p, [&] (int i)
    {
        switch (i % 5)
        {
            case 0: p.getPresets().load ((i / 5) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUndoManager().redo(); break;
            default: setParam (p, params::lowGain, (float) (i % 10)); break;
        }
    });
    CHECK (stateOf (p) == writtenAtRest (p));
}

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("ViridianSessionTests");
    ViridianProcessor p;
    myzel::testing::checkRestoreElsewhere (p, params::output, [&p] (int i) { p.getPresets().load (1 + i); });
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("ViridianSessionTests");
    ViridianProcessor p;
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
            case 3: p.getUiState().setProperty ("view", i % 2 == 0 ? "panel" : "studio", nullptr); break;
            default: editor.toggle(); break;
        }
    });
}
