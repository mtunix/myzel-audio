// BasaltMeasure: renders signals through Basalt's processor, its controls set through the
// parameters as a host sets them, and measures the gates of PLAN.md (Measurement and quality
// gates) with the core's and each model's rows (src/dsp/dynamics/NOTES.md,
// src/dsp/models/<m>/NOTES.md). The measurements live in tests/support, shared with
// tests/GateTests.cpp; this prints them in full.
//
//     BasaltMeasure all                              the fast gates (every one but perf and corpus), full grids
//     BasaltMeasure static ballistics --model vca    some gates for one model
//     BasaltMeasure ballistics --device reference    on the transcription of the NOTES: what a correct engine reads
//     BasaltMeasure selftest                         every measurement against a known answer
//     BasaltMeasure --help                           every option

#include "support/Gates.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <cstdlib>
#include <functional>

using namespace basalt;
using namespace basalt::measure;
using myzel::testing::gates::UsageError;

namespace
{
    constexpr auto usage = R"(BasaltMeasure GATE... [options]

Gates
  identity     Character off, a gain of exactly 1, Mix 100: the output is the latency-aligned input bit for bit;
               every model (unless --model), Normal and Live, every stereo mode, look-ahead, key, block sizes 1 ... 4096
  static       steady reduction against level, 1 kHz sines and the constant-magnitude carrier, over Threshold,
               Ratio, Knee and Range: +-0.25 dB of the model's curve; 100 and 50 Hz reported; pink noise against
               the transcription; Range
  ballistics   attack (63.2 %) and release (36.8 %, the Opto's 50 %) on carrier steps over the model's grid: +-10 % or
               +-0.25 sample; look-ahead shifts; Range; the model's own rows from its NOTES (Clean, VCA and Vari-mu Auto,
               VCA RMS times, FET All's lag, the Opto's history and depth, Upward's lift ballistics and Auto)
  clicks       every knob min <-> max, model and detector switches, Character, latency, bypass: 3rd-difference crest
               of 330 Hz sines <= -60 dB (Halite's method), at Attack 0.02, 10 and (switches) 300 ms, on a key each
               knob reaches (two levels, inside the knee, tones in the key EQ's bands, releases); no swell
  stereo       Linked (bit-identical gains), Link 50 and 0 %, Unlinked, Mid, Side, Mid/Side, the M/S round trip
  distortion   THD+N of a 1 kHz sine at 6 dB of reduction over Attack x Release: <= -80 dBc where the model's NOTES
               gate it (Clean: Attack >= 10 ms, Release >= 50 ms), reported elsewhere; THD (harmonics 2-10) beside it
  aliasing     Character on full-scale sines: the worst alias <= -80 dBc for 200 Hz ... 5 kHz, the A-weighted
               noise-to-mask ratio <= -20 dB at 60 dB SPL for 5 ... 12 kHz, over Drive, every mode
  character    Character's transparency at -60 dBFS, Mix without a comb, its latency, and the laws of Warm, Iron and Edge
  learn        every committed excerpt captured, solved and rendered at the Threshold found: the mean reduction over the
               loud half (Upward: the lift over the quiet half above Floor) within +-1 dB of Target
  corpuslearn  Learn and Auto Gain over a tier (--tier): 90 % of the 8 s captures within +-1 dB of Target, and the
               output's integrated loudness (BS.1770-5) with Auto Gain within +-1.5 LU of the input's, median
  presets      each factory preset over the tier's recordings of its use, at -18 LUFS: Learn's Threshold for its Target,
               what its own Threshold gives, the loudness change and the highest peak (reported)
  listen       the listening kit: the excerpts through every model at matched loudness, Character and the presets,
               as WAV files with a README.md in --out
  perf         % of one core at the rate, stereo, per model and stereo mode, Live, Character, a model switch;
               gated at 48 kHz (PLAN.md's budget), reported at other rates and for what this build does not have
  corpus       every committed excerpt through the model: reduction statistics (for Learn)
  selftest     the measurements on known answers (a one-pole, the transcription of the NOTES, synthetic signals)
  all          identity, static, ballistics, clicks, stereo, distortion, aliasing, character, learn

Options
  --model NAME       clean (default; identity, learn and perf: every model), vca, fet, opto, vari-mu, upward, diode-bridge, pwm, pumping
  --device NAME      processor (default), reference (BasaltMeasure's transcription of the NOTES; Clean), one-pole
  --rate HZ          sample rate (default 48000)
  --latency LIST     normal, live or normal,live (default)
  --probe NAME       external (default: the test signal on the side chain, a probe on the main bus, so the gain is
                     known at every sample) or internal (the test signal on the main bus)
  --quick            the reduced grids CI runs
  --jobs N           worker threads (default 2)
  --set KEY=VALUE    a control for corpus and perf, by parameter ID (latency for the session setting), repeatable;
                     vcaDetector also limits VCA's gates to that detector (by default they run both)
  --tier NAME        corpuslearn, presets: excerpts (default), tune, held-out or all of the full tier (tools/corpus/README.md)
  --out DIR          listen: where to write the kit (about 540 MB)
  --corpus DIR       the committed excerpts (default plugins/basalt/tests/corpus)
  --tsv FILE         every row as TSV (- for stdout)
  --dump DIR         ballistics steps and clicks also write their raw renders to DIR: NAME.f32 (float32 per sample: main
                     input, main output, key, channel 0) and NAME.txt (rate, latency), for checking a row by hand
  --all-rows         print every row; by default a group whose rows all pass is one line
  --help

Exit status: 0 when every gated row passes, 1 when one fails, 2 on a usage error or a gate that throws.
)";

    std::vector<Row> run (const std::string& gate, const Options& o)
    {
        if (gate == "identity")
            return identity (o);
        if (gate == "static")
            return staticCurve (o);
        if (gate == "ballistics")
            return ballistics (o);
        if (gate == "clicks")
            return clicks (o);
        if (gate == "stereo")
            return stereo (o);
        if (gate == "distortion")
            return distortion (o);
        if (gate == "aliasing")
            return aliasing (o);
        if (gate == "character")
            return character (o);
        if (gate == "learn")
            return learn (o);
        if (gate == "corpuslearn")
            return learnCorpus (o);
        if (gate == "presets")
            return presetReport (o);
        if (gate == "listen")
            return listeningKit (o);
        if (gate == "perf")
            return perf (o);
        if (gate == "corpus")
            return corpus (o);
        return selfTest (o);
    }

    bool option (Options& o, const std::string& a, const std::function<std::string()>& value)
    {
        if (a == "--model")
        {
            const auto m = modelFromKey (value());
            if (! m)
                throw UsageError { "unknown model" };
            o.model = *m;
            o.base.model = *m;
        }
        else if (a == "--device")
        {
            const auto d = value();
            if (d == "processor")
                o.device = DeviceKind::processor;
            else if (d == "reference")
                o.device = DeviceKind::reference;
            else if (d == "one-pole")
                o.device = DeviceKind::onePole;
            else
                throw UsageError { "unknown device " + d };
        }
        else if (a == "--rate")
        {
            o.rate = std::atof (value().c_str());
            if (o.rate < 8000.0 || o.rate > 384000.0)
                throw UsageError { "rate out of range" };
        }
        else if (a == "--latency")
        {
            const auto v = value();
            if (v == "normal")
                o.latencies = { LatencyMode::normal };
            else if (v == "live")
                o.latencies = { LatencyMode::live };
            else if (v == "normal,live" || v == "both")
                o.latencies = { LatencyMode::normal, LatencyMode::live };
            else
                throw UsageError { "unknown latency " + v };
        }
        else if (a == "--probe")
        {
            const auto v = value();
            if (v != "external" && v != "internal")
                throw UsageError { "unknown probe " + v };
            o.probe = v == "external" ? Probe::external : Probe::internal;
        }
        else if (a == "--quick")
            o.quick = true;
        else if (a == "--jobs")
            o.jobs = std::max (1, std::atoi (value().c_str()));
        else if (a == "--set")
        {
            const auto kv = value();
            const auto eq = kv.find ('=');
            if (eq == std::string::npos || ! setSetting (o.base, kv.substr (0, eq), kv.substr (eq + 1)))
                throw UsageError { "cannot set " + kv };
            if (kv.substr (0, eq) == "vcaDetector")
                o.detectors = { o.base.vcaDetector };
        }
        else if (a == "--tier")
        {
            const auto v = value();
            if (v != "excerpts" && v != "tune" && v != "held-out" && v != "all")
                throw UsageError { "unknown tier " + v };
            o.fullTier = v == "excerpts" ? "" : v;
        }
        else if (a == "--corpus")
            o.corpusDir = value();
        else if (a == "--out")
            o.outDir = value();
        else if (a == "--dump")
            o.dumpDir = value();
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
    tool.name = "BasaltMeasure";
    tool.usage = usage;
    tool.gates = { "identity", "static", "ballistics", "clicks", "stereo", "distortion", "aliasing", "character", "learn", "corpuslearn", "presets", "listen", "perf", "corpus", "selftest" };
    tool.all = { "identity", "static", "ballistics", "clicks", "stereo", "distortion", "aliasing", "character", "learn" };
    tool.run = [&] (const std::string& gate) { return run (gate, o); };
    tool.option = [&] (const std::string& a, const std::function<std::string()>& value) { return option (o, a, value); };
    tool.header = [&]
    {
        // --set may name a model before --model replaces it.
        if (o.model)
            o.base.model = *o.model;
        return myzel::testing::gates::format ("Device %s, %g Hz, model %s, probe %s, latency %s%s, %d jobs", deviceName (o.device), o.rate,
                            o.model ? modelKey (*o.model) : "clean (identity: every model)", o.probe == Probe::external ? "external" : "internal",
                            o.latencies.size() == 2 ? "Normal and Live" : latencyName (o.latencies[0]), o.quick ? ", quick grids" : "", o.jobs);
    };
    tool.tsvColumns = [&] () -> std::vector<std::pair<std::string, std::string>>
    {
        return { { "device", deviceName (o.device) }, { "model", o.model ? modelKey (*o.model) : "" }, { "rate", myzel::testing::gates::format ("%g", o.rate) } };
    };
    return myzel::testing::gates::runMeasureTool (tool, argc, argv);
}
