// MulberryMeasure: renders each machine through the real chain and measures the quality gates of
// PLAN.md (Measurement and quality gates), one table per machine. The gates live in
// tests/support/GateRows.h, shared with the machines' tests; this prints them in full. Pure DSP,
// no JUCE.
//
//     MulberryMeasure all                     every machine, every gate
//     MulberryMeasure reel loop               these machines
//     MulberryMeasure all --quick             the machines' own circuits, without the long gates
//     MulberryMeasure drum --only flutter     one group of gates
//     MulberryMeasure --help                  every option

#include "support/GateRows.h"

#include <cstdlib>
#include <functional>

using namespace mulberry;
using namespace mulberry::gates;

namespace
{
    constexpr auto usage = R"(MulberryMeasure MACHINE... [options]

Machines: clean, rack, bucket, oilcan, loop, reel, drum, delta; all: every one. Each runs every gate of PLAN.md
(Measurement and quality gates) with its settings from tests/support/GateRows.h (gateOptions()):
  time       Clean's first echo within 0.1 sample, the others' mean echo time within 0.1 %, 44.1 ... 192 kHz
  loss       per-repeat loss per octave band against the predicted loop loss, within 0.2 dB
  drive      Drive loudness (pink, hit) on every circuit; Drive and Circuit jumps without a click; the loop
             independent of Drive
  flutter    AES6 flutter below the still limit at Wobble 0, within 20 % of the target at nominal Wobble
  glide      a 300 -> 450 ms Time jump without a click
  aliasing   7 kHz at -1 dBFS, 44.1 kHz: Drive 0, Drive 5 on every circuit (Drive 10 reported)
  thd        THD at 1 kHz, Drive 0 (reported)
  stability  120 % square stress in every mode, the runaway and its pull-back, trails decaying at 100 %,
             exact silence at Noise 0
  hold       Hold 60 s: band drift and the seam
  rates      per-repeat loss at 44.1, 96 and 192 kHz against 48 kHz
  cpu        Single against the budget, Pattern with 16 steps added

Options
  --quick            Drive's loudness and aliasing on the machine's own circuit; no thd, stability, hold or rates
  --only NAME        one group of gates (repeatable): time, loss, drive, flutter, glide, aliasing, thd, stability,
                     hold, rates, cpu
  --jobs N           worker threads (default 2); cpu runs alone after the others
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    struct Options
    {
        bool quick = false;
        int jobs = 2;
        std::vector<std::string> only;
    };
}

int main (int argc, char** argv)
{
    Options o;
    kit::MeasureTool tool;
    tool.name = "MulberryMeasure";
    tool.usage = usage;
    for (const auto& m : machineInfos)
    {
        tool.gates.push_back (m.key);
        tool.all.push_back (m.key);
    }
    tool.run = [&] (const std::string& key)
    {
        for (const auto& m : machineInfos)
            if (key == m.key)
                return machineRows (m.machine, o.quick, o.jobs, o.only);
        return std::vector<Row> {};
    };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--only")
        {
            const auto v = value();
            const std::vector<std::string> groups { "time", "loss", "drive", "flutter", "glide", "aliasing", "thd", "stability", "hold", "rates", "cpu" };
            if (std::find (groups.begin(), groups.end(), v) == groups.end())
                throw kit::UsageError { "unknown group of gates " + v };
            o.only.push_back (v);
        }
        else
            return false;
        return true;
    };
    tool.header = [&] { return kit::format ("%s, %d jobs, load average %.2f", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage()); };
    return kit::runMeasureTool (tool, argc, argv);
}
