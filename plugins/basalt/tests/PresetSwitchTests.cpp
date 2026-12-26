// A switch between presets (dynamics/NOTES.md, The chain): the engine that fades out keeps the settings it was
// heard with, so the level stays between the two presets held still. "[.pairs]" reports every factory pair.

#include "support/Corpus.h"
#include "support/ProcessorHelpers.h"

#include "plugin/FactoryPresets.h"
#include "plugin/Parameters.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace basalt;
using namespace basalt::testing;

namespace
{
    constexpr double windowSeconds = 0.009, before = 1.5, after = 1.5;

    struct Material
    {
        std::string name;
        double rate = 48000.0;
        juce::AudioBuffer<float> audio;
    };

    Material pinkAt (double rmsDb)
    {
        Material m;
        m.name = "noise at " + std::to_string ((int) rmsDb) + " dB";
        const auto n = (int) ((before + after) * m.rate);
        m.audio.setSize (2, n);
        for (int c = 0; c < 2; ++c)
            m.audio.copyFrom (c, 0, measure::pink (n, m.rate, 71u + (unsigned) c, rmsDb).data(), n);
        return m;
    }

    /** The committed kick, snare and overheads of one bar line, mixed, peaking at -3 dBFS. */
    Material drums()
    {
        Material m;
        m.name = "drums";
        for (const auto* part : { "kick", "snare", "overheads" })
        {
            const auto e = measure::loadExcerpt (measure::defaultCorpusDir(), std::string ("albumdb-extraordinary-") + part);
            REQUIRE (e);
            m.rate = e->rate;
            const auto n = std::min ((int) ((before + after) * m.rate), (int) e->audio[0].size());
            if (m.audio.getNumSamples() == 0)
            {
                m.audio.setSize (2, n);
                m.audio.clear();
            }
            for (int c = 0; c < 2; ++c)
                m.audio.addFrom (c, 0, e->audio[(size_t) std::min (c, (int) e->audio.size() - 1)].data(), n);
        }
        m.audio.applyGain (0.7079f / m.audio.getMagnitude (0, m.audio.getNumSamples()));
        return m;
    }

    using Presets = std::vector<myzel::plugin::FactorySnapshot>;

    void setSound (BasaltProcessor& p, const myzel::plugin::FactorySnapshot& preset)
    {
        for (const auto& id : params::soundParameterIds())
        {
            auto& param = myzel::testing::parameter (p, id.toRawUTF8());
            param.setValueNotifyingHost (preset.values.contains (id) ? param.convertTo0to1 ((float) preset.values[id]) : param.getDefaultValue());
        }
    }

    /** The level per window from the switch on, both channels, in dB. */
    std::vector<double> levels (const juce::AudioBuffer<float>& out, double rate)
    {
        const auto length = (int) (windowSeconds * rate);
        std::vector<double> db;
        for (int at = (int) (before * rate); at + length <= out.getNumSamples(); at += length)
        {
            auto sum = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < length; ++i)
                    sum += juce::square ((double) out.getSample (c, at + i));
            db.push_back (10.0 * std::log10 (sum / (2.0 * length) + 1.0e-20));
        }
        return db;
    }

    juce::AudioBuffer<float> play (BasaltProcessor& p, const Material& m, const myzel::plugin::FactorySnapshot& from,
                                   const myzel::plugin::FactorySnapshot& to, int block = 480)
    {
        setSound (p, from);
        p.setPlayConfigDetails (2, 2, m.rate, block);
        p.prepareToPlay (m.rate, block);
        auto out = m.audio;
        juce::MidiBuffer midi;
        const auto at = (int) (before * m.rate);
        auto switched = false;
        for (int pos = 0; pos < out.getNumSamples();)
        {
            if (pos == at && ! std::exchange (switched, true))
                setSound (p, to);
            const auto n = std::min (block, (pos < at ? at : out.getNumSamples()) - pos);
            juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (part, midi);
            pos += n;
        }
        return out;
    }

    struct Reading
    {
        double burst = 0.0, dip = 0.0;      // over the louder, under the quieter of the two held still
        int burstMs = 0;                    // spent more than 2 dB over
    };

    Reading compare (const std::vector<double>& heard, const std::vector<double>& a, const std::vector<double>& b)
    {
        Reading r;
        for (size_t i = 0; i < heard.size(); ++i)
        {
            const auto high = std::max (a[i], b[i]), low = std::min (a[i], b[i]);
            if (high < -90.0)
                continue;
            r.burst = std::max (r.burst, heard[i] - high);
            r.dip = std::max (r.dip, low - heard[i]);
            if (heard[i] - high > 2.0)
                r.burstMs += (int) (windowSeconds * 1000.0);
        }
        return r;
    }

    int engineOf (const myzel::plugin::FactorySnapshot& s)
    {
        const auto value = [&] (const char* id) { return s.values.contains (id) ? (int) s.values[id] : 0; };
        return (int) dsp::engineFor (static_cast<Model> (value (params::model)), static_cast<VcaDetector> (value (params::vcaDetector)));
    }

    const myzel::plugin::FactorySnapshot& named (const Presets& all, const char* name)
    {
        const auto it = std::find_if (all.begin(), all.end(), [name] (const auto& s) { return juce::String (s.name) == name; });
        REQUIRE (it != all.end());
        return *it;
    }
}

TEST_CASE ("Presets: a switch away from Upward stays with the levels of the two presets", "[presets][switch]")
{
    // The outgoing Upward took the new preset's Range, Threshold and Gain while the new model warmed up: +19 dB.
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    const auto factory = presetFormat().factory;
    const std::pair<const char*, const char*> pairs[] { { "Quiet detail", "Solid low end" }, { "Quiet detail", "Electric guitar" }, { "Everything up", "Init" } };

    for (const auto level : { -50.0, -35.0 })
    {
        const auto m = pinkAt (level);
        for (const auto& [from, to] : pairs)
        {
            const auto &a = named (factory, from), &b = named (factory, to);
            const auto r = compare (levels (play (p, m, a, b), m.rate), levels (play (p, m, a, a), m.rate), levels (play (p, m, b, b), m.rate));
            INFO (from << " to " << to << ", " << m.name << ": +" << r.burst << " dB, " << r.burstMs << " ms over 2 dB, -" << r.dip << " dB");
            CHECK (r.burst < 2.0);
            CHECK (r.dip < 2.0);
        }
    }
}

TEST_CASE ("Presets: every pair of factory presets, the bursts and dips of a switch", "[.pairs]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    const auto factory = presetFormat().factory;

    // One signal alone: -c "noise at -50 dB".
    for (const auto level : { -50, -35, -20, 0 })
        DYNAMIC_SECTION ((level == 0 ? std::string ("drums") : "noise at " + std::to_string (level) + " dB"))
        {
            const auto m = level == 0 ? drums() : pinkAt (level);
            std::vector<std::vector<double>> held;
            for (const auto& s : factory)
                held.push_back (levels (play (p, m, s, s), m.rate));

            struct Row
            {
                Reading r;
                size_t from, to;
                bool sameEngine;
            };
            std::vector<Row> rows;
            for (size_t a = 0; a < factory.size(); ++a)
                for (size_t b = 0; b < factory.size(); ++b)
                    if (a != b)
                        rows.push_back ({ compare (levels (play (p, m, factory[a], factory[b]), m.rate), held[a], held[b]), a, b,
                                          engineOf (factory[a]) == engineOf (factory[b]) });

            for (const auto same : { false, true })
                for (const auto dips : { false, true })
                {
                    const auto value = [dips] (const Row& x) { return dips ? x.r.dip : x.r.burst; };
                    std::vector<Row> some;
                    std::copy_if (rows.begin(), rows.end(), std::back_inserter (some), [same] (const Row& x) { return x.sameEngine == same; });
                    std::sort (some.begin(), some.end(), [&] (const Row& x, const Row& y) { return value (x) > value (y); });
                    std::printf ("%s, %s, %s: %d of %d over 2 dB\n", m.name.c_str(), same ? "one engine" : "engine switch", dips ? "dips" : "bursts",
                                 (int) std::count_if (some.begin(), some.end(), [&] (const Row& x) { return value (x) > 2.0; }), (int) some.size());
                    for (size_t i = 0; i < std::min<size_t> (some.size(), 12); ++i)
                        std::printf ("  %6.2f dB %4d ms  %s -> %s\n", value (some[i]), some[i].r.burstMs, factory[some[i].from].name.toRawUTF8(), factory[some[i].to].name.toRawUTF8());
                }
        }
}
