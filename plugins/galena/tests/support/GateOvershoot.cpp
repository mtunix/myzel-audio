// The Ceiling and Safety clip residue gates (PLAN.md, Measurement and quality gates; NOTES.md,
// Overshoot after down-sampling, Gates): every mode × factor × filter × rate on sweeps, squares,
// impulse trains, white and low-passed noise, the corpus and an automated Ceiling and Input, read at
// the safety clip through the chain's probe. Ceiling: no sample after the clip above the c' = c / g it
// used, as the same float (PLAN.md Settled 108). Residue: what the clip removes, its peak against
// 20·log10(Σ|h| − 1) of that factor's decimator (in Warm, of decimator and DC blocker in series),
// computed here from the product's own resamplers.

#include "support/Corpus.h"
#include "support/MeasureKit.h"
#include "support/Rig.h"

#include "dsp/chain/EngineDesign.h"
#include "dsp/chain/GalenaChain.h"
#include "dsp/clip/Resampler.h"

#include <map>
#include <memory>
#include <mutex>

namespace galena::measure
{

namespace
{
    constexpr double ceilingDb = -6.0;

    // The bounds: the decimator's equivalent impulse response from the oversampled domain, one
    // host-rate response per oversampled phase, read through JUCE's down path alone.
    struct Bounds
    {
        double decimatorL1 = 1.0;   // Σ|h| over every phase, normalised to unity DC gain
        double warmL1 = 2.0;        // the same, the DC blocker after it at the host rate
        double peakDb() const { return kit::db (decimatorL1); }
        double residueDb() const { return kit::db (decimatorL1 - 1.0); }
        double warmPeakDb() const { return kit::db (warmL1); }
        double warmResidueDb() const { return kit::db (warmL1 - 1.0); }
    };

    Bounds computeBounds (OversamplingFilter filter, int factorIndex, double rate)
    {
        constexpr int block = 256;
        const auto factor = oversamplingFactor (factorIndex);
        const auto length = filter == OversamplingFilter::linear ? 1024 : 8192;
        const auto blockerLength = samplesFor (1.5, rate);

        std::vector<std::vector<double>> phases;
        if (factorIndex == 0)
        {
            phases.push_back ({ 1.0 });
        }
        else
        {
            auto resampler = dsp::clip::makeResampler (filter, factorIndex, block);
            juce::AudioBuffer<float> silence (2, block);
            silence.clear();
            const auto top = resampler->processSamplesUp (juce::dsp::AudioBlock<const float> (silence));
            auto* x = top.getChannelPointer (0);
            juce::AudioBuffer<float> out (2, block);

            for (int p = 0; p < factor; ++p)
            {
                resampler->reset();
                std::vector<double> h ((size_t) length);
                for (int start = 0; start < length; start += block)
                {
                    std::fill (x, x + block * factor, 0.0f);
                    std::fill (top.getChannelPointer (1), top.getChannelPointer (1) + block * factor, 0.0f);
                    if (start == 0)
                        x[p] = 1.0f;
                    juce::dsp::AudioBlock<float> down (out);
                    resampler->processSamplesDown (down);
                    for (int i = 0; i < block; ++i)
                        h[(size_t) (start + i)] = out.getSample (0, i);
                }
                phases.push_back (std::move (h));
            }
        }

        Bounds b;
        auto sum = 0.0, l1 = 0.0, warm = 0.0;
        for (const auto& h : phases)
        {
            dsp::DcBlock blocker;
            blocker.prepare (rate);
            for (int i = 0; i < (int) h.size() + blockerLength; ++i)
            {
                const auto v = i < (int) h.size() ? h[(size_t) i] : 0.0;
                sum += v;
                l1 += std::abs (v);
                warm += std::abs (blocker.process (v));
            }
        }
        b.decimatorL1 = l1 / sum;
        b.warmL1 = warm / sum;
        return b;
    }

    Bounds boundsFor (OversamplingFilter filter, int factorIndex, double rate)
    {
        static std::mutex lock;
        static std::map<std::tuple<int, int, double>, Bounds> cache;
        const auto key = std::make_tuple ((int) filter, factorIndex, rate);
        {
            const std::lock_guard<std::mutex> guard (lock);
            if (const auto it = cache.find (key); it != cache.end())
                return it->second;
        }
        const auto b = computeBounds (filter, factorIndex, rate);
        const std::lock_guard<std::mutex> guard (lock);
        cache[key] = b;
        return b;
    }

    enum class Moves
    {
        nothing,
        ceiling,
        input,
        both
    };

    struct Material
    {
        std::string name;
        Channels in;
        Moves moves = Moves::nothing;   // automated: excluded from the residue's bound
        bool noise = false;             // the residue's RMS is reported on it
        bool automated() const { return moves != Moves::nothing; }
    };

    /** Ceiling steps every 0.25 s through the smoother, the whole range and back, and smaller moves. */
    double automatedCeiling (int position, double rate)
    {
        static constexpr double steps[] { 0.0, -24.0, 0.0, -6.0, -12.0, -3.0, -24.0, -9.0 };
        return steps[(position / samplesFor (0.25, rate)) % 8];
    }

    /** Input steps every 0.25 s, from `offset` seconds on: the whole range both ways and smaller moves. */
    double automatedInput (int position, double rate, double offset = 0.0)
    {
        static constexpr double steps[] { 0.0, 24.0, 0.0, -12.0, 6.0, 12.0, -24.0, 3.0 };
        const auto shifted = position - samplesFor (offset, rate);
        return shifted < 0 ? 0.0 : steps[(shifted / samplesFor (0.25, rate)) % 8];
    }

    std::vector<Material> materials (const Options& o, double rate, double c, const std::vector<Excerpt>& corpus)
    {
        const auto seconds = o.quick ? 0.5 : 2.0;
        const auto n = samplesFor (seconds, rate);
        const auto over = [c] (double db) { return c * gainOf (db); };
        const auto top = std::min (20000.0, 0.45 * rate);

        std::vector<Material> m;
        m.push_back ({ "sweeps 20 Hz-20 kHz, +6 / +12 dB", { sweep (20.0, top, n, rate, over (6.0)), sweep (20.0, top, n, rate, over (12.0)) } });
        m.push_back ({ "sweep +24 dB / full-scale noise", { sweep (20.0, top, n, rate, over (24.0)), whiteNoise (n, 1.0, 11u) }, Moves::nothing, true });

        Samples squaresL, squaresR;
        for (const auto hz : { 100.0, 1000.0, 3000.0 })
        {
            append (squaresL, square (hz, n / 3, rate, over (12.0)));
            append (squaresR, square (hz, n / 3, rate, over (24.0)));
        }
        m.push_back ({ "squares 100 Hz, 1 kHz, 3 kHz, +12 / +24 dB", { squaresL, squaresR } });
        m.push_back ({ "impulse trains, +12 / +24 dB", { impulses (100, n / 2, over (12.0)), impulses (37, n / 2, over (24.0)) } });
        m.push_back ({ "noise low-passed at 100 Hz, +6 / +24 dB", { lowNoise (n, rate, over (6.0), 21u), lowNoise (n, rate, over (24.0), 22u) }, Moves::nothing, true });
        m.push_back ({ "white noise, +6 / +12 dB", { whiteNoise (n, over (6.0), 31u), whiteNoise (n, over (12.0), 32u) }, Moves::nothing, true });

        // An automated Ceiling (the input at 0 dBFS): stepping 0 ↔ −24 dB and smaller moves.
        m.push_back ({ "Ceiling automated 0 ... -24 dB, 997 Hz / noise at 0 dBFS", { sine (997.0, 2 * n, rate, 1.0), whiteNoise (2 * n, 1.0, 41u) }, Moves::ceiling });
        m.push_back ({ "Input automated -24 ... +24 dB, 997 Hz / noise at 0 dBFS", { sine (997.0, 2 * n, rate, 1.0), whiteNoise (2 * n, 1.0, 42u) }, Moves::input });
        m.push_back ({ "Ceiling and Input automated, 0.125 s apart, 997 Hz / noise at 0 dBFS", { sine (997.0, 2 * n, rate, 1.0), whiteNoise (2 * n, 1.0, 43u) },
                       Moves::both });

        // The corpus at its peak +12 dB over the Ceiling, run at this rate whatever it was recorded at.
        for (const auto& e : corpus)
        {
            auto l = e.audio[0], r = e.audio[1];
            if (o.quick)
            {
                l.resize (std::min (l.size(), (size_t) samplesFor (2.0, rate)));
                r.resize (l.size());
            }
            const auto peak = std::max (peakOf (l), peakOf (r));
            m.push_back ({ "corpus " + e.name + ", peak +12 dB", { scaled (l, over (12.0) / peak), scaled (r, over (12.0) / peak) } });
        }
        return m;
    }

    /**
        Samples whose c lies outside the Ceilings asked for: with a static Ceiling c must be the parameter's
        value as the same float; moving, within the range of what was asked T + 50 ms before (the smoother
        takes 21 ms, the steps are 0.25 s apart), so c can never pass the user's Ceiling.
    */
    long ceilingsOffRequest (const Samples& c, const Samples& requested, int latency, double rate, bool automated, std::string& at)
    {
        long off = 0;
        const auto window = (std::ptrdiff_t) samplesFor (0.05, rate);
        std::vector<std::ptrdiff_t> starts;
        for (size_t j = 0; j < requested.size(); ++j)
            if (j == 0 || ! juce::exactlyEqual (requested[j], requested[j - 1]))
                starts.push_back ((std::ptrdiff_t) j);

        size_t segment = 0;
        for (size_t i = 0; i < c.size() && i < requested.size(); ++i)
        {
            const auto j = std::max<std::ptrdiff_t> (0, (std::ptrdiff_t) i - latency);
            auto low = requested[(size_t) j], high = low;
            if (automated)
            {
                while (segment + 1 < starts.size() && starts[segment + 1] <= j)
                    ++segment;
                for (auto k = segment; k > 0 && starts[k] > j - window; --k)
                {
                    low = std::min (low, requested[(size_t) starts[k - 1]]);
                    high = std::max (high, requested[(size_t) starts[k - 1]]);
                }
            }
            const auto inside = automated ? (c[i] >= low && c[i] <= high) : juce::exactlyEqual (c[i], low);
            if (! inside && off++ == 0)
                at = kit::format ("sample %zu: c %.9g, asked %.9g ... %.9g", i, (double) c[i], (double) low, (double) high);
        }
        return off;
    }

    struct Stats
    {
        long ceilingOff = 0;                                // c the clip used outside the Ceilings asked for
        long exceptions = 0, samples = 0, overCeiling = 0;  // after the clip above c; samples seen; before it above c
        double prePeak = 0.0;                              // largest |pre| / c, static Ceilings
        double residuePeak = 0.0;                          // largest (|pre| − c) / c, static Ceilings
        double automatedResiduePeak = 0.0;                 // the same under the automated Ceiling (no bound)
        double noiseResidueRms = 0.0;                      // the largest residue RMS / c over the noise signals
        std::string prePeakAt, residuePeakAt, exceptionAt, ceilingOffAt;
    };

    Stats measureConfig (Rig& rig, const Settings& s, const std::vector<Material>& material)
    {
        Stats st;
        for (const auto& m : material)
        {
            RenderOptions ro;
            ro.capture = true;
            const auto rate = rig.rate();
            if (m.moves == Moves::ceiling || m.moves == Moves::both)
                ro.automate = [rate, both = m.moves == Moves::both] (int pos, Settings& x)
                {
                    x.ceilingDb = automatedCeiling (pos, rate);
                    if (both)
                        x.inputDb = automatedInput (pos, rate, 0.125);
                };
            else if (m.moves == Moves::input)
                ro.automate = [rate] (int pos, Settings& x) { x.inputDb = automatedInput (pos, rate); };
            const auto r = rig.render (s, m.in, ro);

            for (size_t ch = 0; ch < r.capture.before.size(); ++ch)
            {
                const auto& pre = r.capture.before[ch];
                const auto& post = r.capture.after[ch];
                const auto& c = r.capture.ceiling[ch];
                st.samples += (long) post.size();
                if (post.size() != m.in[ch].size())
                    st.exceptions += (long) m.in[ch].size();   // the probe must see every sample

                std::string offAt;
                if (const auto off = ceilingsOffRequest (c, r.capture.requested, r.latency, rig.rate(), m.automated(), offAt); off > 0)
                {
                    if (st.ceilingOff == 0)
                        st.ceilingOffAt = m.name + ", ch " + std::to_string (ch) + ", " + offAt;
                    st.ceilingOff += off;
                }

                auto sumSq = 0.0;
                for (size_t i = 0; i < post.size(); ++i)
                {
                    if (std::abs (post[i]) > c[i] || ! std::isfinite (post[i]))
                    {
                        if (st.exceptions++ == 0)
                            st.exceptionAt = kit::format ("%s, ch %zu, sample %zu: %.9g over %.9g", m.name.c_str(), ch, i, (double) post[i], (double) c[i]);
                    }
                    const auto excess = (std::abs ((double) pre[i]) - c[i]) / c[i];
                    if (excess > 0.0)
                        ++st.overCeiling;
                    const auto removed = ((double) pre[i] - post[i]) / c[i];
                    sumSq += removed * removed;
                    if (m.automated())
                    {
                        st.automatedResiduePeak = std::max (st.automatedResiduePeak, excess);
                        continue;
                    }
                    if (std::abs ((double) pre[i]) / c[i] > st.prePeak)
                    {
                        st.prePeak = std::abs ((double) pre[i]) / c[i];
                        st.prePeakAt = m.name;
                    }
                    if (excess > st.residuePeak)
                    {
                        st.residuePeak = excess;
                        st.residuePeakAt = m.name;
                    }
                }
                if (m.noise && ! post.empty())
                    st.noiseResidueRms = std::max (st.noiseResidueRms, std::sqrt (sumSq / (double) post.size()));
            }
        }
        return st;
    }

    struct ConfigRows
    {
        std::vector<Row> ceiling, residue;
    };

    ConfigRows rowsFor (const Settings& s, double rate, const Stats& st, const Bounds& b, float c)
    {
        ConfigRows rows;
        const auto group = kit::format ("%s, %s", kit::rateName (rate).c_str(), filterName (s.filter));
        const auto item = kit::format ("%s, %s", modeName (s.mode), factorName (s.live));
        rows.ceiling.push_back (kit::atMost ("ceiling", group, item, (double) st.exceptions, 0.0, "samples over c",
                                             st.exceptions > 0 ? st.exceptionAt
                                                               : kit::format ("%ld samples after the safety clip, c = %.9g at the static -6 dB", st.samples, (double) c)));
        rows.ceiling.push_back (kit::atMost ("ceiling", group, item + ": c against the Ceiling asked for", (double) st.ceilingOff, 0.0, "samples",
                                             st.ceilingOff > 0 ? st.ceilingOffAt
                                                               : std::string ("static: the parameters' c / g as the same float; automated (Ceiling, Input, both): within the steps asked for")));

        const auto warm = s.mode == Mode::warm;
        const auto boundDb = warm ? b.warmResidueDb() : b.residueDb();
        const auto peakBoundDb = warm ? b.warmPeakDb() : b.peakDb();
        const auto residueDb = kit::db (st.residuePeak);
        if (s.live == 0 && ! warm)
            rows.residue.push_back (kit::atMost ("residue", group, item + ": samples over c before the safety clip", (double) st.overCeiling, 0.0, "samples",
                                                 "Off is the bare curve: nothing to remove"));
        else
            rows.residue.push_back (kit::atMost ("residue", group, item + ": residue peak", residueDb, boundDb, "dB re c",
                                                 st.residuePeak > 0.0 ? "on " + st.residuePeakAt : "nothing removed"));
        rows.residue.push_back (kit::reported ("residue", group, item + ": pre-clip peak", kit::db (st.prePeak), peakBoundDb, "dB re c",
                                               kit::format ("on %s; target: the bound 20 log10 of the L1 norm", st.prePeakAt.c_str())));
        rows.residue.push_back (kit::reported ("residue", group, item + ": residue RMS on noise", kit::db (st.noiseResidueRms), std::numeric_limits<double>::quiet_NaN(),
                                               "dB re c", "white +6 / +12 dB, full-scale, low-passed: the largest"));
        rows.residue.push_back (kit::reported ("residue", group, item + ": residue peak under Ceiling and Input automation", kit::db (st.automatedResiduePeak),
                                               std::numeric_limits<double>::quiet_NaN(), "dB re c", "the bound assumes a static Ceiling and Input"));
        return rows;
    }

    ConfigRows overshootGrid (const Options& o)
    {
        // ceiling and residue share their renders: the second asks for what the first measured.
        static std::mutex lock;
        static std::map<std::string, ConfigRows> cache;
        std::string key = o.quick ? "q" : "f";
        for (const auto r : kit::ratesFor (o))
            key += kit::format (",%g", r);
        for (const auto f : kit::filtersFor (o))
            key += kit::format (",f%d", (int) f);
        for (const auto m : kit::modesFor (o))
            key += kit::format (",m%d", (int) m);
        for (const auto i : o.factors)
            key += kit::format (",x%d", i);
        key += o.corpusDir;
        {
            const std::lock_guard<std::mutex> guard (lock);
            if (const auto it = cache.find (key); it != cache.end())
                return it->second;
        }

        auto corpus = std::make_shared<std::vector<Excerpt>> (loadCorpus (o.corpusDir));
        if (o.quick)
            corpus->erase (std::remove_if (corpus->begin(), corpus->end(), [] (const Excerpt& e) { return e.category != "mix-open"; }), corpus->end());

        std::vector<kit::Job> jobs;
        for (const auto rate : kit::ratesFor (o))
            for (const auto filter : kit::filtersFor (o))
                for (const auto mode : kit::modesFor (o))
                    jobs.push_back ([&o, rate, filter, mode, corpus]
                    {
                        Rig rig (rate, 2, 512);
                        rig.set (at (mode, 0, filter, ceilingDb));
                        const auto c = rig.ceilingNow();
                        const auto material = materials (o, rate, (double) c, *corpus);
                        std::vector<Row> rows;
                        for (const auto factor : kit::factorsFor (o, rate))
                        {
                            const auto s = at (mode, factor, filter, ceilingDb);
                            const auto st = measureConfig (rig, s, material);
                            auto r = rowsFor (s, rate, st, boundsFor (filter, factor, rate), c);
                            rows.insert (rows.end(), r.ceiling.begin(), r.ceiling.end());
                            rows.insert (rows.end(), r.residue.begin(), r.residue.end());
                        }
                        return rows;
                    });

        ConfigRows all;
        for (auto& r : kit::runJobs (jobs, o.jobs))
            (r.gate == "residue" ? all.residue : all.ceiling).push_back (std::move (r));
        const std::lock_guard<std::mutex> guard (lock);
        cache[key] = all;
        return all;
    }
}

std::vector<Row> ceiling (const Options& o)
{
    return overshootGrid (o).ceiling;
}

std::vector<Row> residue (const Options& o)
{
    auto rows = overshootGrid (o).residue;

    // The bounds themselves beside NOTES.md's table (Overshoot after down-sampling), at 48 kHz.
    static constexpr double notesResidue[2][6] { { -400.0, -0.56, 1.15, 1.52, 1.61, 1.63 }, { -400.0, 9.14, 9.38, 9.41, 9.42, 9.42 } };
    for (const auto filter : kit::filtersFor (o))
        for (int i = 1; i < numOversamplingFactors; ++i)
        {
            const auto b = boundsFor (filter, i, 48000.0);
            rows.push_back (kit::reported ("residue", "the bounds, 48 kHz (product decimators)", kit::format ("%s %s: residue bound", filterName (filter), factorName (i)),
                                           b.residueDb(), notesResidue[(int) filter][i], "dB re c",
                                           kit::format ("target: NOTES; pre-clip bound %+.2f dB, Warm %+.2f / %+.2f dB", b.peakDb(), b.warmPeakDb(), b.warmResidueDb())));
        }
    return rows;
}

} // namespace galena::measure
