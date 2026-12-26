// The session a host saves or restores on a thread of its own (issues #84, #101): whole whatever the message thread is
// doing, and at rest the bytes the live tree gives.

#include "plugin/PluginProcessor.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

#include <thread>

using namespace cerulean;
using namespace myzel::testing;

namespace
{
    juce::MemoryBlock writtenAtRest (CeruleanProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), CeruleanProcessor::stateVersion, m);
        return m;
    }

    int indexOf (const myzel::plugin::PresetManager& pm, const juce::String& name)
    {
        const auto& e = pm.getEntries();
        for (size_t i = 0; i < e.size(); ++i)
            if (e[i].name == name)
                return (int) i;
        return -1;
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    CeruleanProcessor p;
    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::decay, 7.3f);
    setParam (p, params::algorithm, 2.0f);
    p.getPresets().setMixLocked (true);
    CHECK (stateOf (p) == writtenAtRest (p));
    p.getPresets().setMixLocked (false);

    // A user preset's values arrive as text.
    REQUIRE (p.getPresets().saveUserPreset ("Text values").wasOk());
    p.getPresets().load (0);
    p.getPresets().load (indexOf (p.getPresets(), "Text values"));
    CHECK (stateOf (p) == writtenAtRest (p));

    p.getUndoManager().undo();
    const auto saved = stateOf (p);
    CHECK (saved == writtenAtRest (p));

    CeruleanProcessor q;
    restore (q, saved);
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    checkSaveLeavesTheTree (p, params::output, 3.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    CeruleanProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    checkSavesWhileEditing (p, [&] (int i)
    {
        switch (i % 6)
        {
            case 0: p.getPresets().load ((i / 6) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUndoManager().redo(); break;
            case 4: p.getUiState().setProperty ("scale", 1.0 + 0.01 * (i % 50), nullptr); break;
            default: setParam (p, params::decay, (float) (1 + i % 50)); break;
        }
    });
    CHECK (stateOf (p) == writtenAtRest (p));
}

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("CeruleanSessionTests");
    CeruleanProcessor p;
    myzel::testing::checkRestoreElsewhere (p, params::mix, [&p] (int i) { p.getPresets().load (1 + i); });

    // The host's program follows the session's preset.
    p.getPresets().load (3);
    const auto session = stateOf (p);
    const auto program = p.getCurrentProgram();
    p.getPresets().load (5);
    REQUIRE (p.getCurrentProgram() != program);
    myzel::testing::restoreElsewhere (p, session);
    CHECK (p.getCurrentProgram() == program);
    p.getUiState();
    CHECK (p.getCurrentProgram() == program);

    // A program the host sets after its restore is the one it is told.
    p.getPresets().load (3);
    const auto withProgram = stateOf (p);
    myzel::testing::restoreElsewhere (p, withProgram);
    std::thread ([&p] { p.setCurrentProgram (5); }).join();
    p.getUiState();
    CHECK (p.getCurrentProgram() == 5);
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("CeruleanSessionTests");
    CeruleanProcessor p;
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
