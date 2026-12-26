// A session a host restores on a thread of its own (issue #101): Placement, the slots, the link ID and the name stand when
// it returns, and what the message thread edits afterwards stays.

#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"
#include "dsp/link/LinkId.h"
#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <thread>

using namespace calcite;
using myzel::testing::restoreElsewhere;
using myzel::testing::stateOf;
using myzel::testing::treeOf;

TEST_CASE ("Session: Switch restored and prepared on one host thread reports the session's latency", "[switch][state][placement][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor source;
    source.setAnyTrack (true);
    const auto anyTrack = stateOf (source);
    source.setAnyTrack (false);
    const auto master = stateOf (source);

    SwitchProcessor p;
    p.prepareToPlay (48000.0, 512);
    const auto latencyAfter = [&p] (const juce::MemoryBlock& session, double rate)
    {
        std::thread ([&]
        {
            p.setStateInformation (session.getData(), (int) session.getSize());
            p.prepareToPlay (rate, 512);
        }).join();
        return p.getLatencySamples();
    };
    CHECK (latencyAfter (anyTrack, 96000.0) == 1920);
    CHECK (p.isAnyTrack());
    CHECK (latencyAfter (master, 96000.0) == 0);
    CHECK (latencyAfter (anyTrack, 48000.0) == 960);

    // Taken into the live tree, it is the same.
    p.refreshLink();
    CHECK (p.isAnyTrack());
    CHECK (p.getLatencySamples() == 960);
    CHECK ((stateOf (p) == anyTrack));

    // Placement chosen right after a restore stays.
    restoreElsewhere (p, anyTrack);
    p.setAnyTrack (false);
    p.refreshLink();
    CHECK_FALSE (p.isAnyTrack());
    CHECK (p.getLatencySamples() == 0);
    CHECK ((stateOf (p) == master));
}

TEST_CASE ("Session: Switch keeps a Tap chosen right after a restore on another thread", "[switch][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap;
    SwitchProcessor source;
    source.setReferenceId (4, tap.getLinkId());
    const auto session = stateOf (source);

    SwitchProcessor p;
    CHECK ((restoreElsewhere (p, session) == session));
    p.refreshLink();
    CHECK (p.getReferenceId (4) == tap.getLinkId());

    restoreElsewhere (p, session);
    p.setReferenceId (1, tap.getLinkId());
    p.refreshLink();
    CHECK (p.getReferenceId (1) == tap.getLinkId());
    CHECK (p.getReferenceId (4).isEmpty());
}

TEST_CASE ("Session: Tap restored on another thread has its name and link ID at once", "[tap][state][pairing][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock session;
    juce::String id;
    {
        TapProcessor source;
        source.setTapName ("Album master");
        id = source.getLinkId();
        session = stateOf (source);
    }

    TapProcessor p;
    CHECK ((restoreElsewhere (p, session) == session));
    const auto listed = [&p]
    {
        for (const auto& t : link::listTaps())
            if (juce::String (link::formatLinkId (t.linkId)) == treeOf (stateOf (p)).getProperty (tapState::linkId).toString())
                return juce::String::fromUTF8 (t.name.c_str());
        return juce::String();
    };
    CHECK (listed() == "Album master");

    // Renamed right after a restore: the name stays, the session's link ID too.
    p.setTapName ("Drums");
    CHECK (p.getTapName() == "Drums");
    CHECK (p.getLinkId() == id);
    CHECK (listed() == "Drums");

    // A copy of a live Tap takes an ID of its own, saved at once.
    TapProcessor copy;
    const auto saved = treeOf (restoreElsewhere (copy, stateOf (p)));
    CHECK (link::isValidId (saved.getProperty (tapState::linkId).toString()));
    CHECK (saved.getProperty (tapState::linkId).toString() != id);
}

TEST_CASE ("Session: a host thread restoring Switch while the message thread edits and opens editors", "[switch][state][restore][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("CalciteSessionTests");
    TapProcessor tap;
    SwitchProcessor p;
    myzel::testing::EditorOpener editor (p);

    myzel::testing::checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 4)
        {
            case 0: p.setReferenceId (i % 16, i % 3 == 0 ? juce::String() : tap.getLinkId()); break;
            case 1: p.setAnyTrack (i % 8 == 1); break;
            case 2: p.refreshLink(); break;
            default: editor.toggle(); break;
        }
    });

    // The message thread's next turn, in which it takes in the last session.
    p.refreshLink();
    CHECK (p.isAnyTrack() == (treeOf (stateOf (p)).getProperty (params::anyTrack).toString() == "1"));
    CHECK (p.getLatencySamples() == (p.isAnyTrack() ? p.anyTrackDelay() : 0));
}

TEST_CASE ("Session: a damaged value restored on another thread becomes the default", "[switch][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    myzel::testing::checkDamagedValuesElsewhere (p);
}

TEST_CASE ("Session: Placement switched while a host thread prepares Switch reports the last rate's latency", "[switch][placement][restore][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    std::atomic<bool> running { true };
    std::thread host ([&]
    {
        for (int i = 0; i < 300; ++i)
            p.prepareToPlay (i % 2 == 0 ? 96000.0 : 48000.0, 512);
        running = false;
    });
    for (int i = 0; running.load(); ++i)
        p.setAnyTrack (i % 2 == 0);
    host.join();
    p.setAnyTrack (true);
    CHECK (p.getLatencySamples() == 960);
}
