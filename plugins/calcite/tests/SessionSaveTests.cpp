// A host may ask for the state on any thread: a save reads the copy the message thread published, never the
// live tree (dsp/NOTES.md, Saving on any thread; issue #84), and holds the bytes the live tree gives at rest.

#include "dsp/link/LinkId.h"
#include "dsp/link/TapEndpoint.h"
#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <thread>

using namespace calcite;
using namespace calcite::testing;

namespace
{
    /** What 0.2.0 saved: the live tree, copied under the APVTS's own lock, and the version. */
    juce::MemoryBlock writtenFromTheLiveTree (juce::AudioProcessorValueTreeState& state, int version)
    {
        auto tree = state.copyState();
        tree.setProperty ("stateVersion", version, nullptr);
        return save (tree);
    }

    /** Saves on a thread of its own while `edit` runs on this one; the first save that was not whole. */
    juce::String saveWhileEditing (juce::AudioProcessor& p, const std::function<juce::String (const juce::ValueTree&)>& problemIn,
                                   const std::function<void (int)>& edit)
    {
        std::atomic<bool> running { true };
        std::atomic<int> saves { 0 }, bad { 0 };
        juce::String firstProblem;

        std::thread host ([&]
        {
            while (running.load())
            {
                juce::MemoryBlock m;
                p.getStateInformation (m);
                const auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
                const auto problem = xml == nullptr ? juce::String ("does not parse") : problemIn (juce::ValueTree::fromXml (*xml));
                if (problem.isNotEmpty() && bad.fetch_add (1) == 0)
                    firstProblem = problem;
                saves.fetch_add (1);
            }
        });

        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (1500);
        for (int i = 0; std::chrono::steady_clock::now() < end || saves.load() < 200; ++i)
            edit (i);

        running = false;
        host.join();
        return firstProblem;
    }
}

TEST_CASE ("Saving: Switch's session is the live tree's bytes at rest", "[switch][state][saving]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap, other;
    SwitchProcessor p;
    const auto atRest = [] (SwitchProcessor& s) { return writtenFromTheLiveTree (s.getState(), SwitchProcessor::stateVersion); };
    CHECK ((stateOf (p) == atRest (p)));

    // Odd values: every step a Trim has, a choice and a switch a host set between their steps.
    myzel::testing::PortableRandom rng (3u);
    for (int round = 0; round < 40; ++round)
    {
        for (auto* param : p.getParameters())
            param->setValueNotifyingHost (rng.uniformFloat (0.0f, 1.0f));
        p.setAnyTrack (round % 2 == 0);
        p.setReferenceId (round % 16, round % 3 == 0 ? juce::String() : tap.getLinkId());

        // The save first: copyState() writes the parameters into the live tree.
        const auto saved = stateOf (p);
        REQUIRE ((saved == atRest (p)));

        SwitchProcessor q;
        restore (q, saved);
        const auto again = stateOf (q);
        REQUIRE ((again == atRest (q)));
        SwitchProcessor r;
        restore (r, again);
        REQUIRE ((stateOf (r) == again));
    }
}

TEST_CASE ("Saving: Tap's session is its name, its link ID and the version, in 0.2.0's order", "[tap][state][saving]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;
    const auto expected = [&p]
    {
        return save (juce::ValueTree (tapState::stateTag, { { tapState::name, p.getTapName() },
                                                            { tapState::linkId, p.getLinkId() },
                                                            { "stateVersion", TapProcessor::stateVersion } }));
    };
    CHECK ((stateOf (p) == expected()));

    p.setTapName ("Album <master> & \"edit\"");
    const auto saved = stateOf (p);
    CHECK ((saved == expected()));
    restore (p, saved);
    CHECK ((stateOf (p) == saved));
}

TEST_CASE ("Saving: a parameter automation set, which the tree has not taken yet, is in the save", "[switch][state][saving]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    auto* trim = p.getState().getParameter (params::trims[3]);
    trim->setValueNotifyingHost (trim->convertTo0to1 (3.5f));   // the tree follows on the APVTS's timer, which has not run here
    const auto tree = treeOf (stateOf (p));
    CHECK (juce::exactlyEqual ((float) tree.getChildWithProperty ("id", params::trims[3]).getProperty ("value"), 3.5f));
}

TEST_CASE ("Saving: a host thread saving Switch while the message thread edits always gets a whole session", "[switch][state][saving][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap, other;
    SwitchProcessor p;
    const std::uint64_t ids[] { *link::parseLinkId (tap.getLinkId().toStdString()), 0, *link::parseLinkId (other.getLinkId().toStdString()) };

    const auto problem = saveWhileEditing (
        p,
        [] (const juce::ValueTree& tree) -> juce::String
        {
            auto parameters = 0;
            for (const auto& child : tree)
                if (child.hasType ("PARAM") && std::isfinite ((double) child.getProperty ("value", std::numeric_limits<double>::quiet_NaN())))
                    ++parameters;
            if (parameters != params::allParameterIds().size())
                return "holds " + juce::String (parameters) + " parameters";
            for (const auto& id : params::referenceIds)
                if (const auto held = tree.getProperty (id).toString(); held.isNotEmpty() && ! link::isValidId (held))
                    return "a slot holds \"" + held + "\"";
            if ((int) tree.getProperty ("stateVersion") != SwitchProcessor::stateVersion)
                return "no state version";
            return {};
        },
        [&] (int i)
        {
            // A new string each time, as the slot's menu writes it: the tree's old one is freed.
            const auto chosen = ids[(i / 3) % 3];
            p.setReferenceId (i % 3, chosen != 0 ? link::formatLinkId (chosen) : juce::String());
            if (i % 16 == 0)
                p.setAnyTrack (i % 32 == 0);
            if (i % 64 == 0)
                setParam (p.getState(), params::trims[(i / 64) % 16], (float) (i % 24) - 12.0f);
            if (i % 4096 == 0)   // it asks the system about every Tap's process: slow beside the rest
                p.refreshLink();
        });
    CHECK (problem == juce::String());
    CHECK ((stateOf (p) == writtenFromTheLiveTree (p.getState(), SwitchProcessor::stateVersion)));
}

TEST_CASE ("Saving: a host thread saving Tap while it is renamed always gets a whole session", "[tap][state][saving][threads]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;
    const auto id = p.getLinkId();

    const auto problem = saveWhileEditing (
        p,
        [id] (const juce::ValueTree& tree) -> juce::String
        {
            if (! tree.getProperty (tapState::name).toString().startsWith ("Take "))
                return tree.getProperty (tapState::name).toString() == tapState::defaultName ? juce::String() : "the name is cut";
            return tree.getProperty (tapState::linkId).toString() == id ? juce::String() : juce::String ("another link ID");
        },
        [&] (int i) { p.setTapName ("Take " + juce::String (i)); });
    CHECK (problem == juce::String());
}
