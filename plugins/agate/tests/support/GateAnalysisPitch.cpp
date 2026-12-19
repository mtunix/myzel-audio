// Gate 9, the pitch side (src/dsp/analysis/NOTES.md, Gates): root key on VSCO and NSynth, file names,
// the exclusion list, fine tune on synthetic tones, layer order, normalise and crop. The labelled
// material is the local corpus (tools/corpus); --split picks the half, and the holdout is measured
// once, after tuning on the tune half.

#include "support/Measure.h"

#include "analysis/AnalysisKit.h"
#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/Loudness.h"
#include "dsp/analysis/Pitch.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <numbers>
#include <numeric>
#include <set>
#include <thread>

namespace agate::measure
{

using namespace myzel::testing::gates;

namespace
{
    namespace an = agate::analysis;
    using Rows = std::vector<Row>;
    using Manifest = std::vector<std::map<std::string, std::string>>;

    const std::string gate9 = "9 analysis";

    // Instruments whose VSCO names and SFZ map name the written note, an octave off the sounding one (NOTES.md, File names).
    const std::set<std::string> transposing { "PiccoloSus", "Glockenspiel", "Xylophone" };

    juce::File corpusDir (const Options& o)
    {
        if (! o.localCorpus.empty())
            return juce::File (o.localCorpus);
        if (const auto* env = std::getenv ("AGATE_CORPUS"))
            return juce::File (juce::String (env));
        return {};
    }

    Manifest manifest (const Options& o, const std::string& set)
    {
        const auto dir = corpusDir (o);
        if (dir == juce::File())
            return {};
        auto rows = an::kit::readTsv (dir.getChildFile ("manifest").getChildFile (set + ".tsv"));
        Manifest out;
        for (auto& r : rows)
            if (r["split"] == o.split)
                out.push_back (std::move (r));
        return out;
    }

    juce::File audioOf (const Options& o, const std::map<std::string, std::string>& row)
    {
        return corpusDir (o).getChildFile (juce::String (row.at ("audio")));
    }

    /** Runs f (i) for i < n on o.jobs threads (at most 2: the machine is shared). */
    template <typename F>
    void parallelFor (std::size_t n, int jobs, F&& f)
    {
        std::atomic<std::size_t> next { 0 };
        auto work = [&]
        {
            for (auto i = next++; i < n; i = next++)
                f (i);
        };
        std::vector<std::thread> threads;
        for (int t = 1; t < std::clamp (jobs, 1, 2); ++t)
            threads.emplace_back (work);
        work();
        for (auto& t : threads)
            t.join();
    }

    double percent (int a, int b) { return b > 0 ? 100.0 * a / b : std::numeric_limits<double>::quiet_NaN(); }
    double labelHz (double key, double cents = 0.0) { return 440.0 * std::pow (2.0, (key + cents / 100.0 - 69.0) / 12.0); }

    Row missingCorpus (const std::string& group)
    {
        return notGated (gate9, group, "local corpus", "not found: pass --local-corpus DIR or set AGATE_CORPUS (tools/corpus fetches it)");
    }

    //==========================================================================
    struct NoteResult
    {
        std::map<std::string, std::string> row;
        int label = 0;
        bool ok = false;
        an::PitchDetail detail;
        an::Periodicity periodicity;
        bool hasPlain = false, hasMpm = false;
        int plainKey = 0, mpmKey = 0;
        juce::String error;
    };

    std::vector<NoteResult> analyseNotes (const Options& o, const Manifest& rows)
    {
        std::vector<NoteResult> out (rows.size());
        parallelFor (rows.size(), o.jobs, [&] (std::size_t i)
                     {
                         auto& r = out[i];
                         r.row = rows[i];
                         r.label = std::stoi (rows[i].at ("pitch"));
                         const auto cents = rows[i].count ("cents") && ! rows[i].at ("cents").empty() ? std::stod (rows[i].at ("cents")) : 0.0;
                         const auto audio = an::kit::loadFile (audioOf (o, rows[i]));
                         if (! audio)
                         {
                             r.error = "unreadable";
                             return;
                         }
                         an::PitchOptions po;
                         po.alwaysRunMpm = true;
                         po.labelHz = labelHz (r.label, cents);
                         r.detail = an::analysePitch (audio->mono, audio->rate, po);
                         r.periodicity = an::periodicityOfLabel (audio->mono, audio->rate, po.labelHz);
                         if (r.detail.trackerF0 > 0.0)
                         {
                             r.hasPlain = true;
                             r.plainKey = an::keyOf (r.detail.trackerF0).key;
                         }
                         if (r.detail.mpmF0 > 0.0)
                         {
                             r.hasMpm = true;
                             r.mpmKey = an::keyOf (r.detail.mpmF0).key;
                         }
                         r.ok = true;
                     });
        return out;
    }

    // The exclusion rule, frozen on the tune half (NOTES.md, Exclusion list): the waveform repeats at an
    // octave of the label's period. Time domain only: the tracker's partial measure never chooses the scored notes (Settled 21).
    juce::String exclusionReason (const NoteResult& r)
    {
        using V = an::Periodicity::Verdict;
        const auto& p = r.periodicity;
        if (p.verdict == V::octaveBelow)
            return juce::String::formatted ("repeats at twice the label's period: r(2P) %.2f against r(P) %.2f", p.atDouble, p.atPeriod);
        if (p.verdict == V::octaveAbove)
            return juce::String::formatted ("repeats at half the label's period: r(P/2) %.2f against r(P) %.2f", p.atHalf, p.atPeriod);
        return {};
    }

    bool excluded (const NoteResult& r)
    {
        using V = an::Periodicity::Verdict;
        return r.periodicity.verdict == V::octaveBelow || r.periodicity.verdict == V::octaveAbove;
    }

    /** The label audit's verdict in words: a diagnostic beside the list, never part of it. */
    juce::String auditText (const an::LabelAudit& a)
    {
        if (! a.measured)
            return "no stable part";
        if (a.oddDb < -25.0)
            return juce::String::formatted ("label's odd partials %.1f dB", a.oddDb);
        if (a.subDb >= -25.0)
            return juce::String::formatted ("half the label has an odd partial at %.1f dB", a.subDb);
        return "passes";
    }

    /** The note followed by 1 s of a sine at its label, for a listener to compare (NOTES.md, Exclusion list). */
    void writeListeningPair (const juce::File& dir, const NoteResult& r, const juce::File& source)
    {
        dir.createDirectory();
        const auto id = juce::String (r.row.at ("id"));
        source.copyFileTo (dir.getChildFile (id + ".wav"));
        const auto audio = an::kit::loadFile (source);
        if (! audio)
            return;
        auto x = audio->mono;
        float peak = 0.0f;
        for (auto v : x)
            peak = std::max (peak, std::abs (v));
        const auto fs = audio->rate;
        x.resize (x.size() + (std::size_t) (0.3 * fs), 0.0f);
        const auto f = labelHz (r.label);
        for (std::size_t i = 0; i < (std::size_t) fs; ++i)
        {
            const auto t = (double) i / fs;
            const auto env = std::min ({ 1.0, t / 0.01, (1.0 - t) / 0.01 });
            x.push_back ((float) (0.5 * peak * env * std::sin (2.0 * std::numbers::pi * f * t)));
        }
        const auto file = dir.getChildFile (id + "-then-label-tone.wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
        juce::WavAudioFormat wav;
        if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (fs).withNumChannels (1).withBitsPerSample (24)))
        {
            const float* ch[] = { x.data() };
            w->writeFromFloatArrays (ch, 1, (int) x.size());
        }
    }

    //==========================================================================
    Rows fineTuneRows()
    {
        Rows rows;
        const std::string group = "fine tune, synthetic";
        for (auto fs : { 44100.0, 48000.0 })
        {
            for (auto kind : { an::kit::ToneKind::harmonic, an::kit::ToneKind::vibrato, an::kit::ToneKind::noise, an::kit::ToneKind::weakFundamental, an::kit::ToneKind::stretched })
            {
                myzel::testing::PortableRandom rng ((unsigned) (fs / 100) + (unsigned) kind);
                std::vector<double> errors;
                int wrong = 0;
                for (int key = 21; key <= 108; key += 4)
                {
                    const auto cents = rng.uniform (-50.0, 50.0);
                    const auto f0 = labelHz (key, cents);
                    const auto x = an::kit::tone (kind, f0, fs, rng);
                    const auto d = an::analysePitch (x, fs);
                    const auto e = std::abs (1200.0 * std::log2 (d.result.f0 / f0));
                    if (! (e <= 50.0))
                        ++wrong;
                    else
                        errors.push_back (e);
                }
                const auto item = format ("%s, %.1f kHz", an::kit::toneName (kind), fs / 1000.0);
                const auto worst = errors.empty() ? std::numeric_limits<double>::quiet_NaN() : *std::max_element (errors.begin(), errors.end());
                const auto note = format ("22 notes, |cents| median %.2f", percentile (errors, 50.0));
                if (kind == an::kit::ToneKind::stretched)
                {
                    // The period method reads stretched partials sharp of the first partial: a known ambiguity, not a gate.
                    rows.push_back (reported (gate9, group, item + ": max |cents|", worst, "cents", note));
                    rows.push_back (reported (gate9, group, item + ": wrong notes", wrong, "notes"));
                }
                else
                {
                    rows.push_back (atMost (gate9, group, item + ": max |cents|", worst, 5.0, "cents", note));
                    rows.push_back (gated (gate9, group, item + ": wrong notes", wrong, 0.0, 0.0, 0.0, "notes"));
                }
            }
        }
        return rows;
    }

    Rows vscoRows (const Options& o)
    {
        Rows rows;
        auto all = manifest (o, "vsco");
        Manifest rowsIn;
        for (auto& r : all)
            if (! transposing.count (r["instrument"]))
                rowsIn.push_back (r);
        if (rowsIn.empty())
            return { missingCorpus ("root key, VSCO") };
        if (o.quick)
        {
            Manifest few;
            for (std::size_t i = 0; i < rowsIn.size(); i += 8)
                few.push_back (rowsIn[i]);
            rowsIn = few;
        }

        const auto notes = analyseNotes (o, rowsIn);
        int confident = 0, correct = 0, plainCorrect = 0, mpmCorrect = 0, total = 0;
        std::vector<double> cents;
        std::string misses;
        for (const auto& r : notes)
        {
            if (! r.ok)
                continue;
            ++total;
            plainCorrect += r.hasPlain && r.plainKey == r.label;
            mpmCorrect += r.hasMpm && r.mpmKey == r.label;
            if (! r.detail.result.confident)
                continue;
            ++confident;
            if (r.detail.result.rootKey == r.label)
            {
                ++correct;
                const auto tune = r.row.count ("cents") && ! r.row.at ("cents").empty() ? std::stod (r.row.at ("cents")) : 0.0;
                cents.push_back (std::abs (r.detail.result.cents - tune));
            }
            else
                misses += format ("%s%s %+d", misses.empty() ? "" : ", ", r.row.at ("id").c_str(), r.detail.result.rootKey - r.label);
        }
        const std::string g = "root key, VSCO";
        rows.push_back (gated (gate9, g, "correct note, % of confident", percent (correct, confident), 100.0, 98.0, 100.0, "%",
                               format ("%d of %d%s%s", correct, confident, misses.empty() ? "" : "; ", misses.c_str())));
        rows.push_back (gated (gate9, g, "confident, % of all", percent (confident, total), 100.0, 90.0, 100.0, "%", format ("%d of %d", confident, total)));
        rows.push_back (reported (gate9, g, "fine tune |cents| median", percentile (cents, 50.0), "cents", "against the SFZ tune; played intonation sets the floor"));
        rows.push_back (reported (gate9, g, "fine tune |cents| p90", percentile (cents, 90.0), "cents"));
        rows.push_back (reported (gate9, g, "plain f0 correct note, % of all", percent (plainCorrect, total), "%"));
        rows.push_back (reported (gate9, g, "MPM correct note, % of all", percent (mpmCorrect, total), "%"));

        // File names: drop = instrument folder; the vote uses the analysis above; names without a note token are out.
        std::map<std::string, std::vector<std::size_t>> byInstrument;
        for (std::size_t i = 0; i < notes.size(); ++i)
            byInstrument[notes[i].row.at ("instrument")].push_back (i);
        int named = 0, nameCorrect = 0;
        std::string nameMisses;
        for (const auto& [instrument, members] : byInstrument)
        {
            std::vector<an::DropFile> drop;
            for (auto i : members)
            {
                an::DropFile f;
                f.name = juce::String (notes[i].row.at ("audio"));
                if (notes[i].ok)
                    f.pitch = notes[i].detail.result;
                drop.push_back (f);
            }
            const auto keys = an::resolveNameKeys (drop, an::MiddleC::c3);
            for (std::size_t k = 0; k < members.size(); ++k)
            {
                if (! an::parseName (drop[k].name).note)
                    continue;
                ++named;
                const auto label = notes[members[k]].label;
                if (keys[k] == label)
                    ++nameCorrect;
                else
                    nameMisses += format ("%s%s", nameMisses.empty() ? "" : ", ", notes[members[k]].row.at ("id").c_str());
            }
        }
        rows.push_back (gated (gate9, "file names, VSCO", "resolved name root, % of named files", percent (nameCorrect, named), 100.0, 98.0, 100.0, "%",
                               format ("%d of %d%s%s", nameCorrect, named, nameMisses.empty() ? "" : "; ", nameMisses.c_str())));
        return rows;
    }

    Rows nsynthRows (const Options& o)
    {
        Rows rows;
        auto all = manifest (o, "nsynth");
        Manifest rowsIn;
        for (auto& r : all)
        {
            const auto p = std::stoi (r["pitch"]);
            if (p >= 21 && p <= 108)
                rowsIn.push_back (r);
        }
        if (rowsIn.empty())
            return { missingCorpus ("root key, NSynth") };
        if (o.quick)
        {
            Manifest few;
            for (std::size_t i = 0; i < rowsIn.size(); i += 16)
                few.push_back (rowsIn[i]);
            rowsIn = few;
        }

        const auto notes = analyseNotes (o, rowsIn);
        const std::map<std::string, double> floors { { "acoustic", 85.0 }, { "electronic", 88.0 }, { "synthetic", 76.0 } };
        int outsideConfident = 0, outsideCorrect = 0;
        std::vector<const NoteResult*> excludedNotes;
        for (const auto& [source, floor] : floors)
        {
            int total = 0, confident = 0, pc = 0, exact = 0, plainExact = 0, mpmExact = 0, audited = 0, auditedExact = 0, auditedConfident = 0;
            std::map<std::string, std::pair<int, int>> octaveOff;   // instrument: (−12, +12) among confident results
            for (const auto& r : notes)
            {
                if (! r.ok || r.row.at ("source") != source)
                    continue;
                ++total;
                plainExact += r.hasPlain && r.plainKey == r.label;
                mpmExact += r.hasMpm && r.mpmKey == r.label;
                const auto& res = r.detail.result;
                if (r.detail.audit.passes())
                {
                    ++audited;
                    if (res.confident)
                    {
                        ++auditedConfident;
                        auditedExact += res.rootKey == r.label;
                    }
                }
                if (! res.confident)
                    continue;
                ++confident;
                pc += ((res.rootKey - r.label) % 12 + 12) % 12 == 0;
                exact += res.rootKey == r.label;
                if (res.rootKey - r.label == -12)
                    ++octaveOff[r.row.at ("instrument")].first;
                if (res.rootKey - r.label == 12)
                    ++octaveOff[r.row.at ("instrument")].second;
            }
            const auto g = "root key, NSynth " + source;
            rows.push_back (gated (gate9, g, "pitch class, % of confident", percent (pc, confident), 100.0, 98.0, 100.0, "%", format ("%d of %d", pc, confident)));
            rows.push_back (gated (gate9, g, "confident, % of all", percent (confident, total), 100.0, 85.0, 100.0, "%", format ("%d of %d", confident, total)));
            rows.push_back (gated (gate9, g, "exact note, % of confident", percent (exact, confident), 100.0, floor, 100.0, "%",
                                   format ("%d of %d; floor 2 points under the tune half", exact, confident)));
            rows.push_back (reported (gate9, g, "plain f0 exact, % of all", percent (plainExact, total), "%"));
            rows.push_back (reported (gate9, g, "MPM exact, % of all", percent (mpmExact, total), "%"));
            rows.push_back (reported (gate9, g, "label audit (diagnostic): exact, % of audited confident", percent (auditedExact, auditedConfident), "%",
                                     format ("audit passes %d of %d", audited, total)));
            std::vector<std::pair<int, std::string>> worst;
            for (const auto& [inst, c] : octaveOff)
                worst.push_back ({ c.first + c.second, format ("%s (-12: %d, +12: %d)", inst.c_str(), c.first, c.second) });
            std::sort (worst.begin(), worst.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
            std::string list;
            for (std::size_t i = 0; i < std::min<std::size_t> (5, worst.size()); ++i)
                list += (i ? ", " : "") + worst[i].second;
            rows.push_back (reported (gate9, g, "octave disagreements with the label", (double) std::accumulate (worst.begin(), worst.end(), 0, [] (int a, const auto& w) { return a + w.first; }),
                                     "notes", list));
        }

        for (const auto& r : notes)
        {
            if (! r.ok)
                continue;
            if (excluded (r))
            {
                excludedNotes.push_back (&r);
                continue;
            }
            if (r.detail.result.confident)
            {
                ++outsideConfident;
                outsideCorrect += r.detail.result.rootKey == r.label;
            }
        }
        std::map<std::string, int> perInstrument;
        for (const auto* r : excludedNotes)
            ++perInstrument[r->row.at ("instrument")];
        std::vector<std::pair<int, std::string>> top;
        for (const auto& [inst, n] : perInstrument)
            top.push_back ({ n, inst });
        std::sort (top.begin(), top.end(), std::greater<>());
        std::string list;
        for (std::size_t i = 0; i < std::min<std::size_t> (6, top.size()); ++i)
            list += format ("%s%s %d", i ? ", " : "", top[i].second.c_str(), top[i].first);
        rows.push_back (reported (gate9, "root key, NSynth exclusion list", "excluded notes", (double) excludedNotes.size(), "notes", list));
        rows.push_back (gated (gate9, "root key, NSynth exclusion list", "exact note outside the list, % of confident", percent (outsideCorrect, outsideConfident), 100.0, 98.0, 100.0, "%",
                               format ("%d of %d; the list is provisional until listened to", outsideCorrect, outsideConfident)));
        int auditConfident = 0, auditCorrect = 0;
        for (const auto& r : notes)
            if (r.ok && ! excluded (r) && r.detail.audit.passes() && r.detail.result.confident)
            {
                ++auditConfident;
                auditCorrect += r.detail.result.rootKey == r.label;
            }
        rows.push_back (reported (gate9, "root key, NSynth exclusion list", "diagnostic: exact outside the list and the label audit, % of confident", percent (auditCorrect, auditConfident), "%",
                                 format ("%d of %d; the audit shares the tracker's partial measure, so it never chooses the scored notes (Settled 21)", auditCorrect, auditConfident)));

        if (! o.dumpDir.empty())
        {
            // Every note's figures, for auditing the exclusion rule and the misses.
            juce::String tsv = "id\tinstrument\tsource\tlabel\troot\tconfident\tcents\tdprime\tstable_s\tplain\tmpm\toctave\taudit\tr_P\tr_2P\tr_halfP\tverdict\n";
            for (const auto& r : notes)
            {
                if (! r.ok)
                    continue;
                const auto& res = r.detail.result;
                tsv << juce::String (r.row.at ("id")) << "\t" << juce::String (r.row.at ("instrument")) << "\t" << juce::String (r.row.at ("source")) << "\t" << r.label << "\t"
                    << res.rootKey << "\t" << (int) res.confident << "\t" << res.cents << "\t" << res.meanDPrime << "\t" << res.stableSeconds << "\t"
                    << (r.hasPlain ? r.plainKey : -1) << "\t" << (r.hasMpm ? r.mpmKey : -1) << "\t" << r.detail.octaveFactor << "\t" << (int) r.detail.audit.passes() << "\t"
                    << r.periodicity.atPeriod << "\t" << r.periodicity.atDouble << "\t" << (r.periodicity.halfMeasured ? r.periodicity.atHalf : -9.0) << "\t"
                    << (int) r.periodicity.verdict << "\n";
            }
            juce::File (o.dumpDir).createDirectory();
            juce::File (o.dumpDir).getChildFile ("rootkey-nsynth-" + juce::String (o.split) + ".tsv").replaceWithText (tsv);
        }
        if (! o.exclusionsOut.empty())
        {
            juce::String tsv = "id\tinstrument\tsource\tlabel\tanalysis\tconfident\treason\tlabel audit (diagnostic)\n";
            for (const auto* r : excludedNotes)
                tsv << juce::String (r->row.at ("id")) << "\t" << juce::String (r->row.at ("instrument")) << "\t" << juce::String (r->row.at ("source")) << "\t"
                    << r->label << "\t" << r->detail.result.rootKey << "\t" << (r->detail.result.confident ? "yes" : "no") << "\t" << exclusionReason (*r) << "\t" << auditText (r->detail.audit) << "\n";
            juce::File (o.exclusionsOut).replaceWithText (tsv);
        }
        if (! o.listeningDir.empty())
        {
            const juce::File dir (o.listeningDir);
            dir.createDirectory();
            for (const auto* r : excludedNotes)
                writeListeningPair (dir.getChildFile ("excluded"), *r, audioOf (o, r->row));
            // The other side of the question: confident results off their label that the rule keeps in.
            for (const auto& r : notes)
                if (r.ok && ! excluded (r) && r.detail.result.confident && r.detail.result.rootKey != r.label)
                    writeListeningPair (dir.getChildFile ("kept-disagreeing"), r, audioOf (o, r.row));
        }
        return rows;
    }

    //==========================================================================
    /** libebur128 (MIT), loaded at run time as the independent BS.1770 reference: nothing links it. */
    class Ebur128
    {
    public:
        Ebur128()
        {
            for (const auto* name : { "libebur128.so.1", "libebur128.so", "libebur128.dylib", "ebur128.dll" })
                if (lib.open (name))
                    break;
            init = (Init) lib.getFunction ("ebur128_init");
            add = (Add) lib.getFunction ("ebur128_add_frames_float");
            global = (Global) lib.getFunction ("ebur128_loudness_global");
            destroy = (Destroy) lib.getFunction ("ebur128_destroy");
        }

        bool available() const { return init && add && global && destroy; }

        /** Integrated loudness of one or two channels; NaN on failure. */
        double integrated (const std::vector<std::vector<float>>& channels, double fs)
        {
            if (! available() || channels.empty() || channels.size() > 2)
                return std::numeric_limits<double>::quiet_NaN();
            constexpr int modeI = (1 << 2) | (1 << 0);
            void* st = init ((unsigned) channels.size(), (unsigned long) fs, modeI);
            if (st == nullptr)
                return std::numeric_limits<double>::quiet_NaN();
            const auto n = channels[0].size();
            std::vector<float> interleaved (n * channels.size());
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t c = 0; c < channels.size(); ++c)
                    interleaved[i * channels.size() + c] = channels[c][i];
            double out = std::numeric_limits<double>::quiet_NaN();
            if (add (st, interleaved.data(), n) != 0 || global (st, &out) != 0)
                out = std::numeric_limits<double>::quiet_NaN();
            destroy (&st);
            return out;
        }

    private:
        using Init = void* (*) (unsigned, unsigned long, int);
        using Add = int (*) (void*, const float*, std::size_t);
        using Global = int (*) (void*, double*);
        using Destroy = void (*) (void**);
        juce::DynamicLibrary lib;
        Init init = nullptr;
        Add add = nullptr;
        Global global = nullptr;
        Destroy destroy = nullptr;
    };

    std::vector<float> sineAt (double freq, double dbfs, double fs, double seconds)
    {
        std::vector<float> x ((std::size_t) std::llround (seconds * fs));
        const auto a = std::pow (10.0, dbfs / 20.0);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (a * std::sin (2.0 * std::numbers::pi * freq * (double) i / fs));
        return x;
    }

    /** EBU Tech 3341's level sequences: (dBFS, seconds) on both channels of a 1 kHz sine, and the expected integrated loudness. */
    struct Sequence
    {
        const char* name;
        std::vector<std::pair<double, double>> parts;
        double expected;
    };
}

//==============================================================================
std::vector<Row> rootKey (const Options& o)
{
    auto rows = fineTuneRows();
    for (auto& r : vscoRows (o))
        rows.push_back (std::move (r));
    for (auto& r : nsynthRows (o))
        rows.push_back (std::move (r));
    for (auto& r : rows)
        r.note = (r.note.empty() ? "" : r.note + "; ") + "split " + o.split;
    return rows;
}

std::vector<Row> layers (const Options& o)
{
    Rows rows;
    const auto vsco = manifest (o, "vsco");
    if (vsco.empty())
        return { missingCorpus ("layer order, VSCO") };

    std::map<std::pair<std::string, std::string>, std::map<std::string, std::string>> byKey;     // (instrument, pitch) → layer → audio
    for (const auto& r : vsco)
        byKey[{ r.at ("instrument"), r.at ("pitch") }][r.at ("layer")] = r.at ("audio");
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> pairs;
    for (const auto& [key, layersOf] : byKey)
        if (layersOf.count ("low") && layersOf.count ("high") && layersOf.at ("low") != layersOf.at ("high"))
            pairs.push_back ({ key.first + " " + key.second, { layersOf.at ("low"), layersOf.at ("high") } });

    std::vector<an::LoudnessResult> low (pairs.size()), high (pairs.size());
    parallelFor (pairs.size(), o.jobs, [&] (std::size_t i)
                 {
                     const auto root = corpusDir (o);
                     if (auto a = an::kit::loadFile (root.getChildFile (juce::String (pairs[i].second.first))))
                         low[i] = an::measureLoudness (*a);
                     if (auto b = an::kit::loadFile (root.getChildFile (juce::String (pairs[i].second.second))))
                         high[i] = an::measureLoudness (*b);
                 });
    int misordered = 0, integratedMisordered = 0;
    std::vector<double> spans;
    std::string misses;
    for (std::size_t i = 0; i < pairs.size(); ++i)
    {
        std::vector<an::DropFile> stack (2);
        stack[0].name = "high";
        stack[0].loudness = high[i];
        stack[1].name = "low";
        stack[1].loudness = low[i];
        an::Options opt;
        opt.layerOrder = { an::LayerSource::loudness, an::LayerSource::header, an::LayerSource::name };
        const auto l = an::layerStack (stack, opt);
        if (l.order != std::vector<int> { 1, 0 })
        {
            ++misordered;
            misses += (misses.empty() ? "" : ", ") + pairs[i].first;
        }
        integratedMisordered += ! (high[i].integrated > low[i].integrated);
        spans.push_back (high[i].attack - low[i].attack);
    }
    const std::string g = "layer order, VSCO";
    rows.push_back (gated (gate9, g, "pairs misordered by attack-weighted loudness", misordered, 0.0, 0.0, 0.0, "pairs",
                           format ("%zu pairs%s%s", pairs.size(), misses.empty() ? "" : "; ", misses.c_str())));
    rows.push_back (reported (gate9, g, "attack span median", percentile (spans, 50.0), "LU"));
    rows.push_back (reported (gate9, g, "attack span p10", percentile (spans, 10.0), "LU"));
    rows.push_back (reported (gate9, g, "pairs misordered by integrated loudness", integratedMisordered, "pairs"));

    // NSynth: peak-normalised notes, so the order falls to the centroid; reported only.
    const auto nsynth = manifest (o, "nsynth");
    std::map<std::pair<std::string, std::string>, std::vector<std::map<std::string, std::string>>> stacks;
    for (const auto& r : nsynth)
        stacks[{ r.at ("instrument"), r.at ("pitch") }].push_back (r);
    std::vector<std::vector<std::map<std::string, std::string>>> list;
    for (auto& [k, v] : stacks)
        if (v.size() >= 3)
            list.push_back (v);
    if (o.quick && list.size() > 20)
        list.resize (20);
    std::vector<int> exactOrder (list.size(), 0), adjacentOk (list.size(), 0), adjacent (list.size(), 0), uncertain (list.size(), 0);
    parallelFor (list.size(), o.jobs, [&] (std::size_t s)
                 {
                     auto members = list[s];
                     std::sort (members.begin(), members.end(), [] (const auto& a, const auto& b) { return std::stoi (a.at ("velocity")) < std::stoi (b.at ("velocity")); });
                     std::vector<an::DropFile> stack;
                     for (const auto& m : members)
                     {
                         an::DropFile f;
                         f.name = juce::String (m.at ("id"));
                         if (auto a = an::kit::loadFile (audioOf (o, m)))
                             f.loudness = an::measureLoudness (*a);
                         stack.push_back (f);
                     }
                     an::Options opt;
                     opt.layerOrder = { an::LayerSource::loudness, an::LayerSource::header, an::LayerSource::name };
                     const auto l = an::layerStack (stack, opt);
                     bool exact = true;
                     for (std::size_t k = 0; k < l.order.size(); ++k)
                         exact &= l.order[k] == (int) k;
                     exactOrder[s] = exact;
                     uncertain[s] = l.orderUncertain;
                     std::vector<int> rank (l.order.size());
                     for (std::size_t k = 0; k < l.order.size(); ++k)
                         rank[(std::size_t) l.order[k]] = (int) k;
                     for (std::size_t k = 0; k + 1 < rank.size(); ++k)
                     {
                         ++adjacent[s];
                         adjacentOk[s] += rank[k] < rank[k + 1];
                     }
                 });
    const auto sum = [] (const std::vector<int>& v) { return std::accumulate (v.begin(), v.end(), 0); };
    const std::string gn = "layer order, NSynth (reported)";
    rows.push_back (reported (gate9, gn, "stacks in exact velocity order", percent (sum (exactOrder), (int) list.size()), "%", format ("%zu stacks of >= 3", list.size())));
    rows.push_back (reported (gate9, gn, "adjacent pairs in order", percent (sum (adjacentOk), sum (adjacent)), "%"));
    rows.push_back (reported (gate9, gn, "stacks flagged order uncertain", percent (sum (uncertain), (int) list.size()), "%"));
    for (auto& r : rows)
        r.note = (r.note.empty() ? "" : r.note + "; ") + "split " + o.split;
    return rows;
}

std::vector<Row> loudness (const Options& o)
{
    Rows rows;
    const std::string g = "normalise, known signals";
    for (auto fs : { 44100.0, 48000.0, 96000.0 })
    {
        const std::vector<std::vector<float>> mono { sineAt (997.0, -20.0, fs, 5.0) };
        rows.push_back (gated (gate9, g, format ("997 Hz at -20 dBFS, one channel, %.1f kHz", fs / 1000.0), an::integratedLoudness (mono, fs), -23.01, -23.06, -22.96, "LUFS"));
    }
    const std::vector<Sequence> sequences {
        { "3341 case 1: -23 dBFS, 20 s", { { -23.0, 20.0 } }, -23.0 },
        { "3341 case 2: -33 dBFS, 20 s", { { -33.0, 20.0 } }, -33.0 },
        { "3341 case 3: -36/-23/-36, 10/60/10 s", { { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 } }, -23.0 },
        { "3341 case 4: -72/-36/-23/-36/-72, 10/10/60/10/10 s", { { -72.0, 10.0 }, { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 }, { -72.0, 10.0 } }, -23.0 },
        { "3341 case 5: -26/-20/-26, 20/20.1/20 s", { { -26.0, 20.0 }, { -20.0, 20.1 }, { -26.0, 20.0 } }, -23.0 },
    };
    Ebur128 reference;
    for (const auto& s : sequences)
    {
        constexpr double fs = 48000.0;
        std::vector<float> x;
        for (const auto& [db, seconds] : s.parts)
        {
            const auto part = sineAt (1000.0, db, fs, seconds);
            x.insert (x.end(), part.begin(), part.end());
        }
        const std::vector<std::vector<float>> stereo { x, x };
        rows.push_back (gated (gate9, g, s.name, an::integratedLoudness (stereo, fs), s.expected, s.expected - 0.1, s.expected + 0.1, "LUFS",
                               "the signal's shape built here, not EBU's files"));
    }

    const std::string gr = "normalise, against libebur128";
    if (! reference.available())
    {
        rows.push_back (notGated (gate9, gr, "Agate's integrated loudness against an independent BS.1770", "libebur128 not installed (MIT; loaded at run time when present)"));
        return rows;
    }
    for (const auto* set : { "vsco", "nsynth" })
    {
        auto files = manifest (o, set);
        if (files.empty())
        {
            rows.push_back (missingCorpus (gr));
            continue;
        }
        // 20 files spread evenly over the half.
        Manifest pick;
        const auto step = std::max<std::size_t> (1, files.size() / 20);
        for (std::size_t i = 0; i < files.size() && pick.size() < 20; i += step)
            pick.push_back (files[i]);
        std::vector<double> diff (pick.size()), after (pick.size());
        std::atomic<int> clamped { 0 };
        parallelFor (pick.size(), o.jobs, [&] (std::size_t i)
                     {
                         Ebur128 ref;
                         diff[i] = after[i] = std::numeric_limits<double>::quiet_NaN();
                         auto a = an::kit::loadFile (audioOf (o, pick[i]));
                         if (! a)
                             return;
                         const auto measured = an::measureLoudness (*a);
                         const auto ours = measured.integrated;
                         diff[i] = ours - ref.integrated (a->channels, a->rate);
                         // A zone's level spans −96 … +24 dB: a file needing more cannot reach the target, and is counted apart.
                         if (-12.0 - ours > 24.0 || -12.0 - ours < -96.0)
                         {
                             ++clamped;
                             return;
                         }
                         const auto gain = std::pow (10.0f, an::normaliseGainDb (measured, -12.0) / 20.0f);
                         for (auto& ch : a->channels)
                             for (auto& v : ch)
                                 v *= gain;
                         after[i] = ref.integrated (a->channels, a->rate) - (-12.0);
                     });
        double worstDiff = 0.0, worstAfter = 0.0;
        std::string worstFile;
        for (std::size_t i = 0; i < pick.size(); ++i)
        {
            if (! (std::abs (diff[i]) <= std::abs (worstDiff)))
            {
                worstDiff = diff[i];
                worstFile = pick[i].at ("id");
            }
            if (! std::isnan (after[i]) && ! (std::abs (after[i]) <= std::abs (worstAfter)))
                worstAfter = after[i];
        }
        rows.push_back (atMost (gate9, gr, format ("%s: |Agate - libebur128|, worst of %zu", set, pick.size()), std::abs (worstDiff), 0.1, "LU", worstFile));
        rows.push_back (atMost (gate9, gr, format ("%s: |normalised - target -12|, by libebur128", set), std::abs (worstAfter), 0.1, "LU",
                                format ("%d of %zu need more than the zone's +24 dB and are left out", clamped.load(), pick.size())));
    }
    for (auto& r : rows)
        if (r.group == gr)
            r.note = (r.note.empty() ? "" : r.note + "; ") + "split " + o.split;
    return rows;
}

std::vector<Row> crop (const Options& o)
{
    Rows rows;
    for (const auto* set : { "vsco", "nsynth" })
    {
        auto files = manifest (o, set);
        if (files.empty())
        {
            rows.push_back (missingCorpus ("crop"));
            continue;
        }
        if (o.quick)
        {
            Manifest few;
            for (std::size_t i = 0; i < files.size(); i += 16)
                few.push_back (files[i]);
            files = few;
        }
        // An end crop moved is new and gated; an end it kept (the file's own first or last frame) is the file's, reported.
        std::vector<double> moved (files.size(), std::numeric_limits<double>::quiet_NaN()), kept = moved;
        parallelFor (files.size(), o.jobs, [&] (std::size_t i)
                     {
                         const auto a = an::kit::loadFile (audioOf (o, files[i]));
                         if (! a)
                             return;
                         const auto c = an::findCrop (*a);
                         if (c.silent)
                             return;
                         const auto steps = an::kit::cropStepRatio (an::applyCrop (a->channels, c), a->rate);
                         double m = -1.0, k = -1.0;
                         (c.start > 0 ? m : k) = steps.start;
                         (c.end < a->frames() ? m : k) = std::max (c.end < a->frames() ? m : k, steps.end);
                         if (m >= 0.0)
                             moved[i] = m;
                         if (k >= 0.0)
                             kept[i] = k;
                     });
        auto worstOf = [&] (const std::vector<double>& v, int& count, std::string& file)
        {
            double worst = 0.0;
            for (std::size_t i = 0; i < v.size(); ++i)
            {
                if (std::isnan (v[i]))
                    continue;
                ++count;
                if (v[i] > worst)
                {
                    worst = v[i];
                    file = files[i].at ("id");
                }
            }
            return worst;
        };
        int movedCount = 0, keptCount = 0;
        std::string movedFile, keptFile;
        const auto worstMoved = worstOf (moved, movedCount, movedFile);
        const auto worstKept = worstOf (kept, keptCount, keptFile);
        rows.push_back (atMost (gate9, "crop", format ("%s: step at the moved ends, worst of %d files", set, movedCount), worstMoved, 1.0, "x body p99",
                               movedFile + "; split " + o.split));
        rows.push_back (reported (gate9, "crop", format ("%s: step at the kept ends (the file's own), worst of %d files", set, keptCount), worstKept, "x body p99",
                                 keptFile + "; split " + o.split));
    }
    return rows;
}

} // namespace agate::measure
