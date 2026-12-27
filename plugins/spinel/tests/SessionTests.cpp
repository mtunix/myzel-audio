// A session a host restores on a thread of its own (issue #101): role, name, link and what was learned stand when it
// returns, and what the message thread does afterwards stays.

#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"
#include "support/Rig.h"
#include "ui/SpinelController.h"

using namespace spinel;
using namespace spinel::testing;

namespace
{
    learn::Learned someTiming (double at)
    {
        learn::Region r;
        r.sampleRate = 48000.0;
        r.start = static_cast<std::int64_t> (at * 48000.0);
        r.frames.resize (400);
        r.leadLevels.assign (400, 80);
        r.room.resize (400);
        r.points = { { 0.5, 0.55 }, { 1.0, 1.06 } };
        learn::Learned known;
        known.regions.push_back (r);
        return known;
    }

    /** A double with a name, a lead chosen, two seconds learned from `at`, and the longest Range. */
    juce::MemoryBlock doublesSession (double at, const juce::String& name, std::uint64_t follows)
    {
        SpinelProcessor p;
        p.setRole (Role::dbl);
        p.setUserName (name);
        p.setChosenLead (follows);
        setParam (p, params::range, 2.0f);
        p.getEngine().setLearned (someTiming (at));
        return stateOf (p);
    }

    juce::MemoryBlock leadsSession (const juce::String& name)
    {
        SpinelProcessor p;
        p.setRole (Role::lead);
        p.setUserName (name);
        return stateOf (p);
    }

    double learnedFrom (const SpinelProcessor& p)
    {
        const auto known = p.getEngine().learned();
        return known->regions.empty() ? -1.0 : known->regions[0].startSeconds();
    }

    juce::String savedProperty (const juce::MemoryBlock& saved, const juce::Identifier& id) { return treeOf (saved)[id].toString(); }
}

TEST_CASE ("Session: restored on another thread, a track is who the session says at once", "[state][restore][roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto dbl = doublesSession (3.0, "Double left", 0x1234), lead = leadsSession ("Main");

    SpinelProcessor p;
    prepare (p, 48000.0);
    REQUIRE (p.getRole() == Role::lead);
    for (int turn = 0; turn < 2; ++turn)
    {
        CHECK ((restoreElsewhere (p, dbl) == dbl));
        const auto check = [&]
        {
            CHECK (p.getRole() == Role::dbl);
            CHECK (p.getDisplayName() == "Double left");
            CHECK (p.getChosenLead() == 0x1234);
            CHECK (juce::exactlyEqual (learnedFrom (p), 3.0));
            CHECK (p.getLatencySamples() == params::latencySamples (2, 48000.0));
            CHECK (link::listLeads().empty());
            CHECK ((stateOf (p) == dbl));
        };
        check();
        p.getSession()->tree();
        check();

        CHECK ((restoreElsewhere (p, lead) == lead));
        CHECK (p.getRole() == Role::lead);
        CHECK (p.getLatencySamples() == 0);
        const auto leads = link::listLeads();
        REQUIRE (leads.size() == 1);
        CHECK (leads[0].linkId == p.getLinkId());
        CHECK (leads[0].name == "Main");
        CHECK (learnedFrom (p) < 0.0);
        // Every other turn the next session comes before the message thread has seen this one.
        if (turn == 0)
            p.getSession()->tree();
    }
}

TEST_CASE ("Session: a copy of a live lead restored on another thread takes an ID of its own, saved at once", "[state][restore][roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead, copy;
    REQUIRE (lead.getRole() == Role::lead);
    const auto saved = restoreElsewhere (copy, stateOf (lead));
    CHECK (copy.getRole() == Role::lead);
    CHECK (copy.getLinkId() != lead.getLinkId());
    CHECK (savedProperty (saved, stateTags::linkId) == juce::String (link::formatLinkId (copy.getLinkId())));
    const auto id = copy.getLinkId();
    copy.getSession()->tree();
    CHECK (copy.getLinkId() == id);
    CHECK (link::listLeads().size() == 2);
}

TEST_CASE ("Session: what the user does right after a restore on another thread stays", "[state][restore][edits]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto session = doublesSession (3.0, "Double left", 0);
    SpinelProcessor p;

    restoreElsewhere (p, session);
    p.setUserName ("Mine");
    p.getSession()->tree();
    CHECK (p.getUserName() == "Mine");
    CHECK (savedProperty (stateOf (p), stateTags::name) == "Mine");
    CHECK (p.getRole() == Role::dbl);

    restoreElsewhere (p, session);
    p.setChosenLead (0x77);
    CHECK (p.getUserName() == "Double left");
    CHECK (p.getChosenLead() == 0x77);
    CHECK (juce::exactlyEqual (learnedFrom (p), 3.0));

    restoreElsewhere (p, session);
    p.setRole (Role::lead);
    CHECK (p.getRole() == Role::lead);
    CHECK (p.getUserName() == "Double left");
    CHECK (savedProperty (stateOf (p), stateTags::role) == "lead");
    CHECK (p.getSession()->lostWrites() == 0);
}

TEST_CASE ("Session: a step of the history before a restore never changes the restored timing", "[state][restore][edits]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto session = doublesSession (3.0, "Double left", 0);
    SpinelProcessor p;
    p.setRole (Role::dbl);
    p.getEngine().setLearned (someTiming (3.0));
    ui::KitHost kit (p);
    ui::SpinelController controller (p, kit);

    // An undo before the message thread has taken the session in: the restored edits are none, the old ones not theirs.
    controller.apply ({ { { 3.5, 3.52 } }, {}, {}, {} }, "Move point");
    controller.apply ({ { { 3.5, 3.53 } }, {}, {}, {} }, "Move point");
    REQUIRE (p.getUndoManager().canUndo());
    restoreElsewhere (p, session);
    p.getUndoManager().undo();
    CHECK (p.getEngine().learned()->edits.points.empty());
    p.getSession()->tree();
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK ((stateOf (p) == session));

    // The same from the editor: the parameters' steps are the old session's too.
    restore (p, session);
    controller.setPlain (params::tightness, 20.0f);
    REQUIRE (p.getUndoManager().canUndo());
    restoreElsewhere (p, session);
    controller.undo();
    CHECK_FALSE (p.getUndoManager().canRedo());
    CHECK ((stateOf (p) == session));

    // A drag the restore runs into.
    controller.refresh();
    controller.preview ({ { { 3.5, 3.52 } }, {}, {}, {} });
    restoreElsewhere (p, session);
    controller.preview ({ { { 3.5, 3.54 } }, {}, {}, {} });
    controller.commit ("Move point");
    p.getSession()->tree();
    CHECK ((stateOf (p) == session));
    CHECK_FALSE (p.getUndoManager().canUndo());

    controller.preview ({ { { 3.5, 3.52 } }, {}, {}, {} });
    restoreElsewhere (p, session);
    controller.cancel();
    CHECK (p.getEngine().learned()->edits.points.empty());

    // An edit of the restored session is one step of its own.
    controller.refresh();
    p.getSession()->tree();
    controller.apply ({ { { 3.5, 3.52 } }, {}, {}, {} }, "Move point");
    CHECK (p.getEngine().learned()->edits.points.size() == 1);
    CHECK (p.getUndoManager().undo());
    CHECK (p.getEngine().learned()->edits.points.empty());
}

TEST_CASE ("Session: a restore on another thread ends a swap, and the lead asked keeps its place", "[state][restore][link][roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead, dbl;
    const auto id = lead.getLinkId();
    const auto session = doublesSession (3.0, "Double left", 0);
    REQUIRE (waitUntil ([&] { return dbl.getEngine().followedLead() == id; }, 5000));
    dbl.swapWithLead();
    REQUIRE (dbl.getSwap() == SpinelProcessor::Swap::asked);
    restoreElsewhere (dbl, session);
    CHECK (dbl.getSwap() == SpinelProcessor::Swap::none);
    CHECK_FALSE (link::takeHandOver (id));
    CHECK (dbl.getRole() == Role::dbl);
    CHECK (lead.getRole() == Role::lead);
}

TEST_CASE ("Session: a damaged value restored on another thread becomes the default", "[state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    checkDamagedValuesElsewhere (p);
}

TEST_CASE ("Session: two host threads restoring at once leave one of the two sessions", "[state][restore][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    checkTwoRestoresAtOnce (p, 2000);
}

TEST_CASE ("Session: a value the host sets right after its restore stays", "[state][restore][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    checkValuesRightAfterRestores (p, params::tightness, 1000);
}

TEST_CASE ("Session: a host thread restoring while the message thread edits and opens editors", "[state][restore][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const ScratchSession scratch ("SpinelSessionTests");
    SpinelProcessor p;
    EditorOpener editor (p);
    checkRestoresOnAHostThread (p, [&] (int i)
    {
        switch (i % 5)
        {
            case 0: p.setUserName ("Name " + juce::String (i)); break;
            case 1: p.setChosenLead (static_cast<std::uint64_t> (i)); break;
            case 2: p.setRole (i % 2 == 0 ? Role::lead : Role::dbl); break;
            case 3: p.learnAll (false); break;
            default: editor.toggle(); break;
        }
    });

    // Tree, mirror and segment agree once the message thread has had its turn.
    const auto& tree = p.getSession()->tree();
    CHECK (p.getUserName() == tree[stateTags::name].toString());
    CHECK ((p.getRole() == Role::lead) == (tree[stateTags::role].toString() == "lead"));
    CHECK (juce::String (link::formatLinkId (p.getLinkId())) == tree[stateTags::linkId].toString());
    CHECK (link::listLeads().size() == (p.getRole() == Role::lead ? 1u : 0u));
    CHECK (p.getSession()->lostWrites() == 0);
}

TEST_CASE ("Session: a host thread restores another role while blocks play and the message thread reads", "[state][restore][threads][roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto dbl = doublesSession (3.0, "Double left", 0), lead = leadsSession ("Main");
    SpinelProcessor p;
    prepare (p, 48000.0);
    std::atomic<bool> running { true };
    int wrong = 0;
    std::thread host ([&]
    {
        for (int i = 0; i < 60; ++i)
        {
            const auto& session = i % 2 == 0 ? dbl : lead;
            p.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
            wrong += p.getRole() == (i % 2 == 0 ? Role::dbl : Role::lead) ? 0 : 1;
        }
        running = false;
    });
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        while (running)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
            std::this_thread::sleep_for (std::chrono::microseconds (100));
        }
    });
    int seen = 0;
    while (running)
    {
        p.learnAll (false);
        seen += p.getDisplayName().isNotEmpty() && p.getLinkId() != 0 ? 1 : 0;
        p.isLinked();
        std::this_thread::sleep_for (std::chrono::microseconds (50));
    }
    host.join();
    audio.join();
    CHECK (wrong == 0);
    CHECK (seen > 0);
    p.getSession()->tree();
    CHECK (p.getRole() == Role::lead);
    CHECK (link::listLeads().size() == 1);
}
