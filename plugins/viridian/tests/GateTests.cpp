// PLAN.md's quality gates through the real chain: the rows of tests/support/GateRows.h on the
// grids ctest runs, split by card, base and rate so ctest runs them side by side.
// ViridianMeasure prints the full grids; tools/measure/compare.py checks the curves against ngspice.

#include "support/GateRows.h"

#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <initializer_list>
#include <string>

using namespace viridian;
using namespace viridian::gates;
using myzel::testing::gates::checkRows;

TEST_CASE ("Gates: display = audio through the chain, and the networks' H(s), at every rate", "[gates][curves]")
{
    REQUIRE (sampleCurveSettings().size() == 18);
    checkRows (curveRows (true, 1));
}

TEST_CASE ("Gates: flat is the circuit's flat (Settled 12), at every rate", "[gates][flat]")
{
    checkRows (flatRows());
}

TEST_CASE ("Gates: Drive changes the colour, not the level; Drive and Output jump without a click", "[gates][drive][automation]")
{
    // Drive -12 <-> +24 dB every 50 ms, the amps linear (-40 dBFS): the chain divides by the Drive
    // that went in a model latency earlier, so the level holds while Drive glides. Output's
    // two-stage glide has no corner where it starts or stops.
    checkRows (driveRows (true));
}

TEST_CASE ("Gates: every knob sweeps through the chain without a click", "[gates][automation]")
{
    for (const bool alt : { false, true })
    {
        checkRows (sweepRows (alt, 44100.0, { std::begin (consoleSweptKnobs), std::end (consoleSweptKnobs) }));
        // The filters and band frequencies at 48 kHz (the map's band edge at 20 kHz) and 192 kHz (a map of degree 2).
        for (const auto fs : { 48000.0, 192000.0 })
            checkRows (sweepRows (alt, fs, { Control::hpfFreq, Control::lowFreq, Control::lmFreq, Control::hmFreq, Control::highFreq, Control::lpfFreq }));
    }
}

TEST_CASE ("Gates: every knob jumps across its travel without a click", "[gates][automation]")
{
    // A host jumps a knob in one block: the pots glide (Network) instead of the coefficients
    // stepping. From and to each end of the travel and the middle (travelPoints()).
    for (const auto fs : { 44100.0, 48000.0 })
        for (const bool alt : { false, true })
            checkRows (knobJumpRows (alt, fs));
}

TEST_CASE ("Gates: Alt crossfades the cards without a click, both ways", "[gates][automation]")
{
    // The fading card keeps its own pots: the current ones follow the other card's laws.
    checkRows (altRows());
}

TEST_CASE ("Gates: the shape keys, the filters, EQ In, Stereo and model changes do not click", "[gates][automation]")
{
    checkRows (switchRows (false));
    checkRows (switchRows (true));
}

TEST_CASE ("Gates: Tolerance 0 keeps L and R bit-identical; Noise 0 keeps silence silent", "[gates][identity]")
{
    checkRows (identityRows());
}

namespace
{
    void groupSweeps (bool alt, int base)
    {
        for (const auto fs : rates)
            checkRows (groupSweepRows (alt, base, fs));
    }

    void groupJumps (bool alt, int base)
    {
        for (const auto fs : rates)
            checkRows (groupJumpRows (alt, base, fs));
    }
} // namespace

// One test case per card and base (consoleBases()), the random jumps (200 pairs, seeds 0) also per rate.
#define VIRIDIAN_RANDOM_JUMP_TEST(card, alt, base, baseName, rate, rateName)                                                                 \
    TEST_CASE ("Gates: every knob jumped at once between random settings, " card ", " baseName ", " rateName, "[gates][automation][groups]") \
    {                                                                                                                                        \
        checkRows ({ randomJumpRow (alt, base, rate, 200, 1, 0) });                                                                          \
    }

#define VIRIDIAN_GROUP_TESTS(card, alt, base, baseName)                                                                 \
    TEST_CASE ("Gates: knobs moved together sweep without a click, " card ", " baseName, "[gates][automation][groups]") \
    {                                                                                                                   \
        groupSweeps (alt, base);                                                                                        \
    }                                                                                                                   \
    TEST_CASE ("Gates: knobs jumped together without a click, " card ", " baseName, "[gates][automation][groups]")      \
    {                                                                                                                   \
        groupJumps (alt, base);                                                                                         \
    }                                                                                                                   \
    VIRIDIAN_RANDOM_JUMP_TEST (card, alt, base, baseName, 44100.0, "44.1 kHz")                                          \
    VIRIDIAN_RANDOM_JUMP_TEST (card, alt, base, baseName, 48000.0, "48 kHz")                                            \
    VIRIDIAN_RANDOM_JUMP_TEST (card, alt, base, baseName, 96000.0, "96 kHz")                                            \
    VIRIDIAN_RANDOM_JUMP_TEST (card, alt, base, baseName, 192000.0, "192 kHz")

VIRIDIAN_GROUP_TESTS ("early card", false, 0, "LF shelf, HF bell, both filters in")
VIRIDIAN_GROUP_TESTS ("early card", false, 1, "LF bell, HF shelf, both filters in")
VIRIDIAN_GROUP_TESTS ("early card", false, 2, "LF shelf, HF shelf, high-pass in, low-pass Off")
VIRIDIAN_GROUP_TESTS ("early card", false, 3, "LF bell, HF bell, both filters Off")
VIRIDIAN_GROUP_TESTS ("later card", true, 0, "LF shelf, HF bell, both filters in")
VIRIDIAN_GROUP_TESTS ("later card", true, 1, "LF bell, HF shelf, both filters in")
VIRIDIAN_GROUP_TESTS ("later card", true, 2, "LF shelf, HF shelf, high-pass in, low-pass Off")
VIRIDIAN_GROUP_TESTS ("later card", true, 3, "LF bell, HF bell, both filters Off")
VIRIDIAN_GROUP_TESTS ("early card", false, 4, "LF bell, HF shelf, high-pass Off, low-pass in")
VIRIDIAN_GROUP_TESTS ("later card", true, 4, "LF bell, HF shelf, high-pass Off, low-pass in")

// PLAN.md Provisional 7: a preset change or an A/B switch moves every parameter at once. A whole
// setting's change moves the tone's level by tens of dB, so its clicks are read against the tone's
// level around them (worstPhaseLocalCrestDb()). 200 preset changes and 100 toggled pairs, seeds 0.
#define VIRIDIAN_PRESET_TESTS(card, alt, rate, rateName)                                                                                     \
    TEST_CASE ("Gates: every parameter jumped at once as a preset change does, from the " card ", " rateName, "[gates][automation][groups]") \
    {                                                                                                                                        \
        checkRows (presetJumpRows (alt, rate, 200, 1, 0));                                                                                   \
    }                                                                                                                                        \
    TEST_CASE ("Gates: A/B toggled between whole settings, from the " card ", " rateName, "[gates][automation][groups]")                     \
    {                                                                                                                                        \
        checkRows (toggleRows (alt, rate, 100, 1, 0));                                                                                       \
    }

VIRIDIAN_PRESET_TESTS ("early card", false, 44100.0, "44.1 kHz")
VIRIDIAN_PRESET_TESTS ("early card", false, 48000.0, "48 kHz")
VIRIDIAN_PRESET_TESTS ("early card", false, 96000.0, "96 kHz")
VIRIDIAN_PRESET_TESTS ("early card", false, 192000.0, "192 kHz")
VIRIDIAN_PRESET_TESTS ("later card", true, 44100.0, "44.1 kHz")
VIRIDIAN_PRESET_TESTS ("later card", true, 48000.0, "48 kHz")
VIRIDIAN_PRESET_TESTS ("later card", true, 96000.0, "96 kHz")
VIRIDIAN_PRESET_TESTS ("later card", true, 192000.0, "192 kHz")

TEST_CASE ("Gates: the bases are the ones the group tests name", "[gates][groups]")
{
    for (const bool alt : { false, true })
    {
        const auto bases = consoleBases (alt);
        REQUIRE (bases.size() == 5);
        CHECK (bases[0].name == "LF shelf, HF bell, both filters in");
        CHECK (bases[1].name == "LF bell, HF shelf, both filters in");
        CHECK (bases[2].name == "LF shelf, HF shelf, high-pass in, low-pass Off");
        CHECK (bases[3].name == "LF bell, HF bell, both filters Off");
        CHECK (bases[4].name == "LF bell, HF shelf, high-pass Off, low-pass in");
    }
}

namespace
{
    /**
        The aliasing gate's ctest subset (PLAN.md Settled 16, Provisional 4, 6 and 11; the full grid
        is ViridianMeasure's): per card and tone, Init, every band at work and three settings among
        the worst over the full grid (ViridianMeasure aliasing, 2026-11-14), at every Drive
        -12 ... +24 dB in 3 dB steps; on the later card at 7 kHz also the HF bell at full boost near
        the top of its travel (Provisional 4's case), and at 15 kHz the random setting that reads
        worst against the output's tone (Provisional 11).
    */
    void aliasingGate (bool alt, double tone, std::initializer_list<const char*> worst)
    {
        std::vector<NamedSettings> settings { { "Init", consoleFlat (alt) }, { "every band at work", consoleWorking (alt) } };
        std::vector<std::string> names (worst.begin(), worst.end());
        if (alt && myzel::dsp::isExactly (tone, 7000.0))
            names.push_back ("HF boosted, bell, freq 90 %");
        auto all = boostedSettings (alt);
        for (auto& c : cutSettings (alt))
            all.push_back (std::move (c));
        for (const auto& name : names)
        {
            const auto it = std::find_if (all.begin(), all.end(), [&] (const NamedSettings& n) { return n.name == name; });
            REQUIRE (it != all.end());
            settings.push_back (*it);
        }
        std::vector<AliasCase> cases;
        for (const auto& [name, s] : settings)
            for (float drive = -12.0f; drive <= 24.0f; drive += 3.0f)
                cases.push_back ({ name, s, drive, tone });
        checkRows (aliasRows (cases, 1));
    }

    /** The tone scan (aliasToneScan()) on one card at one Drive, tones from `from` to `to`. */
    void toneScanGate (bool alt, float drive, int from, int to)
    {
        std::vector<AliasCase> cases;
        for (const auto& c : aliasToneScan())
            if (c.settings.alt == alt && myzel::dsp::isExactly (c.driveDb, drive) && c.toneHz >= from && c.toneHz <= to)
                cases.push_back (c);
        REQUIRE (cases.size() >= 65);
        checkRows (aliasRows (cases, 1));
    }
} // namespace

// Drive +6.3 dB clips the tone at the input amp's rails, a band boosted earlier at T8; the clip and
// the slew run at 8x on the cubic spline of the input, antialiased (console NOTES.md, "Amplifier").
#define VIRIDIAN_ALIAS_GATE(card, alt, tone, ...)                                                                                  \
    TEST_CASE ("Gates: the amps alias below -80 dBc at every Drive and setting, " card " card, " #tone " Hz", "[gates][aliasing]") \
    {                                                                                                                              \
        aliasingGate (alt, (double) tone, { __VA_ARGS__ });                                                                        \
    }

VIRIDIAN_ALIAS_GATE ("early", false, 1000, "HF boosted, shelf, freq 50 %", "HF boosted, shelf, freq 75 %", "HF boosted, bell, freq 100 %")
VIRIDIAN_ALIAS_GATE ("later", true, 1000, "HF boosted, bell, freq 90 %", "HF boosted, bell, freq 100 %", "HF boosted, shelf, freq 50 %")
VIRIDIAN_ALIAS_GATE ("early", false, 3000, "HF boosted, shelf, freq 90 %", "HF boosted, shelf, freq 100 %", "HF boosted, bell, freq 90 %")
VIRIDIAN_ALIAS_GATE ("later", true, 3000, "HF boosted, shelf, freq 75 %", "HF boosted, shelf, freq 90 %", "HF boosted, bell, freq 75 %")
VIRIDIAN_ALIAS_GATE ("early", false, 7000, "every band boosted, shelves", "LF boosted, bell, freq 0 %", "HMF boosted, highest Q, freq 100 %")
VIRIDIAN_ALIAS_GATE ("later", true, 7000, "HMF boosted, highest Q, freq 100 %", "every band boosted, shelves", "every band boosted, bells")
VIRIDIAN_ALIAS_GATE ("early", false, 11000, "LF boosted, bell, freq 100 %", "LMF boosted, lowest Q, freq 0 %", "LMF boosted, highest Q, freq 75 %")
VIRIDIAN_ALIAS_GATE ("later", true, 11000, "random 19", "LMF boosted, highest Q, freq 90 %", "LF boosted, shelf, freq 90 %")
VIRIDIAN_ALIAS_GATE ("early", false, 15000, "HMF boosted, lowest Q, freq 90 %", "HMF boosted, highest Q, freq 90 %", "HF boosted, bell, freq 0 %")
VIRIDIAN_ALIAS_GATE ("later", true, 15000, "LMF boosted, lowest Q, freq 100 %", "HF boosted, bell, freq 100 %", "HPF at its top", "random 4")

// A clipped harmonic within reach of Nyquist meets the chain's 2x pairs' transition band
// (ChainBandLimit); the five tones above never put one there.
#define VIRIDIAN_TONE_SCAN(card, alt, drive, from, to)                                                                                          \
    TEST_CASE ("Gates: tones from " #from " to " #to " Hz alias below -80 dBc, Init, " card " card, Drive +" #drive " dB", "[gates][aliasing]") \
    {                                                                                                                                           \
        toneScanGate (alt, (float) drive, from, to);                                                                                            \
    }

VIRIDIAN_TONE_SCAN ("early", false, 12, 2000, 8400)
VIRIDIAN_TONE_SCAN ("early", false, 12, 8500, 15000)
VIRIDIAN_TONE_SCAN ("early", false, 24, 2000, 8400)
VIRIDIAN_TONE_SCAN ("early", false, 24, 8500, 15000)
VIRIDIAN_TONE_SCAN ("later", true, 12, 2000, 8400)
VIRIDIAN_TONE_SCAN ("later", true, 12, 8500, 15000)
VIRIDIAN_TONE_SCAN ("later", true, 24, 2000, 8400)
VIRIDIAN_TONE_SCAN ("later", true, 24, 8500, 15000)

TEST_CASE ("Gates: input near Nyquist aliases below -80 dB in the input amp", "[gates][aliasing]")
{
    // The 2x pairs image half of what lies near Nyquist; the band-limit in front of the first pair
    // keeps it from the input amp's clip (ChainBandLimit). Read against the input tone, which the
    // band-limit removes above 20.3 kHz.
    const auto cases = aliasNyquistScan (200);
    std::vector<AliasCase> picked;
    for (const auto& c : cases)
        if (c.toneHz >= 19000.0 && ! myzel::dsp::isExactly (c.driveDb, 18.0f))
            picked.push_back (c);
    REQUIRE (picked.size() == 120);
    checkRows (aliasRows (picked, 1, AliasReference::input));
}

TEST_CASE ("Gates: CPU within the model's budget, at rest and during a model crossfade", "[gates][.perf]")
{
    // PLAN.md, Performance budget (Settled 22, Provisional 10): ViridianMeasure cpu's rows.
    checkRows (cpuRows (false));
    checkRows (cpuRows (true));
}

TEST_CASE ("Gates: no callback around a change or while every knob moves exceeds three quarters of its period (Settled 19)", "[gates][.perf]")
{
    // The longest process() call, best of five fresh runs (a stray preemption does not count):
    // ViridianMeasure callback's rows.
    checkRows (callbackRows());
}
