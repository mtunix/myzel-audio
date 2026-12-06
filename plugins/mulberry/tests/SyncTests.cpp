/*
    The SYNC key: turning Sync off from the editor keeps the echo time; Sync changed any other way
    (automation, a session, a preset, A/B, undo) leaves the free times as stored.
*/

#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"
#include "ui/PanelController.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>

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

namespace
{
    /** A host transport for Clean's Reverse: 120 BPM from ppq 0.3 unless told otherwise. */
    struct Transport final : juce::AudioPlayHead
    {
        static constexpr double startPpq = 0.3, samplesPerBeat = 24000.0;     // 120 BPM at 48 kHz

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (playing);
            info.setPpqPosition (std::isnan (ppq) ? ppq : startPpq + (double) sample / samplesPerBeat);
            return info;
        }

        bool playing = true;
        double bpm = 120.0, ppq = 0.0;      // ppq NaN: the host reports a broken position
        int sample = 0;
    };

    struct Heard
    {
        int at = 0;             // the loudest sample after the impulse: its reversed echo
        bool finite = true;
    };

    /** Clean at full Reverse, Time 1/4, Sync as given: where an impulse comes back. */
    Heard reversedImpulse (bool sync, Transport& host, bool monoOut = false, int maxBlock = 256, int impulseAt = 20000)
    {
        constexpr int block = 256, total = 96000;
        MulberryProcessor p;
        if (monoOut)
        {
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::mono());
            layout.outputBuses.add (juce::AudioChannelSet::mono());
            REQUIRE (p.setBusesLayout (layout));
        }
        p.setPlayHead (&host);
        automate (p, params::machine, (float) (int) Machine::clean);
        automate (p, params::sync, sync ? 1.0f : 0.0f);
        automate (p, params::note, (float) notes::index1_4);
        automate (p, params::time, 500.0f);
        automate (p, params::feedback, 0.0f);
        automate (p, params::wobble, 0.0f);
        automate (p, params::paramB, 100.0f);
        automate (p, params::mix, 100.0f);
        automate (p, params::wetOnly, 1.0f);
        // A smaller prepared block than the host's makes a mono output run the chain in chunks.
        p.prepareToPlay (48000.0, maxBlock);

        Heard r;
        std::vector<float> out;
        juce::MidiBuffer midi;
        const auto channels = monoOut ? 1 : 2;
        for (host.sample = 0; host.sample < total; host.sample += block)
        {
            juce::AudioBuffer<float> buffer (channels, block);
            buffer.clear();
            if (impulseAt >= host.sample && impulseAt < host.sample + block)
                for (int ch = 0; ch < channels; ++ch)
                    buffer.setSample (ch, impulseAt - host.sample, 1.0f);
            p.processBlock (buffer, midi);
            for (int i = 0; i < block; ++i)
            {
                out.push_back (buffer.getSample (0, i));
                r.finite = r.finite && std::isfinite (out.back());
            }
        }
        p.setPlayHead (nullptr);

        auto at = (size_t) impulseAt + 1;
        for (size_t i = at; i < out.size(); ++i)
            if (std::abs (out[i]) > std::abs (out[at]))
                at = i;
        r.at = (int) at;
        return r;
    }

    // Beat lines at (k - 0.3) beats: 16800, 40800, ... samples; free running, multiples of 24000. The reversed
    // echo of an impulse at x in the window before e arrives at 2 e - x.
    constexpr int onBeat = 2 * 40800 - 20000, freeRunning = 2 * 24000 - 20000;
}

TEST_CASE ("Sync: Clean's Reverse windows sit on the host's beat while it plays", "[sync][reverse]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Transport playing, stopped;
    stopped.playing = false;
    CHECK (std::abs (reversedImpulse (true, playing).at - onBeat) <= 1);
    CHECK (std::abs (reversedImpulse (true, stopped).at - freeRunning) <= 1);    // stopped: no grid
    CHECK (std::abs (reversedImpulse (false, playing).at - freeRunning) <= 1);   // Sync off: no grid
}

TEST_CASE ("Sync: a mono output keeps Reverse's windows on the beat, chunk by chunk", "[sync][reverse]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Transport host;
    // Blocks of 256 run as four chunks of 64: each chunk takes the grid where it starts.
    CHECK (std::abs (reversedImpulse (true, host, true, 64).at - onBeat) <= 1);
}

TEST_CASE ("Sync: a host position or tempo that makes no sense leaves Reverse's windows free running", "[sync][reverse]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Transport broken, racing, absurd;
    broken.ppq = std::numeric_limits<double>::quiet_NaN();
    racing.bpm = 1000.0;                // past the synced notes' 999 BPM: Time 1/4 is 60.06 ms, windows of 2882.9 samples
    absurd.bpm = std::numeric_limits<double>::infinity();

    CHECK (std::abs (reversedImpulse (true, broken).at - freeRunning) <= 1);
    CHECK (std::abs (reversedImpulse (true, racing, false, 256, 21600).at - (2 * 23063 - 21600)) <= 1);
    CHECK (reversedImpulse (true, absurd).finite);
}
