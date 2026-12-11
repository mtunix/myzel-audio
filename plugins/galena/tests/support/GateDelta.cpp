// The Delta gate (PLAN.md, Measurement and quality gates; NOTES.md, Delta). Output + Delta (two
// renders of the same input from reset, both at the same gain) against the down-sampled linear part
// L, DC-blocked in Warm, within −100 dB of L's peak. Below every knee the chain is that linear part
// alone, and scaling by a power of two is exact through every stage, so L is the render of the
// input scaled by 2⁻⁸ (under Smooth's knee after C5), scaled back by 2⁸. Delta exactly 0 below the knee.
// Again with Input +7.5 dB and Auto Gain off, so the gain after the clip is Input's (PLAN.md Settled 108).

#include "support/MeasureKit.h"
#include "support/Rig.h"

#include "common/dsp/FloatCompare.h"

namespace galena::measure
{

namespace
{
    constexpr double ceilingDb = -6.0;
    constexpr double down = 1.0 / 256.0;

    std::vector<Row> deltaFor (const Options& o, double rate, OversamplingFilter filter, Mode mode)
    {
        Rig rig (rate, 2, 512);
        rig.set (at (mode, 0, filter, ceilingDb));
        const auto c = (double) rig.ceilingNow();
        const auto n = samplesFor (o.quick ? 0.25 : 0.5, rate);
        const Channels loud { whiteNoise (n, 4.0 * c, 71u), whiteNoise (n, 4.0 * c, 72u) };
        const Channels quiet { scaled (loud[0], down), scaled (loud[1], down) };

        std::vector<Row> rows;
        const auto group = kit::format ("%s, %s, %s", kit::rateName (rate).c_str(), filterName (filter), modeName (mode));
        for (const auto factor : kit::factorsFor (o, rate))
        {
            auto s = at (mode, factor, filter, ceilingDb);
            for (const auto withInput : { false, true })
            {
                auto t = s;
                if (withInput)
                {
                    t.inputDb = 7.5;
                    t.autoGain = false;
                }
                const auto output = rig.render (t, loud);
                t.delta = true;
                const auto removed = rig.render (t, loud);
                t.delta = false;
                const auto linear = rig.render (t, quiet);

                auto worst = 0.0, peak = 0.0;
                for (size_t ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                    {
                        const auto l = (double) linear.out[ch][(size_t) i] / down;
                        worst = std::max (worst, std::abs ((double) output.out[ch][(size_t) i] + removed.out[ch][(size_t) i] - l));
                        peak = std::max (peak, std::abs (l));
                    }
                rows.push_back (kit::atMost ("delta", group, kit::format ("%s: Output + Delta - L%s", factorName (factor), withInput ? ", Input +7.5 dB" : ""),
                                             kit::db (worst / peak), -100.0, "dB re L's peak",
                                             withInput ? "uniform noise +-4c, Ceiling -6 dB, Input +7.5 dB, Auto Gain off" : "uniform noise +-4c, Ceiling -6 dB, Auto Gain on"));
            }

            // Below every knee after the pre-filter: ±0.24c at Off, ±0.072c with oversampling.
            const auto level = factor == 0 ? 0.24 : 0.072;
            const Channels idle { whiteNoise (n, level * c, 73u), whiteNoise (n, level * c, 74u) };
            s.delta = true;
            const auto silent = rig.render (s, idle);
            long nonZero = 0;
            for (const auto& ch : silent.out)
                for (const auto v : ch)
                    nonZero += myzel::dsp::isExactly (v, 0.0f) ? 0 : 1;
            rows.push_back (kit::atMost ("delta", group, kit::format ("%s: Delta below the knee, samples not 0", factorName (factor)), (double) nonZero, 0.0,
                                         "samples", kit::format ("uniform noise +-%gc", level)));
        }
        return rows;
    }
}

std::vector<Row> delta (const Options& o)
{
    std::vector<kit::Job> jobs;
    for (const auto rate : kit::ratesFor (o))
        for (const auto filter : kit::filtersFor (o))
            for (const auto mode : kit::modesFor (o))
                jobs.push_back ([&o, rate, filter, mode] { return deltaFor (o, rate, filter, mode); });
    return kit::runJobs (jobs, o.jobs);
}

} // namespace galena::measure
