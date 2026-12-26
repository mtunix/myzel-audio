#include "common/testing/Allocations.h"
#include "common/testing/ProcessorHelpers.h"
#include "plugin/PluginProcessor.h"
#include "support/MachineGates.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>

using namespace mulberry;
using namespace mulberry::analysis;

namespace
{
    constexpr double fs = 48000.0;

    size_t at (double seconds) { return (size_t) (seconds * fs); }

    double peak (const Stereo& x, size_t from, size_t to)
    {
        double p = 0.0;
        for (size_t i = from; i < std::min (to, x.size()); ++i)
            p = std::max (p, (double) std::max (std::abs (x.left[i]), std::abs (x.right[i])));
        return p;
    }

    /** Settings that switch to `after` from a sample position on. */
    SettingsAt from (size_t position, const dsp::ChainSettings& before, const dsp::ChainSettings& after)
    {
        return [position, before, after] (size_t pos) { return pos >= position ? after : before; };
    }

    /** A machine at its starting point (the A and B its key sets), wet only. */
    dsp::ChainSettings machine (const MachineInfo& info, float timeMs, float feedback)
    {
        auto s = gates::machineAt (info.machine, timeMs, feedback);
        s.paramA = info.defaultA;
        s.paramB = info.defaultB;
        return s;
    }

    dsp::ChainSettings cleared (dsp::ChainSettings s)
    {
        ++s.clearGeneration;
        return s;
    }
}

TEST_CASE ("Clear: a runaway goes silent within 50 ms without a click, on every machine", "[clear]")
{
    for (const auto& info : machineInfos)
    {
        INFO (info.name);
        // The runaway gate's click, Time and ten seconds.
        const auto s = machine (info, 250.0f, maps::maxFeedback);
        const auto clearAt = at (10.0);
        const auto n = clearAt + at (0.5);

        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, from (clearAt, s, cleared (s)), impulse (n, fs, 0.5f, at (0.01)), n);

        INFO ("runaway " << toDb (peak (out, at (9.0), clearAt)) << " dBFS");
        REQUIRE (peak (out, at (9.0), clearAt) > fromDb (-40.0));
        CHECK (peak (out, clearAt + at (0.05), n) < fromDb (-120.0));

        // The family's click gate, against the runaway's own steady crest.
        const auto jumpDb = clickCrestDb (out.left, (std::int64_t) at (9.0), (std::int64_t) (clearAt + at (0.05)));
        REQUIRE (sounds (out.left, at (9.0), clearAt));
        const auto steadyDb = clickCrestDb (out.left, (std::int64_t) at (9.0), (std::int64_t) clearAt);
        INFO ("3rd-difference crest " << jumpDb << " dB through Clear, " << steadyDb << " dB steady");
        CHECK (jumpDb <= std::max (-60.0, steadyDb + 3.0));
    }
}

TEST_CASE ("Clear: under a held tone the echoes fade out and back in without a click, on every machine", "[clear]")
{
    for (const auto& info : machineInfos)
    {
        INFO (info.name);
        const auto s = machine (info, 300.0f, 0.5f);
        const auto in = sine (330.0, fs, 5.0, 0.25);
        const auto clearAt = at (2.0);

        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, from (clearAt, s, cleared (s)), in, in.size());

        dsp::EchoChain steadyChain;
        steadyChain.prepare (fs, 256);
        const auto steady = render (steadyChain, s, in, in.size());

        const auto jumpDb = clickCrestDb (out.left, (std::int64_t) at (1.0));
        REQUIRE (sounds (steady.left, at (1.0)));
        const auto steadyDb = clickCrestDb (steady.left, (std::int64_t) at (1.0));
        INFO ("3rd-difference crest " << jumpDb << " dB through Clear, " << steadyDb << " dB steady");
        CHECK (jumpDb <= std::max (-60.0, steadyDb + 3.0));

        // Empty until the input that came after the Clear returns one Time later; then the echoes are back.
        CHECK (peak (out, clearAt + at (0.05), clearAt + at (0.3)) < fromDb (-120.0));
        CHECK (rms (out.left, at (3.0), at (4.0)) > 0.5 * rms (steady.left, at (3.0), at (4.0)));
    }
}

TEST_CASE ("Clear: the dry signal passes untouched", "[clear]")
{
    auto s = gates::machineAt (Machine::reel, 300.0f, 0.9f);
    s.wetOnly = false;
    s.mix = 0.35f;      // pedal law: the dry stays at full level
    const auto in = sine (220.0, fs, 4.0, 0.25);
    const auto clearAt = at (2.0);

    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, from (clearAt, s, cleared (s)), in, in.size());

    // Echoes before the Clear, the dry alone after it, then the echoes of what followed.
    const auto wetPeak = [&] (size_t a, size_t b)
    {
        double p = 0.0;
        for (size_t i = a; i < b; ++i)
            p = std::max (p, (double) std::abs (out.left[i] - in.left[i]));
        return p;
    };
    CHECK (wetPeak (at (1.5), clearAt) > fromDb (-30.0));
    CHECK (wetPeak (clearAt + at (0.05), clearAt + at (0.3)) < fromDb (-120.0));
    CHECK (wetPeak (at (2.5), at (3.5)) > fromDb (-30.0));
}

TEST_CASE ("Clear: silences the held loop, and Hold stays on", "[clear]")
{
    auto s = gates::machineAt (Machine::reel, 300.0f, 0.6f);
    auto held = s;
    held.hold = true;
    const auto clearAt = at (2.0), releaseAt = at (3.0), n = at (4.0);

    // A burst, held at 0.5 s; a tone from 2.2 s on, which Hold keeps out of the loop until released.
    auto in = toneBurst (440.0, fs, 0.25, 0.25, n);
    const auto tone = sine (330.0, fs, 4.0 - 2.2, 0.25);
    std::copy (tone.left.begin(), tone.left.end(), in.left.begin() + (long) at (2.2));
    std::copy (tone.right.begin(), tone.right.end(), in.right.begin() + (long) at (2.2));

    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, [&] (size_t pos)
    {
        if (pos >= releaseAt) return cleared (s);
        if (pos >= clearAt)   return cleared (held);
        return pos >= at (0.5) ? held : s;
    }, in, n);

    CHECK (rms (out.left, at (1.5), clearAt) > fromDb (-40.0));
    CHECK (peak (out, clearAt + at (0.05), releaseAt) < fromDb (-120.0));
    CHECK (rms (out.left, releaseAt + at (0.4), n) > fromDb (-30.0));
}

TEST_CASE ("Clear: silences a slot ringing out, and the live one", "[clear]")
{
    const auto reel = gates::machineAt (Machine::reel, 300.0f, maps::maxFeedback);
    auto clean = reel;
    clean.machine = Machine::clean;
    const auto changeAt = at (5.0), clearAt = at (6.0), n = at (6.5);

    // A runaway on Reel rings out (Trails) under Clean, which echoes a second click.
    auto in = impulse (n, fs, 0.5f);
    in.left[changeAt + at (0.1)] = in.right[changeAt + at (0.1)] = 0.5f;

    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, [&] (size_t pos)
    {
        if (pos >= clearAt) return cleared (clean);
        return pos >= changeAt ? clean : reel;
    }, in, n);

    CHECK (peak (out, at (5.5), clearAt) > fromDb (-40.0));
    CHECK (peak (out, clearAt + at (0.05), n) < fromDb (-120.0));
    CHECK (chain.getBusySlotCount() == 0);
}

TEST_CASE ("Clear: the audio thread never allocates", "[clear]")
{
    dsp::EchoChain chain;
    chain.prepare (fs, 512);
    auto s = gates::machineAt (Machine::loop, 300.0f, maps::maxFeedback);
    s.hold = true;
    std::vector<float> left (512), right (512);
    dsp::ChainMeters meters;
    left[0] = right[0] = 0.5f;
    chain.process (left.data(), right.data(), 512, s, meters);

    myzel::testing::CountAllocations allocations;
    for (int block = 0; block < 200; ++block)
    {
        if (block % 20 == 0)
            ++s.clearGeneration;
        chain.process (left.data(), right.data(), 512, s, meters);
    }
    allocations.stop();
    CHECK (allocations.count() == 0);
}

TEST_CASE ("Clear: every press counts, however short, and a session never loads it on", "[clear][processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    auto* clear = p.getState().getParameter (params::clear);
    REQUIRE (clear != nullptr);
    CHECK (clear->isAutomatable());
    CHECK (clear->getValue() == 0.0f);
    CHECK (p.clearPresses() == 0);

    // A press and release before any block plays still counts; holding it on counts once.
    clear->setValueNotifyingHost (1.0f);
    clear->setValueNotifyingHost (0.0f);
    CHECK (p.clearPresses() == 1);
    clear->setValueNotifyingHost (1.0f);
    clear->setValueNotifyingHost (1.0f);
    CHECK (p.clearPresses() == 2);
    CHECK (p.readSettings (120.0).clearGeneration == 2);

    // Saved while held: off in the session, still held here.
    const auto saved = myzel::testing::stateOf (p);
    CHECK ((float) myzel::testing::treeOf (saved).getChildWithProperty ("id", params::clear)["value"] == 0.0f);
    CHECK (clear->getValue() == 1.0f);
    CHECK (p.clearPresses() == 2);

    // A session that holds it on (they did once) loads off, without a press, here and in a fresh instance.
    auto held = myzel::testing::treeOf (saved);
    held.getChildWithProperty ("id", params::clear).setProperty ("value", 1.0, nullptr);
    const auto state = myzel::testing::save (held);
    clear->setValueNotifyingHost (0.0f);
    p.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (clear->getValue() == 0.0f);
    CHECK (p.clearPresses() == 2);

    MulberryProcessor fresh;
    fresh.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (fresh.getState().getParameter (params::clear)->getValue() == 0.0f);
    CHECK (fresh.clearPresses() == 0);
    CHECK (myzel::testing::stateOf (fresh) == saved);

    // Not an undo step, and not part of a preset or an A/B slot.
    clear->beginChangeGesture();
    clear->setValueNotifyingHost (1.0f);
    clear->setValueNotifyingHost (0.0f);
    clear->endChangeGesture();
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK_FALSE (params::soundParameterIds().contains (params::clear));
}

TEST_CASE ("Clear: a press through the processor empties the echoes", "[clear][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    p.setPlayConfigDetails (2, 2, fs, 512);
    p.prepareToPlay (fs, 512);
    for (const auto& [id, value] : { std::pair { params::wetOnly, 1.0f }, std::pair { params::sync, 0.0f },
                                     std::pair { params::time, 100.0f }, std::pair { params::feedback, 120.0f } })
    {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    const auto run = [&] (int blocks)
    {
        float loudest = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
            loudest = std::max (loudest, buffer.getMagnitude (0, 512));
        }
        return loudest;
    };

    buffer.clear();
    buffer.setSample (0, 0, 0.5f);
    buffer.setSample (1, 0, 0.5f);
    p.processBlock (buffer, midi);
    CHECK (run (200) > 0.01f);

    auto* clear = p.getState().getParameter (params::clear);
    clear->setValueNotifyingHost (1.0f);
    clear->setValueNotifyingHost (0.0f);
    run (5);    // 53 ms: the fade and the flush
    CHECK (run (100) == 0.0f);
}

TEST_CASE ("Clear: what the flush costs the block it lands in", "[clear][.perf]")
{
    for (const auto rate : { 48000.0, 96000.0, 192000.0 })
    {
        dsp::EchoChain chain;
        chain.prepare (rate, 256);
        auto s = gates::machineAt (Machine::clean, 300.0f, maps::maxFeedback);
        std::vector<float> left (256), right (256);
        dsp::ChainMeters meters;
        left[0] = right[0] = 0.5f;

        // Both slots busy (a ring-out under the live machine), as a Clear's worst case.
        const auto blocks = [&] (int count, const dsp::ChainSettings& settings)
        {
            double worst = 0.0;
            for (int b = 0; b < count; ++b)
            {
                const auto start = std::chrono::steady_clock::now();
                chain.process (left.data(), right.data(), 256, settings, meters);
                worst = std::max (worst, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
                std::fill (left.begin(), left.end(), 0.0f);
                std::fill (right.begin(), right.end(), 0.0f);
            }
            return worst;
        };
        blocks ((int) (rate / 256.0), s);
        auto reel = s;
        reel.machine = Machine::reel;
        const auto steady = blocks ((int) (rate / 256.0), reel);
        const auto flush = blocks ((int) (0.1 * rate / 256.0), cleared (reel));
        WARN (rate / 1000.0 << " kHz: worst block " << steady << " ms steady, " << flush << " ms with the flush ("
                            << 256.0 / rate * 1000.0 << " ms of audio per block)");
    }
}
