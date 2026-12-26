// The session a host saves or restores on a thread of its own (issues #84, #101): whole whatever the message thread is
// doing, and at rest the bytes the live tree gives.

#include "support/ProcessorHelpers.h"
#include "ui/InkcapEditor.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

#include <thread>
#include <vector>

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

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("InkcapSessionTests");
    InkcapProcessor p;
    myzel::testing::checkRestoreElsewhere (p, params::damage, [&p] (int i) { p.getPresets().load (1 + i); });

    // A program the host sets after its restore is the one it is told.
    p.getPresets().load (3);
    const auto withProgram = saveState (p);
    myzel::testing::restoreElsewhere (p, withProgram);
    std::thread ([&p] { p.setCurrentProgram (5); }).join();
    p.getUiState();
    CHECK (p.getCurrentProgram() == 5);

    // The seed and its Lock, which the audio thread and a host's program change read, without a message.
    p.getSeeds().paste ("thrift");
    p.setSeedLocked (true);
    const auto session = saveState (p);
    const auto seed = p.getSeeds().current();
    p.setSeedLocked (false);
    p.getSeeds().paste ("another");
    CHECK ((myzel::testing::restoreElsewhere (p, session) == session));
    CHECK (p.getSeeds().current() == seed);
    CHECK (p.getSeeds().lockedNow());

    // A seed set right after a restore stays.
    myzel::testing::restoreElsewhere (p, session);
    p.getSeeds().paste ("another");
    CHECK (p.getSeeds().label() == "another");
    p.getUiState();
    CHECK (p.getSeeds().label() == "another");
    CHECK (p.getSession()->lostWrites() == 0);
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("InkcapSessionTests");
    InkcapProcessor p;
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
            case 3: p.getSeeds().set ((uint32_t) i, "", "Seed"); break;
            default: editor.toggle(); break;
        }
    });
}

TEST_CASE ("Session: the editor follows a session taken in a message later, never inside an edit", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("InkcapSessionTests");
    InkcapProcessor p;
    const std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorAndMakeActive());
    auto& display = dynamic_cast<InkcapEditor&> (*window).getDisplay();
    const auto shown = [&display]
    {
        std::vector<bool> v;
        for (const auto* child : display.getChildren())
            v.push_back (child->isVisible());
        return v;
    };

    const auto list = saveState (p);
    display.openModulePage (2);
    const auto page = saveState (p);
    const auto pageShown = shown();
    myzel::testing::restore (p, list);
    const auto listShown = shown();
    REQUIRE (listShown != pageShown);

    myzel::testing::restoreElsewhere (p, page);
    p.getUiState();
    CHECK (shown() == listShown);
    juce::MessageManager::callAsync ([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    CHECK (shown() == pageShown);
    p.editorBeingDeleted (window.get());
}
