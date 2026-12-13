// The Perf gate (PLAN.md, Performance budget, Settled 40, 68, 80): % of one core at 48 kHz stereo,
// 512-sample blocks, through processBlock, noise peaking 6 dB over a −6 dB Ceiling, the best of
// three runs. Gated: Linear, Warm, Delta off, Live 4× ≤ 1.3 % and 16× ≤ 3.7 % with the Ceiling
// still, ≤ 1.5 % and 4.0 % with it automated (a new target every block, the worst case), and an
// engine crossfade ≤ 2× the 16× figure, timed over the blocks that ran two engines (4× and 16×, one
// warming up or both crossfading; ChainStatus::enginesRun); every other case reported. Wall time on
// the calling thread, pinned with --cpu. Load only slows a run down, so a gated row that fails
// while the 1-minute load average is above 2 is void, not failed; a pass stands.

#include "support/MeasureKit.h"
#include "support/Rig.h"

#include "plugin/PluginProcessor.h"

#include <chrono>

#if defined(__linux__)
    #include <pthread.h>
    #include <sched.h>
#endif

namespace galena::measure
{

namespace
{
    constexpr double rate = 48000.0, budget4 = 1.3, budget16 = 3.7;
    constexpr double automatedBudget4 = 1.5, automatedBudget16 = 4.0;
    constexpr int block = 512;

    struct Pinned
    {
        explicit Pinned (int cpu)
        {
#if defined(__linux__)
            if (cpu < 0)
                return;
            pthread_getaffinity_np (pthread_self(), sizeof (previous), &previous);
            cpu_set_t one;
            CPU_ZERO (&one);
            CPU_SET ((size_t) cpu, &one);
            pinned = pthread_setaffinity_np (pthread_self(), sizeof (one), &one) == 0;
#else
            juce::ignoreUnused (cpu);
#endif
        }

        ~Pinned()
        {
#if defined(__linux__)
            if (pinned)
                pthread_setaffinity_np (pthread_self(), sizeof (previous), &previous);
#endif
        }

        bool pinned = false;
#if defined(__linux__)
        cpu_set_t previous {};
#endif
    };

    struct Cost
    {
        double all = 0.0;           // % of one core over every block
        double twoEngines = 0.0;    // over the blocks that ran two engines; 0 if none did
        int twoEngineBlocks = 0;
    };

    /** % of one core, the best of three runs; `automate` may move the controls between blocks. */
    Cost costOf (const Settings& s, double seconds, const Automation& automate = {})
    {
        Rig rig (rate, 2, block);
        rig.restart (s);
        const auto c = (double) rig.ceilingNow();
        const Channels source { whiteNoise (block * 64, 2.0 * c, 81u), whiteNoise (block * 64, 2.0 * c, 82u) };
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        auto& processor = rig.processor();
        const auto blocks = (int) (rate * seconds / block);
        auto settings = s;

        const auto& status = processor.getChain().status();
        const auto blockSeconds = block / rate;

        const auto pass = [&] (int count)
        {
            Cost cost;
            auto total = 0.0, two = 0.0;
            for (int b = 0; b < count; ++b)
            {
                if (automate)
                {
                    automate (b * block, settings);
                    rig.set (settings);
                }
                for (int ch = 0; ch < 2; ++ch)
                    std::copy_n (source[(size_t) ch].begin() + (b % 64) * block, block, buffer.getWritePointer (ch));
                const auto start = std::chrono::steady_clock::now();
                processor.processBlock (buffer, midi);
                const auto spent = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
                total += spent;
                if (status.enginesRun.load (std::memory_order_relaxed) > 1)
                {
                    two += spent;
                    ++cost.twoEngineBlocks;
                }
            }
            cost.all = 100.0 * total / (count * blockSeconds);
            cost.twoEngines = cost.twoEngineBlocks > 0 ? 100.0 * two / (cost.twoEngineBlocks * blockSeconds) : 0.0;
            return cost;
        };

        pass (100);
        Cost best { 1.0e9, 1.0e9, 0 };
        for (int run = 0; run < 3; ++run)
        {
            const auto measured = pass (blocks);
            best.all = std::min (best.all, measured.all);
            best.twoEngines = std::min (best.twoEngines, measured.twoEngines);
            best.twoEngineBlocks = measured.twoEngineBlocks;
        }
        return best;
    }

    Row budgetRow (const std::string& group, const std::string& item, double measured, double limit, double load, const std::string& note)
    {
        auto r = kit::atMost ("perf", group, item, measured, limit, "% of a core", note);
        if (r.verdict == Verdict::fail && load > 2.0)
        {
            r.verdict = Verdict::notGated;
            r.note += kit::format ("; void: load average %.2f above 2", load);
        }
        return r;
    }
}

std::vector<Row> perf (const Options& o)
{
    std::vector<Row> rows;
    const auto load = kit::loadAverage();
    rows.push_back (kit::reported ("perf", "machine", "load average (1 min) at the start", load, 2.0, "",
                                   o.cpu >= 0 ? kit::format ("measuring thread on core %d; a failing row above 2 is void", o.cpu)
                                              : std::string ("unpinned (--cpu N pins it); a failing row above 2 is void")));
    const Pinned pin (o.cpu);
    if (o.cpu >= 0 && ! pin.pinned)
        rows.push_back (kit::reported ("perf", "machine", "pinning refused", (double) o.cpu, std::numeric_limits<double>::quiet_NaN(), "core", ""));

    const auto seconds = o.quick ? 2.0 : 3.0;
    const auto group = kit::format ("48 kHz stereo, %d-sample blocks, Delta off / on", block);
    const auto budgetGroup = std::string ("the budget: Linear, Warm, Delta off");

    std::vector<OversamplingFilter> filters = o.quick ? std::vector<OversamplingFilter> { OversamplingFilter::linear } : kit::filtersFor (o);
    std::vector<Mode> modes = o.quick ? std::vector<Mode> { Mode::warm } : kit::modesFor (o);
    double at16 = 0.0;
    for (const auto filter : filters)
        for (const auto mode : modes)
            for (const auto factor : kit::factorsFor (o, rate, { 2, 4 }))
                for (const auto withDelta : o.quick ? std::vector<bool> { false } : std::vector<bool> { false, true })
                {
                    auto s = at (mode, factor, filter, -6.0);
                    s.delta = withDelta;
                    const auto cost = costOf (s, seconds).all;
                    const auto item = kit::format ("%s, %s, %s, Delta %s", filterName (filter), modeName (mode), factorName (factor), withDelta ? "on" : "off");
                    const auto budgetCase = filter == OversamplingFilter::linear && mode == Mode::warm && ! withDelta;
                    if (budgetCase && (factor == 2 || factor == 4))
                        rows.push_back (budgetRow (budgetGroup, item, cost, factor == 2 ? budget4 : budget16, load, kit::format ("load average now %.2f", kit::loadAverage())));
                    else
                        rows.push_back (kit::reported ("perf", group, item, cost, std::numeric_limits<double>::quiet_NaN(), "% of a core"));
                    if (budgetCase && factor == 4)
                        at16 = cost;
                }

    // Two engines at once: Live between 4× and 16× every 50 ms, so a crossfade or a warm-up always runs.
    if (at16 > 0.0)
    {
        const auto s = at (Mode::warm, 2, OversamplingFilter::linear, -6.0);
        const auto period = samplesFor (0.05, rate);
        const auto cost = costOf (s, seconds, [period] (int pos, Settings& x) { x.live = (pos / period) % 2 == 0 ? 2 : 4; });
        rows.push_back (budgetRow (budgetGroup, "engine crossfades, Live 4x <-> 16x every 50 ms: the blocks running two engines", cost.twoEngines, 2.0 * at16, load,
                                   kit::format ("bound: twice the 16x figure, %.2f %%; %d of %d blocks; over every block %.2f %%", at16, cost.twoEngineBlocks,
                                                (int) (rate * seconds / block), cost.all)));
    }
    // The Ceiling always moving: a new target every block, so every oversampled sample reads its own c.
    for (const auto factor : kit::factorsFor (o, rate, { 2, 4 }))
    {
        const auto s = at (Mode::warm, factor, OversamplingFilter::linear, -6.0);
        const auto cost = costOf (s, seconds, [] (int pos, Settings& x)
        {
            const auto phase = std::fmod (pos / rate, 1.0);
            x.ceilingDb = std::round (-24.0 * (phase < 0.5 ? 2.0 * phase : 2.0 - 2.0 * phase) * 10.0) / 10.0;
        });
        const auto item = kit::format ("Linear, Warm, %s, Delta off, the Ceiling automated: a 1 Hz triangle 0 to -24 dB", factorName (factor));
        if (factor == 2 || factor == 4)
            rows.push_back (budgetRow (budgetGroup, item, cost.all, factor == 2 ? automatedBudget4 : automatedBudget16, load,
                                       kit::format ("a new target every block; load average now %.2f", kit::loadAverage())));
        else
            rows.push_back (kit::reported ("perf", "Ceiling automation", item, cost.all, std::numeric_limits<double>::quiet_NaN(), "% of a core", "a new target every block"));
    }

    rows.push_back (kit::reported ("perf", "machine", "load average (1 min) at the end", kit::loadAverage(), 2.0, "", ""));
    return rows;
}

} // namespace galena::measure
