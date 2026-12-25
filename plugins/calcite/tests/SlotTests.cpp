// Three reference slots: each plays its own Tap, every slot is read and matched whatever is heard, the
// crossfade between any two, a Trim per slot (PLAN.md, Calcite Switch; issue #63).

#include "support/Rig.h"

#include "common/testing/Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>

using namespace calcite;
using namespace calcite::testing;
using Catch::Matchers::WithinAbs;
using Set = juce::AudioChannelSet;
using myzel::testing::gates::clickCrestDb;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;
    constexpr int slots = 3;

    /** Three Taps, one per slot, and a Switch on the master, each with its own playhead. */
    struct Rig
    {
        Rig()
        {
            REQUIRE (sw.setBusesLayout (layout (Set::stereo(), Set::stereo())));
            sw.setPlayHead (&switchHead);
            for (int k = 0; k < slots; ++k)
            {
                taps[(size_t) k].setPlayHead (&tapHeads[(size_t) k]);
                taps[(size_t) k].prepareToPlay (rate, block);
            }
            sw.prepareToPlay (rate, block);
            for (int k = 0; k < slots; ++k)
                sw.setReferenceId (k, taps[(size_t) k].getLinkId());
            sw.refreshLink();
            setParam (sw.getState(), params::match, 0.0f);
        }

        /** Each Tap plays `source (k, pos)`, then Switch runs the mix in place. */
        void run (std::int64_t pos, juce::AudioBuffer<float>& mix, const std::function<juce::AudioBuffer<float> (int, std::int64_t)>& source)
        {
            for (int k = 0; k < slots; ++k)
            {
                auto in = source (k, pos);
                processAt (taps[(size_t) k], tapHeads[(size_t) k], in, pos);
            }
            processAt (sw, switchHead, mix, pos);
        }

        void listen (int choice)
        {
            if (choice > 0)
                setParam (sw.getState(), params::reference, (float) (choice - 1));
            setParam (sw.getState(), params::listen, choice > 0 ? 1.0f : 0.0f);
        }

        std::array<TapProcessor, slots> taps;
        std::array<TestPlayHead, slots> tapHeads;
        SwitchProcessor sw;
        TestPlayHead switchHead;
    };

    juce::AudioBuffer<float> slotSource (int k, std::int64_t pos)
    {
        return sourceBlock (2, pos + (std::int64_t) (k + 1) * 10'000'000, block);
    }

    juce::AudioBuffer<float> sine (double hz, float amplitude, std::int64_t position)
    {
        juce::AudioBuffer<float> b (2, block);
        for (int i = 0; i < block; ++i)
        {
            const auto v = amplitude * (float) std::sin (2.0 * std::numbers::pi * hz * (double) (position + i) / rate);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }

    juce::AudioBuffer<float> scaledNoise (unsigned seed, float gain)
    {
        auto b = noise (2, block, seed);
        b.applyGain (gain);
        return b;
    }
}

TEST_CASE ("Slots: each slot plays its own Tap bit for bit, Match off and Trim 0", "[slots][fidelity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;

    std::int64_t pos = 0;
    for (const auto choice : { 1, 2, 3, 1, 3, 2 })
    {
        INFO ("Ref " << choice);
        rig.listen (choice);

        // Past the crossfade (20 ms) every block is the chosen Tap's input exactly.
        for (const auto end = pos + (std::int64_t) (0.2 * rate); pos < end; pos += block)
        {
            auto mix = noise (2, block, (unsigned) pos);
            rig.run (pos, mix, slotSource);
            if (pos >= end - (std::int64_t) (0.1 * rate))
                CHECK (identical (mix, slotSource (choice - 1, pos)));
        }
    }
}

TEST_CASE ("Slots: on Mix the output is the input bit for bit, with every slot read and trimmed", "[slots][identity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    setParam (rig.sw.getState(), params::match, 1.0f);
    for (int k = 0; k < slots; ++k)
        setParam (rig.sw.getState(), params::trims[k], -3.0f + 2.5f * (float) k);
    setParam (rig.sw.getState(), params::reference, 1.0f);

    for (std::int64_t pos = 0; pos < (std::int64_t) (2.0 * rate); pos += block)
    {
        auto mix = noise (2, block, (unsigned) pos + 7u);
        const auto in = mix;
        rig.run (pos, mix, slotSource);
        REQUIRE (identical (mix, in));
    }
}

TEST_CASE ("Clicks: a switch between any two slots, and one mid-fade, without a step above -60 dB", "[slots][clicks][gates]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    setParam (rig.sw.getState(), params::match, 1.0f);

    struct Event { double at; const char* what; int choice; };
    const std::vector<Event> events {
        { 3.0, "Mix to Ref 1", 1 },
        { 4.0, "Ref 1 to Ref 2", 2 },
        { 5.0, "Ref 2 to Ref 3", 3 },
        { 6.0, "Ref 3 to Ref 1", 1 },
        { 7.0, "Ref 1 to Ref 2 …", 2 },
        { 7.005, "… and to Ref 3 mid-fade", 3 },
        { 8.0, "Ref 3 to Mix", 0 },
    };

    const double tones[slots] { 85.0, 110.0, 70.0 };
    const float levels[slots] { 0.3f, 0.4f, 0.2f };
    const auto source = [&] (int k, std::int64_t pos) { return sine (tones[k], levels[k], pos); };

    std::vector<float> out;
    size_t next = 0;
    for (std::int64_t pos = 0; pos < (std::int64_t) (9.0 * rate); pos += block)
    {
        while (next < events.size() && pos >= (std::int64_t) (events[next].at * rate))
            rig.listen (events[next++].choice);

        auto mix = sine (60.0, 0.5f, pos);
        rig.run (pos, mix, source);
        for (int i = 0; i < block; ++i)
            out.push_back (mix.getSample (0, i));
    }

    for (const auto& e : events)
    {
        const auto at = (int) (e.at * rate);
        const auto crest = clickCrestDb (out, at - (int) (0.05 * rate), at + (int) (0.3 * rate));
        INFO (e.what << ": " << crest << " dB");
        CHECK (crest < -60.0);
    }
}

TEST_CASE ("Slots: every slot's match is ready when it is chosen", "[slots][match]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    setParam (rig.sw.getState(), params::match, 1.0f);

    // Noise at three levels against a mix at a fourth: each slot's match is its own difference.
    const float gains[slots] { 0.5f, 0.1f, 0.25f };
    const auto source = [&] (int k, std::int64_t pos) { return scaledNoise ((unsigned) (pos * 3 + k), gains[k]); };

    std::int64_t pos = 0;
    const auto play = [&] (double seconds)
    {
        for (const auto end = pos + (std::int64_t) (seconds * rate); pos < end; pos += block)
        {
            auto mix = scaledNoise ((unsigned) pos + 99u, 0.2f);
            rig.run (pos, mix, source);
        }
    };

    rig.listen (1);
    play (10.0);

    const auto& r = rig.sw.getReadouts();
    const auto mixLufs = r.mixLufs.load();
    for (int k = 0; k < slots; ++k)
    {
        INFO ("Ref " << (k + 1));
        const auto& ref = r.references[(size_t) k];
        const auto expected = 20.0f * std::log10 (0.2f / gains[k]);
        CHECK_THAT (mixLufs - ref.lufs.load(), WithinAbs (expected, 0.1));
        CHECK_THAT (ref.matchDb.load(), WithinAbs (mixLufs - ref.lufs.load(), 0.05));
    }

    // Ref 2 was never heard, yet its match holds from its first block, not gliding in from 0 dB.
    const auto ready = r.references[1].matchDb.load();
    rig.listen (2);
    play (0.05);
    CHECK_THAT (r.references[1].matchDb.load(), WithinAbs (ready, 0.05));
}

TEST_CASE ("Slots: a new Tap in a heard slot plays without a match until it is measured, and the figure is a dash till then", "[slots][match][newtap]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    struct Case { const char* name; float before, after; };
    for (const auto& c : { Case { "quiet to loud", 0.1f, 0.8f }, Case { "loud to quiet", 0.8f, 0.1f } })
    {
        INFO (c.name);
        Rig rig;
        setParam (rig.sw.getState(), params::match, 1.0f);
        const float gains[slots] { c.before, c.after, 0.2f };
        const auto source = [&] (int k, std::int64_t pos) { return scaledNoise ((unsigned) (pos * 3 + k), gains[k]); };
        const auto& figure = rig.sw.getReadouts().references[0].matchDb;

        std::int64_t pos = 0;
        std::vector<float> levels;
        const auto play = [&] (double seconds)
        {
            for (const auto end = pos + (std::int64_t) (seconds * rate); pos < end; pos += block)
            {
                auto mix = scaledNoise ((unsigned) pos + 99u, 0.2f);
                rig.run (pos, mix, source);
                levels.push_back (juce::Decibels::gainToDecibels (mix.getRMSLevel (0, 0, block)));
            }
        };

        CHECK (std::isnan (figure.load()));
        rig.listen (1);
        play (8.0);
        CHECK_THAT (figure.load(), WithinAbs (std::clamp (20.0f * std::log10 (0.2f / c.before), -24.0f, 6.0f), 0.2));

        rig.sw.setReferenceId (0, rig.taps[1].getLinkId());
        rig.sw.refreshLink();
        play (0.05);
        CHECK (std::isnan (figure.load()));

        // Past the source fade and before the first reading (400 ms): the new Tap at its own level.
        levels.clear();
        play (0.2);
        CHECK (std::isnan (figure.load()));
        const auto own = juce::Decibels::gainToDecibels (c.after / std::sqrt (3.0f));
        for (const auto level : levels)
            REQUIRE_THAT (level, WithinAbs (own, 1.5));

        // Then the match glides in from 0 dB, never past its target.
        levels.clear();
        const auto target = std::clamp (20.0f * std::log10 (0.2f / c.after), -24.0f, 6.0f);
        play (4.0);
        CHECK_THAT (figure.load(), WithinAbs (target, 0.2));
        for (const auto level : levels)
            REQUIRE ((level > own + std::min (0.0f, target) - 1.5f && level < own + std::max (0.0f, target) + 1.5f));

        // A pause of the same Tap keeps its match (the first second lets the blocks across the edge in).
        const auto pause = [&] (double seconds)
        {
            for (const auto end = pos + (std::int64_t) (seconds * rate); pos < end; pos += block)
            {
                juce::AudioBuffer<float> mix (2, block);
                mix.clear();
                rig.run (pos, mix, [] (int, std::int64_t) { juce::AudioBuffer<float> b (2, block); b.clear(); return b; });
            }
        };
        pause (1.0);
        CHECK_THAT (figure.load(), WithinAbs (target, 0.5));
        pause (3.0);
        CHECK_THAT (figure.load(), WithinAbs (target, 0.5));

        // Emptied, the slot has none.
        rig.sw.setReferenceId (0, {});
        rig.sw.refreshLink();
        play (0.1);
        CHECK (std::isnan (figure.load()));
    }
}

TEST_CASE ("Slots: a new Tap or an emptied slot that is not heard drops the old match at once", "[slots][match][newtap]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    auto play = [&, pos = std::int64_t { 0 }] (double seconds) mutable
    {
        for (const auto end = pos + (std::int64_t) (seconds * rate); pos < end; pos += block)
        {
            auto mix = scaledNoise ((unsigned) pos + 99u, 0.2f);
            rig.run (pos, mix, [&] (int k, std::int64_t p) { return scaledNoise ((unsigned) (p * 3 + k), k == 0 ? 0.1f : 0.8f); });
        }
    };
    const auto& readouts = rig.sw.getReadouts();
    play (3.0);
    REQUIRE (std::isfinite (readouts.references[0].matchDb.load()));

    rig.sw.setReferenceId (0, rig.taps[1].getLinkId());   // … which empties slot 1
    rig.sw.refreshLink();
    play (0.05);
    CHECK (std::isnan (readouts.references[0].matchDb.load()));
    CHECK (std::isnan (readouts.references[1].matchDb.load()));
    CHECK (std::isfinite (readouts.references[2].matchDb.load()));

    play (3.0);
    CHECK_THAT (readouts.references[0].matchDb.load(), WithinAbs (20.0 * std::log10 (0.2 / 0.8), 0.2));
    CHECK (std::isnan (readouts.references[1].matchDb.load()));
}

TEST_CASE ("Clicks: a heard slot's Tap changed with Match on, 12 dB apart, without a step above -60 dB", "[slots][clicks][gates][newtap]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    setParam (rig.sw.getState(), params::match, 1.0f);
    rig.listen (1);

    std::vector<float> out;
    for (std::int64_t pos = 0; pos < (std::int64_t) (12.0 * rate); pos += block)
    {
        // At 4 s to the loud Tap, at 8 s back to the quiet one.
        if (pos / block == (std::int64_t) (4.0 * rate) / block || pos / block == (std::int64_t) (8.0 * rate) / block)
        {
            rig.sw.setReferenceId (0, rig.taps[pos < (std::int64_t) (6.0 * rate) ? 1 : 0].getLinkId());
            rig.sw.refreshLink();
        }
        auto mix = sine (60.0, 0.3f, pos);
        rig.run (pos, mix, [] (int k, std::int64_t p) { return sine (k == 0 ? 85.0 : 110.0, k == 0 ? 0.15f : 0.6f, p); });
        for (int i = 0; i < block; ++i)
            out.push_back (mix.getSample (0, i));
    }

    for (const auto at : { 4.0, 8.0 })
    {
        const auto swap = clickCrestDb (out, (int) ((at - 0.05) * rate), (int) ((at + 0.3) * rate));
        const auto reading = clickCrestDb (out, (int) ((at + 0.3) * rate), (int) ((at + 2.0) * rate));
        INFO ("at " << at << " s: the swap " << swap << " dB, the first reading " << reading << " dB");
        CHECK (swap < -60.0);
        CHECK (reading < -60.0);
    }
}

TEST_CASE ("Slots: each Trim acts on its own slot", "[slots][trim]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Rig rig;
    setParam (rig.sw.getState(), params::trims[1], -6.0f);

    std::int64_t pos = 0;
    for (const auto choice : { 1, 2, 3 })
    {
        INFO ("Ref " << choice);
        rig.listen (choice);
        const auto gain = choice == 2 ? std::pow (10.0f, -6.0f / 20.0f) : 1.0f;

        for (const auto end = pos + (std::int64_t) (0.2 * rate); pos < end; pos += block)
        {
            auto mix = noise (2, block, (unsigned) pos);
            rig.run (pos, mix, slotSource);
            if (pos < end - (std::int64_t) (0.1 * rate))
                continue;

            auto expected = slotSource (choice - 1, pos);
            if (choice == 2)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < block; ++i)
                        REQUIRE_THAT (mix.getSample (ch, i), WithinAbs (expected.getSample (ch, i) * gain, 1.0e-6));
            }
            else
            {
                REQUIRE (identical (mix, expected));
            }
        }
    }
}

TEST_CASE ("Slots: sixteen, one per Tap the segment holds, the last as faithful as the first", "[slots][fidelity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::array<TapProcessor, SwitchProcessor::numReferences> taps;
    std::array<TestPlayHead, SwitchProcessor::numReferences> heads;
    SwitchProcessor sw;
    TestPlayHead switchHead;
    REQUIRE (sw.setBusesLayout (layout (Set::stereo(), Set::stereo())));
    sw.setPlayHead (&switchHead);
    for (int k = 0; k < SwitchProcessor::numReferences; ++k)
    {
        taps[(size_t) k].setPlayHead (&heads[(size_t) k]);
        taps[(size_t) k].prepareToPlay (rate, block);
    }
    sw.prepareToPlay (rate, block);
    sw.refreshLink();
    CHECK (sw.getShownReferences() == SwitchProcessor::numReferences);

    const auto last = SwitchProcessor::numReferences - 1;
    const auto lastTap = std::find_if (taps.begin(), taps.end(), [&] (auto& t) { return t.getLinkId() == sw.getReferenceId (last); });
    REQUIRE (lastTap != taps.end());
    const auto source = (int) (lastTap - taps.begin());

    setParam (sw.getState(), params::match, 0.0f);
    setParam (sw.getState(), params::reference, (float) last);
    setParam (sw.getState(), params::listen, 1.0f);
    for (std::int64_t pos = 0; pos < (std::int64_t) (0.2 * rate); pos += block)
    {
        for (int k = 0; k < SwitchProcessor::numReferences; ++k)
        {
            auto in = slotSource (k, pos);
            processAt (taps[(size_t) k], heads[(size_t) k], in, pos);
        }
        auto mix = noise (2, block, (unsigned) pos);
        processAt (sw, switchHead, mix, pos);
        if (pos >= (std::int64_t) (0.1 * rate))
            REQUIRE (identical (mix, slotSource (source, pos)));
    }
}
