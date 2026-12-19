// Auto-loop (src/dsp/analysis/NOTES.md, Auto-loop, Tests): the C++ search against the M0 prototype's
// candidates on the committed sustained excerpts (prototypes/m2/analysis-time/ref_loops.py, given the
// prototype's stable part and plain f0), and on a tone whose period is known.

#include "AnalysisKit.h"

#include "dsp/analysis/AutoLoop.h"

#include <catch2/catch_test_macros.hpp>

#include <numbers>

using namespace agate::analysis;

namespace
{
    struct Expected
    {
        const char* excerpt;
        double f0;
        std::int64_t s, e, x;
        double ncc, r;
    };

    // ref_loops.py: rank 0 of aloop.candidates + refine under the corr rule; stable part 2288 … 128656 on all four.
    constexpr Expected rankZero[] {
        { "vsco-PSBassoon_A#1_v2_1", 116.57385823708009, 89568, 102052, 1526, 0.999824, 0.999797 },
        { "vsco-LLVln_ArcoVib_G4_f", 392.3435669746288, 58518, 92374, 701, 0.988791, 0.846141 },
        { "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", 261.3732188942392, 120403, 124955, 835, 0.995234, 0.994275 },
        { "vsco-ViolaEns_susvib_B2_v2_1", 246.9757146912448, 47143, 95632, 2974, 0.936703, 0.870728 },
    };
}

TEST_CASE ("Auto-loop: rank 0 on the committed excerpts as the prototype found it", "[analysis][autoloop]")
{
    for (const auto& x : rankZero)
    {
        const auto audio = kit::loadExcerpt (x.excerpt);
        REQUIRE (audio.has_value());
        LoopSearch search;
        search.mono = &audio->mono;
        search.rate = audio->rate;
        search.stableStart = 2288;
        search.stableEnd = 128656;
        search.f0 = x.f0;
        const auto loops = findLoops (search);
        INFO (x.excerpt);
        REQUIRE (loops.size() == (size_t) keptLoopCandidates);
        CHECK (loops[0].start == x.s);
        CHECK (loops[0].end == x.e);
        CHECK (loops[0].crossfade == x.x);
        CHECK (std::abs (loops[0].ncc - x.ncc) < 1.0e-5);
        CHECK (std::abs (loops[0].r - x.r) < 1.0e-4);
    }
}

TEST_CASE ("Auto-loop: the next candidates follow the prototype's ranking", "[analysis][autoloop]")
{
    // The bassoon's eight (ref_loops.txt): start refined, end, crossfade.
    const std::int64_t expected[8][3] { { 89568, 102052, 1526 }, { 88258, 105283, 1537 }, { 88914, 103668, 1532 }, { 87575, 100437, 1529 },
                                        { 91560, 103668, 1531 }, { 84242, 95591, 1532 }, { 85858, 97206, 1536 }, { 89088, 100437, 1526 } };
    const auto audio = kit::loadExcerpt ("vsco-PSBassoon_A#1_v2_1");
    REQUIRE (audio.has_value());
    LoopSearch search { &audio->mono, audio->rate, 2288, 128656, 116.57385823708009 };
    const auto loops = findLoops (search);
    REQUIRE (loops.size() == 8);
    for (size_t i = 0; i < 8; ++i)
    {
        INFO ("rank " << i);
        CHECK (loops[i].start == expected[i][0]);
        CHECK (loops[i].end == expected[i][1]);
        CHECK (loops[i].crossfade == expected[i][2]);
    }
}

TEST_CASE ("Auto-loop: a steady tone loops over whole periods", "[analysis][autoloop]")
{
    // A harmonic tone of period 100 frames: every candidate's length is a whole number of periods, NCC ≈ 1,
    // the crossfade the corr rule's floor max (10 ms, 4P) and r ≈ 1.
    const double fs = 44100.0, f0 = fs / 100.0;
    std::vector<float> y ((size_t) (2.0 * fs));
    for (size_t i = 0; i < y.size(); ++i)
    {
        const auto t = (double) i / fs;
        y[i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * f0 * t) + 0.2 * std::sin (4.0 * std::numbers::pi * f0 * t + 0.3));
    }
    LoopSearch search { &y, fs, 4410, 80000, f0 };
    const auto loops = findLoops (search);
    REQUIRE_FALSE (loops.empty());
    for (const auto& l : loops)
    {
        INFO (l.start << " … " << l.end);
        CHECK ((l.end - l.start) % 100 == 0);
        CHECK (l.ncc > 0.99999f);
        CHECK (l.r > 0.9999f);
        CHECK (l.crossfade == 441);
    }
    // Longer loops first within the best bucket.
    CHECK (loops[0].end - loops[0].start >= loops.back().end - loops.back().start);
}

TEST_CASE ("Auto-loop: no candidate in silence or a stable part too short", "[analysis][autoloop]")
{
    std::vector<float> silence (88200, 0.0f);
    LoopSearch search { &silence, 44100.0, 4410, 80000, 0.0 };
    CHECK (findLoops (search).empty());

    std::vector<float> tone (88200);
    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = (float) std::sin (0.05 * (double) i);
    LoopSearch tooShort { &tone, 44100.0, 1000, 5000, 350.0 };
    CHECK (findLoops (tooShort).empty());
}

TEST_CASE ("Auto-loop: the correlated crossfade keeps power for its r", "[analysis][autoloop]")
{
    // Fink, Holters & Zölzer eq. 13: w² + 2r·w·wᵢ + wᵢ² = 1 at every α. A gain stays ≤ 1 for r ≥ 0; at the clamp
    // r = −0.5 it peaks at 2/√3 (+1.25 dB, α = 2/3), which anti-correlated sides need to keep their power.
    for (const double r : { -0.5, 0.0, 0.5, 0.87, 1.0 })
        for (const double alpha : { 0.0, 0.1, 0.5, 0.77, 1.0 })
        {
            const auto w = correlatedGain (alpha, r), wi = correlatedGain (1.0 - alpha, r);
            CHECK (std::abs (w * w + 2.0 * r * w * wi + wi * wi - 1.0) < 1.0e-12);
            CHECK (w <= (r >= 0.0 ? 1.0 : 2.0 / std::sqrt (3.0)) + 1.0e-12);
        }
}
