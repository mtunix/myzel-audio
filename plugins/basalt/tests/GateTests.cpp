// The fast gates of PLAN.md (Measurement and quality gates) through the processor, on the reduced
// grids CI runs, for every model, and BasaltMeasure's self-tests. [.perf] and [.corpus] run
// locally. The measurements are tests/support's, shared with tools/measure: `BasaltMeasure all
// --model <m>` prints the full grids and every number.

#include "support/Corpus.h"
#include "support/Gates.h"

#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_events/juce_events.h>

#include <cstdio>

using namespace basalt;
using namespace basalt::measure;
using myzel::testing::gates::checkRows;
using myzel::testing::gates::Held;

namespace
{
    Options ci (Model model = Model::clean)
    {
        Options o;
        o.model = model;
        o.base.model = model;
        o.quick = true;
        o.jobs = 2;
        return o;
    }

    /** A gate's rows; held rows (GateChecks.h) warn instead of failing. */
    void checkGate (std::vector<Row> (*gate) (const Options&), Model model, Held held = {})
    {
        const juce::ScopedJuceInitialiser_GUI juce;
        checkRows (gate (ci (model)), held);
    }
}

TEST_CASE ("Gates: identity, every model, Normal and Live, every stereo mode, look-ahead, key and block size", "[gates][identity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    auto o = ci();
    o.model.reset();
    checkRows (identity (o));
}

// Each model's static curve on the reduced grid, with its own rows (coupling, rising ratio, Upward's shape, pink noise).
TEST_CASE ("Gates: static curve, Clean", "[gates][static][clean]") { checkGate (staticCurve, Model::clean); }
TEST_CASE ("Gates: static curve, VCA, both detectors", "[gates][static][vca]") { checkGate (staticCurve, Model::vca); }
TEST_CASE ("Gates: static curve, FET", "[gates][static][fet]") { checkGate (staticCurve, Model::fet); }
TEST_CASE ("Gates: static curve, Opto", "[gates][static][opto]") { checkGate (staticCurve, Model::opto); }
TEST_CASE ("Gates: static curve, Vari-mu", "[gates][static][varimu]") { checkGate (staticCurve, Model::variMu); }
TEST_CASE ("Gates: static curve, Upward", "[gates][static][upward]") { checkGate (staticCurve, Model::upward); }

// A few knob points per model, look-ahead, Range, and the program-dependent rows of each model's NOTES.
TEST_CASE ("Gates: ballistics, Clean, with Auto release", "[gates][ballistics][clean]") { checkGate (ballistics, Model::clean); }
TEST_CASE ("Gates: ballistics, VCA, Peak Auto and RMS times", "[gates][ballistics][vca]") { checkGate (ballistics, Model::vca); }
TEST_CASE ("Gates: ballistics, FET, All's lag", "[gates][ballistics][fet]") { checkGate (ballistics, Model::fet); }
TEST_CASE ("Gates: ballistics, Opto, history and depth", "[gates][ballistics][opto]") { checkGate (ballistics, Model::opto); }
TEST_CASE ("Gates: ballistics, Vari-mu, Auto tiers", "[gates][ballistics][varimu]") { checkGate (ballistics, Model::variMu); }
TEST_CASE ("Gates: ballistics, Upward, lift and Auto", "[gates][ballistics][upward]") { checkGate (ballistics, Model::upward); }

// Every knob and switch, the model and detector switches with their no-swell rows, Upward's Floor.
// The key filter and key source moves still click on VCA RMS, Opto and Vari-mu (#1): those rows are
// held, every other row gates.
TEST_CASE ("Gates: clicks, Clean", "[gates][clicks][clean]") { checkGate (clicks, Model::clean); }
TEST_CASE ("Gates: clicks, VCA, both detectors", "[gates][clicks][vca]")
{
    checkGate (clicks, Model::vca, { "vca rms, Normal, Attack 0.02 ms | Key Internal <-> External",
                                     "vca rms, Live, Attack 0.02 ms | Key Internal <-> External",
                                     "vca rms, Normal, Attack 10 ms | Key HPF Off <-> 2 kHz (1 kHz key)",
                                     "vca rms, Live, Attack 10 ms | Key HPF Off <-> 2 kHz (1 kHz key)",
                                     "vca rms, Normal, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)",
                                     "vca rms, Live, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)",
                                     "vca rms, Normal, Attack 10 ms | Key Bell Freq 40 Hz <-> 16 kHz, +18 dB (16 kHz key)",
                                     "vca rms, Live, Attack 10 ms | Key Bell Freq 40 Hz <-> 16 kHz, +18 dB (16 kHz key)",
                                     "vca rms, Normal, Attack 10 ms | Key Bell Q 0.3 <-> 6, +18 dB (2 kHz key)",
                                     "vca rms, Live, Attack 10 ms | Key Bell Q 0.3 <-> 6, +18 dB (2 kHz key)" });
}
TEST_CASE ("Gates: clicks, FET", "[gates][clicks][fet]") { checkGate (clicks, Model::fet); }
TEST_CASE ("Gates: clicks, Opto", "[gates][clicks][opto]")
{
    checkGate (clicks, Model::opto, { "opto, Normal, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)",
                                      "opto, Live, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)" });
}
TEST_CASE ("Gates: clicks, Vari-mu", "[gates][clicks][varimu]")
{
    checkGate (clicks, Model::variMu, { "vari-mu, Normal, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)",
                                        "vari-mu, Live, Attack 10 ms | Key Bell Gain -18 <-> +18 dB (1 kHz key)" });
}
TEST_CASE ("Gates: clicks, Upward, with Floor", "[gates][clicks][upward]") { checkGate (clicks, Model::upward); }

TEST_CASE ("Gates: stereo, Clean", "[gates][stereo][clean]") { checkGate (stereo, Model::clean); }
TEST_CASE ("Gates: stereo, VCA, both detectors", "[gates][stereo][vca]") { checkGate (stereo, Model::vca); }
TEST_CASE ("Gates: stereo, FET", "[gates][stereo][fet]") { checkGate (stereo, Model::fet); }
TEST_CASE ("Gates: stereo, Opto", "[gates][stereo][opto]") { checkGate (stereo, Model::opto); }
TEST_CASE ("Gates: stereo, Vari-mu", "[gates][stereo][varimu]") { checkGate (stereo, Model::variMu); }
TEST_CASE ("Gates: stereo, Upward", "[gates][stereo][upward]") { checkGate (stereo, Model::upward); }

// THD+N at 6 dB of reduction (Upward: of lift): gated where the model's NOTES gate it, reported elsewhere.
TEST_CASE ("Gates: distortion, Clean", "[gates][distortion][clean]") { checkGate (distortion, Model::clean); }
TEST_CASE ("Gates: distortion, VCA, both detectors and the RMS ripple", "[gates][distortion][vca]") { checkGate (distortion, Model::vca); }
TEST_CASE ("Gates: distortion, FET (reported)", "[gates][distortion][fet]") { checkGate (distortion, Model::fet); }
TEST_CASE ("Gates: distortion, Opto (reported)", "[gates][distortion][opto]") { checkGate (distortion, Model::opto); }
TEST_CASE ("Gates: distortion, Vari-mu (reported)", "[gates][distortion][varimu]") { checkGate (distortion, Model::variMu); }
TEST_CASE ("Gates: distortion, Upward (reported)", "[gates][distortion][upward]") { checkGate (distortion, Model::upward); }

// Character through the processor: src/dsp/character/NOTES.md, Gates.
TEST_CASE ("Gates: Character's aliasing, every mode", "[gates][aliasing][character]") { checkGate (aliasing, Model::clean); }
TEST_CASE ("Gates: Character's aliasing at 96 and 192 kHz", "[gates][aliasing][character]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto rate : { 96000.0, 192000.0 })
    {
        INFO (rate << " Hz");
        auto o = ci();
        o.rate = rate;
        checkRows (aliasing (o));
    }
}
TEST_CASE ("Gates: Character's transparency, Mix and each mode's laws", "[gates][character]") { checkGate (character, Model::clean); }

// Learn on the committed excerpts as 5 s captures (Settled 50), every model.
TEST_CASE ("Gates: Learn's Threshold gives the Target on every excerpt, every model", "[gates][learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    auto o = ci();
    o.model.reset();
    checkRows (learn (o));
}

TEST_CASE ("BasaltMeasure: every measurement reads its known answer", "[measure]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    checkRows (selfTest (ci()));
}

TEST_CASE ("Gates: perf, every model and stereo mode at 48 kHz (report)", "[.perf]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    auto o = ci();
    o.model.reset();
    o.quick = false;
    o.jobs = 1;
    const auto rows = perf (o);
    for (const auto& r : rows)
        std::printf ("%s\n", describe (r).c_str());
    checkRows (rows);
}

TEST_CASE ("Gates: corpus, every committed excerpt through Clean (report)", "[.corpus]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    auto rows = corpus (ci());
    // Learn and Auto Gain over the full tier's tune half, where it has been fetched (tools/corpus/README.md).
    if (! fullPassages (fullCorpusDir(), defaultCorpusDir()).empty())
    {
        auto o = ci();
        o.fullTier = "tune";
        o.model = Model::clean;
        for (auto& r : learnCorpus (o))
            rows.push_back (std::move (r));
    }
    for (const auto& r : rows)
        std::printf ("%s\n", describe (r).c_str());
    checkRows (rows);
}
