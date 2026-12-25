#pragma once

#include "common/plugin/SessionState.h"
#include "common/testing/ProcessorHelpers.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

/**
    A host may ask for the session on any thread (issue #84). What every plugin's session tests check, with
    the plugin's own edits.
*/
namespace myzel::testing
{

/** What a save lacks, whatever the message thread was doing: it parses, holds every parameter with a value, and its version. */
inline juce::String problemInSession (const juce::MemoryBlock& saved, const juce::AudioProcessor& p)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    if (xml == nullptr)
        return "does not parse";

    const auto tree = juce::ValueTree::fromXml (*xml);
    for (auto* param : p.getParameters())
    {
        const auto id = idOf (param);
        const auto child = tree.getChildWithProperty ("id", id);
        if (! child.hasProperty ("value") || ! std::isfinite ((double) child["value"]))
            return "no value for " + id;
    }
    return tree.hasProperty (plugin::sessionState::versionId) ? juce::String() : juce::String ("no state version");
}

/**
    Calls `edit (i)`, the plugin's own edits, on this thread for `length` while another saves in a loop; CHECKs that
    every save was whole. Between the edits the UI state grows and shrinks, as an editor's writes do: on a plugin that
    copies its live tree in getStateInformation this crashes or fails within the first second.
*/
template <WithState Processor, typename Edit>
void checkSavesWhileEditing (Processor& p, Edit&& edit, std::chrono::milliseconds length = std::chrono::milliseconds (2000))
{
    std::atomic<bool> running { true };
    std::atomic<int> saves { 0 }, bad { 0 };
    juce::String firstProblem;

    std::thread host ([&]
    {
        while (running.load())
        {
            if (const auto problem = problemInSession (stateOf (p), p); problem.isNotEmpty() && bad.fetch_add (1) == 0)
                firstProblem = problem;
            saves.fetch_add (1);
        }
    });

    const auto growAndShrink = [&p]
    {
        auto ui = p.getState().state.getOrCreateChildWithName ("UI", nullptr);
        for (int k = 0; k < 24; ++k)
        {
            ui.setProperty ("probe" + juce::String (k), "text " + juce::String (k), nullptr);
            ui.appendChild (juce::ValueTree ("Probe", { { "k", k } }), nullptr);
        }
        for (int k = 0; k < 24; ++k)
        {
            ui.removeProperty ("probe" + juce::String (k), nullptr);
            ui.removeChild (ui.getChildWithName ("Probe"), nullptr);
        }
    };

    const auto end = std::chrono::steady_clock::now() + length;
    for (int i = 0; std::chrono::steady_clock::now() < end || saves.load() < 20; ++i)
    {
        edit (i);
        growAndShrink();
    }

    running = false;
    host.join();

    INFO ("first problem: " << firstProblem << ", saves: " << saves.load());
    CHECK (bad.load() == 0);
}

/**
    A save on another thread holds a value the host has just automated, which the tree does not have yet (the
    APVTS writes it there on its timer), and leaves the live tree to the message thread.
*/
template <WithState Processor>
void checkSaveLeavesTheTree (Processor& p, const char* id, float plain)
{
    const auto inTree = [&] { return (float) p.getState().state.getChildWithProperty ("id", id)["value"]; };

    stateOf (p);
    setParam (p, id, plain);
    const auto before = inTree();
    REQUIRE_FALSE (juce::exactlyEqual (before, plainValue (p, id)));

    juce::MemoryBlock saved;
    std::thread ([&] { p.getStateInformation (saved); }).join();

    CHECK (juce::exactlyEqual ((float) treeOf (saved).getChildWithProperty ("id", id)["value"], plainValue (p, id)));
    CHECK (juce::exactlyEqual (inTree(), before));
}

} // namespace myzel::testing
