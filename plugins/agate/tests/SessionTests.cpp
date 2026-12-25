// The session a host saves on a thread of its own (issue #84): whole whatever the message thread is editing, and at
// rest the bytes the live tree gives.

#include "dsp/engine/InstrumentModel.h"
#include "support/ProcessorHelpers.h"

#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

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
