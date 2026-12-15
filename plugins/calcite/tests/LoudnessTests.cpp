// The loudness meter and the match (PLAN.md, Loudness match; Gates: Loudness).

#include "dsp/loudness/LoudnessMeter.h"
#include "support/Rig.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using namespace calcite;
using namespace calcite::testing;
using Catch::Matchers::WithinAbs;
using Set = juce::AudioChannelSet;

namespace
{
    /** Feeds a stereo 1 kHz sine at each level (dBFS peak, both channels) for its seconds. */
    std::optional<double> measureTones (double rate, const std::vector<std::pair<double, double>>& tones, double windowSeconds)
    {
        loudness::LoudnessMeter meter;
        meter.prepare (rate, windowSeconds);

        std::vector<float> left (4096), right (4096);
        double phase = 0;
        const auto step = 2.0 * std::numbers::pi * 1000.0 / rate;

        for (const auto& [db, seconds] : tones)
        {
            const auto amplitude = std::pow (10.0, db / 20.0);
            auto remaining = (std::int64_t) std::llround (seconds * rate);
            while (remaining > 0)
            {
                const auto n = (int) std::min<std::int64_t> (4096, remaining);
                for (int i = 0; i < n; ++i, phase += step)
                    left[(size_t) i] = right[(size_t) i] = (float) (amplitude * std::sin (phase));
                const float* channels[] { left.data(), right.data() };
                meter.process (channels, 2, n);
                remaining -= n;
            }
        }
        return meter.integrated();
    }
}

TEST_CASE ("Loudness: the K-weighting at 48 kHz is BS.1770's", "[loudness]")
{
    const auto shelf = loudness::kShelf (48000.0);
    CHECK_THAT (shelf.b0, WithinAbs (1.53512485958697, 1.0e-9));
    CHECK_THAT (shelf.b1, WithinAbs (-2.69169618940638, 1.0e-9));
    CHECK_THAT (shelf.b2, WithinAbs (1.19839281085285, 1.0e-9));
    CHECK_THAT (shelf.a1, WithinAbs (-1.69065929318241, 1.0e-9));
    CHECK_THAT (shelf.a2, WithinAbs (0.73248077421585, 1.0e-9));

    const auto hp = loudness::kHighPass (48000.0);
    CHECK_THAT (hp.a1, WithinAbs (-1.99004745483398, 1.0e-9));
    CHECK_THAT (hp.a2, WithinAbs (0.99007225036621, 1.0e-9));
}

TEST_CASE ("Loudness: EBU Tech 3341 cases 1 to 5 within 0.1 LU at 44.1, 48 and 96 kHz", "[loudness][gates]")
{
    struct Case { const char* name; std::vector<std::pair<double, double>> tones; double expected; };
    const std::vector<Case> cases {
        { "1", { { -23.0, 20.0 } }, -23.0 },
        { "2", { { -33.0, 20.0 } }, -33.0 },
        { "3", { { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 } }, -23.0 },
        { "4", { { -72.0, 10.0 }, { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 }, { -72.0, 10.0 } }, -23.0 },
        { "5", { { -26.0, 20.0 }, { -20.0, 20.1 }, { -26.0, 20.0 } }, -23.0 },
    };

    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto& c : cases)
        {
            INFO ("case " << c.name << " at " << rate << " Hz");
            const auto reading = measureTones (rate, c.tones, 200.0);
            REQUIRE (reading.has_value());
            CHECK_THAT (*reading, WithinAbs (c.expected, 0.1));
        }
}

TEST_CASE ("Loudness: the window covers the last 30 s of signal, and a pause keeps the reading", "[loudness]")
{
    CHECK_THAT (*measureTones (48000.0, { { -30.0, 40.0 }, { -20.0, 31.0 } }, 30.0), WithinAbs (-20.0, 0.1));
    CHECK_THAT (*measureTones (48000.0, { { -20.0, 31.0 }, { -30.0, 31.0 } }, 30.0), WithinAbs (-30.0, 0.1));
    CHECK_THAT (*measureTones (48000.0, { { -20.0, 31.0 }, { -200.0, 60.0 } }, 30.0), WithinAbs (-20.0, 0.1));
    CHECK_FALSE (measureTones (48000.0, { { -80.0, 10.0 } }, 30.0).has_value());
}

namespace
{
    /** White noise at a level; with lowpass, a one-pole at about 500 Hz: another spectrum. */
    void fillNoise (juce::AudioBuffer<float>& b, myzel::testing::PortableRandom& rng, float gain, bool lowpass, float& state)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const auto x = rng.uniformFloat (-1.0f, 1.0f) * gain;
            state = lowpass ? state + 0.06f * (x * 4.0f - state) : x;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                b.setSample (ch, i, state);
        }
    }

    double lufsOf (const std::vector<float>& left, const std::vector<float>& right, double rate)
    {
        loudness::LoudnessMeter meter;
        meter.prepare (rate, 1000.0);
        const float* channels[] { left.data(), right.data() };
        meter.process (channels, 2, (int) left.size());
        return meter.integrated().value_or (-200.0);
    }
}

TEST_CASE ("Loudness: after 30 s the reference plays within 0.5 LU of the mix, and the gain stays in -24 ... +6 dB", "[loudness][match][gates]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    struct Case { float mixGain, refGain; bool refLowpass; };
    for (const auto& c : { Case { 0.1f, 0.5f, true }, Case { 0.25f, 0.15f, false }, Case { 0.3f, 0.6f, true } })
    {
        INFO ("mix gain " << c.mixGain << ", reference gain " << c.refGain);
        Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
        setParam (pair.sw.getState(), params::listen, 0.0f);
        setParam (pair.sw.getState(), params::match, 1.0f);

        myzel::testing::PortableRandom mixRng (1u), refRng (2u);
        float mixState = 0, refState = 0;
        std::vector<float> mixL, mixR, outL, outR;
        std::int64_t pos = 0;

        const auto run = [&] (double seconds, bool record)
        {
            for (const auto end = pos + (std::int64_t) (seconds * 48000.0); pos < end; pos += 512)
            {
                juce::AudioBuffer<float> ref (2, 512), mix (2, 512);
                fillNoise (ref, refRng, c.refGain, c.refLowpass, refState);
                fillNoise (mix, mixRng, c.mixGain, false, mixState);
                processAt (pair.tap, pair.tapHead, ref, pos);
                const auto mixIn = mix;
                processAt (pair.sw, pair.switchHead, mix, pos);
                if (record)
                    for (int i = 0; i < 512; ++i)
                    {
                        mixL.push_back (mixIn.getSample (0, i));
                        mixR.push_back (mixIn.getSample (1, i));
                        outL.push_back (mix.getSample (0, i));
                        outR.push_back (mix.getSample (1, i));
                    }
            }
        };

        run (30.0, false);
        setParam (pair.sw.getState(), params::listen, 1.0f);
        run (0.5, false);
        run (10.0, true);

        const auto difference = lufsOf (outL, outR, 48000.0) - lufsOf (mixL, mixR, 48000.0);
        INFO ("reference − mix " << difference << " LU, match " << pair.sw.getReadouts().references[0].matchDb.load() << " dB");
        CHECK (std::abs (difference) <= 0.5);
    }

    // 40 dB apart: the gain stops at +6 dB.
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
    myzel::testing::PortableRandom rng (3u);
    float a = 0, b = 0;
    for (std::int64_t pos = 0; pos < 48000 * 5; pos += 512)
    {
        juce::AudioBuffer<float> ref (2, 512), mix (2, 512);
        fillNoise (ref, rng, 0.003f, false, a);
        fillNoise (mix, rng, 0.3f, false, b);
        processAt (pair.tap, pair.tapHead, ref, pos);
        processAt (pair.sw, pair.switchHead, mix, pos);
    }
    CHECK_THAT (pair.sw.getReadouts().references[0].matchDb.load(), WithinAbs (6.0, 1.0e-4));
}

namespace
{
    /** A committed excerpt (tests/corpus, ATTRIBUTION.md), stereo, at its own rate. */
    juce::AudioBuffer<float> loadExcerpt (const char* name, double& rate)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto file = juce::File (CALCITE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (juce::String (name) + ".flac");
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        REQUIRE (reader != nullptr);
        REQUIRE (reader->numChannels == 2);
        juce::AudioBuffer<float> b (2, (int) reader->lengthInSamples);
        REQUIRE (reader->read (&b, 0, b.getNumSamples(), 0, true, true));
        rate = reader->sampleRate;
        return b;
    }
}

TEST_CASE ("Loudness: on the committed masters, after 30 s the reference plays within 0.5 LU of the mix", "[loudness][match][gates]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    double rate = 0, otherRate = 0;
    const auto open = loadExcerpt ("albumdb-it-aint-easy-mix", rate);
    const auto dense = loadExcerpt ("albumdb-diva-mix", otherRate);
    REQUIRE (juce::exactlyEqual (rate, otherRate));

    // A quieter mix against a loud master, the usual case, and the other way round.
    struct Case { const char* name; const juce::AudioBuffer<float>& mix; float mixDb; const juce::AudioBuffer<float>& ref; };
    const Case cases[] {
        { "open mix, dense reference", open, 0.0f, dense },
        { "open mix 12 dB down, dense reference", open, -12.0f, dense },
        { "dense mix 10 dB down, open reference", dense, -10.0f, open },
    };

    constexpr int block = 512;
    for (const auto& c : cases)
    {
        INFO (c.name);
        Pair pair (Set::stereo(), Set::stereo(), rate, block);
        setParam (pair.sw.getState(), params::listen, 0.0f);
        setParam (pair.sw.getState(), params::match, 1.0f);
        const auto mixGain = juce::Decibels::decibelsToGain (c.mixDb);

        std::vector<float> mixL, mixR, outL, outR;
        std::int64_t pos = 0;

        // Each excerpt loops, so any stretch of whole loops reads as the excerpt does.
        const auto run = [&] (double seconds, bool record)
        {
            for (const auto end = pos + (std::int64_t) (seconds * rate); pos < end; pos += block)
            {
                juce::AudioBuffer<float> ref (2, block), mix (2, block);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < block; ++i)
                    {
                        const auto at = pos + i;
                        ref.setSample (ch, i, c.ref.getSample (ch, (int) (at % c.ref.getNumSamples())));
                        mix.setSample (ch, i, mixGain * c.mix.getSample (ch, (int) (at % c.mix.getNumSamples())));
                    }
                processAt (pair.tap, pair.tapHead, ref, pos);
                const auto mixIn = mix;
                processAt (pair.sw, pair.switchHead, mix, pos);
                if (record)
                    for (int i = 0; i < block; ++i)
                    {
                        mixL.push_back (mixIn.getSample (0, i));
                        mixR.push_back (mixIn.getSample (1, i));
                        outL.push_back (mix.getSample (0, i));
                        outR.push_back (mix.getSample (1, i));
                    }
            }
        };

        run (30.0, false);
        setParam (pair.sw.getState(), params::listen, 1.0f);
        run (0.5, false);
        run (10.0, true);

        const auto mixLufs = lufsOf (mixL, mixR, rate);
        const auto difference = lufsOf (outL, outR, rate) - mixLufs;
        const auto match = pair.sw.getReadouts().references[0].matchDb.load();
        INFO ("mix " << mixLufs << " LUFS, reference − mix " << difference << " LU, match " << match << " dB");
        CHECK (match > -24.0f);
        CHECK (match < 6.0f);
        CHECK (std::abs (difference) <= 0.5);
    }
}
