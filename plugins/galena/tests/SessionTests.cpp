// A session a host restores on a thread of its own (issue #101): whole whatever the message thread is doing.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"

#include <catch2/catch_test_macros.hpp>

using namespace galena;

TEST_CASE ("Session: a host thread restoring while editors open and close", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("GalenaSessionTests");
    GalenaProcessor p;
    myzel::testing::EditorOpener editor (p);

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int) { editor.toggle(); });
}

TEST_CASE ("Session: a host thread restoring while the message thread edits", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("GalenaSessionTests");
    GalenaProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    const auto presets = (int) p.getPresets().getEntries().size();

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 6)
        {
            case 0: p.getPresets().load ((i / 6) % presets); break;
            case 1: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 2: p.getUndoManager().undo(); break;
            case 3: p.getOversampling().setLive ((i / 6) % numOversamplingFactors); break;
            case 4: p.getUiState().setProperty ("scopeWindow", (float) (1 + i % 10), nullptr); break;
            default:
                auto& ceiling = myzel::testing::parameter (p, params::ceiling);
                ceiling.beginChangeGesture();
                ceiling.setValueNotifyingHost (0.01f * (float) (i % 100));
                ceiling.endChangeGesture();
                break;
        }
    }, [] (int i) { return i % 6 == 5; });
}

TEST_CASE ("Session: a restore on another thread holds at once, and nothing after it is lost", "[processor][state][session][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("GalenaSessionTests");
    GalenaProcessor p;

    // The one factory preset, and one far from it.
    for (const auto* id : { params::input, params::output, params::ceiling })
        myzel::testing::setParam (p, id, id == params::ceiling ? -9.0f : 5.0f);
    p.getOversampling().setLive (5);
    REQUIRE (p.getPresets().saveUserPreset ("Far").wasOk());
    myzel::testing::checkRestoreElsewhere (p, params::ceiling, [&p] (int i) { p.getPresets().load (i); });

    // The oversampling, which the audio thread reads, and its latency, without a message.
    p.getOversampling().setRender (1);
    p.getOversampling().setFilter (OversamplingFilter::minimum);
    const auto session = myzel::testing::stateOf (p);
    const auto latency = p.getLatencySamples();
    p.getOversampling().setRender (3);
    p.getOversampling().setFilter (OversamplingFilter::linear);
    REQUIRE (p.getLatencySamples() != latency);
    CHECK ((myzel::testing::restoreElsewhere (p, session) == session));
    CHECK (p.readSettings().oversampling.render == 1);
    CHECK (p.getLatencySamples() == latency);

    // A change right after a restore stays.
    p.getOversampling().setRender (4);
    p.getUiState();
    CHECK (p.readSettings().oversampling.render == 4);
    CHECK (myzel::testing::treeOf (myzel::testing::stateOf (p)).getProperty (stateKeys::osRender).toString() == "4");
    CHECK (p.getSession()->lostWrites() == 0);
}
