// What the editor will read (src/dsp/feed/NOTES.md): columns aligned with the audio leaving the
// plugin, the kept signal under the Ceiling, RMS, mono, the ring's cursor rules and the epoch.

#include "support/ChainHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;
using dsp::ScopeColumn;
using dsp::ScopeFeed;

namespace
{
    std::vector<ScopeColumn> drain (const ScopeFeed& feed, std::int64_t& cursor)
    {
        std::vector<ScopeColumn> out (4096);
        std::vector<ScopeColumn> all;
        for (int n; (n = feed.columns().read (cursor, out.data(), (int) out.size())) > 0;)
            all.insert (all.end(), out.begin(), out.begin() + n);
        return all;
    }
}

TEST_CASE ("Feed: a column per 32 samples at 48 kHz, longer at higher rates", "[feed]")
{
    CHECK (ScopeFeed::columnSamplesFor (44100.0) == 32);
    CHECK (ScopeFeed::columnSamplesFor (48000.0) == 32);
    CHECK (ScopeFeed::columnSamplesFor (88200.0) == 64);
    CHECK (ScopeFeed::columnSamplesFor (96000.0) == 64);
    CHECK (ScopeFeed::columnSamplesFor (192000.0) == 128);
    CHECK (ScopeFeed::columnSamplesFor (384000.0) == 256);
}

TEST_CASE ("Feed: columns carry the latency-aligned input, the kept signal and the output", "[feed]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    GalenaProcessor p;
    setParam (p, params::mode, 0.0f);
    setParam (p, params::ceiling, -6.0f);
    p.getOversampling().setLive (0);
    p.prepareToPlay (rate, 500);
    const auto& feed = p.getChain().feed();
    REQUIRE (feed.columnSamples() == 32);
    REQUIRE (feed.channels() == 2);
    const auto t = p.getLatencySamples();

    // 1500 Hz is one period per column; the right channel is half as loud.
    auto in = sine (2, 32 * 600, 1500.0, rate, 1.0f);
    in.applyGain (1, 0, in.getNumSamples(), 0.5f);
    const auto out = run (p, in, { 500 });

    std::int64_t cursor = 0;
    const auto columns = drain (feed, cursor);
    REQUIRE (columns.size() == 600);
    REQUIRE (cursor == 600);

    const auto c = dsp::GalenaChain::ceilingFor (-6.0f);
    for (size_t k = 100; k < columns.size(); ++k)
    {
        const auto& col = columns[k];
        for (int ch = 0; ch < 2; ++ch)
        {
            auto high = -1.0f, low = 1.0f, peak = 0.0f;
            for (int i = 0; i < 32; ++i)
            {
                const auto x = in.getSample (ch, (int) k * 32 + i - t);
                high = std::max (high, x);
                low = std::min (low, x);
                peak = std::max (peak, std::abs (out.getSample (ch, (int) k * 32 + i)));
            }
            const auto chi = (size_t) ch;
            REQUIRE (juce::exactlyEqual (col.inputMax[chi], high));
            REQUIRE (juce::exactlyEqual (col.inputMin[chi], low));
            REQUIRE (col.keptMax[chi] <= c);
            REQUIRE (col.keptMin[chi] >= -c);
            REQUIRE (juce::exactlyEqual (col.outputPeak[chi], peak));
        }
        REQUIRE (juce::exactlyEqual (col.ceiling, c));

        // The louder channel sets the Clip meter: a 0 dBFS sine under a −6 dB Ceiling.
        REQUIRE_THAT (ScopeFeed::clipDb (col), WithinAbs (6.0, 0.01));
    }
    CHECK_THAT (feed.ceiling(), WithinAbs (c, 1.0e-6));
}

TEST_CASE ("Feed: input and kept are on the Ceiling's scale, the Input-scaled signal", "[feed][input]")
{
    // PLAN.md Settled 108: the scope draws the signal the Ceiling clips, g · x, against c.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    GalenaProcessor p;
    setParam (p, params::mode, 0.0f);
    setParam (p, params::ceiling, -6.0f);
    setParam (p, params::input, 10.0f);
    p.getOversampling().setLive (0);
    p.prepareToPlay (rate, 500);
    const auto& feed = p.getChain().feed();
    const auto t = p.getLatencySamples();

    const auto in = sine (2, 32 * 600, 1500.0, rate, juce::Decibels::decibelsToGain (-10.0f));
    run (p, in, { 500 });

    std::int64_t cursor = 0;
    const auto columns = drain (feed, cursor);
    REQUIRE (columns.size() == 600);

    const auto c = dsp::GalenaChain::ceilingFor (-6.0f);
    const auto g = dsp::GalenaChain::gainFor (plainValue (p, params::input));
    for (size_t k = 100; k < columns.size(); ++k)
    {
        const auto& col = columns[k];
        for (size_t ch = 0; ch < 2; ++ch)
        {
            auto high = -1.0f;
            for (int i = 0; i < 32; ++i)
                high = std::max (high, in.getSample ((int) ch, (int) k * 32 + i - t) * g);
            REQUIRE (juce::exactlyEqual (col.inputMax[ch], high));
            REQUIRE_THAT (col.keptMax[ch], WithinAbs (c, 1.0e-6));
            REQUIRE_THAT (col.keptMin[ch], WithinAbs (-c, 1.0e-6));
        }
        REQUIRE (juce::exactlyEqual (col.ceiling, c));
        REQUIRE_THAT (ScopeFeed::clipDb (col), WithinAbs (6.0, 0.01));
    }
    CHECK_THAT (feed.ceiling(), WithinAbs (c, 1.0e-6));
}

TEST_CASE ("Feed: RMS of a sine below the Ceiling, and mono repeats channel 0", "[feed]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    GalenaProcessor p;
    REQUIRE (p.setBusesLayout (layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
    setParam (p, params::mode, 0.0f);
    p.getOversampling().setLive (0);
    p.prepareToPlay (rate, 512);
    REQUIRE (p.getChain().feed().channels() == 1);

    run (p, sine (1, 32 * 300, 1500.0, rate, 0.5f), { 512 });
    std::int64_t cursor = 0;
    const auto columns = drain (p.getChain().feed(), cursor);
    REQUIRE (columns.size() == 300);
    for (size_t k = 10; k < columns.size(); ++k)
    {
        const auto& col = columns[k];
        REQUIRE_THAT (col.keptRms[0], WithinAbs (0.5 / std::sqrt (2.0), 1.0e-5));
        REQUIRE_THAT (col.outputRms[0], WithinAbs (0.5 / std::sqrt (2.0), 1.0e-5));
        REQUIRE (juce::exactlyEqual (col.keptRms[1], col.keptRms[0]));
        REQUIRE (juce::exactlyEqual (col.inputMax[1], col.inputMax[0]));
        REQUIRE (juce::exactlyEqual (col.outputPeak[1], col.outputPeak[0]));
        REQUIRE (juce::exactlyEqual (ScopeFeed::clipDb (col), 0.0f));
    }
}

TEST_CASE ("Feed: a slow reader keeps the newest columns, a new rate restarts the count", "[feed]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    p.getOversampling().setLive (0);
    p.prepareToPlay (48000.0, 4096);
    const auto& feed = p.getChain().feed();
    const auto epoch = feed.epoch();

    const auto columns = dsp::ColumnRing::capacity + 5000;
    run (p, scaled (noise (2, columns * 32, 3u), 0.5f), { 4096 });
    REQUIRE (feed.columns().count() == columns);

    std::int64_t cursor = 0;
    std::vector<ScopeColumn> out (16);
    CHECK (feed.columns().read (cursor, out.data(), 16) == 16);
    CHECK (cursor == feed.columns().oldest() + 16);
    CHECK (feed.columns().oldest() > columns - dsp::ColumnRing::capacity);

    // The same rate again keeps counting; a new one starts from 0 under a new epoch.
    p.prepareToPlay (48000.0, 4096);
    CHECK (feed.epoch() == epoch);
    CHECK (feed.columns().count() == columns);
    p.prepareToPlay (96000.0, 4096);
    CHECK (feed.epoch() != epoch);
    CHECK (feed.columns().count() == 0);
    CHECK (feed.columnSamples() == 64);
}
