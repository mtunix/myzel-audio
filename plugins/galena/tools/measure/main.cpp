// GalenaMeasure: renders signals through Galena's processor, its controls set through the
// parameters and the oversampling state as a host sets them, and measures the gates of PLAN.md
// (Measurement and quality gates) with the methods and limits of src/dsp/clip/NOTES.md. The
// measurements live in tests/support, shared with tests/GateTests.cpp; this prints them in full.
//
//     GalenaMeasure all --jobs 2                 every gate but perf, full grids
//     GalenaMeasure aliasing --rate 44100        one gate at one rate
//     GalenaMeasure determinism --update-golden  re-record the goldens (an intended sound change only)
//     GalenaMeasure listen --out DIR             the listening kit
//     GalenaMeasure finalstages-listen --out DIR #48's candidates for listening
//     GalenaMeasure --help                       every option

#include "FinalStages.h"
#include "support/MeasureKit.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <cstdlib>
#include <functional>

using namespace galena;
using namespace galena::measure;
using myzel::testing::gates::UsageError;

namespace
{
    constexpr auto usage = R"(GalenaMeasure GATE... [options]

Gates (PLAN.md, Measurement and quality gates; src/dsp/clip/NOTES.md, Gates)
  ceiling      no sample after the safety clip above the c it used, every mode x factor x filter x rate: sweeps,
               squares, impulse trains, white and low-passed noise, the corpus, an automated Ceiling
  residue      what the safety clip removes: its peak against 20 log10 (sum|h| - 1) of the factor's decimator (Warm: with
               the DC blocker), pre-clip peaks and RMS reported (the same renders as ceiling)
  aliasing     non-harmonic content of 1-15 kHz sines 12 dB over the Ceiling before the safety clip, at NOTES's limits per
               mode and factor; after it reported
  passband     idle: Off bit-identical to the input delayed by T (Hard, Soft, Smooth); oversampled within +-0.01 dB to
               20 kHz; Linear's phase a pure delay of T; Minimum's group delay at 100 Hz as tabled
  autogain     exactly -Ceiling dB to float precision; under an automated Ceiling the output at or under the 0 dBFS input
  delta        Output + Delta against the down-sampled linear part within -100 dB; Delta exactly 0 below the knee
  clicks       Ceiling sweeps, mode, factor, Live/Render, Filter, Bypass, Delta, Auto Gain: no step above -60 dB re the
               programme (Basalt's third difference, read against steady renders)
  latency      the reported latency is the table's and the measured delay of every factor; Live and Render alike
  determinism  the goldens (tests/golden) per mode at 4x Linear and 16x Minimum; bit-identity across block sizes
  perf         % of one core at 48 kHz against PLAN's budget (a failing row above load average 2 is void)
  selftest     every measurement on a known answer; ADAA1 and ADAA2 against an exact reference
  listen       the listening kit: the excerpts per mode at -3, -6, -12 dB and Delta, as WAV in --out
  finalstages  study (NOTES, Final stages against the safety clip): candidates for the stage after the down-sampler
               on sines and programme; finalstages.csv, finalstages_sines.csv (and, in full, finalstages_cpu.csv) in --out
  finalstages-listen
               #48's candidates (today's safety clip, the margins, the true-peak limiter) on the corpus, pink noise, a
               sweep and high tones, as WAV in --out, as rendered and RMS-matched, with a README; default 44.1 and 48 kHz,
               both filters, Hard and Warm, 16x (--rate, --filter, --mode, --factor narrow or widen it; --quick: 48 kHz)
  all          selftest, ceiling, residue, aliasing, passband, autogain, delta, clicks, latency, determinism

Options
  --quick            the reduced grids CI runs
  --jobs N           worker threads (default 2)
  --rate HZ          a rate (repeatable; default each gate's: 44.1, 48 and 96 kHz in full)
  --filter NAME      linear or minimum (repeatable; default both)
  --mode NAME        hard, soft, smooth, warm (repeatable; default all)
  --factor N         a factor index 0-5: Off, 2x, 4x, 8x, 16x, 32x (repeatable; default every one the rate allows)
  --corpus DIR       the excerpts (default plugins/galena/tests/corpus)
  --golden DIR       the goldens (default plugins/galena/tests/golden)
  --update-golden    determinism: re-record the goldens
  --out DIR          listen, finalstages, finalstages-listen: where to write the kit, the CSVs or the WAVs
  --cpu N            perf: pin the measuring thread to core N
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "ceiling") return ceiling (o);
        if (gate == "residue") return residue (o);
        if (gate == "aliasing") return aliasing (o);
        if (gate == "passband") return passband (o);
        if (gate == "autogain") return autoGain (o);
        if (gate == "delta") return delta (o);
        if (gate == "clicks") return clicks (o);
        if (gate == "latency") return latency (o);
        if (gate == "determinism") return determinism (o);
        if (gate == "perf") return perf (o);
        if (gate == "listen") return listen (o);
        if (gate == "finalstages") return finalStages (o);
        if (gate == "finalstages-listen") return finalStagesListen (o);
        return selfTest (o);
    }

    bool option (Options& o, const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--rate")
        {
            const auto rate = std::atof (value().c_str());
            if (rate < 8000.0 || rate > 384000.0)
                throw UsageError { "rate out of range" };
            o.rates.push_back (rate);
        }
        else if (a == "--filter")
        {
            const auto v = value();
            if (v != "linear" && v != "minimum")
                throw UsageError { "unknown filter " + v };
            o.filters.push_back (v == "linear" ? OversamplingFilter::linear : OversamplingFilter::minimum);
        }
        else if (a == "--mode")
        {
            const auto v = value();
            const std::vector<std::string> names { "hard", "soft", "smooth", "warm" };
            const auto it = std::find (names.begin(), names.end(), v);
            if (it == names.end())
                throw UsageError { "unknown mode " + v };
            o.modes.push_back (static_cast<Mode> (it - names.begin()));
        }
        else if (a == "--factor")
        {
            const auto v = std::atoi (value().c_str());
            if (v < 0 || v >= numOversamplingFactors)
                throw UsageError { "factor index out of range" };
            o.factors.push_back (v);
        }
        else if (a == "--corpus")
            o.corpusDir = value();
        else if (a == "--golden")
            o.goldenDir = value();
        else if (a == "--update-golden")
            o.updateGolden = true;
        else if (a == "--out")
            o.outDir = value();
        else if (a == "--cpu")
            o.cpu = std::atoi (value().c_str());
        else
            return false;
        return true;
    }
}

int main (int argc, char** argv)
{
    // The processor's parameters and their attachments expect JUCE's message manager to exist.
    const juce::ScopedJuceInitialiser_GUI juce;

    Options o;
    myzel::testing::gates::MeasureTool tool;
    tool.name = "GalenaMeasure";
    tool.usage = usage;
    tool.gates = { "ceiling", "residue", "aliasing", "passband", "autogain", "delta", "clicks", "latency", "determinism", "perf", "selftest",
                   "listen", "finalstages", "finalstages-listen" };
    tool.all = { "selftest", "ceiling", "residue", "aliasing", "passband", "autogain", "delta", "clicks", "latency", "determinism" };
    tool.run = [&] (const std::string& gate) { return run (gate, o); };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value) { return option (o, a, value); };
    tool.header = [&] { return kit::format ("%s, %d jobs, load average %.2f", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage()); };
    return myzel::testing::gates::runMeasureTool (tool, argc, argv);
}
