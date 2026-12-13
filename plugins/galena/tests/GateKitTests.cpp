// The shared gate-row kit (common/testing/Gates.h) on known answers; it has no suite of its own
// (common/DESIGN.md, Tests and tools).

#include "common/dsp/FloatCompare.h"
#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_core/juce_core.h>

#include <fstream>
#include <limits>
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
