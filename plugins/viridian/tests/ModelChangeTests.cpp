// What is heard while a preset, A/B or undo moves the Model and the other controls at once: the
// outgoing model at its old settings until it is silent, the incoming one settled at its own.

#include "dsp/chain/EqChain.h"
#include "plugin/Parameters.h"
#include "support/ChainGates.h"
#include "ui/FactoryPresets.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace viridian;

namespace
{
    constexpr double fs = 48000.0;

    struct Stereo
    {
        std::vector<float> left, right;
    };

    Stereo sine (size_t samples, double hz, float level)
    {
        std::vector<float> v (samples);
        for (size_t i = 0; i < samples; ++i)
            v[i] = level * (float) std::sin (2.0 * std::numbers::pi * hz * (double) i / fs);
        return { v, v };
    }

    /** Pink noise (a sum of one-poles), each channel its own over a common half. */
    Stereo pink (size_t samples, unsigned seed, float level)
    {
        auto channel = [samples] (unsigned s)
        {
            std::mt19937 rng (s);
            std::normal_distribution<double> white;
            static constexpr double poles[] { 0.99886, 0.99332, 0.969, 0.8665, 0.55 }, gains[] { 0.0555179, 0.0750759, 0.153852, 0.3104856, 0.5329522 };
            double state[5] {};
            std::vector<double> v (samples);
            for (auto& x : v)
            {
                const auto w = white (rng);
                x = 0.5362 * w;
                for (int k = 0; k < 5; ++k)
                    x += state[k] = poles[k] * state[k] + gains[k] * w;
            }
            return v;
        };
        const auto common = channel (seed), a = channel (seed + 1), b = channel (seed + 2);
        Stereo s { std::vector<float> (samples), std::vector<float> (samples) };
        for (size_t i = 0; i < samples; ++i)
        {
            s.left[i] = (float) (level * (common[i] + 0.5 * a[i]));
            s.right[i] = (float) (level * (common[i] + 0.5 * b[i]));
        }
        return s;
    }

    /** The chain's settings from each position on. */
    using Changes = std::vector<std::pair<size_t, dsp::ChainSettings>>;

    /** A block that would cross a change ends there, as a host splits its blocks at automation points. */
    Stereo render (const Changes& changes, Stereo x, const std::vector<int>& sizes = { 64 })
    {
        dsp::EqChain chain;
        chain.prepare (fs, *std::max_element (sizes.begin(), sizes.end()), 2, changes.front().second);
        auto s = changes.front().second;
        size_t pos = 0, k = 0;
        while (pos < x.left.size())
        {
            auto end = std::min (pos + (size_t) sizes[k++ % sizes.size()], x.left.size());
            for (const auto& [at, settings] : changes)
            {
                if (at <= pos)
                    s = settings;
                else
                    end = std::min (end, at);
            }
            float* ptrs[] { x.left.data() + pos, x.right.data() + pos };
            chain.process (ptrs, 2, (int) (end - pos), s);
            pos = end;
        }
        return x;
    }

    dsp::ChainSettings settingsOf (const myzel::plugin::FactorySnapshot& p)
    {
        auto value = [&p] (const char* id) { return (float) p.values[id]; };
        dsp::ChainSettings s;
        s.model = static_cast<Model> ((int) value (params::model));
        s.alt = value (params::alt) >= 0.5f;
        for (int i = 0; i < numControls; ++i)
            s.positions[(size_t) i] = value (params::controlId (static_cast<Control> (i)));
        s.driveDb = value (params::drive);
        s.autoGain = value (params::autoGain) >= 0.5f;
        s.eqIn = value (params::eqIn) >= 0.5f;
        s.outputDb = value (params::output);
        s.stereo = static_cast<StereoMode> ((int) value (params::stereo));
        s.tolerance = value (params::tolerance) / 100.0f;
        s.noise = value (params::noise) / 100.0f;
        return s;
    }

    dsp::ChainSettings flat (Model m)
    {
        dsp::ChainSettings s;
        s.model = m;
        s.positions = flatPositions (m);
        return s;
    }

    /** Two settings with nothing in common but the bypass. */
    dsp::ChainSettings bright()
    {
        auto s = flat (Model::console);
        s.positions[(size_t) Control::highGain] = 0.8f;
        s.positions[(size_t) Control::lmGain] = 0.3f;
        s.driveDb = 12.0f;
        s.outputDb = -6.0f;
        s.stereo = StereoMode::mid;
        return s;
    }

    dsp::ChainSettings dark()
    {
        auto s = flat (Model::mastering);
        s.positions[(size_t) Control::highGain] = 0.2f;
        s.positions[(size_t) Control::lowGain] = 0.8f;
        s.positions[(size_t) Control::hpfFreq] = 0.4f;
        s.driveDb = -6.0f;
        s.autoGain = false;
        s.outputDb = 3.0f;
        s.tolerance = 0.5f;
        return s;
    }

    /** Both channels' level in n samples from `at`, dB. */
    double levelDb (const Stereo& x, size_t at, size_t n)
    {
        double sum = 1.0e-20;
        for (size_t i = at; i < at + n; ++i)
            sum += (double) x.left[i] * x.left[i] + (double) x.right[i] * x.right[i];
        return 10.0 * std::log10 (sum / (double) (2 * n));
    }

    struct Excursion
    {
        double over = -1.0e9, under = -1.0e9;       // dB above, and below, both steady sounds
    };

    /** 10 ms windows, 1 ms apart, from the change on, each against the same window of the two steady renders. */
    Excursion excursionOf (const Stereo& changed, const Stereo& before, const Stereo& after, size_t change, double seconds)
    {
        const auto n = (size_t) (0.01 * fs), hop = (size_t) (0.001 * fs);
        Excursion e;
        for (auto at = change; at + n <= change + (size_t) (seconds * fs); at += hop)
        {
            const auto a = levelDb (before, at, n), b = levelDb (after, at, n), x = levelDb (changed, at, n);
            e.over = std::max (e.over, x - std::max (a, b));
            e.under = std::max (e.under, std::min (a, b) - x);
        }
        return e;
    }

    size_t firstDifference (const Stereo& a, const Stereo& b)
    {
        for (size_t i = 0; i < a.left.size(); ++i)
            if (std::memcmp (&a.left[i], &b.left[i], sizeof (float)) != 0 || std::memcmp (&a.right[i], &b.right[i], sizeof (float)) != 0)
                return i;
        return a.left.size();
    }

    constexpr auto warmUp = (size_t) (dsp::EqChain::warmUpSeconds * fs), fade = (size_t) (dsp::EqChain::transitionSeconds * fs);
} // namespace

TEST_CASE ("Model change: between flat presets the level stays within 1 dB", "[chain][modelchange]")
{
    for (const auto hz : { 100.0, 1000.0, 4000.0, 12000.0 })
    {
        const auto x = sine (19200, hz, 0.1f);
        std::map<int, Stereo> steady;
        for (int m = 0; m < numModels; ++m)
            steady[m] = render ({ { 0, flat (static_cast<Model> (m)) } }, x);
        for (int from = 0; from < numModels; ++from)
            for (int to = 0; to < numModels; ++to)
            {
                if (from == to)
                    continue;
                constexpr size_t change = 9600;
                const auto out = render ({ { 0, flat (static_cast<Model> (from)) }, { change, flat (static_cast<Model> (to)) } }, x);
                const auto e = excursionOf (out, steady[from], steady[to], change, 0.15);
                INFO (hz << " Hz, " << modelInfos()[(size_t) from].name << " -> " << modelInfos()[(size_t) to].name << ": " << e.over << " dB over, "
                         << e.under << " dB under both");
                CHECK (e.over <= 1.0);
                CHECK (e.under <= 1.0);
            }
    }
}

TEST_CASE ("Model change: the outgoing model keeps every setting until the fade", "[chain][modelchange]")
{
    constexpr size_t change = 9600;
    const auto x = pink (24000, 3u, 0.05f);
    for (const auto& [from, to] : { std::pair { bright(), dark() }, std::pair { dark(), bright() } })
    {
        const auto held = render ({ { 0, from } }, x);
        const auto changed = render ({ { 0, from }, { change, to } }, x);
        INFO ("from model " << (int) from.model << ": the first difference " << (long long) firstDifference (held, changed) - (long long) change
                            << " samples after the change");
        CHECK (firstDifference (held, changed) >= change + warmUp);
    }
}

TEST_CASE ("Model change: factory presets on different models, no dip and no burst", "[chain][modelchange]")
{
    // Every sixteenth pair; the hidden report below runs them all.
    const auto x = pink (24000, 11u, 0.05f);
    const auto presets = ui::presetFormat().factory;
    int index = 0;
    for (const auto& a : presets)
        for (const auto& b : presets)
        {
            const auto from = settingsOf (a), to = settingsOf (b);
            if (from.model == to.model || index++ % 16 != 0)
                continue;
            constexpr size_t change = 14400;
            const auto e = excursionOf (render ({ { 0, from }, { change, to } }, x), render ({ { 0, from } }, x), render ({ { 0, to } }, x), change, 0.19);
            INFO (a.name << " -> " << b.name << ": " << e.over << " dB over, " << e.under << " dB under both");
            CHECK (e.over <= 1.0);
            CHECK (e.under <= 3.0);
        }
}

TEST_CASE ("Model change: a knob turned meanwhile belongs to the incoming model", "[chain][modelchange]")
{
    constexpr size_t change = 9600;
    const auto x = pink (48000, 4u, 0.05f);
    const auto from = bright();
    auto to = dark(), turned = to;
    turned.positions[(size_t) Control::highGain] = 0.7f;
    turned.driveDb = 6.0f;
    turned.outputDb = -3.0f;
    const auto plain = render ({ { 0, from }, { change, to } }, x), settled = render ({ { 0, turned } }, x);
    for (const auto at : { change + warmUp / 2, change + warmUp + warmUp / 4 })
    {
        const auto out = render ({ { 0, from }, { change, to }, { at, turned } }, x);
        INFO ("turned " << at - change << " samples after the change");
        CHECK (firstDifference (plain, out) >= std::max (at, change + warmUp));
        CHECK (std::abs (levelDb (out, 36000, 12000) - levelDb (settled, 36000, 12000)) <= 0.05);
    }
}

TEST_CASE ("Model change: another one meanwhile leaves the sounding models at their settings", "[chain][modelchange]")
{
    constexpr size_t change = 9600, second = change + warmUp + warmUp / 2;      // in the first fade
    const auto x = pink (48000, 5u, 0.05f);
    const auto from = bright(), to = dark();
    auto third = flat (Model::inductor), back = from;
    third.outputDb = -9.0f;
    back.outputDb = 6.0f;
    back.driveDb = -3.0f;
    const auto plain = render ({ { 0, from }, { change, to } }, x);
    for (const auto& next : { third, back })
    {
        const auto out = render ({ { 0, from }, { change, to }, { second, next } }, x), settled = render ({ { 0, next } }, x);
        INFO ("then model " << (int) next.model);
        CHECK (firstDifference (plain, out) >= second + fade / 2 + warmUp);
        CHECK (std::abs (levelDb (out, 36000, 12000) - levelDb (settled, 36000, 12000)) <= 0.05);
    }

    // Back on the first model before its fade: its knobs glide as without the detour.
    const auto detour = render ({ { 0, from }, { change, to }, { change + 300, back } }, x), direct = render ({ { 0, from }, { change + 300, back } }, x);
    CHECK (firstDifference (detour, direct) == x.left.size());
}

TEST_CASE ("Model change: a preset whose parameters arrive over two callbacks", "[chain][modelchange]")
{
    // The Model first, as PresetManager sets it, the rest with the next block.
    constexpr size_t change = 9600;
    const auto x = pink (28800, 11u, 0.05f);
    for (const auto& [a, b] : { std::pair { Model::passive, Model::console }, std::pair { Model::console, Model::passive },
                                std::pair { Model::passive, Model::mastering }, std::pair { Model::mastering, Model::inductor },
                                std::pair { Model::passive, Model::proportional } })
    {
        const auto from = flat (a), to = flat (b);
        auto half = from;
        half.model = b;
        for (const auto block : { 64u, 512u, 1024u })
        {
            const auto out = render ({ { 0, from }, { change, half }, { change + block, to } }, x);
            const auto e = excursionOf (out, render ({ { 0, from } }, x), render ({ { 0, to } }, x), change, 0.19);
            INFO ("model " << (int) a << " -> " << (int) b << ", blocks of " << block << ": " << e.over << " dB over, " << e.under << " dB under both");
            CHECK (e.over <= 1.0);
            CHECK (e.under <= 1.0);
        }
    }
}

TEST_CASE ("Model change: automation that never rests does not hold it up", "[chain][modelchange]")
{
    dsp::EqChain chain;
    auto s = bright();
    chain.prepare (fs, 64, 2, s);
    s = dark();
    auto x = pink (4800, 12u, 0.05f);
    for (size_t pos = 0; pos < x.left.size(); pos += 64)
    {
        s.positions[(size_t) Control::highGain] = 0.2f + 0.6f * (float) pos / (float) x.left.size();
        float* ptrs[] { x.left.data() + pos, x.right.data() + pos };
        chain.process (ptrs, 2, 64, s);
    }
    CHECK_FALSE (chain.isChangingModel());
}

TEST_CASE ("Model change: whole settings changing do not depend on the host's block sizes", "[chain][modelchange]")
{
    auto a = bright(), b = dark(), c = flat (Model::passive), d = a;
    a.noise = b.noise = 0.3f;
    c.alt = c.bypass = true;
    d.driveDb = 20.0f;
    d.stereo = StereoMode::side;
    auto e = b;
    e.eqIn = false;
    const Changes changes { { 0, a }, { 3001, b }, { 3300, d }, { 6000, b }, { 7500, c }, { 7777, a }, { 12000, e }, { 13400, d }, { 13500, b } };
    const auto x = pink (24000, 6u, 0.1f);
    const auto reference = render (changes, x, { 32 });
    for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 7 }, { 64 }, { 333 }, { 4096 }, { 7, 129, 1, 32, 500 } })
    {
        INFO ("first block " << sizes.front());
        CHECK (firstDifference (render (changes, x, sizes), reference) == x.left.size());
    }
}

TEST_CASE ("Model change: Drive, Output and Auto Gain move with the model, without a click", "[chain][modelchange]")
{
    constexpr size_t change = 24000;
    const auto x = sine (48000, 330.0, 0.05f);
    for (const auto& [from, to] : { std::pair { bright(), dark() }, std::pair { dark(), bright() } })
    {
        const auto out = render ({ { 0, from }, { change, to } }, x);
        const auto crest = std::max (gates::clickCrestDb (out.left, 4800), gates::clickCrestDb (out.right, 4800));
        INFO ("from model " << (int) from.model << ": " << crest << " dB");
        CHECK (crest <= -60.0);
    }
}

TEST_CASE ("Model change: Bypass and reset in the middle of one", "[chain][modelchange]")
{
    const auto x = pink (48000, 7u, 0.05f);
    auto from = bright(), to = dark();
    from.tolerance = to.tolerance = 0.0f;

    // Bypassed, nothing of the change is heard.
    auto bypassedFrom = from, bypassedTo = to;
    bypassedFrom.bypass = bypassedTo.bypass = true;
    CHECK (firstDifference (render ({ { 0, bypassedFrom } }, x), render ({ { 0, bypassedFrom }, { 9600, bypassedTo } }, x)) == x.left.size());

    // Reset while the incoming model warms up, and in the fade: the change completes at the new settings.
    const auto settled = render ({ { 0, to } }, x);
    for (const auto after : { warmUp / 2, warmUp + fade / 2 })
    {
        dsp::EqChain chain;
        chain.prepare (fs, 64, 2, from);
        auto out = x;
        for (size_t pos = 0; pos < out.left.size(); pos += 64)
        {
            if (pos == 9600 + after / 64 * 64)
            {
                CHECK (chain.isChangingModel());
                chain.reset();
            }
            float* ptrs[] { out.left.data() + pos, out.right.data() + pos };
            chain.process (ptrs, 2, 64, pos < 9600 ? from : to);
        }
        INFO ("reset " << after << " samples after the change");
        CHECK_FALSE (chain.isChangingModel());
        CHECK (std::abs (levelDb (out, 36000, 12000) - levelDb (settled, 36000, 12000)) <= 0.05);
    }
}

TEST_CASE ("Model change: every pair of factory presets on different models, pink noise", "[chain][modelchange][.report]")
{
    // Each line: dB over and under both steady sounds, in brackets those of an ideal fade between them.
    // VIRIDIAN_PAIRS=<part>/<parts> runs one part of the pairs, VIRIDIAN_TORN=<samples> sets the Model that
    // long before the rest (negative: after it, as undo does).
    int part = 0, parts = 1;
    if (const auto* text = std::getenv ("VIRIDIAN_PAIRS"))
        REQUIRE (std::sscanf (text, "%d/%d", &part, &parts) == 2);
    const auto* tornText = std::getenv ("VIRIDIAN_TORN");
    const auto torn = tornText != nullptr ? std::atoi (tornText) : 0;

    constexpr size_t change = 14400, length = 24000;
    const auto x = pink (length, 11u, 0.05f);
    const auto presets = ui::presetFormat().factory;
    std::vector<dsp::ChainSettings> settings;
    std::vector<Stereo> steady;
    for (const auto& p : presets)
    {
        settings.push_back (settingsOf (p));
        steady.push_back (render ({ { 0, settings.back() } }, x));
    }

    int pairs = 0, outside = 0, index = 0;
    for (size_t a = 0; a < presets.size(); ++a)
        for (size_t b = 0; b < presets.size(); ++b)
        {
            if (settings[a].model == settings[b].model || index++ % parts != part)
                continue;
            Changes changes { { 0, settings[a] }, { change, settings[b] } };
            if (torn != 0)
            {
                auto half = torn > 0 ? settings[a] : settings[b];
                half.model = torn > 0 ? settings[b].model : settings[a].model;
                changes = { { 0, settings[a] }, { change, half }, { change + (size_t) std::abs (torn), settings[b] } };
            }
            const auto out = render (changes, x);
            const auto e = excursionOf (out, steady[a], steady[b], change, 0.19);
            ++pairs;
            outside += e.over > 3.0 || e.under > 6.0 ? 1 : 0;
            // What a fade between the two steady renders does by itself: their phases differ.
            auto ideal = steady[a];
            for (size_t i = change + warmUp; i < length; ++i)
            {
                const auto p = 0.5 - 0.5 * std::cos (std::numbers::pi * std::min (1.0, (double) (i - change - warmUp) / (double) fade));
                ideal.left[i] += (float) (p * (steady[b].left[i] - ideal.left[i]));
                ideal.right[i] += (float) (p * (steady[b].right[i] - ideal.right[i]));
            }
            const auto least = excursionOf (ideal, steady[a], steady[b], change, 0.19);
            std::printf ("PAIR %6.2f %6.2f  (%.2f %.2f)  %s -> %s\n", e.over, e.under, least.over, least.under, presets[a].name.toRawUTF8(),
                         presets[b].name.toRawUTF8());
        }
    std::printf ("%d pairs, %d more than 3 dB over or 6 dB under both\n", pairs, outside);
}
