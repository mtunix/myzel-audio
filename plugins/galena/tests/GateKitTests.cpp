// The shared gate kit (common/testing/Gates.h, Signals.h) on known answers; it has no suite of its own
// (common/DESIGN.md, Tests and tools).

#include "common/dsp/FloatCompare.h"
#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

using namespace myzel::testing::gates;

namespace
{
    constexpr auto inf = std::numeric_limits<double>::infinity();
    constexpr auto notANumber = std::numeric_limits<double>::quiet_NaN();

    int runTool (MeasureTool& tool, std::vector<std::string> args)
    {
        args.insert (args.begin(), "TestMeasure");
        std::vector<char*> argv;
        for (auto& a : args)
            argv.push_back (a.data());
        return runMeasureTool (tool, (int) argv.size(), argv.data());
    }

    using Samples = std::vector<float>;

    Samples sine (double hz, int n, double amplitude, double phase = 0.0)
    {
        Samples x ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * hz * i / 48000.0 + phase));
        return x;
    }

    /** 0 before `at`, `level` from it on. */
    Samples step (int n, int at, float level = 1.0f)
    {
        Samples x ((size_t) n, 0.0f);
        std::fill (x.begin() + at, x.end(), level);
        return x;
    }

    /** A clipper's two steady outputs of a 110 Hz sine at twice the ceiling: hard at ±1, and a quadratic knee. */
    std::pair<Samples, Samples> clipped (int n)
    {
        Samples hard ((size_t) n), soft ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const auto x = 2.0 * std::sin (2.0 * std::numbers::pi * 110.0 * i / 48000.0);
            const auto a = std::abs (x);
            hard[(size_t) i] = (float) std::clamp (x, -1.0, 1.0);
            const auto g = a <= 0.5 ? a : (a >= 1.5 ? 1.0 : a - 0.5 * (a - 0.5) * (a - 0.5));
            soft[(size_t) i] = (float) std::copysign (g, x);
        }
        return { hard, soft };
    }

    /** A fresh folder for golden files, removed afterwards. */
    struct ScratchFolder
    {
        ScratchFolder() { folder.createDirectory(); }
        ~ScratchFolder() { folder.deleteRecursively(); }
        std::string path (const char* name) const { return folder.getChildFile (name).getFullPathName().toStdString(); }
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("gatekit-golden-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    };
}

TEST_CASE ("Gate kit: a gated row's verdict, NaN and the infinities", "[gatekit]")
{
    CHECK (gated ("g", "a", "inside", 0.5, 0.0, 0.0, 1.0, "").verdict == Verdict::pass);
    CHECK (gated ("g", "a", "on the bound", 1.0, 0.0, 0.0, 1.0, "").verdict == Verdict::pass);
    CHECK (gated ("g", "a", "outside", 1.5, 0.0, 0.0, 1.0, "").verdict == Verdict::fail);
    CHECK (gated ("g", "a", "NaN", notANumber, 0.0, -inf, inf, "").verdict == Verdict::fail);
    CHECK (gated ("g", "a", "-inf under a limit", -inf, -100.0, -inf, -100.0, "dB").verdict == Verdict::pass);
    CHECK (gated ("g", "a", "+inf over a floor", inf, 60.0, 60.0, inf, "dB").verdict == Verdict::pass);
    CHECK (gated ("g", "a", "+inf under a limit", inf, -100.0, -inf, -100.0, "dB").verdict == Verdict::fail);
    CHECK (atMost ("g", "a", "at most", -60.0, -60.0, "dB").verdict == Verdict::pass);
    CHECK (reported ("g", "a", "r", 3.0, "dB").verdict == Verdict::reported);
    CHECK (std::isnan (reported ("g", "a", "r", 3.0, "dB").target));
    CHECK (myzel::dsp::isExactly (reported ("g", "a", "r", 3.0, 2.0, "dB").target, 2.0));
    CHECK (notGated ("g", "a", "n", "not built: M2").verdict == Verdict::notGated);

    CHECK (passed ({ gated ("g", "a", "x", 0.5, 0.0, 0.0, 1.0, ""), reported ("g", "a", "r", 9.0, ""), notGated ("g", "a", "n", "") }));
    CHECK_FALSE (passed ({ gated ("g", "a", "x", 2.0, 0.0, 0.0, 1.0, "") }));
}

TEST_CASE ("Gate kit: bounds and the one-line description", "[gatekit]")
{
    CHECK (boundsText (gated ("g", "a", "x", 0.0, 0.0, -0.05, 0.05, "")) == "[-0.05, 0.05]");
    CHECK (boundsText (atMost ("g", "a", "x", -70.0, -60.0, "dB")) == "<= -60");
    CHECK (boundsText (gated ("g", "a", "x", 0.0, 0.0, -3.0, inf, "dB")) == ">= -3");
    CHECK (boundsText (gated ("g", "a", "x", 0.0, 0.0, 0.0, 0.0, "")) == "= 0");
    CHECK (boundsText (reported ("g", "a", "x", 0.0, "")).empty());
    CHECK (describe (atMost ("clicks", "Hard", "Ceiling sweep", -72.5, -60.0, "dB", "a note"))
           == "clicks | Hard | Ceiling sweep: -72.5 dB (target -60) <= -60 pass; a note");
}

TEST_CASE ("Gate kit: the row closest to its bounds", "[gatekit]")
{
    const std::vector<Row> rows { atMost ("g", "a", "far", -90.0, -60.0, "dB"), atMost ("g", "a", "near", -61.0, -60.0, "dB"),
                                  gated ("g", "a", "exact zero", 0.0, 0.0, 0.0, 0.0, "samples"), reported ("g", "a", "ignored", -59.0, "dB") };
    REQUIRE (worstRow (rows) != nullptr);
    CHECK (worstRow (rows)->item == "near");

    auto failing = rows;
    failing.push_back (atMost ("g", "a", "over", -50.0, -60.0, "dB"));
    CHECK (worstRow (failing)->item == "over");

    CHECK (worstRow ({ reported ("g", "a", "r", 1.0, "") }) == nullptr);
}

TEST_CASE ("Gate kit: jobs keep their order; a job that throws fails a row", "[gatekit]")
{
    std::vector<Job> jobs;
    for (int i = 0; i < 9; ++i)
        jobs.push_back ([i]
                        {
                            if (i == 4)
                                throw std::runtime_error ("broken");
                            return std::vector<Row> { reported ("g", "a", std::to_string (i), (double) i, "") };
                        });
    const auto rows = runJobs (jobs, 3);
    REQUIRE (rows.size() == 9);
    for (int i = 0; i < 9; ++i)
        CHECK (rows[(size_t) i].item == (i == 4 ? "broken" : std::to_string (i)));
    CHECK (rows[4].verdict == Verdict::fail);
    CHECK_FALSE (passed (rows));
}

TEST_CASE ("Gate kit: percentile, linear between ranks", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    CHECK_THAT (percentile ({ 4.0, 1.0, 3.0, 2.0 }, 50.0), WithinAbs (2.5, 1.0e-12));
    CHECK_THAT (percentile ({ 1.0, 2.0, 3.0, 4.0, 5.0 }, 90.0), WithinAbs (4.6, 1.0e-12));
    CHECK (myzel::dsp::isExactly (percentile ({ 7.0 }, 99.0), 7.0));
    CHECK (std::isnan (percentile ({}, 50.0)));
}

TEST_CASE ("Gate kit: the measure tool's arguments, exit status and TSV", "[gatekit]")
{
    auto quick = false;
    std::vector<std::string> ran;
    MeasureTool tool;
    tool.name = "TestMeasure";
    tool.usage = "TestMeasure GATE... [options]\n";
    tool.gates = { "good", "bad" };
    tool.all = { "good" };
    tool.run = [&] (const std::string& gate)
    {
        ran.push_back (gate);
        return std::vector<Row> { gated (gate, "a", "x", gate == "good" ? 0.5 : 2.0, 0.0, 0.0, 1.0, "") };
    };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--quick")
            quick = true;
        else if (a == "--level")
        {
            if (value() != "1")
                throw UsageError { "bad level" };
        }
        else
            return false;
        return true;
    };
    tool.tsvColumns = [] () -> std::vector<std::pair<std::string, std::string>> { return { { "device", "test" } }; };

    CHECK (runTool (tool, {}) == 2);
    CHECK (runTool (tool, { "good", "--unknown" }) == 2);
    CHECK (runTool (tool, { "good", "--level" }) == 2);
    CHECK (runTool (tool, { "good", "--level", "2" }) == 2);
    CHECK (ran.empty());

    CHECK (runTool (tool, { "all", "--quick", "--level", "1" }) == 0);
    CHECK (quick);
    CHECK (ran == std::vector<std::string> { "good" });

    const auto tsv = juce::File::createTempFile (".tsv");
    CHECK (runTool (tool, { "good", "bad", "--tsv", tsv.getFullPathName().toStdString() }) == 1);
    std::ifstream in (tsv.getFullPathName().toStdString());
    std::string header, first;
    std::getline (in, header);
    std::getline (in, first);
    CHECK (header == "gate\tdevice\tgroup\titem\tmeasured\ttarget\tlow\thigh\tunit\tverdict\tnote");
    CHECK (first.rfind ("good\ttest\ta\tx\t0.5\t", 0) == 0);
    tsv.deleteFile();
}

TEST_CASE ("Gate kit: held rows warn instead of failing", "[gatekit]")
{
    checkRows ({ gated ("g", "a", "x", 0.5, 0.0, 0.0, 1.0, ""), gated ("g", "a", "known", 2.0, 0.0, 0.0, 1.0, "") }, { "a | known" });
}

TEST_CASE ("Gate kit: the click crest of a steady sine is its own third difference", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    const auto x = sine (330.0, 48000, 0.25);
    const auto own = 20.0 * std::log10 (std::pow (2.0 * std::sin (std::numbers::pi * 330.0 / 48000.0), 3.0) * std::sqrt (2.0));
    CHECK_THAT (clickCrestDb (x), WithinAbs (own, 0.05));

    const std::vector<double> wide (x.begin(), x.end());
    CHECK (myzel::dsp::isExactly (clickCrestDb (wide, 100, 40000), clickCrestDb (x, 100, 40000)));
}

TEST_CASE ("Gate kit: a hard cut reads its step", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    // A unit step's third differences are 1, -2, 1: the peak is 2.
    const auto x = step (2000, 1000);
    CHECK_THAT (clickCrestDb (x, 0, 2000, 1.0), WithinAbs (20.0 * std::log10 (2.0), 1.0e-12));
    CHECK_THAT (clickCrestDb (x, 0, 2000), WithinAbs (20.0 * std::log10 (2.0 / std::sqrt (0.5)), 1.0e-12));

    // A 220 Hz sine cut to silence at its crest: far above any click limit.
    auto cut = sine (220.0, 4800, 0.5, std::numbers::pi / 2.0 - 2.0 * std::numbers::pi * 220.0 * 2400 / 48000.0);
    std::fill (cut.begin() + 2400, cut.end(), 0.0f);
    CHECK (clickCrestDb (cut, 0, 4800, 0.5 / std::sqrt (2.0)) > 0.0);
}

TEST_CASE ("Gate kit: silence reads a finite floor, an empty window +inf", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    const Samples silence (4800, 0.0f);
    CHECK (myzel::dsp::isExactly (clickCrestDb (silence), 0.0));
    CHECK_THAT (clickCrestDb (silence, 0, 4800, 0.5), WithinAbs (20.0 * std::log10 (1.0e-30 / 0.5), 1.0e-9));

    // No third difference to read: +inf, which fails every gate, with or without a reference.
    constexpr auto inf = std::numeric_limits<double>::infinity();
    CHECK (myzel::dsp::isExactly (clickCrestDb (Samples {}), inf));
    CHECK (myzel::dsp::isExactly (clickCrestDb (Samples {}, 0, wholeSignal, 0.5), inf));
    CHECK (myzel::dsp::isExactly (clickCrestDb (silence, 0, 3, 0.5), inf));

    // DC has no third difference: the peak's floor over its RMS, finite.
    const Samples dc (4800, 0.25f);
    CHECK (std::isfinite (clickCrestDb (dc)));
    CHECK (clickCrestDb (dc) < -500.0);
}

TEST_CASE ("Gate kit: the click window is clamped to the signal and reaches back three samples", "[gatekit]")
{
    const auto x = sine (330.0, 4800, 0.25);
    CHECK (myzel::dsp::isExactly (clickCrestDb (x, -500, 1 << 30), clickCrestDb (x, 0, 4800)));
    CHECK (myzel::dsp::isExactly (clickCrestDb (x), clickCrestDb (x, 0, 4800)));
    constexpr auto inf = std::numeric_limits<double>::infinity();
    CHECK (myzel::dsp::isExactly (clickCrestDb (x, 3000, 2000), inf));
    CHECK (myzel::dsp::isExactly (clickCrestDb (x, 9000, 9100), inf));
    CHECK (myzel::dsp::isExactly (clickCrestDb (x, 9000, 9100, 0.5), inf));

    // A window from the step's first sample on still sees its third difference there.
    const auto s = step (2000, 1000);
    CHECK_THAT (clickCrestDb (s, 1000, 1003, 1.0), Catch::Matchers::WithinAbs (20.0 * std::log10 (2.0), 1.0e-12));
    CHECK (clickCrestDb (s, 1003, 2000, 1.0) < -500.0);
    CHECK (clickCrestDb (s, 0, 1000, 1.0) < -500.0);
}

TEST_CASE ("Gate kit: a reference RMS replaces the window's", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    auto x = sine (330.0, 9600, 0.25);
    std::fill (x.begin() + 4800, x.end(), 0.0f);
    const auto steady = 0.25 / std::sqrt (2.0);
    const auto windowRms = steady / std::sqrt (2.0);
    CHECK_THAT (clickCrestDb (x, 0, 9600, steady) - clickCrestDb (x, 0, 9600), WithinAbs (20.0 * std::log10 (windowRms / steady), 1.0e-3));
}

TEST_CASE ("Gate kit: a 220 Hz sine cut or faded at a zero crossing reads against its steady RMS", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    // Agate's reference figures (plugins/agate/src/dsp/engine/NOTES.md, Click-free events): a sine at 0.5, 48 kHz.
    constexpr int n = 24000, zero = 10000;
    const auto rms = 0.5 / std::sqrt (2.0);
    const auto steady = sine (220.0, n, 0.5, -2.0 * std::numbers::pi * 220.0 * zero / 48000.0);
    CHECK_THAT (clickCrestDb (steady, 0, n, rms), WithinAbs (-89.4, 0.3));

    auto cut = steady;
    std::fill (cut.begin() + zero, cut.end(), 0.0f);
    CHECK_THAT (clickCrestDb (cut, zero - 240, zero + 2400, rms), WithinAbs (-27.8, 0.3));

    for (const auto& [ms, expected] : { std::pair { 2.0, -74.5 }, std::pair { 6.0, -87.7 } })
    {
        auto faded = steady;
        const auto length = (int) (ms * 0.001 * 48000.0);
        for (int i = zero; i < n; ++i)
        {
            const auto t = (i - zero) / (double) length;
            faded[(size_t) i] *= t >= 1.0 ? 0.0f : (float) (0.5 + 0.5 * std::cos (std::numbers::pi * t));
        }
        INFO (ms << " ms");
        CHECK_THAT (clickCrestDb (faded, zero - 240, zero + length + 2400, rms), WithinAbs (expected, 0.3));
    }
}

TEST_CASE ("Gate kit: a small gain step clicks where a 20 ms raised-cosine fade of 20 dB does not", "[gatekit]")
{
    constexpr int n = 48000;
    const auto x = sine (330.0, n, 0.25);
    auto stepped = x, faded = x;
    for (int i = n / 2; i < n; ++i)
    {
        stepped[(size_t) i] = (float) (x[(size_t) i] * std::pow (10.0, -0.5 / 20.0));
        const auto u = std::min (1.0, (i - n / 2) / 960.0);
        faded[(size_t) i] = (float) (x[(size_t) i] * std::pow (10.0, -20.0 * 0.5 * (1.0 - std::cos (std::numbers::pi * u)) / 20.0));
    }
    CHECK (clickCrestDb (stepped) > -60.0);
    CHECK (clickCrestDb (faded) <= -60.0);
}

TEST_CASE ("Gate kit: a switch's click excess against steady renders", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    constexpr int n = 48000, at = 24000, fade = 960;
    const auto [hard, soft] = clipped (n);

    // Why a clipper's switches are read against steady renders: its corners alone read -31 dB.
    CHECK_THAT (clickCrestDb (hard), WithinAbs (-30.96, 0.01));

    Samples faded = hard;
    for (int i = at; i < n; ++i)
    {
        const auto w = std::min (1.0, (i - at) / (double) fade);
        const auto shaped = 0.5 - 0.5 * std::cos (std::numbers::pi * w);
        faded[(size_t) i] = (float) ((1.0 - shaped) * hard[(size_t) i] + shaped * soft[(size_t) i]);
    }
    Samples louder (hard);
    for (auto& v : louder)
        v = (float) (v * std::pow (10.0, 0.5 / 20.0));
    // The cut and the gain step where Hard and Soft differ most (on a clipped top).
    auto worstCut = at;
    auto widest = 0.0f;
    for (int i = at; i < at + 48000 / 110; ++i)
        if (std::abs (hard[(size_t) i] - soft[(size_t) i]) > widest)
        {
            widest = std::abs (hard[(size_t) i] - soft[(size_t) i]);
            worstCut = i;
        }
    Samples cutWorst = hard, stepped = hard;
    for (int i = worstCut; i < n; ++i)
    {
        cutWorst[(size_t) i] = soft[(size_t) i];
        stepped[(size_t) i] = louder[(size_t) i];
    }
    // The same hard clip after a 0.4 % DC offset fades in: its corners move a fraction of a sample.
    Samples shifted ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const auto offset = 0.004 * std::min (1.0, std::max (0.0, (i - at) / (double) fade));
        shifted[(size_t) i] = (float) std::clamp (2.0 * std::sin (2.0 * std::numbers::pi * 110.0 * i / 48000.0) + offset, -1.0, 1.0);
    }

    CHECK (clickExcessDb (faded, hard, soft, 0, n) <= -60.0);
    CHECK (clickExcessDb (cutWorst, hard, soft, 0, n) > -60.0);
    CHECK (clickExcessDb (stepped, hard, louder, 0, n) > -60.0);
    CHECK (clickExcessDb (shifted, hard, hard, 0, n) <= -60.0);
    CHECK (clickExcessDb (hard, hard, soft, 0, n) <= -290.0);

    // Clamped to the shortest of the three: a cut past the end of a steady render is not read.
    const Samples shortHard (hard.begin(), hard.begin() + at);
    CHECK (clickExcessDb (cutWorst, shortHard, soft, 0, n) <= -290.0);
    CHECK (myzel::dsp::isExactly (clickExcessDb (cutWorst, hard, soft, -100, n + 100), clickExcessDb (cutWorst, hard, soft, 0, n)));
}

TEST_CASE ("Gate kit: a golden file is recorded, then matched", "[gatekit]")
{
    ScratchFolder scratch;
    const auto path = scratch.path ("nested/tone.f32");
    const auto out = sine (1000.0, 4800, 0.5);

    const auto recorded = compareGolden (out, path, -60.0, true);
    CHECK (recorded.status == GoldenResult::Status::recorded);
    CHECK (recorded.passed);
    CHECK (juce::File (path).getSize() == (juce::int64) (out.size() * sizeof (float)));

    const auto matched = checkGolden (out, path, -60.0, false);
    CHECK (matched.status == GoldenResult::Status::compared);
    CHECK (matched.measured <= -290.0);
    CHECK (matched.golden == out);
}

TEST_CASE ("Gate kit: a golden mismatch fails at the caller's limit and scale", "[gatekit]")
{
    using Catch::Matchers::WithinAbs;
    ScratchFolder scratch;
    const auto path = scratch.path ("tone.f32");
    const auto golden = sine (1000.0, 4800, 0.5), reference = sine (1000.0, 4800, 0.6, 0.2);
    REQUIRE (compareGolden (golden, path, -60.0, true).passed);

    // 1 % louder: the error is 40 dB under the golden.
    Samples louder (golden);
    for (auto& v : louder)
        v *= 1.01f;
    const auto off = compareGolden (louder, path, -60.0, false);
    CHECK (off.status == GoldenResult::Status::compared);
    CHECK_FALSE (off.passed);
    CHECK_THAT (off.measured, WithinAbs (-40.0, 0.01));
    CHECK (compareGolden (louder, path, -30.0, false).passed);

    // A thousandth of what the processing changed reads -60 dB against the change.
    Samples nudged (golden);
    for (size_t i = 0; i < nudged.size(); ++i)
        nudged[i] = (float) (golden[i] + 1.0e-3 * ((double) reference[i] - golden[i]));
    const auto changed = compareGolden (nudged, path, -59.9, false, GoldenScale::changedEnergy, reference);
    CHECK (changed.passed);
    CHECK_THAT (changed.measured, WithinAbs (-60.0, 0.05));
    CHECK_FALSE (compareGolden (nudged, path, -60.1, false, GoldenScale::changedEnergy, reference).passed);

    // The worst sample, in the signal's units.
    Samples spiked (golden);
    spiked[100] += 2.0e-3f;
    const auto worst = compareGolden (spiked, path, 1.0e-3, false, GoldenScale::worstSample);
    CHECK_FALSE (worst.passed);
    CHECK_THAT (worst.measured, WithinAbs (2.0e-3, 1.0e-6));
    CHECK (compareGolden (golden, path, 1.0e-3, false, GoldenScale::worstSample).passed);
}

TEST_CASE ("Gate kit: a missing golden, one of another length, or nothing to scale by fails", "[gatekit]")
{
    ScratchFolder scratch;
    const auto path = scratch.path ("tone.f32");
    const auto out = sine (1000.0, 4800, 0.5);

    const auto missing = compareGolden (out, path, -60.0, false);
    CHECK (missing.status == GoldenResult::Status::missing);
    CHECK_FALSE (missing.passed);
    CHECK (std::isinf (missing.measured));
    CHECK (missing.message.find (path) != std::string::npos);

    REQUIRE (compareGolden (out, path, -60.0, true).passed);
    const Samples shorter (out.begin(), out.end() - 1);
    Samples longer (out);
    longer.push_back (0.0f);
    CHECK (compareGolden (shorter, path, -60.0, false).status == GoldenResult::Status::wrongLength);
    CHECK (compareGolden (longer, path, -60.0, false).status == GoldenResult::Status::wrongLength);
    CHECK_FALSE (compareGolden (longer, path, -60.0, false).passed);

    CHECK (compareGolden (out, path, -60.0, false, GoldenScale::changedEnergy, shorter).status == GoldenResult::Status::unscaled);
    CHECK (compareGolden (out, path, -60.0, false, GoldenScale::changedEnergy, out).status == GoldenResult::Status::unscaled);

    const auto silentPath = scratch.path ("silence.f32");
    const Samples silence (4800, 0.0f);
    REQUIRE (compareGolden (silence, silentPath, -60.0, true).passed);
    CHECK_FALSE (compareGolden (silence, silentPath, -60.0, false).passed);
}
