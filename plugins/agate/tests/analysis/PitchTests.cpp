// Root key and fine tune against the M0 prototype on the committed excerpts, and the fine-tune gate on
// synthetic tones (src/dsp/analysis/NOTES.md, Tests, Gates).

#include "analysis/AnalysisKit.h"
#include "dsp/analysis/Pitch.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace agate::analysis;

namespace
{
    struct Expected
    {
        const char* excerpt;
        int root;
        double cents;
        bool confident;
    };

    PitchDetail analyse (const juce::String& excerpt)
    {
        const auto audio = kit::loadExcerpt (excerpt);
        REQUIRE (audio.has_value());
        return analysePitch (audio->mono, audio->rate);
    }
}

TEST_CASE ("Root key and cents match the prototype on the committed excerpts", "[analysis][pitch]")
{
    // NOTES.md, Tests: the prototype's root, its cents (the sample's pitch above the root), its confidence.
    const Expected cases[] = {
        { "nsynth-keyboard_acoustic_004-026-100", 26, 3.8, true },
        { "nsynth-brass_acoustic_006-034-100", 34, -0.2, true },
        { "nsynth-reed_acoustic_018-085-100", 85, -1.0, true },
        { "nsynth-organ_electronic_028-041-100", 41, 3.7, true },
        { "nsynth-bass_synthetic_068-036-100", 36, 3.4, true },
        { "vsco-PSBassoon_A#1_v2_1", 46, 0.5, true },
        { "vsco-LLVln_ArcoVib_G4_f", 67, 4.0, true },
        { "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", 60, -1.7, true },
        { "vsco-Sum_SHTrumpet_sus_C3_v1_rr1", 60, -1.9, true },
        { "vsco-ViolaEns_susvib_B2_v2_1", 59, -0.2, true },
        { "vsco-UR1_C3_f_RR2", 48, 4.5, true },
    };
    for (const auto& c : cases)
    {
        INFO (c.excerpt);
        const auto d = analyse (c.excerpt);
        CHECK (d.result.voiced);
        CHECK (d.result.rootKey == c.root);
        CHECK (d.result.cents == Catch::Approx (c.cents).margin (0.5));
        CHECK (d.result.fineTune == Catch::Approx (-c.cents).margin (0.55));
        CHECK (d.result.confident == c.confident);
    }
}

TEST_CASE ("A dark, reverberant guitar note is not confident", "[analysis][pitch]")
{
    const auto d = analyse ("nsynth-guitar_acoustic_015-024-100");
    CHECK (d.result.rootKey == 24);
    // The prototype's d′ at the period: 0.308, over the 0.20 the confidence rule allows.
    CHECK (d.result.meanDPrime == Catch::Approx (0.308).margin (0.01));
    CHECK_FALSE (d.result.confident);
}

TEST_CASE ("The NSynth layer excerpts read root 24", "[analysis][pitch]")
{
    for (auto v : { "025", "075", "127" })
    {
        INFO (v);
        CHECK (analyse (juce::String ("nsynth-guitar_acoustic_010-024-") + v).result.rootKey == 24);
    }
}

TEST_CASE ("Fine tune is within 5 cents on synthetic tones", "[analysis][pitch][gates]")
{
    // The gate's grid on one rate (AgateMeasure rootkey runs 44.1 and 48 kHz); fewer keys keep CI short.
    myzel::testing::PortableRandom rng (1);
    for (auto kind : { kit::ToneKind::harmonic, kit::ToneKind::vibrato, kit::ToneKind::noise, kit::ToneKind::weakFundamental })
    {
        for (int key = 21; key <= 108; key += 12)
        {
            const auto cents = rng.uniform (-50.0, 50.0);
            const auto f0 = 440.0 * std::pow (2.0, (key - 69 + cents / 100.0) / 12.0);
            const auto x = kit::tone (kind, f0, 44100.0, rng);
            const auto d = analysePitch (x, 44100.0);
            INFO (kit::toneName (kind) << " key " << key << " cents " << cents << " read " << d.result.f0);
            const auto error = 1200.0 * std::log2 (d.result.f0 / f0);
            CHECK (std::abs (error) <= 5.0);
            CHECK (d.result.confident);
        }
    }
}

TEST_CASE ("Decimation keeps the root at 96 kHz", "[analysis][pitch]")
{
    myzel::testing::PortableRandom rng (7);
    const auto f0 = 440.0 * std::pow (2.0, (57 - 69 + 13.0 / 100.0) / 12.0);
    const auto x = kit::tone (kit::ToneKind::harmonic, f0, 96000.0, rng);
    const auto d = analysePitch (x, 96000.0);
    CHECK (d.rate == Catch::Approx (48000.0));
    CHECK (d.result.rootKey == 57);
    CHECK (std::abs (1200.0 * std::log2 (d.result.f0 / f0)) <= 5.0);
}

TEST_CASE ("Silence and noise report no confident pitch", "[analysis][pitch]")
{
    std::vector<float> silence (44100, 0.0f);
    CHECK_FALSE (analysePitch (silence, 44100.0).result.confident);

    myzel::testing::PortableRandom rng (3);
    std::vector<float> noise (44100);
    for (auto& v : noise)
        v = (float) (0.3 * rng.gaussian());
    CHECK_FALSE (analysePitch (noise, 44100.0).result.confident);

    CHECK_FALSE (analysePitch ({}, 44100.0).result.voiced);
}

TEST_CASE ("keyOf rounds to the nearest key", "[analysis][pitch]")
{
    CHECK (keyOf (440.0).key == 69);
    CHECK (keyOf (440.0).cents == Catch::Approx (0.0).margin (1e-9));
    const auto k = keyOf (440.0 * std::pow (2.0, 0.3 / 12.0));
    CHECK (k.key == 69);
    CHECK (k.cents == Catch::Approx (30.0).margin (1e-6));
    CHECK (keyOf (440.0 * std::pow (2.0, 0.7 / 12.0)).key == 70);
}

TEST_CASE ("A cancelled analysis stops", "[analysis][pitch]")
{
    myzel::testing::PortableRandom rng (5);
    const auto x = kit::tone (kit::ToneKind::harmonic, 220.0, 44100.0, rng);
    std::atomic<bool> flag { true };
    const auto d = analysePitch (x, 44100.0, {}, CancelToken { &flag });
    CHECK_FALSE (d.result.voiced);
}
