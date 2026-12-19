// Gate 9, the time side (src/dsp/analysis/NOTES.md, Gates): slicing on E-GMD after the lag audit,
// auto-loop on VSCO's sustained notes (NSynth's loop role reported), zone per note on sequences of
// labelled notes. The labelled material is the local corpus (tools/corpus); --split picks the half,
// and the holdout is measured once, after tuning on the tune half.

#include "support/Measure.h"

#include "analysis/AnalysisKit.h"
#include "dsp/analysis/AutoLoop.h"
#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Onsets.h"
#include "dsp/analysis/Pitch.h"
#include "dsp/analysis/ZonePerNote.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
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

    Manifest manifest (const Options& o, const std::string& set, const std::string& role)
    {
        const auto dir = corpusDir (o);
        if (dir == juce::File())
            return {};
        Manifest out;
        for (auto& r : an::kit::readTsv (dir.getChildFile ("manifest").getChildFile (set + ".tsv")))
            if (r["split"] == o.split && juce::StringArray::fromTokens (juce::String (r["roles"]), ",", "").contains (juce::String (role)))
                out.push_back (std::move (r));
        return out;
    }

    juce::File corpusFile (const Options& o, const std::string& relative) { return corpusDir (o).getChildFile (juce::String (relative)); }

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

    Row missingCorpus (const std::string& group)
    {
        return notGated (gate9, group, "local corpus", "not found: pass --local-corpus DIR or set AGATE_CORPUS (tools/corpus fetches it)");
    }

    /** Note-on times (s) of a standard MIDI file, through its tempo map. */
    std::vector<double> midiOnsets (const juce::File& file)
    {
        juce::FileInputStream in (file);
        juce::MidiFile midi;
        if (! in.openedOk() || ! midi.readFrom (in))
            return {};
        midi.convertTimestampTicksToSeconds();
        std::vector<double> t;
        for (int k = 0; k < midi.getNumTracks(); ++k)
            for (const auto* e : *midi.getTrack (k))
                if (e->message.isNoteOn())
                    t.push_back (e->message.getTimeStamp());
        std::sort (t.begin(), t.end());
        return t;
    }

    std::vector<double> shifted (std::vector<double> t, double by)
    {
        for (auto& v : t)
            v += by;
        return t;
    }

    //==========================================================================
    struct Render
    {
        std::string id;
        bool ok = false;
        int lagMs = 0;
        std::vector<double> detected, reference;
    };

    Rows slicingRows (const Options& o)
    {
        const std::string group = "slicing, E-GMD";
        const auto rows = manifest (o, "egmd", "onsets");
        if (rows.empty())
            return { missingCorpus (group) };

        std::vector<Render> renders (rows.size());
        parallelFor (rows.size(), o.jobs, [&] (std::size_t i)
                     {
                         auto& r = renders[i];
                         r.id = rows[i].at ("id");
                         const auto audio = an::kit::loadFile (corpusFile (o, rows[i].at ("audio")));
                         const auto notes = midiOnsets (corpusFile (o, rows[i].at ("midi")));
                         if (! audio || notes.empty())
                             return;
                         const auto seconds = (double) audio->frames() / audio->rate;
                         std::vector<double> kept;
                         for (const auto t : notes)
                             if (t < seconds - 0.05)
                                 kept.push_back (t);
                         r.reference = an::combineOnsets (kept, 0.03);
                         r.detected = an::onsetSeconds (an::pickOnsets (an::odfPeaks (an::superFlux (audio->mono, audio->rate)), an::deltaOf (50.0)));

                         // The lag audit: the shift in −100 … +100 ms that matches the most at ±25 ms.
                         int best = -1;
                         for (int lag = -100; lag <= 100; lag += 5)
                         {
                             const auto tp = an::scoreOnsets (shifted (r.detected, -lag / 1000.0), r.reference, 0.025).truePositives;
                             if (tp > best || (tp == best && std::abs (lag) < std::abs (r.lagMs)))
                             {
                                 best = tp;
                                 r.lagMs = lag;
                             }
                         }
                         r.ok = true;
                     });

        int tp = 0, fp = 0, fn = 0, tp25 = 0, used = 0, unreadable = 0;
        std::vector<double> perFile, offsets;
        juce::StringArray late;
        for (const auto& r : renders)
        {
            if (! r.ok)
            {
                ++unreadable;
                continue;
            }
            if (std::abs (r.lagMs) > 20)
            {
                late.add (juce::String (r.id) + " " + juce::String (r.lagMs) + " ms");
                continue;
            }
            ++used;
            const auto s = an::scoreOnsets (r.detected, r.reference, 0.05);
            tp += s.truePositives;
            fp += s.falsePositives;
            fn += s.falseNegatives;
            tp25 += an::scoreOnsets (r.detected, r.reference, 0.025).truePositives;
            perFile.push_back (s.f);
            for (const auto ref : r.reference)
            {
                const auto it = std::min_element (r.detected.begin(), r.detected.end(), [&] (double a, double b) { return std::abs (a - ref) < std::abs (b - ref); });
                if (it != r.detected.end() && std::abs (*it - ref) <= 0.05)
                    offsets.push_back (1000.0 * (*it - ref));
            }
        }

        const auto fOf = [] (int t, int p, int n) { return t > 0 ? 2.0 * t / (2.0 * t + p + n) : 0.0; };
        Rows out;
        out.push_back (gated (gate9, group, "F at ±50 ms, pooled, δ 0.4", fOf (tp, fp, fn), 1.0, 0.90, 1.0, "",
                              format ("%s half, %d renders, TP %d FP %d FN %d", o.split.c_str(), used, tp, fp, fn)));
        out.push_back (reported (gate9, group, "precision", tp + fp > 0 ? (double) tp / (tp + fp) : 0.0, ""));
        out.push_back (reported (gate9, group, "recall", tp + fn > 0 ? (double) tp / (tp + fn) : 0.0, ""));
        out.push_back (reported (gate9, group, "F at ±25 ms", fOf (tp25, tp + fp - tp25, tp + fn - tp25), ""));
        out.push_back (reported (gate9, group, "per-render F, min", perFile.empty() ? 0.0 : *std::min_element (perFile.begin(), perFile.end()), "",
                                 format ("p10 %.3f, median %.3f", percentile (perFile, 10.0), percentile (perFile, 50.0))));
        out.push_back (reported (gate9, group, "timing, detected − reference, median", percentile (offsets, 50.0), "ms",
                                 format ("quartiles %.1f / %.1f, p5 %.1f, p95 %.1f", percentile (offsets, 25.0), percentile (offsets, 75.0),
                                         percentile (offsets, 5.0), percentile (offsets, 95.0))));
        out.push_back (reported (gate9, group, "renders left out by the lag audit", (double) late.size(), "renders",
                                 late.joinIntoString (", ").toStdString()));
        if (unreadable > 0)
            out.push_back (gated (gate9, group, "unreadable renders", (double) unreadable, 0.0, 0.0, 0.0, "renders"));
        return out;
    }

    //==========================================================================
    struct LoopNote
    {
        std::string id;
        bool readable = false;
        std::vector<an::LoopCandidate> candidates;
        std::vector<SeamMetrics> metrics;               // per candidate, the first three
    };

    bool passes (const SeamMetrics& m) { return m.step <= 1.0 && m.jump <= 1.0; }

    /** The candidate's body baked per channel, the channels' mean, three passes: the prototype's render_loop and seam_metrics. */
    SeamMetrics loopMetrics (const an::Audio& audio, const an::LoopCandidate& c)
    {
        const auto length = c.end - c.start;
        std::vector<double> mean ((size_t) length, 0.0);
        for (const auto& ch : audio.channels)
        {
            const auto body = an::bakedLoopBody (ch, c);
            for (size_t i = 0; i < body.size(); ++i)
                mean[i] += body[i] / (double) audio.channels.size();
        }
        std::vector<double> m;
        m.reserve ((size_t) (3 * length));
        for (int pass = 0; pass < 3; ++pass)
            m.insert (m.end(), mean.begin(), mean.end());
        return seamMetrics (m, length, 2 * length, audio.rate);
    }

    std::vector<LoopNote> searchLoops (const Options& o, const Manifest& rows)
    {
        std::vector<LoopNote> notes (rows.size());
        parallelFor (rows.size(), o.jobs, [&] (std::size_t i)
                     {
                         auto& n = notes[i];
                         n.id = rows[i].at ("id");
                         const auto audio = an::kit::loadFile (corpusFile (o, rows[i].at ("audio")));
                         if (! audio)
                             return;
                         n.readable = true;
                         const auto pitch = an::analysePitch (audio->mono, audio->rate);
                         if (! pitch.result.voiced || pitch.result.stableEnd <= pitch.result.stableStart)
                             return;
                         an::LoopSearch search { &audio->mono, audio->rate, pitch.result.stableStart, pitch.result.stableEnd, pitch.result.trackerF0 };
                         n.candidates = an::findLoops (search);
                         for (size_t k = 0; k < std::min<size_t> (3, n.candidates.size()); ++k)
                             n.metrics.push_back (loopMetrics (*audio, n.candidates[k]));
                     });
        return notes;
    }

    Rows loopRows (const std::string& group, const std::vector<LoopNote>& notes, bool gate, const std::string& split)
    {
        int rank0 = 0, firstThree = 0, step0 = 0, jump0 = 0, without = 0, unreadable = 0;
        std::vector<double> ncc, seconds, xfade;
        for (const auto& n : notes)
        {
            if (! n.readable)
                ++unreadable;
            if (n.metrics.empty())
            {
                ++without;
                continue;
            }
            rank0 += passes (n.metrics[0]) ? 1 : 0;
            step0 += n.metrics[0].step <= 1.0 ? 1 : 0;
            jump0 += n.metrics[0].jump <= 1.0 ? 1 : 0;
            firstThree += std::any_of (n.metrics.begin(), n.metrics.end(), passes) ? 1 : 0;
            ncc.push_back (n.candidates[0].ncc);
            xfade.push_back ((double) n.candidates[0].crossfade);
        }
        const auto total = (int) notes.size();
        const auto note = format ("%s half, %d notes, %d without a candidate (rank 0 passes on %.1f %% of the rest)", split.c_str(), total, without,
                                  percent (rank0, total - without));
        Rows out;
        if (gate)
        {
            out.push_back (gated (gate9, group, "rank 0 passes, % of notes", percent (rank0, total), 100.0, 80.0, 100.0, "%", note));
            out.push_back (gated (gate9, group, "a pass among the first 3, % of notes", percent (firstThree, total), 100.0, 90.0, 100.0, "%",
                                  format ("%d of %d", firstThree, total)));
        }
        else
        {
            out.push_back (reported (gate9, group, "rank 0 passes, % of notes", percent (rank0, total), "%", note));
            out.push_back (reported (gate9, group, "a pass among the first 3, % of notes", percent (firstThree, total), "%", format ("%d of %d", firstThree, total)));
        }
        out.push_back (reported (gate9, group, "rank 0 step <= 1, % of notes", percent (step0, total), "%"));
        out.push_back (reported (gate9, group, "rank 0 jump <= 1, % of notes", percent (jump0, total), "%"));
        out.push_back (reported (gate9, group, "rank 0 NCC, median", percentile (ncc, 50.0), ""));
        out.push_back (reported (gate9, group, "rank 0 crossfade, median", percentile (xfade, 50.0), "frames"));
        if (unreadable > 0)
            out.push_back (gated (gate9, group, "unreadable files", (double) unreadable, 0.0, 0.0, 0.0, "files"));
        return out;
    }

    void writeLoopTable (const Options& o, const std::string& set, const std::vector<LoopNote>& notes)
    {
        if (o.dumpDir.empty())
            return;
        juce::String text ("id\trank\ts\te\tncc\tX\tr\tstep\tjump\n");
        for (const auto& n : notes)
            for (size_t k = 0; k < n.metrics.size(); ++k)
            {
                const auto& c = n.candidates[k];
                text << juce::String (n.id) << "\t" << (int) k << "\t" << c.start << "\t" << c.end << "\t" << juce::String (c.ncc, 6) << "\t"
                     << c.crossfade << "\t" << juce::String (c.r, 6) << "\t" << juce::String (n.metrics[k].step, 4) << "\t"
                     << juce::String (n.metrics[k].jump, 4) << "\n";
            }
        juce::File (o.dumpDir).getChildFile ("loops_" + set + "_" + o.split + ".tsv").replaceWithText (text);
    }

    //==========================================================================
    struct Labelled
    {
        std::vector<float> mono;
        double rate = 0.0;
        int key = 0;
        std::int64_t onset = 0;                         // the crop's start: where the note becomes audible
    };

    /** 20 sequences of 8 notes joined with 0 … 50 ms of silence; F of the slice starts against the notes, root per matched slice. */
    Rows zoneRows (const Options& o, const std::string& set, const Manifest& rows, bool pitchClassOnly)
    {
        const std::string group = "zone per note, " + set;
        if (rows.size() < 8)
            return { missingCorpus (group) };

        constexpr int sequences = 20, perSequence = 8;
        myzel::testing::PortableRandom rng (set == "VSCO" ? 9001u : 9002u);
        std::vector<std::vector<std::size_t>> picks (sequences);
        std::vector<std::vector<double>> gaps (sequences);
        for (int s = 0; s < sequences; ++s)
            for (int k = 0; k < perSequence; ++k)
            {
                picks[(size_t) s].push_back (std::min (rows.size() - 1, (std::size_t) (rng.uniform() * (double) rows.size())));
                gaps[(size_t) s].push_back (rng.uniform (0.0, 0.05));
            }

        struct Outcome
        {
            int tp = 0, fp = 0, fn = 0, matched = 0, confident = 0, correct = 0;
            bool ok = true;
        };
        std::vector<Outcome> outcomes (sequences);
        parallelFor ((std::size_t) sequences, o.jobs, [&] (std::size_t s)
                     {
                         auto& out = outcomes[s];
                         an::Audio audio;
                         std::vector<std::pair<double, int>> truth;
                         for (int k = 0; k < perSequence; ++k)
                         {
                             const auto& row = rows[picks[s][(size_t) k]];
                             const auto note = an::kit::loadFile (corpusFile (o, row.at ("audio")));
                             if (! note || (audio.rate > 0.0 && ! juce::exactlyEqual (note->rate, audio.rate)))
                             {
                                 out.ok = false;
                                 return;
                             }
                             audio.rate = note->rate;
                             // The reference: where the note becomes audible in the mono mix the sequence is made of.
                             an::Audio monoNote;
                             monoNote.rate = note->rate;
                             monoNote.mono = note->mono;
                             monoNote.channels = { note->mono };
                             const auto crop = an::findCrop (monoNote, -60.0f);
                             const auto at = (std::int64_t) audio.mono.size();
                             truth.emplace_back ((double) (at + (crop.silent ? 0 : crop.start)) / audio.rate, std::stoi (row.at ("pitch")));
                             audio.mono.insert (audio.mono.end(), note->mono.begin(), note->mono.end());
                             audio.mono.insert (audio.mono.end(), (size_t) std::llround (gaps[s][(size_t) k] * audio.rate), 0.0f);
                         }
                         audio.channels = { audio.mono };

                         const auto zones = an::zonePerNote (audio);
                         std::vector<double> starts, reference;
                         for (const auto& z : zones)
                             starts.push_back ((double) z.sliceStart / audio.rate);
                         for (const auto& t : truth)
                             reference.push_back (t.first);
                         const auto score = an::scoreOnsets (starts, reference, 0.05);
                         out.tp = score.truePositives;
                         out.fp = score.falsePositives;
                         out.fn = score.falseNegatives;

                         for (const auto& [t, key] : truth)
                         {
                             const an::NoteZone* nearest = nullptr;
                             for (const auto& z : zones)
                                 if (std::abs ((double) z.sliceStart / audio.rate - t) <= 0.05
                                     && (nearest == nullptr || std::abs ((double) z.sliceStart / audio.rate - t) < std::abs ((double) nearest->sliceStart / audio.rate - t)))
                                     nearest = &z;
                             if (nearest == nullptr)
                                 continue;
                             ++out.matched;
                             if (! nearest->pitched)
                                 continue;
                             ++out.confident;
                             const bool right = pitchClassOnly ? ((nearest->rootKey - key) % 12 + 12) % 12 == 0 : nearest->rootKey == key;
                             out.correct += right ? 1 : 0;
                         }
                     });

        Outcome sum;
        int failed = 0;
        for (const auto& r : outcomes)
        {
            failed += r.ok ? 0 : 1;
            sum.tp += r.tp;
            sum.fp += r.fp;
            sum.fn += r.fn;
            sum.matched += r.matched;
            sum.confident += r.confident;
            sum.correct += r.correct;
        }
        const auto f = sum.tp > 0 ? 2.0 * sum.tp / (2.0 * sum.tp + sum.fp + sum.fn) : 0.0;
        const auto what = pitchClassOnly ? "root's pitch class, % of confident slices" : "root, % of confident slices";
        Rows out;
        out.push_back (gated (gate9, group, "slice F at ±50 ms against the notes", f, 1.0, 0.90, 1.0, "",
                              format ("%s half, %d sequences of 8, TP %d FP %d FN %d", o.split.c_str(), sequences - failed, sum.tp, sum.fp, sum.fn)));
        out.push_back (gated (gate9, group, what, percent (sum.correct, sum.confident), 100.0, 98.0, 100.0, "%",
                              format ("%d of %d", sum.correct, sum.confident)));
        out.push_back (reported (gate9, group, "confident, % of matched slices", percent (sum.confident, sum.matched), "%",
                                 format ("%d of %d", sum.confident, sum.matched)));
        if (failed > 0)
            out.push_back (gated (gate9, group, "sequences not built", (double) failed, 0.0, 0.0, 0.0, "sequences"));
        return out;
    }
} // namespace

std::vector<Row> onsets (const Options& o)
{
    return slicingRows (o);
}

std::vector<Row> autoLoop (const Options& o)
{
    Rows out;
    const auto vsco = manifest (o, "vsco", "loop");
    if (vsco.empty())
        out.push_back (missingCorpus ("auto-loop, VSCO"));
    else
    {
        const auto notes = searchLoops (o, vsco);
        writeLoopTable (o, "vsco", notes);
        for (auto& r : loopRows ("auto-loop, VSCO", notes, true, o.split))
            out.push_back (std::move (r));
    }

    // NSynth's loop role within 21 … 108, as the prototype; every fourth note with --quick.
    Manifest nsynth;
    std::size_t index = 0;
    for (auto& r : manifest (o, "nsynth", "loop"))
    {
        const auto key = std::stoi (r.at ("pitch"));
        if (key >= 21 && key <= 108 && (! o.quick || index++ % 4 == 0))
            nsynth.push_back (std::move (r));
    }
    if (nsynth.empty())
        out.push_back (missingCorpus ("auto-loop, NSynth"));
    else
    {
        const auto notes = searchLoops (o, nsynth);
        writeLoopTable (o, "nsynth", notes);
        for (auto& r : loopRows ("auto-loop, NSynth", notes, false, o.split))
            out.push_back (std::move (r));
    }
    return out;
}

std::vector<Row> zonePerNote (const Options& o)
{
    Rows out;
    Manifest vsco;
    for (auto& r : manifest (o, "vsco", "pitch"))
        if (! transposing.count (r.at ("instrument")))
            vsco.push_back (std::move (r));
    for (auto& r : zoneRows (o, "VSCO", vsco, false))
        out.push_back (std::move (r));
    Manifest nsynth;
    for (auto& r : manifest (o, "nsynth", "pitch"))
        if (const auto key = std::stoi (r.at ("pitch")); key >= 21 && key <= 108)
            nsynth.push_back (std::move (r));
    for (auto& r : zoneRows (o, "NSynth", nsynth, true))
        out.push_back (std::move (r));
    return out;
}

} // namespace agate::measure
