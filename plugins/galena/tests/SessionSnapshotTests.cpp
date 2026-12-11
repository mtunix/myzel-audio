// The session a host thread saves (PLAN.md, Settled 81): getStateInformation reads the copy the message thread
// published after its last change, the parameters and the oversampling state from their atomics, never the live
// tree; the bytes are those sessionState::write gives at rest.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/plugin/SessionState.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <thread>

using namespace galena;
using namespace galena::testing;

namespace
{
    juce::MemoryBlock writtenAtRest (GalenaProcessor& p)
    {
        juce::MemoryBlock m;
        myzel::plugin::sessionState::write (p.getState(), GalenaProcessor::stateVersion, m);
        return m;
    }

    /** What a save must hold whatever the message thread was doing: every parameter, the oversampling keys in range. */
    juce::String problemsIn (const juce::MemoryBlock& m)
    {
        const auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
        if (xml == nullptr)
            return "does not parse";

        const auto tree = juce::ValueTree::fromXml (*xml);
        auto params = 0;
        for (const auto& child : tree)
            if (child.hasType ("PARAM"))
            {
                const auto v = (double) child.getProperty ("value", std::numeric_limits<double>::quiet_NaN());
                if (! std::isfinite (v))
                    return "a parameter without a value";
                ++params;
            }
        if (params != params::allParameterIds().size())
            return "holds " + juce::String (params) + " parameters";

        const auto inRange = [&] (const char* key, int top)
        {
            const auto v = tree.getProperty (key);
            return ! v.isVoid() && (int) v >= 0 && (int) v <= top && juce::String ((int) v) == v.toString();
        };
        if (! inRange ("osLive", numOversamplingFactors - 1) || ! inRange ("osRender", numOversamplingFactors - 1) || ! inRange ("osFilter", 1))
            return "an oversampling value out of range";
        if ((int) tree.getProperty (myzel::plugin::sessionState::versionId) != GalenaProcessor::stateVersion)
            return "no state version";
        return {};
    }
}

TEST_CASE ("Session snapshot: a save holds the same bytes the live tree would give at rest", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    GalenaProcessor p;

    CHECK (stateOf (p) == writtenAtRest (p));

    setParam (p, params::ceiling, -7.3f);
    setParam (p, params::mode, 2.0f);
    setParam (p, params::delta, 1.0f);
    p.getOversampling().setLive (4);
    p.getOversampling().setFilter (OversamplingFilter::minimum);
    p.getUiState().setProperty ("scopeWindow", 5.0f, nullptr);
    CHECK (stateOf (p) == writtenAtRest (p));

    // A user preset's values arrive as text; the save writes them as before.
    REQUIRE (p.getPresets().saveUserPreset ("Text values").wasOk());
    p.getPresets().load (0);
    for (int i = 0; i < (int) p.getPresets().getEntries().size(); ++i)
        if (p.getPresets().getEntries()[(size_t) i].name == "Text values")
            p.getPresets().load (i);
    CHECK (p.getOversampling().current().live == 4);
    CHECK (stateOf (p) == writtenAtRest (p));

    // Undo, and a restored session.
    p.getUndoManager().undo();
    CHECK (stateOf (p) == writtenAtRest (p));
    const auto saved = stateOf (p);
    GalenaProcessor q;
    restore (q, saved);
    CHECK (stateOf (q) == saved);
    CHECK (stateOf (q) == writtenAtRest (q));
}

TEST_CASE ("Session snapshot: a parameter a host set since the last publication saves its value now", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    const auto published = p.getSessionSnapshot().publications();

    // Automation writes the parameter, not the tree; the tree follows on the APVTS's timer, which has not run here.
    p.getState().getParameter (params::output)->setValue (p.getState().getParameter (params::output)->convertTo0to1 (3.5f));
    CHECK (p.getSessionSnapshot().publications() == published);
    const auto tree = treeOf (stateOf (p));
    CHECK (juce::exactlyEqual ((float) tree.getChildWithProperty ("id", params::output).getProperty ("value"), 3.5f));
}

TEST_CASE ("Session snapshot: a host thread saving while the message thread edits always gets a whole, valid session",
           "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    GalenaProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());
    auto& os = p.getOversampling();

    setParam (p, params::ceiling, -3.0f);
    os.setLive (1);
    REQUIRE (p.getPresets().saveUserPreset ("Busy").wasOk());
    auto userIndex = -1;
    for (int i = 0; i < (int) p.getPresets().getEntries().size(); ++i)
        if (p.getPresets().getEntries()[(size_t) i].name == "Busy")
            userIndex = i;
    REQUIRE (userIndex >= 0);

    std::atomic<bool> running { true };
    std::atomic<int> saves { 0 }, bad { 0 };
    juce::String firstProblem;

    std::thread host ([&]
    {
        while (running.load())
        {
            juce::MemoryBlock m;
            p.getStateInformation (m);
            if (const auto problem = problemsIn (m); problem.isNotEmpty() && bad.fetch_add (1) == 0)
                firstProblem = problem;
            saves.fetch_add (1);
        }
    });

    // Everything that writes the tree on the message thread: the toolbar's menus, presets, A/B, undo and redo, UI state.
    for (int i = 0; i < 1500 || saves.load() < 200; ++i)
    {
        switch (i % 9)
        {
            case 0: os.setLive (i % numOversamplingFactors); break;
            case 1: os.setRender ((i / 9) % numOversamplingFactors); break;
            case 2: os.setFilter (i % 2 == 0 ? OversamplingFilter::linear : OversamplingFilter::minimum); break;
            case 3: p.getPresets().load (userIndex); break;
            case 4: ab.selectSlot (ab.getActiveSlot() == 0 ? 1 : 0); break;
            case 5: p.getUndoManager().undo(); break;
            case 6: p.getUndoManager().redo(); break;
            case 7: p.getUiState().setProperty ("scopeWindow", (float) (1 + i % 10), nullptr); break;
            default: p.getPresets().load (0); break;
        }
        if (i > 100000)
            break;
    }

    running = false;
    host.join();

    INFO ("first problem: " << firstProblem);
    CHECK (saves.load() >= 200);
    CHECK (bad.load() == 0);
    CHECK (stateOf (p) == writtenAtRest (p));
}
