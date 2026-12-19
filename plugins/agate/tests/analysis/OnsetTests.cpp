// Onsets (src/dsp/analysis/NOTES.md, Slicing, Tests): SuperFlux and its peak picking against the M0
// prototype on the committed E-GMD excerpts (prototypes/m2/analysis-time/ref_onsets.py), and the
// slice start on a known click.

#include "AnalysisKit.h"

#include "dsp/analysis/Onsets.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate::analysis;

namespace
{
    struct Expected
    {
        const char* excerpt;
        double f;
        std::vector<std::int64_t> frames;     // the prototype's detections at δ 0.4, ODF frames
    };

    std::vector<double> referenceOnsets (const char* excerpt)
    {
        const auto rows = kit::readTsv (kit::testDataDir().getChildFile ("corpus").getChildFile (juce::String (excerpt) + ".onsets.tsv"));
        std::vector<double> t;
        for (const auto& row : rows)
            t.push_back (std::stod (row.at ("time")));
        return combineOnsets (t, 0.03);
    }
}

TEST_CASE ("Onsets: SuperFlux on the E-GMD excerpts as the prototype picks them", "[analysis][onsets]")
{
    const Expected cases[] {
        { "egmd-1_funk-groove1_138_beat_4-4_53-eda000", 0.8052,
          { 2, 39, 85, 154, 197, 217, 236, 260, 333, 353, 396, 440, 503, 543, 566, 587, 608, 680, 700, 742, 783, 849, 890, 913, 958, 1001, 1064, 1082, 1105, 1129, 1195 } },
        { "egmd-11_rock_100_beat_4-4_56-dea9cc", 0.9630,
          { 2, 58, 120, 148, 181, 211, 239, 272, 302, 327, 356, 414, 476, 538, 599, 662, 692, 720, 751, 780, 810, 839, 867, 898, 956, 1082, 1142, 1174 } },
        { "egmd-117_rock_95_beat_4-4_8-36a6e8", 0.8750,
          { 55, 118, 181, 223, 237, 252, 285, 314, 344, 376, 407, 441, 471, 503, 566, 589, 623, 686, 814, 880, 945, 976, 1006, 1040, 1067, 1093, 1129, 1192 } },
    };

    for (const auto& c : cases)
    {
        const auto audio = kit::loadExcerpt (c.excerpt);
        REQUIRE (audio.has_value());
        int lag = 0;
        const auto odf = superFlux (audio->mono, audio->rate, &lag);
        const auto picked = pickOnsets (odfPeaks (odf), deltaOf (50.0));
        const auto score = scoreOnsets (onsetSeconds (picked), referenceOnsets (c.excerpt), 0.05);
        INFO (c.excerpt);
        CHECK (lag == 2);
        CHECK (odf.size() == 1200);
        CHECK (picked == c.frames);
        CHECK (std::abs (score.f - c.f) < 0.02);
    }
}

TEST_CASE ("Onsets: sensitivity maps to delta, doubling per 12.5 %", "[analysis][onsets]")
{
    CHECK (std::abs (deltaOf (50.0) - 0.4) < 1.0e-12);
    CHECK (std::abs (deltaOf (100.0) - 0.025) < 1.0e-12);
    CHECK (std::abs (deltaOf (0.0) - 6.4) < 1.0e-12);
    CHECK (std::abs (deltaOf (62.5) - 0.2) < 1.0e-12);
}

TEST_CASE ("Onsets: picking keeps 30 ms between onsets and a stored peak list serves every sensitivity", "[analysis][onsets]")
{
    std::vector<OdfPeak> peaks { { 10, 1.0 }, { 14, 2.0 }, { 17, 0.3 }, { 30, 0.5 }, { 36, 0.9 }, { 37, 5.0 } };
    // 14 is 4 frames (20 ms) after 10; 36 is 6 frames (30 ms, not more) after 30.
    CHECK (pickOnsets (peaks, 0.4) == std::vector<std::int64_t> { 10, 30, 37 });
    CHECK (pickOnsets (peaks, 1.5) == std::vector<std::int64_t> { 14, 37 });
}

TEST_CASE ("Onsets: a slice starts before its onset, in the quiet before it, at a zero crossing", "[analysis][onsets]")
{
    // A low tone, then a 1 kHz burst from frame 22050: the slice start lies in the quiet just before the burst.
    const double fs = 44100.0;
    std::vector<float> y (44100, 0.0f);
    for (size_t i = 0; i < y.size(); ++i)
        y[i] = (float) (1.0e-4 * std::sin (0.37 * (double) i));
    for (size_t i = 22050; i < y.size(); ++i)
        y[i] += (float) (0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * (double) (i - 22050) / fs) * std::exp (-(double) (i - 22050) / 8000.0));

    const auto odf = superFlux (y, fs);
    const auto picked = pickOnsets (odfPeaks (odf), 0.4);
    // The burst's onset near frame 100 (22050 / 220.5) first; the file's cut end may give another.
    REQUIRE_FALSE (picked.empty());
    CHECK (std::abs (picked[0] - 100) <= 3);
    const auto start = sliceStart (y, fs, picked[0]);
    CHECK (start <= 22050);
    CHECK (start >= 22050 - 88);
}

TEST_CASE ("Onsets: the F-measure matches each reference once", "[analysis][onsets]")
{
    const auto s = scoreOnsets ({ 0.10, 0.12, 0.50, 0.90 }, { 0.11, 0.52, 0.70 }, 0.05);
    CHECK (s.truePositives == 2);
    CHECK (s.falsePositives == 2);
    CHECK (s.falseNegatives == 1);
    CHECK (std::abs (s.f - 2.0 * 0.5 * (2.0 / 3.0) / (0.5 + 2.0 / 3.0)) < 1.0e-12);
    CHECK (combineOnsets ({ 0.0, 0.02, 0.029, 0.07 }) == std::vector<double> { 0.0, 0.07 });
}
