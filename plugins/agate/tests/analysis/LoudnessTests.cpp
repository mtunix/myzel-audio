// BS.1770 loudness, the attack-weighted sort key, the centroid fallback, layers and normalise
// (src/dsp/analysis/NOTES.md, Velocity layers, Normalise, Tests).

#include "analysis/AnalysisKit.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/Loudness.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

using namespace agate::analysis;

namespace
{
    std::vector<float> sine (double freq, double dbfs, double fs, double seconds)
    {
        std::vector<float> x ((std::size_t) (seconds * fs));
        const auto a = std::pow (10.0, dbfs / 20.0);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (a * std::sin (2.0 * std::numbers::pi * freq * (double) i / fs));
        return x;
    }

    DropFile excerptFile (const juce::String& name)
    {
        const auto audio = kit::loadExcerpt (name);
        REQUIRE (audio.has_value());
        DropFile f;
        f.name = name + ".flac";
        f.loudness = measureLoudness (*audio);
        return f;
    }
}

TEST_CASE ("A 997 Hz sine at -20 dBFS reads -23.01 LUFS on one channel", "[analysis][loudness]")
{
    for (auto fs : { 44100.0, 48000.0, 96000.0 })
    {
        INFO (fs);
        const std::vector<std::vector<float>> mono { sine (997.0, -20.0, fs, 5.0) };
        CHECK (integratedLoudness (mono, fs) == Catch::Approx (-23.01).margin (0.02));
        const std::vector<std::vector<float>> stereo { mono[0], mono[0] };
        CHECK (integratedLoudness (stereo, fs) == Catch::Approx (-20.0).margin (0.02));
    }
}

TEST_CASE ("The gates leave silence and quiet passages out", "[analysis][loudness]")
{
    constexpr double fs = 48000.0;
    // EBU Tech 3341 case 3's shape: −36, −23, −36 dBFS on both channels for 10, 60, 10 s reads −23 LUFS.
    auto a = sine (1000.0, -36.0, fs, 10.0), b = sine (1000.0, -23.0, fs, 60.0), c = a;
    std::vector<float> x;
    x.insert (x.end(), a.begin(), a.end());
    x.insert (x.end(), b.begin(), b.end());
    x.insert (x.end(), c.begin(), c.end());
    const std::vector<std::vector<float>> stereo { x, x };
    CHECK (integratedLoudness (stereo, fs) == Catch::Approx (-23.0).margin (0.1));

    const std::vector<std::vector<float>> silence { std::vector<float> (48000, 0.0f) };
    CHECK (std::isinf (integratedLoudness (silence, fs)));
    CHECK (std::isinf (attackLoudness (silence, fs)));

    // Shorter than one 400 ms block: one block over the whole length.
    const std::vector<std::vector<float>> shortTone { sine (997.0, -20.0, fs, 0.2) };
    CHECK (integratedLoudness (shortTone, fs) == Catch::Approx (-23.01).margin (0.05));
}

TEST_CASE ("Attack loudness and centroid match the prototype on the layer excerpts", "[analysis][loudness]")
{
    const struct
    {
        const char* name;
        double attack, centroid;
    } cases[] = {
        { "nsynth-guitar_acoustic_010-024-025", -18.02, 111.8 },
        { "nsynth-guitar_acoustic_010-024-075", -19.03, 168.5 },
        { "nsynth-guitar_acoustic_010-024-127", -18.94, 514.5 },
        { "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", -22.33, 0.0 },
        { "vsco-Sum_SHTrumpet_sus_C3_v1_rr1", -37.25, 0.0 },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto f = excerptFile (c.name);
        CHECK (f.loudness->attack == Catch::Approx (c.attack).margin (0.05));
        if (c.centroid > 0.0)
            CHECK (f.loudness->centroid == Catch::Approx (c.centroid).epsilon (0.01));
    }
}

TEST_CASE ("A normalised stack is ordered by its centroid and flagged", "[analysis][loudness][layers]")
{
    // Given out of order on purpose.
    const std::vector<DropFile> stack { excerptFile ("nsynth-guitar_acoustic_010-024-127"),
                                        excerptFile ("nsynth-guitar_acoustic_010-024-025"),
                                        excerptFile ("nsynth-guitar_acoustic_010-024-075") };
    Options options;
    options.layerOrder = { LayerSource::loudness, LayerSource::header, LayerSource::name };
    const auto layering = layerStack (stack, options);
    CHECK (layering.orderUncertain);
    CHECK (layering.order == std::vector<int> { 1, 2, 0 });
    CHECK (layering.ranges[1] == agate::engine::IntRange { 1, 42 });
    CHECK (layering.ranges[2] == agate::engine::IntRange { 43, 85 });
    CHECK (layering.ranges[0] == agate::engine::IntRange { 86, 127 });
}

TEST_CASE ("Trumpet v3 sorts above v1 by attack loudness, by name marks too", "[analysis][loudness][layers]")
{
    const std::vector<DropFile> stack { excerptFile ("vsco-Sum_SHTrumpet_sus_C3_v3_rr1"), excerptFile ("vsco-Sum_SHTrumpet_sus_C3_v1_rr1") };
    Options byLoudness;
    byLoudness.layerOrder = { LayerSource::loudness, LayerSource::header, LayerSource::name };
    const auto a = layerStack (stack, byLoudness);
    CHECK (a.source == LayerSource::loudness);
    CHECK_FALSE (a.orderUncertain);
    CHECK (a.order == std::vector<int> { 1, 0 });

    const auto b = layerStack (stack, Options {});
    CHECK (b.source == LayerSource::name);
    CHECK (b.order == std::vector<int> { 1, 0 });
    CHECK (b.ranges[1] == agate::engine::IntRange { 1, 64 });
    CHECK (b.ranges[0] == agate::engine::IntRange { 65, 127 });

    Options proportional = byLoudness;
    proportional.ranges = LayerRanges::loudnessProportional;
    const auto c = layerStack (stack, proportional);
    // Centres 127 and 127·10^(−14.92/40) = 53.7: the boundary at their midpoint.
    CHECK (c.ranges[1] == agate::engine::IntRange { 1, 90 });
    CHECK (c.ranges[0] == agate::engine::IntRange { 91, 127 });
}

TEST_CASE ("Header velocity ranges are taken as they are", "[analysis][layers]")
{
    std::vector<DropFile> stack (3);
    stack[0].header.velocity = agate::engine::IntRange { 90, 127 };
    stack[1].header.velocity = agate::engine::IntRange { 1, 40 };
    stack[2].header.velocity = agate::engine::IntRange { 41, 89 };
    const auto l = layerStack (stack, Options {});
    CHECK (l.source == LayerSource::header);
    CHECK (l.order == std::vector<int> { 1, 2, 0 });
    CHECK (l.ranges[0] == agate::engine::IntRange { 90, 127 });

    // Full ranges on every file say nothing: the next source decides.
    for (auto& f : stack)
        f.header.velocity = agate::engine::IntRange { 1, 127 };
    CHECK (layerStack (stack, Options {}).source != LayerSource::header);
}

TEST_CASE ("Normalise reaches the target within 0.1 LU, and a stack keeps its balance", "[analysis][normalise]")
{
    for (const auto* name : { "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", "nsynth-keyboard_acoustic_004-026-100", "vsco-ViolaEns_susvib_B2_v2_1" })
    {
        INFO (name);
        auto audio = kit::loadExcerpt (name);
        REQUIRE (audio.has_value());
        const auto before = integratedLoudness (audio->channels, audio->rate);
        const auto gain = normaliseGainDb (before, -12.0);
        const auto g = std::pow (10.0f, gain / 20.0f);
        for (auto& ch : audio->channels)
            for (auto& v : ch)
                v *= g;
        CHECK (integratedLoudness (audio->channels, audio->rate) == Catch::Approx (-12.0).margin (0.1));
    }

    const auto perZone = normaliseLevels ({ -20.0, -30.0, -std::numeric_limits<double>::infinity() }, -12.0, false);
    CHECK (perZone == std::vector<float> { 8.0f, 18.0f, 0.0f });
    const auto stack = normaliseLevels ({ -20.0, -30.0 }, -12.0, true);
    CHECK (stack == std::vector<float> { 8.0f, 8.0f });
    CHECK (juce::exactlyEqual (normaliseGainDb (-200.0, -12.0), 24.0f));
}

TEST_CASE ("Normalise solves on the block powers when the gain moves blocks across the gate", "[normalise][loudness]")
{
    // A 1 kHz note decaying with τ 0.1 s over 4 s at 16 kHz: its tail crosses −70 LUFS under the gain,
    // the shape of the holdout's mallet_acoustic_047-079-127 (NOTES.md, Normalise).
    constexpr double fs = 16000.0;
    Audio audio;
    audio.rate = fs;
    std::vector<float> x ((std::size_t) (4 * fs));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const auto t = (double) i / fs;
        x[i] = (float) (0.3 * std::sin (2.0 * std::numbers::pi * 1000.0 * t) * std::exp (-t / 0.1));
    }
    audio.channels = { x };
    audio.mono = x;
    const auto measured = measureLoudness (audio);
    REQUIRE (measured.blockPowers.size() == 37);
    CHECK (integratedLoudness (measured.blockPowers, 1.0) == Catch::Approx (measured.integrated).margin (1e-5));

    auto after = [&] (float gainDb)
    {
        auto y = audio.channels;
        const auto g = std::pow (10.0f, gainDb / 20.0f);
        for (auto& v : y[0])
            v *= g;
        return integratedLoudness (y, fs);
    };
    const auto oneStep = after (normaliseGainDb (measured.integrated, -12.0));
    CHECK (std::abs (oneStep + 12.0) > 1.0);
    CHECK (after (normaliseGainDb (measured, -12.0)) == Catch::Approx (-12.0).margin (0.1));

    const auto stack = normaliseLevels (std::vector<LoudnessResult> { measured, measured }, -12.0, true);
    CHECK (stack[0] == Catch::Approx (normaliseGainDb (measured, -12.0)));
}
