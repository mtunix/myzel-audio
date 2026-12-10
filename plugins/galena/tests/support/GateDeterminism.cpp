// The Determinism gate (PLAN.md, Measurement and quality gates: golden renders of the committed
// excerpts per mode, at 4× and 16×, re-recorded only for an intended sound change). Each golden is
// 0.75 s of the left output from 3.5 s of the input (raw float32, mono, the excerpt's 44.1 kHz), an excerpt
// normalised to 0 dBFS through the processor at a −9 dB Ceiling with Auto Gain on: 4× with Linear
// and 16× with Minimum phase, every mode, each excerpt twice. Basalt's tolerance: the error's
// energy at least 60 dB under what the render changes (the output against the input at Auto
// Gain's gain, latency-aligned). Beside it, the output is bit-identical at any host block size.

#include "support/Corpus.h"
#include "support/MeasureKit.h"
#include "support/Rig.h"

#include <juce_core/juce_core.h>

#include <cstring>
#include <fstream>

namespace galena::measure
{

namespace
{
    constexpr double windowFrom = 3.5, windowSeconds = 0.75, ceilingDb = -9.0;

    struct Golden
    {
        const char* name;
        const char* excerpt;
        Mode mode;
        int factor;
        OversamplingFilter filter;
    };

    /** Fixed settings, not the defaults: a change of the defaults must not move these files. */
    const std::vector<Golden>& goldens()
    {
        using F = OversamplingFilter;
        static const std::vector<Golden> g {
            { "hard-4x-linear-overheads", "albumdb-extraordinary-overheads", Mode::hard, 2, F::linear },
            { "hard-16x-minimum-mix", "albumdb-it-aint-easy-mix", Mode::hard, 4, F::minimum },
            { "soft-4x-linear-mix", "albumdb-it-aint-easy-mix", Mode::soft, 2, F::linear },
            { "soft-16x-minimum-vocal", "albumdb-extraordinary-vocal", Mode::soft, 4, F::minimum },
            { "smooth-4x-linear-vocal", "albumdb-extraordinary-vocal", Mode::smooth, 2, F::linear },
            { "smooth-16x-minimum-bass", "albumdb-extraordinary-bass", Mode::smooth, 4, F::minimum },
            { "warm-4x-linear-bass", "albumdb-extraordinary-bass", Mode::warm, 2, F::linear },
            { "warm-16x-minimum-overheads", "albumdb-extraordinary-overheads", Mode::warm, 4, F::minimum },
        };
        return g;
    }

    struct Render
    {
        Channels out, in;   // the whole render, and its input
        int latency = 0;
        float gain = 1.0f;  // Auto Gain's
        double rate = 0.0;
    };

    Render render (const Golden& g, const std::vector<Excerpt>& corpus, const std::vector<int>& blocks)
    {
        const auto e = std::find_if (corpus.begin(), corpus.end(), [&g] (const Excerpt& x) { return x.name == g.excerpt; });
        if (e == corpus.end())
            throw std::runtime_error (std::string ("no excerpt ") + g.excerpt);
        const auto peak = std::max (peakOf (e->audio[0]), peakOf (e->audio[1]));
        const Channels in { scaled (e->audio[0], 1.0 / peak), scaled (e->audio[1], 1.0 / peak) };

        Rig rig (e->rate, 2, 4096);
        const auto s = at (g.mode, g.factor, g.filter, ceilingDb);
        RenderOptions ro;
        ro.blocks = blocks;
        auto r = rig.render (s, in, ro);
        return { std::move (r.out), in, r.latency, 1.0f / rig.ceilingNow(), e->rate };
    }

    std::string pathOf (const Options& o, const Golden& g)
    {
        return (o.goldenDir.empty() ? defaultGoldenDir() : o.goldenDir) + "/" + g.name + ".f32";
    }
}

std::vector<Row> determinism (const Options& o)
{
    const auto corpus = std::make_shared<std::vector<Excerpt>> (loadCorpus (o.corpusDir));
    std::vector<kit::Job> jobs;
    for (const auto& g : goldens())
        jobs.push_back ([&o, &g, corpus]
        {
            std::vector<Row> rows;
            const auto group = std::string ("goldens");
            const auto r = render (g, *corpus, { 512 });
            const auto rate = r.rate;
            const auto start = (size_t) (samplesFor (windowFrom, rate) + r.latency), length = (size_t) samplesFor (windowSeconds, rate);
            if (start + length > r.out[0].size())
                throw std::runtime_error ("the excerpt is shorter than the golden window");
            const Samples out (r.out[0].begin() + (std::ptrdiff_t) start, r.out[0].begin() + (std::ptrdiff_t) (start + length));
            Samples reference (length);
            for (size_t i = 0; i < length; ++i)
                reference[i] = r.in[0][start - (size_t) r.latency + i] * r.gain;

            const auto path = pathOf (o, g);
            if (o.updateGolden)
            {
                std::ofstream file (path, std::ios::binary);
                file.write (reinterpret_cast<const char*> (out.data()), (std::streamsize) (out.size() * sizeof (float)));
                rows.push_back (kit::reported ("determinism", group, std::string (g.name) + ": re-recorded", kit::db (rmsOf (out)),
                                               std::numeric_limits<double>::quiet_NaN(), "dBFS RMS", path));
            }
            else
            {
                // A missing file fails: a checkout without tests/golden must not pass with nothing compared.
                std::ifstream file (path, std::ios::binary);
                Samples golden (length);
                if (file)
                    file.read (reinterpret_cast<char*> (golden.data()), (std::streamsize) (golden.size() * sizeof (float)));
                const auto complete = file && (size_t) file.gcount() == golden.size() * sizeof (float);
                const auto errorDb = complete ? goldenErrorDb (out, golden, reference) : std::numeric_limits<double>::infinity();
                double changedSq = 0.0, inSq = 0.0;
                for (size_t i = 0; i < length; ++i)
                {
                    changedSq += std::pow ((double) reference[i] - golden[i], 2.0);
                    inSq += (double) reference[i] * reference[i];
                }
                rows.push_back (kit::atMost ("determinism", group, g.name, errorDb, -60.0, "dB re the change",
                                             complete ? kit::format ("the render changes the input by %.1f dB under it", 10.0 * std::log10 ((inSq + 1.0e-30) / (changedSq + 1.0e-30)))
                                                      : "no golden file at " + path));
            }

            // Bit-identical at any host block size.
            const auto varied = render (g, *corpus, { 1, 333, 4096, 17, 512, 2048, 64, 1000 });
            long differing = 0;
            for (size_t c = 0; c < 2; ++c)
                for (size_t i = 0; i < varied.out[c].size(); ++i)
                    differing += std::memcmp (&varied.out[c][i], &r.out[c][i], sizeof (float)) != 0 ? 1 : 0;
            rows.push_back (kit::atMost ("determinism", "block sizes", std::string (g.name) + ": samples differing from 512-sample blocks", (double) differing, 0.0,
                                         "samples", "blocks 1, 333, 4096, 17, 512, 2048, 64, 1000 cycled, the whole excerpt, both channels"));
            return rows;
        });
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
