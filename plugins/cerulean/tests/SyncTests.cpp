/*
    Pre-delay's SYNC key: turning Sync off from the editor keeps the pre-delay; Sync changed any
    other way (automation, a session, a preset, A/B, undo) leaves Pre-delay as stored.
*/

#include "plugin/PluginProcessor.h"
#include "ui/PanelController.h"

#include <catch2/catch_test_macros.hpp>

using namespace cerulean;

namespace
{
    /** Host automation: no gestures, so nothing reaches the undo history. */
    void automate (CeruleanProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.getState().getParameter (id);
        REQUIRE (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    float valueOf (CeruleanProcessor& p, const char* id)
    {
        return p.getState().getRawParameterValue (id)->load();
    }

    bool near (float a, double b, double tolerance = 0.01) { return std::abs ((double) a - b) < tolerance; }

    struct FixedTempo final : juce::AudioPlayHead
    {
        explicit FixedTempo (double b) : bpm (b) {}
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            return info;
        }
        double bpm;
    };
}

TEST_CASE ("Sync: Pre-delay's SYNC key turns Sync off at the note's length, one undo step", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    ui::PanelController c (p);
    automate (p, params::preDelaySync, 1.0f);
    automate (p, params::preDelayNote, (float) NoteValue::n1_8D);
    automate (p, params::preDelay, 20.0f);
    const auto before = p.readSettings (0.0).preDelayMs;
    REQUIRE (near (before, 375.0));

    c.setPreDelaySynced (false);
    CHECK_FALSE (c.flag (params::preDelaySync));
    CHECK (near (valueOf (p, params::preDelay), 375.0));
    CHECK (near (p.readSettings (0.0).preDelayMs, before));

    auto& um = p.getUndoManager();
    REQUIRE (um.canUndo());
    um.undo();
    CHECK (c.flag (params::preDelaySync));
    CHECK (near (valueOf (p, params::preDelay), 20.0));
    CHECK_FALSE (um.canUndo());

    um.redo();
    c.setPreDelaySynced (true);
    CHECK (c.flag (params::preDelaySync));
    CHECK (near (valueOf (p, params::preDelay), 375.0));
}

TEST_CASE ("Sync: a synced pre-delay over 500 ms turns into 500 ms", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    ui::PanelController c (p);
    automate (p, params::bpm, 60.0f);
    automate (p, params::preDelaySync, 1.0f);
    automate (p, params::preDelayNote, (float) NoteValue::n1_8D);   // 750 ms at 60 BPM

    c.setPreDelaySynced (false);
    CHECK (near (valueOf (p, params::preDelay), 500.0));
}

TEST_CASE ("Sync: the free pre-delay follows the host tempo", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    FixedTempo host (100.0);
    p.setPlayHead (&host);
    p.prepareToPlay (48000.0, 256);
    automate (p, params::preDelaySync, 1.0f);
    automate (p, params::preDelayNote, (float) NoteValue::n1_16);

    juce::AudioBuffer<float> buffer (2, 256);
    buffer.clear();
    juce::MidiBuffer midi;
    p.processBlock (buffer, midi);

    ui::PanelController c (p);
    c.setPreDelaySynced (false);
    CHECK (near (valueOf (p, params::preDelay), 150.0));     // 1/16 at 100 BPM
    p.setPlayHead (nullptr);
}

TEST_CASE ("Sync: automation, sessions, presets, A/B and undo never write the pre-delay", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("automation")
    {
        CeruleanProcessor p;
        automate (p, params::preDelaySync, 1.0f);
        automate (p, params::preDelay, 40.0f);
        automate (p, params::preDelaySync, 0.0f);
        CHECK (near (valueOf (p, params::preDelay), 40.0));
    }

    SECTION ("a session")
    {
        CeruleanProcessor saved;
        automate (saved, params::preDelay, 90.0f);
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        CeruleanProcessor p;
        automate (p, params::preDelaySync, 1.0f);
        p.setStateInformation (state.getData(), (int) state.getSize());
        CHECK_FALSE (p.getState().getRawParameterValue (params::preDelaySync)->load() >= 0.5f);
        CHECK (near (valueOf (p, params::preDelay), 90.0, 0.05));
    }

    SECTION ("a preset")
    {
        CeruleanProcessor p;
        automate (p, params::preDelaySync, 1.0f);
        automate (p, params::preDelayNote, (float) NoteValue::n1_4);
        p.getPresets().load (0);                                   // Init: free, 20 ms
        CHECK_FALSE (p.getState().getRawParameterValue (params::preDelaySync)->load() >= 0.5f);
        CHECK (near (valueOf (p, params::preDelay), 20.0, 0.05));
    }

    SECTION ("A/B and undo")
    {
        CeruleanProcessor p;
        ui::PanelController c (p);
        automate (p, params::preDelaySync, 1.0f);
        automate (p, params::preDelayNote, (float) NoteValue::n1_8D);
        automate (p, params::preDelay, 40.0f);
        c.getAb().copyActiveToOther();                             // B: synced, free pre-delay 40 ms

        automate (p, params::preDelaySync, 0.0f);
        automate (p, params::preDelay, 90.0f);
        c.getAb().selectSlot (1);
        CHECK (c.flag (params::preDelaySync));
        CHECK (near (valueOf (p, params::preDelay), 40.0));
        c.getAb().selectSlot (0);
        CHECK_FALSE (c.flag (params::preDelaySync));
        CHECK (near (valueOf (p, params::preDelay), 90.0));

        auto& um = p.getUndoManager();
        um.undo();                                                 // back to B: Sync on
        CHECK (c.flag (params::preDelaySync));
        CHECK (near (valueOf (p, params::preDelay), 40.0));
        um.redo();
        CHECK_FALSE (c.flag (params::preDelaySync));
        CHECK (near (valueOf (p, params::preDelay), 90.0));

        // The key after A/B: one undo step restores both.
        c.getAb().selectSlot (1);
        c.setPreDelaySynced (false);
        CHECK (near (valueOf (p, params::preDelay), 375.0));
        um.undo();
        CHECK (c.flag (params::preDelaySync));
        CHECK (near (valueOf (p, params::preDelay), 40.0));
    }
}
