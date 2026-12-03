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
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

using namespace agate::measure;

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

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error.
)";

    const std::vector<std::string> gateNames { "identity", "aliasing", "passband", "clicks", "seams", "stream", "determinism", "perf", "selftest", "golden" };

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

    std::string number (double v)
    {
        if (std::isnan (v))
            return "n/a";
        if (std::isinf (v))
            return v > 0 ? "inf" : "-inf";
        char text[32];
        std::snprintf (text, sizeof (text), std::abs (v) >= 1.0e6 || (! juce::exactlyEqual (v, 0.0) && std::abs (v) < 1.0e-3) ? "%.3g" : "%.4f", v);
        auto s = std::string (text);
        if (s.find ('.') != std::string::npos && s.find ('e') == std::string::npos)
        {
            while (s.back() == '0')
                s.pop_back();
            if (s.back() == '.')
                s.pop_back();
        }
        return s;
    }

    /** How far a gated row is from failing, in units of its own tolerance (smaller is closer). */
    double margin (const Row& r)
    {
        if (r.verdict != Verdict::pass)
            return -1.0;
        const auto width = std::isfinite (r.low) && std::isfinite (r.high) && r.high > r.low ? 0.5 * (r.high - r.low) : 1.0;
        return std::min (r.measured - r.low, r.high - r.measured) / width;
    }

    std::string clean (std::string s)
    {
        for (auto& c : s)
            if (c == '\t' || c == '\n' || c == '|')
                c = c == '|' ? '/' : ' ';
        return s;
    }

    void printTable (const std::string& gate, const std::vector<Row>& rows, bool allRows)
    {
        std::printf ("\n## %s\n\n| Group | Item | Measured | Target | Bounds | Verdict | Note |\n|---|---|---|---|---|---|---|\n", gate.c_str());
        std::vector<std::string> order;
        std::map<std::string, std::vector<const Row*>> groups;
        for (const auto& r : rows)
        {
            if (! groups.contains (r.group))
                order.push_back (r.group);
            groups[r.group].push_back (&r);
        }

        const auto line = [] (const Row& r)
        {
            std::printf ("| %s | %s | %s %s | %s | %s | %s | %s |\n", clean (r.group).c_str(), clean (r.item).c_str(), number (r.measured).c_str(),
                         r.unit.c_str(), number (r.target).c_str(), boundsText (r).c_str(), r.verdict == Verdict::fail ? "**FAIL**" : verdictName (r.verdict),
                         clean (r.note).c_str());
        };

        for (const auto& g : order)
        {
            const auto& members = groups[g];
            const auto failing = std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::fail; });
            const auto gatedRows = std::count_if (members.begin(), members.end(), [] (const Row* r) { return r->verdict == Verdict::pass || r->verdict == Verdict::fail; });
            if (allRows || members.size() == 1 || gatedRows < (long) members.size())
            {
                for (const auto* r : members)
                    line (*r);
                continue;
            }
            if (failing == 0)
            {
                const auto* closest = *std::min_element (members.begin(), members.end(), [] (const Row* a, const Row* b) { return margin (*a) < margin (*b); });
                std::printf ("| %s | all %zu pass; closest to its bounds: %s | %s %s | %s | %s | pass | %s |\n", clean (g).c_str(), members.size(),
                             clean (closest->item).c_str(), number (closest->measured).c_str(), closest->unit.c_str(), number (closest->target).c_str(),
                             boundsText (*closest).c_str(), clean (closest->note).c_str());
                continue;
            }
            std::printf ("| %s | %ld of %zu fail: | | | | | |\n", clean (g).c_str(), (long) failing, members.size());
            auto shown = 0;
            for (const auto* r : members)
                if (r->verdict == Verdict::fail && shown++ < 25)
                    line (*r);
            if (shown > 25)
                std::printf ("| %s | ... %d more failing rows (--all-rows or --tsv) | | | | | |\n", clean (g).c_str(), shown - 25);
        }
    }

    void writeTsv (const std::string& path, const std::vector<std::pair<std::string, std::vector<Row>>>& results)
    {
        FILE* f = path == "-" ? stdout : std::fopen (path.c_str(), "w");
        if (f == nullptr)
        {
            std::fprintf (stderr, "cannot write %s\n", path.c_str());
            return;
        }
        std::fprintf (f, "gate\tgroup\titem\tmeasured\ttarget\tlow\thigh\tunit\tverdict\tnote\n");
        for (const auto& [gate, rows] : results)
            for (const auto& r : rows)
                std::fprintf (f, "%s\t%s\t%s\t%.9g\t%.9g\t%.9g\t%.9g\t%s\t%s\t%s\n", gate.c_str(), clean (r.group).c_str(), clean (r.item).c_str(), r.measured,
                              r.target, r.low, r.high, r.unit.c_str(), verdictName (r.verdict), clean (r.note).c_str());
        if (f != stdout)
            std::fclose (f);
    }

    int usageError (const std::string& message)
    {
        std::fprintf (stderr, "%s\n\n%s", message.c_str(), usage);
        return 2;
    }
}

int main (int argc, char** argv)
{
    // The processor's parameters and the instrument host expect JUCE's message manager; this thread is its message thread.
    const juce::ScopedJuceInitialiser_GUI juce;

    Options o;
    std::vector<std::string> gates;
    std::string tsv;
    auto allRows = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto missing = false;
        const auto value = [&] () -> std::string
        {
            if (i + 1 >= argc || std::strncmp (argv[i + 1], "--", 2) == 0)
            {
                missing = true;
                return {};
            }
            return argv[++i];
        };

        if (a == "--help" || a == "-h")
        {
            std::fputs (usage, stdout);
            return 0;
        }
        if (a == "all")
            gates.insert (gates.end(), { "identity", "aliasing", "passband", "clicks", "seams", "determinism" });
        else if (std::find (gateNames.begin(), gateNames.end(), a) != gateNames.end())
            gates.push_back (a);
        else if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--rate")
        {
            const auto rate = std::atof (value().c_str());
            if (rate < 8000.0 || rate > 384000.0)
                return usageError ("rate out of range");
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
        else if (a == "--tsv")
            tsv = value();
        else if (a == "--all-rows")
            allRows = true;
        else
            return usageError ("unknown argument " + a);

        if (missing)
            return usageError ("missing value for " + a);
    }
    if (gates.empty())
        return usageError ("no gate given");

    std::printf ("# AgateMeasure\n\n%s, %d jobs, load average %.2f\n", o.quick ? "quick grids" : "full grids", o.jobs, kit::loadAverage());

    std::vector<std::pair<std::string, std::vector<Row>>> results;
    auto ok = true;
    for (const auto& gate : gates)
    {
        const auto t0 = std::chrono::steady_clock::now();
        auto rows = run (gate, o);
        const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        printTable (gate, rows, allRows);

        std::map<Verdict, int> counts;
        for (const auto& r : rows)
            ++counts[r.verdict];
        std::printf ("\n%s: %d pass, %d fail, %d reported, %d not built (%.1f s)\n", gate.c_str(), counts[Verdict::pass], counts[Verdict::fail],
                     counts[Verdict::reported], counts[Verdict::notBuilt], seconds);
        std::fflush (stdout);
        ok = ok && passed (rows);
        results.emplace_back (gate, std::move (rows));
    }

    if (! tsv.empty())
        writeTsv (tsv, results);

    std::printf ("\n%s\n", ok ? "Every gated row passes." : "Some gated rows FAIL.");
    return ok ? 0 : 1;
}
