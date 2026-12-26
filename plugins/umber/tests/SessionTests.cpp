// The session a host saves or restores on a thread of its own (issues #84, #101): whole whatever the message thread is
// doing, and at rest the bytes the live tree gives.

#include "plugin/PluginProcessor.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ProcessorHelpers.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace umber;
using myzel::testing::ScratchPresets;
using myzel::testing::setParam;
using myzel::testing::stateOf;

namespace
{
    juce::MemoryBlock writtenAtRest (UmberProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), UmberProcessor::stateVersion, m);
        return m;
    }

    int indexOf (const myzel::plugin::PresetManager& presets, const juce::String& name)
    {
        const auto& entries = presets.getEntries();
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].name == name)
                return (int) i;
        return -1;
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    UmberProcessor p;
    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::drive, 7.3f);
    setParam (p, params::stereoMode, (float) StereoMode::midSide);
    p.getUiState().setProperty ("scale", 1.25, nullptr);
    CHECK (stateOf (p) == writtenAtRest (p));

    // A user preset's values arrive as text.
    REQUIRE (p.getPresets().saveUserPreset ("Text values").wasOk());
    p.getPresets().load (0);
    p.getPresets().load (indexOf (p.getPresets(), "Text values"));
    CHECK (stateOf (p) == writtenAtRest (p));

    p.getUndoManager().undo();
    const auto saved = stateOf (p);
    CHECK (saved == writtenAtRest (p));

    UmberProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;
    myzel::testing::checkSaveLeavesTheTree (p, params::output, 3.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    UmberProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkSavesWhileEditing (p, [&] (int i)
    {
        switch (i % 6)
        {
            case 0: p.getPresets().load ((i / 6) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUndoManager().redo(); break;
            case 4: p.getUiState().setProperty ("meterMode", i % 2, nullptr); break;
            default: setParam (p, params::drive, 0.1f * (float) (i % 100)); break;
        }
    });
    CHECK (stateOf (p) == writtenAtRest (p));
}

TEST_CASE ("Session: a host thread restoring while editors open and close", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("UmberSessionTests");
    UmberProcessor p;
    myzel::testing::EditorOpener editor (p);

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int) { editor.toggle(); });
}

TEST_CASE ("Session: a host thread restoring while the message thread edits", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("UmberSessionTests");
    UmberProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 6)
        {
            case 0: p.getPresets().load ((i / 6) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getUndoManager().redo(); break;
            case 4: p.getUiState().setProperty ("meterMode", i % 2, nullptr); break;
            default:
                auto& drive = myzel::testing::parameter (p, params::drive);
                drive.beginChangeGesture();
                drive.setValueNotifyingHost (0.01f * (float) (i % 100));
                drive.endChangeGesture();
                break;
        }
    });
}

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("UmberSessionTests");
    UmberProcessor p;
    myzel::testing::checkRestoreElsewhere (p, params::drive, [&p] (int i) { p.getPresets().load (1 + i); });
}

TEST_CASE ("Session: a value the host sets right after its restore stays", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;
    myzel::testing::checkValuesRightAfterRestores (p, params::drive);
}

TEST_CASE ("Session: two host threads restoring at once leave one session whole", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;
    myzel::testing::checkTwoRestoresAtOnce (p);
}
