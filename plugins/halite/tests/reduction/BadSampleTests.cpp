// One sample that is no signal (infinite, NaN, or far past any level): what the display shows after it.

#include "ChainRun.h"

#include "dsp/feed/SpectrumAnalyser.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace halite;
using namespace halite::testing;

namespace
{
    constexpr float infinite = std::numeric_limits<float>::infinity(), notANumber = std::numeric_limits<float>::quiet_NaN();
    constexpr double rate = 48000.0;
    constexpr int block = 512, points = 160;

    /** What the display would show at the end, read block by block as the editor reads it. */
    struct Shown
    {
        std::vector<float> levels, spectrum, target;    // dB
        std::vector<dsp::HistoryRecord> records;        // every one
        Channels out;
    };

    Shown play (const Channels& in, const dsp::ChainSettings& settings)
    {
        dsp::HaliteChain chain;
        chain.prepare (rate, block, 2, settings.detector.latency);
        dsp::LevelMeters meters;
        meters.prepare (rate);
        dsp::SpectrumAnalyser analyser;
        analyser.prepare (rate, points);
        dsp::SpectralView view;

        Shown shown;
        shown.out = in;
        const juce::ScopedNoDenormals noDenormals;
        for (int pos = 0; pos + block <= (int) in[0].size(); pos += block)
        {
            float* channels[] { shown.out[0].data() + pos, shown.out[1].data() + pos };
            chain.process (channels, 2, block, settings, nullptr, 0);
            meters.update (chain.feed().samples());
            analyser.update (chain.feed().samples());
        }

        for (int s = 0; s < dsp::SampleFifo::numStreams; ++s)
            shown.levels.push_back (meters.rmsDb (s));
        for (const auto* db : { analyser.inputDb(), analyser.outputDb() })
            shown.spectrum.insert (shown.spectrum.end(), db, db + points);
        if (settings.shape == Shape::spectral && chain.feed().spectralSnapshot().read (view))
        {
            shown.target.resize (points);
            analyser.bandLevels (view.target.data(), view.bins, view.binHz, shown.target.data());
        }

        shown.records.resize ((size_t) dsp::HopHistory::capacity);
        auto cursor = chain.feed().history().oldest();
        shown.records.resize ((size_t) chain.feed().history().read (cursor, shown.records.data(), (int) shown.records.size()));
        return shown;
    }

    /** The largest difference in dB above `floor`; infinite if one is not a number. */
    float apart (const std::vector<float>& a, const std::vector<float>& b, float floor)
    {
        auto worst = a.size() == b.size() ? 0.0f : infinite;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
            worst = std::isfinite (a[i]) ? std::max (worst, std::abs (std::max (a[i], floor) - std::max (b[i], floor))) : infinite;
        return worst;
    }
}

TEST_CASE ("Bad sample: the meters, the spectrum and the Timeline are back within six seconds", "[feed][meters]")
{
    // A voice with an ess every 0.4 s: a sample far past any level is a click the detector follows, and the next ess
    // finds it where it was.
    // Six seconds: a loud click falls at the display's own 300 ms, 14.5 dB a second, down to the axis's end at -96 dB.
    constexpr auto lowest = -96.0f;
    const auto n = 7 * (int) rate / block * block, at = (int) rate + 100;
    auto signal = harmonic ({ .f0 = 160.0, .topHz = 0.45 * rate, .tiltDbPerOctave = -9.0, .peakHz = 3200.0, .peakDb = 18.0, .rms = 0.1, .seed = 1 }, n, rate);
    for (auto t = 0.2; t + 0.15 < n / rate; t += 0.4)
        signal = sum (signal, gated (bandNoise (4500.0, 12000.0, n, rate, 1 + (unsigned) (t * 100.0), 0.04), samplesFor (t, rate),
                                     samplesFor (t + 0.15, rate), rate));
    const Channels in { signal, scaled (signal, 0.7) };

    struct Case { Shape shape; LatencyMode latency; bool bypass; };
    for (const auto& c : { Case { Shape::split, LatencyMode::normal, false }, Case { Shape::split, LatencyMode::live, false },
                           Case { Shape::spectral, LatencyMode::normal, false }, Case { Shape::wide, LatencyMode::normal, false },
                           Case { Shape::split, LatencyMode::normal, true } })
    {
        dsp::ChainSettings s;
        s.shape = c.shape;
        s.detector.latency = c.latency;
        s.detector.harshOn = true;
        s.bypass = c.bypass;
        const auto clean = play (in, s);

        for (const auto bad : { infinite, -infinite, notANumber, 1.0e25f, -3.0e38f })
        {
            auto hit = in;
            hit[0][(size_t) at] = bad;
            const auto shown = play (hit, s);

            INFO ("shape " << (int) c.shape << (c.latency == LatencyMode::live ? ", Live" : ", Normal") << (c.bypass ? ", bypassed" : "") << ", sample " << bad);
            CHECK (apart (shown.levels, clean.levels, lowest) <= 0.2f);
            CHECK (apart (shown.spectrum, clean.spectrum, lowest) <= 1.0f);
            // The target is Spectral's own, not the feed's: after a huge finite click it learns nothing for a while, and the line shows it.
            CHECK (apart (shown.target, clean.target, lowest) <= (std::isfinite (bad) ? 1000.0f : 1.0f));

            // The Timeline keeps its records for a minute: none may hold what no signal reaches.
            REQUIRE (shown.records.size() == clean.records.size());
            auto broken = 0;
            auto differing = 0;
            for (size_t i = 0; i < shown.records.size(); ++i)
            {
                const auto& r = shown.records[i];
                const auto& usual = clean.records[i];
                for (const auto v : { r.inputPeak, r.outputPeak, r.removedPeak, r.outputRms, r.sibilanceDb, r.essDb, r.harshDb })
                    broken += ! (std::abs (v) <= 1.0e4f);
                if (i + (size_t) (1.0 * rate) / 32 >= shown.records.size())     // the last second
                    differing += std::abs (r.outputPeak - usual.outputPeak) > 0.01f || std::abs (r.outputRms - usual.outputRms) > 0.01f;
            }
            CHECK (broken == 0);
            CHECK (differing == 0);
        }
    }
}
