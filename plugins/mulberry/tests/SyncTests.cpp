/*
    The SYNC key: turning Sync off from the editor keeps the echo time; Sync changed any other way
    (automation, a session, a preset, A/B, undo) leaves the free times as stored.
*/

#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"
#include "ui/PanelController.h"

#include <catch2/catch_test_macros.hpp>

using namespace mulberry;

namespace
{
    /** Host automation: no gestures, so nothing reaches the undo history. */
    void automate (MulberryProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.getState().getParameter (id);
        REQUIRE (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    float valueOf (MulberryProcessor& p, const char* id)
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

    void processOneBlock (MulberryProcessor& p)
    {
        juce::AudioBuffer<float> buffer (2, 256);
        buffer.clear();
        juce::MidiBuffer midi;
        p.processBlock (buffer, midi);
    }
}

TEST_CASE ("Sync: the SYNC key turns Sync off at the note's length, one undo step", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    ui::PanelController c (p);
    automate (p, params::time, 800.0f);     // a stale free time from earlier

    REQUIRE (c.flag (params::sync));
    REQUIRE (juce::roundToInt (valueOf (p, params::note)) == notes::index1_8D);
    const auto before = p.readSettings (0.0).timeMs[0];
    REQUIRE (near (before, 375.0));

    c.setSynced (false);
    CHECK_FALSE (c.flag (params::sync));
    CHECK (near (valueOf (p, params::time), 375.0));                  // 1/8D at 120 BPM
    CHECK (near (p.readSettings (0.0).timeMs[0], before));           // the echo doesn't jump
    CHECK (near (valueOf (p, params::timeRight), 500.0));            // Single: the right time is left alone

    auto& um = p.getUndoManager();
    REQUIRE (um.canUndo());
    um.undo();
    CHECK (c.flag (params::sync));
    CHECK (near (valueOf (p, params::time), 800.0));
    CHECK_FALSE (um.canUndo());

    um.redo();
    CHECK_FALSE (c.flag (params::sync));
    CHECK (near (valueOf (p, params::time), 375.0));

    // Turning it back on only sets Sync.
    c.setSynced (true);
    CHECK (c.flag (params::sync));
    CHECK (near (valueOf (p, params::time), 375.0));
}

TEST_CASE ("Sync: the free time follows the host tempo, or the BPM without one", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("host tempo")
    {
        MulberryProcessor p;
        FixedTempo host (90.0);
        p.setPlayHead (&host);
        p.prepareToPlay (48000.0, 256);
        automate (p, params::bpm, 60.0f);
        processOneBlock (p);

        ui::PanelController c (p);
        c.setSynced (false);
        CHECK (near (valueOf (p, params::time), 500.0));     // 1/8D at 90 BPM
        p.setPlayHead (nullptr);
    }

    SECTION ("BPM fallback")
    {
        MulberryProcessor p;
        automate (p, params::bpm, 100.0f);
        ui::PanelController c (p);
        c.setSynced (false);
        CHECK (near (valueOf (p, params::time), 450.0));     // 1/8D at 100 BPM
    }
}

TEST_CASE ("Sync: a note longer than 4 s turns into its folded time", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    ui::PanelController c (p);
    automate (p, params::bpm, 60.0f);
    automate (p, params::note, 20.0f);                          // 1/1D at 60 BPM: 6 s, folded to 3 s
    p.prepareToPlay (48000.0, 256);
    processOneBlock (p);
    REQUIRE (c.noteText (20).contains ("3.00 s"));
    REQUIRE (c.noteText (20).contains ("folded"));

    c.setSynced (false);
    CHECK (near (valueOf (p, params::time), 3000.0, 0.05));
    CHECK (near (p.readSettings (0.0).timeMs[0], 3000.0, 0.05));
    CHECK (ui::PanelController::freeTimeForNote (0, 999.0) >= maps::minTimeMs);
}

TEST_CASE ("Sync: in Dual the right time follows its own note", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    ui::PanelController c (p);
    automate (p, params::mode, (float) (int) Mode::dual);
    automate (p, params::noteRight, (float) notes::index1_4);
    automate (p, params::timeRight, 900.0f);
    const auto before = p.readSettings (0.0).timeMs;

    c.setSynced (false);
    CHECK (near (valueOf (p, params::time), 375.0));
    CHECK (near (valueOf (p, params::timeRight), 500.0));       // 1/4 at 120 BPM
    const auto after = p.readSettings (0.0).timeMs;
    CHECK (near (after[0], before[0]));
    CHECK (near (after[1], before[1]));

    p.getUndoManager().undo();
    CHECK (c.flag (params::sync));
    CHECK (near (valueOf (p, params::timeRight), 900.0));
}

TEST_CASE ("Sync: Feel keeps its offset when the SYNC key turns Sync off", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("within range, the heads don't move")
    {
        MulberryProcessor p;
        ui::PanelController c (p);
        automate (p, params::feel, -24.0f);                         // -0.8 of a 1/64 note: -25 ms at 120 BPM
        const auto before = p.readSettings (0.0);
        REQUIRE (near (before.plan.feelMs, -25.0));

        c.setSynced (false);
        CHECK (near (valueOf (p, params::feel), -25.0));
        const auto after = p.readSettings (0.0);
        CHECK (near (after.plan.feelMs, before.plan.feelMs));
        CHECK (near (after.timeMs[0] + after.plan.feelMs, before.timeMs[0] + before.plan.feelMs));
    }

    SECTION ("a synced offset over 30 ms clamps")
    {
        MulberryProcessor p;
        ui::PanelController c (p);
        automate (p, params::bpm, 60.0f);
        automate (p, params::feel, 30.0f);                          // a whole 1/64 note: 62.5 ms at 60 BPM
        REQUIRE (near (p.readSettings (0.0).plan.feelMs, 62.5));

        c.setSynced (false);
        CHECK (near (valueOf (p, params::feel), 30.0));
        CHECK (near (p.readSettings (0.0).plan.feelMs, 30.0));
        CHECK (near (ui::PanelController::freeFeelForSynced (-30.0f, 60.0), -30.0));
    }

    SECTION ("one undo step restores Sync, Time and Feel")
    {
        MulberryProcessor p;
        ui::PanelController c (p);
        automate (p, params::time, 800.0f);
        automate (p, params::feel, 12.0f);

        c.setSynced (false);
        CHECK (near (valueOf (p, params::time), 375.0));
        CHECK (near (valueOf (p, params::feel), 12.5));            // 0.4 of 31.25 ms

        auto& um = p.getUndoManager();
        um.undo();
        CHECK (c.flag (params::sync));
        CHECK (near (valueOf (p, params::time), 800.0));
        CHECK (near (valueOf (p, params::feel), 12.0));
        CHECK_FALSE (um.canUndo());
    }
}

TEST_CASE ("Sync: automation, sessions, presets, A/B and undo never write the time", "[sync]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("automation")
    {
        MulberryProcessor p;
        automate (p, params::time, 800.0f);
        automate (p, params::sync, 0.0f);
        CHECK (near (valueOf (p, params::time), 800.0));
        CHECK (near (p.readSettings (0.0).timeMs[0], 800.0));
    }

    SECTION ("a session")
    {
        MulberryProcessor saved;
        automate (saved, params::sync, 0.0f);
        automate (saved, params::time, 640.0f);
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        MulberryProcessor p;
        p.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (near (valueOf (p, params::time), 640.0));
    }

    SECTION ("a preset")
    {
        MulberryProcessor p;
        const auto format = ui::presetFormat();
        int index = -1;
        for (int i = 0; i < (int) format.factory.size(); ++i)
            if (format.factory[(size_t) i].name == "Smear Cloud")
                index = i;
        REQUIRE (index >= 0);

        p.getPresets().load (index);                            // free, 700 ms
        CHECK_FALSE (p.getState().getRawParameterValue (params::sync)->load() >= 0.5f);
        CHECK (near (valueOf (p, params::time), 700.0, 0.05));
    }

    SECTION ("A/B and undo")
    {
        MulberryProcessor p;
        ui::PanelController c (p);
        automate (p, params::time, 800.0f);
        c.getAb().copyActiveToOther();                          // B: synced, free time 800 ms

        automate (p, params::sync, 0.0f);
        automate (p, params::time, 650.0f);
        c.getAb().selectSlot (1);
        CHECK (c.flag (params::sync));
        CHECK (near (valueOf (p, params::time), 800.0));
        c.getAb().selectSlot (0);
        CHECK_FALSE (c.flag (params::sync));
        CHECK (near (valueOf (p, params::time), 650.0));

        auto& um = p.getUndoManager();
        um.undo();                                              // back to B: Sync on
        CHECK (c.flag (params::sync));
        CHECK (near (valueOf (p, params::time), 800.0));
        um.redo();
        CHECK (near (valueOf (p, params::time), 650.0));
    }
}
