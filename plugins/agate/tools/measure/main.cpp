// AgateMeasure: renders signals through Agate's real engine (and its processor where a gate says
// so) and measures the gates of PLAN.md (Gates 1–7 and 12) with the rows of the area NOTES
// (src/dsp/player, stream and engine NOTES.md, Gates). The measurements live in tests/support,
// shared with tests/GateTests.cpp; this prints them in full.
//
//     AgateMeasure all                   identity, aliasing, passband, clicks, seams, determinism: the full grids
//     AgateMeasure clicks --quick        one gate on CI's grid
//     AgateMeasure stream --voices 128   Gate 6 with another size
//     AgateMeasure selftest              every measurement against a known answer
//     AgateMeasure --help                every option

#include "support/Measure.h"
#include "support/MeasureKit.h"

#include "dsp/stream/Loader.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <cstdlib>
#include <functional>

using namespace agate::measure;
using myzel::testing::gates::UsageError;

namespace
{
    constexpr auto usage = R"(AgateMeasure GATE... [options]

Gates
  identity     Gate 1: a zone at its root plays its file to the bit (sign included, FTZ and DAZ on) and exact zeros
               after it; mono and stereo, 16, 24 and 32-bit float, every tier, blocks 1, 7, 64, 512 and random,
               resident and streaming, Main, Out 2 and Out 2 off; through the engine and through the processor
  aliasing     Gate 2: worst spur of steady sines, -24 ... +36 st and r = 1.02, 1.09, files at 44.1, 48, 96 kHz,
               every tier, through the engine; the log sweep reported
  passband     Gate 3: the fundamental's gain to the band edge at 0 and -12 st, every tier, through the engine
  clicks       Gate 4: 3rd-difference crest of a 220 Hz sine sample <= -60 dB at every voice event, 44.1, 48, 96 kHz,
               blocks 1, 64, 512; underrun, mute, edit and the other rows reported
  seams        Gate 5: periodic loops through the engine (X = 0 bit-exact, crossfaded <= -130 dB, alternate <= -115);
               the committed VSCO loops with and without their crossfade and under modulation, the analysis seam metrics
  stream       Gate 6: 64 voices streaming through the engine from the fault-injecting reader (2 +- 2 ms a read),
               paced in real time: 0 underruns; a 3 s stall (one fade and one count per voice, the fade's crest);
               a failing file; no allocation on the audio thread
  determinism  Gate 7: the 20 s event script through the processor at blocks 1, 7, 64, 512 and random, all 18
               channels to the bit, per tier, and against the goldens (tests/golden)
  perf         Gate 12: cycles per voice per tier at r = 0.5, 1 (the copy path, reported), 1.02, 2, 4 through the
               engine; 64 voices streaming files from disk with the loader's CPU and the worst time to empty
               (run with --cpu on a P-core and the load average at or below 2)
  selftest     the measurements on known answers
  golden       Gate 7's goldens alone (with --update-golden: re-record them, for an intended sound change only)
  all          identity, aliasing, passband, clicks, seams, determinism (stream and perf run on their own)

Options
  --quick            the reduced grids CI runs
  --jobs N           worker threads for the engine-only grids (default 2; the processor's rows run one at a time)
  --rate HZ          host rate (repeatable): replaces a gate's own list
  --corpus DIR       the committed excerpts (default plugins/agate/tests/corpus)
  --golden DIR       the goldens (default plugins/agate/tests/golden)
  --update-golden    golden: write the goldens instead of comparing
  --voices N         stream, perf: voices of the nominal row (default 64)
  --head FRAMES      stream: the preloaded head (default 32768)
  --workers N        stream: loader workers (default 2, at most 4)
  --cpu N            perf: pin the measuring thread to core N (the loader and the disk row stay unpinned)
  --seconds S        stream, perf: length of the nominal row (default 60; --quick 8)
  --stall-ms MS      stream: the stall (default 3000)
  --dump DIR         clicks writes each render (Main L, Out 2 L interleaved) to DIR as float32 for checking a row by hand
  --tsv FILE         every row as TSV (- for stdout)
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "identity")
            return identity (o);
        if (gate == "aliasing")
            return aliasing (o);
        if (gate == "passband")
            return passband (o);
        if (gate == "clicks")
            return clicks (o);
        if (gate == "seams")
            return seams (o);
        if (gate == "stream")
            return streaming (o);
        if (gate == "determinism")
            return determinism (o);
        if (gate == "perf")
            return perf (o);
        if (gate == "golden")
            return goldens (o);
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
            o.hostRates.push_back (rate);
        }
        else if (a == "--corpus")
            o.corpusDir = value();
        else if (a == "--golden")
            o.goldenDir = value();
        else if (a == "--update-golden")
            o.updateGolden = true;
        else if (a == "--voices")
            o.voices = std::max (1, std::atoi (value().c_str()));
        else if (a == "--head")
            o.head = std::max (4096LL, std::atoll (value().c_str()));
        else if (a == "--workers")
            o.workers = std::clamp (std::atoi (value().c_str()), 1, agate::stream::maxLoaderWorkers);
        else if (a == "--cpu")
            o.cpu = std::max (0, std::atoi (value().c_str()));
        else if (a == "--seconds")
            o.seconds = std::max (1.0, std::atof (value().c_str()));
        else if (a == "--stall-ms")
            o.stallMs = std::max (0.0, std::atof (value().c_str()));
        else if (a == "--dump")
            o.dumpDir = value();
        else
            return false;
        return true;
    }
}

int main (int argc, char** argv)
{
    // The processor's parameters and the instrument host expect JUCE's message manager; this thread is its message thread.
    const juce::ScopedJuceInitialiser_GUI juce;

    Options o;
    myzel::testing::gates::MeasureTool tool;
    tool.name = "AgateMeasure";
    tool.usage = usage;
    tool.gates = { "identity", "aliasing", "passband", "clicks", "seams", "stream", "determinism", "perf", "selftest", "golden" };
    tool.all = { "identity", "aliasing", "passband", "clicks", "seams", "determinism" };
    tool.run = [&] (const std::string& gate) { return run (gate, o); };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value) { return option (o, a, value); };
    tool.header = [&] { return kit::format ("%s, %d jobs, load average %.2f", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage()); };
    return myzel::testing::gates::runMeasureTool (tool, argc, argv);
}
