// The Aliasing gate (PLAN.md, Measurement and quality gates; NOTES.md, Aliasing): a sine 12 dB
// over a −6 dB Ceiling on an odd bin of N = 16384, 1 to 15 kHz in 500 Hz steps, from reset in
// 512-sample blocks for (P + 1)·N samples (P = 1, Warm 3), the last N unwindowed. Non-harmonic
// energy in 20 Hz … 20 kHz, dB re the fundamental, before the safety clip (gated per mode and
// factor at NOTES's limits) and after it (reported). Two fundamentals per render, one per channel.

#include "support/MeasureKit.h"
#include "support/Rig.h"

namespace galena::measure
{

namespace
{
    constexpr int fftSize = 16384;
    constexpr double ceilingDb = -6.0;

    std::vector<double> fundamentals (const Options& o)
    {
        if (o.quick)
            return { 1000.0, 5000.0, 9000.0, 12500.0, 14500.0, 15000.0 };
        std::vector<double> f;
        for (auto hz = 1000.0; hz <= 15000.0 + 1.0; hz += 500.0)
            f.push_back (hz);
        return f;
    }

    /** A sine on bin k of N, its phase reduced exactly, so the run is periodic in N to the bit. */
    Samples binSine (int k, int length, double amplitude)
    {
        Samples x ((size_t) length);
        for (int i = 0; i < length; ++i)
            x[(size_t) i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * (double) (((std::int64_t) k * i) % fftSize) / fftSize));
        return x;
    }

    struct Worst
    {
        double before = -400.0, after = -400.0, beforeBin = -400.0;
        double beforeHz = 0.0, afterHz = 0.0, beforeBinHz = 0.0;
    };

    std::vector<Row> aliasingFor (const Options& o, double rate, OversamplingFilter filter, Mode mode)
    {
        Rig rig (rate, 2, 512);
        rig.set (at (mode, 0, filter, ceilingDb));
        const auto c = (double) rig.ceilingNow();
        const auto amplitude = 4.0 * c;
        const auto periods = mode == Mode::warm ? 4 : 2;
        const auto length = periods * fftSize;
        const auto freqs = fundamentals (o);

        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s, %s", kit::rateName (rate).c_str(), filterName (filter), modeName (mode));
        for (const auto factor : kit::factorsFor (o, rate, { 0, 1, 2, 3, 4, 5 }))
        {
            Worst w;
            for (size_t i = 0; i < freqs.size(); i += 2)
            {
                int bins[2] { aliasingBin (freqs[i], fftSize, rate), aliasingBin (freqs[std::min (i + 1, freqs.size() - 1)], fftSize, rate) };
                Channels in;
                for (const auto k : bins)
                    in.push_back (binSine (k, length, amplitude));

                RenderOptions ro;
                ro.capture = true;
                const auto r = rig.render (at (mode, factor, filter, ceilingDb), in, ro);
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    const auto hz = bins[ch] * rate / fftSize;
                    const auto pre = aliasingOf (r.capture.before[ch].data() + length - fftSize, fftSize, bins[ch], rate);
                    const auto post = aliasingOf (r.capture.after[ch].data() + length - fftSize, fftSize, bins[ch], rate);
                    if (pre.nonHarmonicDb > w.before)
                    {
                        w.before = pre.nonHarmonicDb;
                        w.beforeHz = hz;
                    }
                    if (pre.worstBinDb > w.beforeBin)
                    {
                        w.beforeBin = pre.worstBinDb;
                        w.beforeBinHz = hz;
                    }
                    if (post.nonHarmonicDb > w.after)
                    {
                        w.after = post.nonHarmonicDb;
                        w.afterHz = hz;
                    }
                }
            }
            rows.push_back (kit::atMost ("aliasing", group, kit::format ("%s, before the safety clip", factorName (factor)), w.before,
                                         aliasingLimitDb (mode, factor), "dBc",
                                         kit::format ("worst at %.0f Hz; worst single bin %.1f dBc (%.0f Hz)", w.beforeHz, w.beforeBin, w.beforeBinHz)));
            rows.push_back (kit::reported ("aliasing", group, kit::format ("%s, after the safety clip", factorName (factor)), w.after,
                                           std::numeric_limits<double>::quiet_NaN(), "dBc", kit::format ("worst at %.0f Hz", w.afterHz)));
        }
        return rows;
    }
}

std::vector<Row> aliasing (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o, { 44100.0, 48000.0, 96000.0 }, { 44100.0 }))
        for (const auto filter : kit::filtersFor (o))
            for (const auto mode : kit::modesFor (o))
                jobs.push_back ([&o, rate, filter, mode] { return aliasingFor (o, rate, filter, mode); });
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
