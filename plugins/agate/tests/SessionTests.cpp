// The session a host saves or restores on a thread of its own (issues #84, #101): whole whatever the message thread is
// doing, and at rest the bytes the live tree gives.

#include "dsp/engine/InstrumentModel.h"
#include "plugin/Presets.h"
#include "support/ProcessorHelpers.h"
#include "ui/AgateEditor.h"

#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <barrier>
#include <chrono>
#include <thread>

using namespace agate;
using namespace agate::testing;

namespace
{
    juce::MemoryBlock writtenAtRest (AgateProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), AgateProcessor::stateVersion, m);
        return m;
    }

    engine::Instrument named (const juce::String& name)
    {
        juce::Random rng (3);
        auto instrument = engine::newInstrument (rng);
        instrument.meta.name = name;
        return instrument;
    }
}

TEST_CASE ("Session: a save holds the bytes the live tree gives at rest", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::pan, 33.3f);
    p.setInstrumentData (named ("Bells"), {});
    const auto saved = stateOf (p);
    CHECK (saved == writtenAtRest (p));
    CHECK (treeOf (saved).getChildWithName ("Instrument")["document"].toString().contains ("Bells"));

    AgateProcessor q;
    restore (q, saved);
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session: a save on another thread holds the automated value and leaves the live tree alone", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    myzel::testing::checkSaveLeavesTheTree (p, params::pan, 33.5f);
}

TEST_CASE ("Session: a host thread saving while the message thread edits always gets a whole session", "[processor][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    myzel::testing::checkSavesWhileEditing (p, [&] (int i)
    {
        switch (i % 3)
        {
            case 0: p.setInstrumentData (named ("Instrument " + juce::String (i)), {}); break;
            case 1: p.getUndoManager().undo(); break;
            default: setParam (p, params::pan, (float) (i % 50)); break;
        }
    });
    CHECK (stateOf (p) == writtenAtRest (p));
}

TEST_CASE ("Session: an instrument restored on another thread holds at once, and an edit after it stays", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    p.setInstrumentData (named ("Bells"), {});
    const auto bells = stateOf (p);
    p.setInstrumentData (named ("Strings"), {});
    const auto strings = stateOf (p);
    const auto saved = [&p] { return treeOf (stateOf (p)).getChildWithName ("Instrument")["document"].toString(); };

    CHECK ((myzel::testing::restoreElsewhere (p, bells) == bells));
    CHECK ((myzel::testing::restoreElsewhere (p, strings) == strings));
    CHECK (p.getInstrument()["document"].toString().contains ("Strings"));
    CHECK ((stateOf (p) == strings));

    myzel::testing::restoreElsewhere (p, bells);
    p.setInstrumentData (named ("Pad"), {});
    CHECK (saved().contains ("Pad"));
    CHECK (p.getInstrument()["document"].toString().contains ("Pad"));
    CHECK (p.getSession().lostWrites() == 0);
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("AgateSessionTests");
    AgateProcessor p;
    myzel::testing::EditorOpener editor (p);

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 4)
        {
            case 0: p.setInstrumentData (named ("Instrument " + juce::String (i)), {}); break;
            case 1: p.getUndoManager().undo(); break;
            case 2: p.getPresets().getUiState().setProperty ("probe", i, nullptr); break;
            default: editor.toggle(); break;
        }
    });
}

TEST_CASE ("Session: damaged values and a value set right after a restore, on another thread", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    myzel::testing::checkDamagedValuesElsewhere (p);
    myzel::testing::checkValuesRightAfterRestores (p, params::pan, 500);
}

namespace
{
    /** What plays, what the editor would edit and what a save holds are the instrument of this name. */
    void checkIsNamed (AgateProcessor& p, const juce::String& name)
    {
        REQUIRE (waitUntilSettled (p));
        CHECK (p.getInstrumentHost().instrument().meta.name == name);
        CHECK (p.getInstrumentData().meta.name == name);
        CHECK (treeOf (stateOf (p)).getChildWithName ("Instrument")["document"].toString().contains (name));
        CHECK (p.getInstrument()["document"].toString().contains (name));
    }
}

TEST_CASE ("Session: a restore in the middle of an instrument edit or a file load leaves one instrument, played and saved", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("AgateSessionTests");
    AgateProcessor p;
    if (GENERATE (false, true))
        p.getPresets();
    p.setInstrumentData (named ("Bells"), {});
    const auto bells = stateOf (p);
    p.setInstrumentData (named ("Strings"), {});

    SECTION ("an edit")
    {
        const myzel::testing::NextWrite restoring (p.getState().state, [&] { myzel::testing::restoreElsewhere (p, bells); });
        p.setInstrumentData (named ("Pad"), {});
        REQUIRE (restoring.struck());
    }

    SECTION ("a file load")
    {
        const juce::TemporaryFile file (".agate");
        REQUIRE (formats::writeDocumentFile (named ("Pad"), file.getFile()).wasOk());
        p.loadInstrumentFile (file.getFile());
        const myzel::testing::NextWrite restoring (p.getState().state, [&] { myzel::testing::restoreElsewhere (p, bells); });
        REQUIRE (waitUntilSettled (p));
        REQUIRE (restoring.struck());
    }

    checkIsNamed (p, "Bells");
}

TEST_CASE ("Session: a restore during a drag drops the drag", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("AgateSessionTests");
    AgateProcessor p;
    p.setInstrumentData (named ("Bells"), {});
    const auto bells = stateOf (p);
    p.setInstrumentData (named ("Strings"), {});
    REQUIRE (waitUntilSettled (p));

    const std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorAndMakeActive());
    auto& model = dynamic_cast<ui::AgateEditor&> (*window).getModel();
    model.tick (0.0);
    const auto drag = [&model] (const juce::String& name) { model.gestureEdit ([&name] (engine::Instrument& i) { i.meta.name = name; }); };
    REQUIRE (model.beginGesture ("Rename"));
    drag ("Drag");
    const auto posted = GENERATE (false, true);
    if (posted)
    {
        model.tick (0.0);
        drag ("Drag on");
    }

    const auto onMessageThread = GENERATE (false, true);
    if (onMessageThread)
        restore (p, bells);
    else
        myzel::testing::restoreElsewhere (p, bells);

    SECTION ("the frame comes first") { model.tick (0.0); }
    SECTION ("the frame comes once it has loaded")
    {
        REQUIRE (waitUntilSettled (p));
        model.tick (0.0);
    }
    SECTION ("the editor follows first") { model.sessionRestored(); }
    SECTION ("the release comes first") { model.endGesture(); }

    drag ("Drag further");
    model.tick (0.0);
    model.endGesture();
    CHECK_FALSE (model.inGesture());
    checkIsNamed (p, "Bells");
    model.tick (0.0);
    CHECK (model.instrument().meta.name == "Bells");
    p.editorBeingDeleted (window.get());
}

TEST_CASE ("Session: an instrument edit and a restore at the same moment leave one instrument, played and saved", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("AgateSessionTests");
    AgateProcessor p;
    p.setInstrumentData (named ("Bells"), {});
    const auto bells = stateOf (p);

    constexpr int rounds = 400;
    int apart = 0;
    for (int i = 0; i < rounds; ++i)
    {
        std::barrier<> begin (2);
        std::thread host ([&]
        {
            begin.arrive_and_wait();
            p.setStateInformation (bells.getData(), (int) bells.getSize());
        });
        auto edit = named ("Edit " + juce::String (i));
        begin.arrive_and_wait();
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds (3 * (i % 200));
        while (std::chrono::steady_clock::now() < until) {}
        p.setInstrumentData (std::move (edit), {});
        host.join();

        p.getInstrument();
        REQUIRE (waitUntilSettled (p));
        const auto name = p.getInstrumentHost().instrument().meta.name;
        apart += ! p.getInstrument()["document"].toString().contains ("\"" + name + "\"") ? 1 : 0;
    }
    INFO (apart << " of " << rounds << " saved another instrument than the one that plays");
    CHECK (apart == 0);
}
