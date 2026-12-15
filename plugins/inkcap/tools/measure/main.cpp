// InkcapMeasure: renders through the real chain and measures the quality gates of PLAN.md
// (Measurement and quality gates). The gates live in tests/support/GateRows.h, shared with the
// chain suite; this prints them in full. Pure DSP, no JUCE.
//
//     InkcapMeasure all --jobs 2        every gate but cpu, full grids
//     InkcapMeasure all --quick         the reduced grids the chain suite runs
//     InkcapMeasure null mix            these gates
//     InkcapMeasure cpu                 the performance budget
//     InkcapMeasure --help              every option

#include "support/GateRows.h"

#include <cstdlib>
#include <functional>

using namespace inkcap;
using namespace inkcap::gates;

namespace
{
    constexpr auto usage = R"(InkcapMeasure GATE... [options]

Gates (PLAN.md, Measurement and quality gates)
  latency      the reported latency is the 2x pair's 3 and Warble's rest of 6, at 44.1 ... 192 kHz
  null         Damage 0 is the aligned dry to the bit: each module alone, every module on at every Amount, Glitch type,
               Chaos and Mix 100 and 37 %, every rate
  determinism  the same render for block sizes 1 ... 4096; from bar 17 against bar 17 of a render from bar 1, after
               500 ms, within -80 dB (each Glitch type, Room's Closet)
  periodic     Chaos 0: Glitch's events repeat with its pattern's period; Warble is a pure LFO (residual <= 3 %)
  clicks       the 3rd-difference crest on a 330 Hz sine <= -60 dB: Glitch's event edges, Bypass, Mix, Output, Warble,
               seed and Damage changes (Glitch, Hiss and Bits off)
  silence      Hiss off and silence in: exact silence once the longest Hall and Spring decay, no subnormal
  tempo        Glitch's events on the grid to the sample at 60-200 BPM, with swing
  match        pink noise's loudness within +-1 dB with Match on, each module alone, every type, Damage 25 ... 100 %
  mix          Mix 50 % within 1 dB of the in-phase sum of wet and dry to 0.4 fs, Crush and Bits, 44.1 and 48 kHz
  cpu          % of one core at 48 kHz stereo against PLAN's budget (idle, the default types, the heaviest, Crush Tape)
  all          every gate but cpu

Options
  --quick            the reduced grids the chain suite (InkcapTests_chain) runs
  --jobs N           worker threads (default 2)
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "latency") return latencyRows (o);
        if (gate == "null") return nullRows (o);
        if (gate == "determinism") return determinismRows (o);
        if (gate == "periodic") return periodicRows (o);
        if (gate == "clicks") return clickRows (o);
        if (gate == "silence") return silenceRows (o);
        if (gate == "tempo") return tempoRows (o);
        if (gate == "match") return matchRows (o);
        if (gate == "mix") return mixRows (o);
        return cpuRows (o);
    }
}

int main (int argc, char** argv)
{
    Options o;
    kit::MeasureTool tool;
    tool.name = "InkcapMeasure";
    tool.usage = usage;
    tool.gates = { "latency", "null", "determinism", "periodic", "clicks", "silence", "tempo", "match", "mix", "cpu" };
    tool.all = { "latency", "null", "determinism", "periodic", "clicks", "silence", "tempo", "match", "mix" };
    tool.run = [&] (const std::string& gate) { return run (gate, o); };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else
            return false;
        return true;
    };
    tool.header = [&] { return kit::format ("%s, %d jobs, load average %.2f", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage()); };
    return kit::runMeasureTool (tool, argc, argv);
}
