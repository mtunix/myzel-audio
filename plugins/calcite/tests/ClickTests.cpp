// Every switch is click-free: Listen, Reference, Match, Trim, Bypass, Placement (PLAN.md, Gates: Clicks).

#include "support/Rig.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;

namespace
{
    constexpr double rate = 48000.0;
    constexpr double clickLimitDb = -60.0;

    /** Basalt's (and Halite's) click measure: the largest 3rd difference over [from, to) against the RMS, in dB. */
    double clickCrestDb (const std::vector<float>& x, int from, int to)
    {
        to = std::min (to, (int) x.size());
        auto peak = 0.0, sum = 0.0;
        for (int i = std::max (from, 3); i < to; ++i)
        {
            const auto d = (double) x[(size_t) i] - 3.0 * x[(size_t) i - 1] + 3.0 * x[(size_t) i - 2] - (double) x[(size_t) i - 3];
            peak = std::max (peak, std::abs (d));
        }
        for (int i = from; i < to; ++i)
            sum += (double) x[(size_t) i] * x[(size_t) i];
        const auto rms = std::sqrt (sum / std::max (1, to - from));
        return 20.0 * std::log10 (std::max (peak, 1.0e-30) / std::max (rms, 1.0e-30));
    }

    juce::AudioBuffer<float> sine (double hz, float amplitude, std::int64_t position, int samples)
    {
        juce::AudioBuffer<float> b (2, samples);
        for (int i = 0; i < samples; ++i)
        {
            const auto v = amplitude * (float) std::sin (2.0 * std::numbers::pi * hz * (double) (position + i) / rate);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }
}

TEST_CASE ("Clicks: Listen, Reference, Match, Trim and Bypass switch without a step above -60 dB", "[clicks][gates]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), rate, 256);

    TestPlayHead secondHead;
    TapProcessor second;
    second.setPlayHead (&secondHead);
    second.prepareToPlay (rate, 256);

    auto& state = pair.sw.getState();
    struct Event { double at; const char* what; std::function<void()> apply; };
    const std::vector<Event> events {
        { 3.0, "Listen to Reference", [&] { setParam (state, params::listen, 1.0f); } },
        { 4.0, "Listen to Mix", [&] { setParam (state, params::listen, 0.0f); } },
        { 5.0, "Listen to Reference again", [&] { setParam (state, params::listen, 1.0f); } },
        { 6.0, "Reference to the second Tap", [&] { pair.sw.setReferenceId (second.getLinkId()); pair.sw.refreshLink(); } },
        { 7.0, "Match off", [&] { setParam (state, params::match, 0.0f); } },
        { 8.0, "Match on", [&] { setParam (state, params::match, 1.0f); } },
        { 9.0, "Trim to −6 dB", [&] { setParam (state, params::trim, -6.0f); } },
        { 10.0, "Trim to +3 dB", [&] { setParam (state, params::trim, 3.0f); } },
        { 11.0, "Bypass on", [&] { setParam (state, params::bypass, 1.0f); } },
        { 12.0, "Bypass off", [&] { setParam (state, params::bypass, 0.0f); } },
        { 13.0, "Listen to Mix at the end", [&] { setParam (state, params::listen, 0.0f); } },
    };

    std::vector<float> out;
    size_t next = 0;
    for (std::int64_t pos = 0; pos < (std::int64_t) (14.0 * rate); pos += 256)
    {
        if (next < events.size() && pos >= (std::int64_t) (events[next].at * rate))
            events[next++].apply();

        auto a = sine (85.0, 0.3f, pos, 256), b = sine (110.0, 0.4f, pos, 256);
        processAt (pair.tap, pair.tapHead, a, pos);
        processAt (second, secondHead, b, pos);

        auto mix = sine (60.0, 0.5f, pos, 256);
        processAt (pair.sw, pair.switchHead, mix, pos);
        for (int i = 0; i < 256; ++i)
            out.push_back (mix.getSample (0, i));
    }

    const auto baseline = clickCrestDb (out, (int) (1.0 * rate), (int) (2.0 * rate));
    INFO ("baseline (the mix alone) " << baseline << " dB");
    CHECK (baseline < clickLimitDb - 20.0);

    for (const auto& e : events)
    {
        const auto at = (int) (e.at * rate);
        const auto crest = clickCrestDb (out, at - (int) (0.05 * rate), at + (int) (0.3 * rate));
        INFO (e.what << ": " << crest << " dB");
        CHECK (crest < clickLimitDb);
    }
}

TEST_CASE ("Clicks: the first match reading arrives while the reference plays", "[clicks][gates]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), rate, 256);
    setParam (pair.sw.getState(), params::listen, 1.0f);

    // The mix is silent for 2 s (an intro), so the match has nothing to read until then.
    std::vector<float> out;
    for (std::int64_t pos = 0; pos < (std::int64_t) (5.0 * rate); pos += 256)
    {
        auto ref = sine (85.0, 0.3f, pos, 256);
        processAt (pair.tap, pair.tapHead, ref, pos);
        auto mix = pos < (std::int64_t) (2.0 * rate) ? juce::AudioBuffer<float> (2, 256) : sine (60.0, 0.05f, pos, 256);
        if (pos < (std::int64_t) (2.0 * rate))
            mix.clear();
        processAt (pair.sw, pair.switchHead, mix, pos);
        for (int i = 0; i < 256; ++i)
            out.push_back (mix.getSample (0, i));
    }

    const auto crest = clickCrestDb (out, (int) (2.0 * rate), (int) (4.5 * rate));
    INFO ("from the first reading on: " << crest << " dB, match " << pair.sw.getReadouts().matchDb.load() << " dB");
    CHECK (crest < clickLimitDb);
    CHECK (pair.sw.getReadouts().matchDb.load() < -10.0f);
}

TEST_CASE ("Clicks: a change of Placement dips and comes back without a step above -60 dB, on Mix and on Reference", "[clicks][gates][placement]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), rate, 256);

    auto& state = pair.sw.getState();
    struct Event { double at; const char* what; std::function<void()> apply; };
    const std::vector<Event> events {
        { 2.0, "Any track, on Mix", [&] { pair.sw.setAnyTrack (true); } },
        { 3.0, "Master bus, on Mix", [&] { pair.sw.setAnyTrack (false); } },
        { 4.0, "Listen to Reference", [&] { setParam (state, params::listen, 1.0f); } },
        { 5.0, "Any track, on Reference", [&] { pair.sw.setAnyTrack (true); } },
        { 6.0, "Master bus, on Reference", [&] { pair.sw.setAnyTrack (false); } },
    };

    std::vector<float> out;
    size_t next = 0;
    for (std::int64_t pos = 0; pos < (std::int64_t) (7.0 * rate); pos += 256)
    {
        if (next < events.size() && pos >= (std::int64_t) (events[next].at * rate))
            events[next++].apply();

        auto ref = sine (85.0, 0.3f, pos, 256);
        processAt (pair.tap, pair.tapHead, ref, pos);
        auto mix = sine (60.0, 0.5f, pos, 256);
        processAt (pair.sw, pair.switchHead, mix, pos);
        for (int i = 0; i < 256; ++i)
            out.push_back (mix.getSample (0, i));
    }

    for (const auto& e : events)
    {
        const auto at = (int) (e.at * rate);
        const auto crest = clickCrestDb (out, at - (int) (0.05 * rate), at + (int) (0.3 * rate));
        INFO (e.what << ": " << crest << " dB");
        CHECK (crest < clickLimitDb);
    }
}
