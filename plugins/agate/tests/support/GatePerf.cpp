// Gate 12 through the engine (PLAN.md, Performance budget; src/dsp/engine/NOTES.md, Gates): the
// cost of a voice is the engine's cycles with eight voices minus its cycles with none, per voice and
// output sample, the least of five runs of one second in 256-sample blocks, host 48 kHz, a stereo
// 48 kHz file (so r = 1 is the copy path, reported; r = 1.02 is the 2× path the budget names).
// User-space cycles from perf_event_open on the calling thread; on the hybrid reference (i9-12900K)
// `--cpu 4` pins that thread alone to a P-core, since the cycle event counts on the core type it was
// opened for, while the loader and the disk row stay unpinned. A run with the 1-minute load average
// above 2 is void. Percentages of a core assume the reference's 4.7 GHz: 0.1 % is 98 cycles per sample.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#if defined(__linux__)
    #include <pthread.h>
    #include <sched.h>
#endif

namespace agate::measure
{

std::vector<Row> diskStreaming (const Options&);

namespace
{
    constexpr const char* gate = "perf";
    constexpr double rate = 48000.0, referenceHz = 4.7e9;
    constexpr int block = 256, rootKey = 60;

    double percentOfCore (double cyclesPerSample) { return 100.0 * cyclesPerSample * rate / referenceHz; }

    const char* tierName (player::Tier t)
    {
        static const char* names[] { "Draft", "Standard", "High", "Render" };
        return names[(int) t];
    }

    enum class Config
    {
        player,         // filters off, drive 0, no slot with an amount
        budget,         // two LP 24 in series, ENV 2 and ENV 3 moving (PLAN's budget voice)
        modulated,      // the budget voice plus four LFOs and eight slots
        driven,         // the budget voice with drive 0.3
        ladder          // filter 1 the ladder, filter 2 LP 24
    };

    const char* configName (Config c)
    {
        switch (c)
        {
            case Config::player: return "player only (filters off, drive 0)";
            case Config::budget: return "two LP 24, three envelopes";
            case Config::modulated: return "two LP 24, three envelopes, four LFOs, eight slots";
            case Config::driven: return "two LP 24, three envelopes, drive 0.3";
            case Config::ladder: return "ladder and LP 24, three envelopes";
        }
        return "?";
    }

    engine::Instrument perfInstrument (const juce::File& file, Config c)
    {
        auto in = bareInstrument();
        in.voice.polyphony = 128;
        in.samples.push_back (sampleOf ("s00000001", file));
        in.groups[0].zones.push_back (wholeZone ("z00000001", "s00000001", rootKey));
        if (c == Config::player)
            return in;

        auto& v = in.voice;
        v.filters[0].mode = c == Config::ladder ? engine::FilterMode::ladder : engine::FilterMode::lowpass;
        v.filters[0].slope24 = true;
        v.filters[1].mode = engine::FilterMode::lowpass;
        v.filters[1].slope24 = true;
        v.routing = engine::FilterRouting::serial;
        // ENV 2 and 3 in long attacks for the whole run, each on a cutoff, so both move every tick.
        v.env[1] = { 0.0f, 3.0f, 0.0f, 1.0f, 0.5f, 0.3f, 0.0f, 1.0f, 1.0f, 0.0f };
        v.env[2] = { 0.0f, 2.5f, 0.0f, 1.0f, 0.5f, 0.3f, 0.0f, 1.0f, 1.0f, 0.0f };
        const auto slot = [] (const char* id, engine::ModSource s, engine::ModTarget t, float amount)
        {
            engine::MatrixSlot m;
            m.id = id;
            m.source.source = s;
            m.target = t;
            m.amount = amount;
            return m;
        };
        in.matrix.push_back (slot ("m000000e2", engine::ModSource::env2, engine::ModTarget::filter1Cutoff, -24.0f));
        in.matrix.push_back (slot ("m000000e3", engine::ModSource::env3, engine::ModTarget::filter2Cutoff, -12.0f));
        if (c == Config::driven)
            v.drive = 0.3f;
        if (c == Config::modulated)
        {
            for (int i = 0; i < engine::numLfos; ++i)
                v.lfo[(size_t) i].rateHz = 0.7f + 1.3f * (float) i;
            in.matrix.push_back (slot ("m000000f1", engine::ModSource::lfo1, engine::ModTarget::pitch, 0.1f));
            in.matrix.push_back (slot ("m000000f2", engine::ModSource::lfo2, engine::ModTarget::filter1Resonance, 0.1f));
            in.matrix.push_back (slot ("m000000f3", engine::ModSource::lfo3, engine::ModTarget::pan, 0.2f));
            in.matrix.push_back (slot ("m000000f4", engine::ModSource::lfo4, engine::ModTarget::level, -0.2f));
            in.matrix.push_back (slot ("m000000f5", engine::ModSource::velocity, engine::ModTarget::filter2Resonance, 0.1f));
            in.matrix.push_back (slot ("m000000f6", engine::ModSource::modWheel, engine::ModTarget::lfo1Depth, 0.5f));
        }
        return in;
    }

    /** Pins the calling thread to one core for its lifetime; threads it starts meanwhile inherit the pin. */
    struct PinnedThread
    {
        explicit PinnedThread (int cpu)
        {
#if defined(__linux__)
            if (cpu < 0 || pthread_getaffinity_np (pthread_self(), sizeof (previous), &previous) != 0)
                return;
            cpu_set_t one;
            CPU_ZERO (&one);
            CPU_SET ((size_t) cpu, &one);
            pinned = pthread_setaffinity_np (pthread_self(), sizeof (one), &one) == 0;
#else
            juce::ignoreUnused (cpu);
#endif
        }

        ~PinnedThread()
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

    /** The engine's cycles per output sample with `voices` notes at ratio r (the least of `runs`), and the voices that sounded. */
    double cyclesPerSample (EngineRig& rig, player::Tier tier, double r, int voices, int runs, std::int64_t frames, int* sounding)
    {
        rig.context.parameters.quality = tier == player::Tier::render ? player::Tier::standard : tier;
        rig.context.offline = tier == player::Tier::render;
        const auto semitones = 12.0 * std::log2 (r);
        const auto key = rootKey + (int) std::lround (semitones);
        rig.context.parameters.tune = (float) (semitones - std::round (semitones));
        std::vector<engine::Event> notes;
        for (int v = 0; v < voices; ++v)
            notes.push_back (events::on (0, key, 1.0f, v % 16, -1));

        double best = 1.0e300;
        for (int run = 0; run < runs; ++run)
        {
            rig.engine().reset();
            const auto out = rig.render (notes, frames, { block, 0u, false, false });
            best = std::min (best, (double) out.cycles / (double) frames);
            *sounding = rig.telemetry().activeVoices.load();
        }
        return best;
    }

    /** Budget of the voice (PLAN.md): 0.1 % at r ≤ rx (1.067 at 48 kHz), 0.2 % at r = 2, 0.35 % at r = 4, in cycles at 4.7 GHz. */
    double voiceBudget (double r) { return r <= 1.067 ? 97.9 : r <= 2.0 ? 195.8 : 342.6; }
} // namespace

std::vector<Row> perf (const Options& o)
{
    std::vector<Row> rows;
    rows.push_back (kit::reported (gate, "machine", "load average (1 min)", kit::loadAverage(), "",
                                   o.cpu >= 0 ? kit::format ("measuring thread on core %d; a run above 2 is void", o.cpu)
                                              : std::string ("unpinned: pin a P-core with --cpu; a run above 2 is void")));

    MemoryFiles files;
    const auto path = files.add ("tone", sineBuffer (220.0, rate, (std::int64_t) (6.0 * rate), 2, 0.3), rate);
    if (! kit::CycleCounter().cycles())
        rows.push_back (kit::reported (gate, "machine", "cycle counter", 0.0, "", "perf_event_open refused: the figures are nanoseconds"));

    const auto voices = 8;
    const auto runs = o.quick ? 3 : 5;
    const auto frames = (std::int64_t) (o.quick ? 0.25 * rate : 1.0 * rate);
    const auto tiers = o.quick ? std::vector<player::Tier> { player::Tier::standard }
                               : std::vector<player::Tier> { player::Tier::draft, player::Tier::standard, player::Tier::high, player::Tier::render };
    const auto configs = o.quick ? std::vector<Config> { Config::budget }
                                 : std::vector<Config> { Config::player, Config::budget, Config::modulated, Config::driven, Config::ladder };

    // One at a time: the counter measures the calling thread, and a second job would share its core's caches.
    for (const auto config : configs)
    {
        RigSetup s;
        s.hostRate = rate;
        s.maxBlock = block;
        s.readers = files.source();
        EngineRig rig (s);
        if (std::string error; ! rig.load (perfInstrument (path, config), &error))
        {
            rows.push_back (kit::gated (gate, configName (config), "load", 1.0, 0.0, 0.0, 0.0, "", error));
            continue;
        }

        // Pinned after the rig starts its loader, which keeps every core.
        const PinnedThread pin (o.cpu);
        for (const auto tier : tiers)
            for (const auto r : { 0.5, 1.0, 1.02, 2.0, 4.0 })
            {
                int sounding = 0, none = 0;
                const auto empty = cyclesPerSample (rig, tier, r, 0, runs, frames, &none);
                const auto full = cyclesPerSample (rig, tier, r, voices, runs, frames, &sounding);
                const auto perVoice = (full - empty) / voices;
                const auto group = kit::format ("%s", configName (config));
                const auto item = kit::format ("%s, r %g%s", tierName (tier), r, juce::exactlyEqual (r, 1.0) ? " (copy path)" : "");
                const auto note = kit::format ("%.3f %% of a core; engine with no voice %.1f cycles per sample; %d voices sounding", percentOfCore (perVoice), empty,
                                               sounding);
                if (sounding != voices)
                    rows.push_back (kit::gated (gate, group, item + ": voices sounding", (double) sounding, (double) voices, (double) voices, (double) voices, ""));
                if (config == Config::budget && tier == player::Tier::standard && ! juce::exactlyEqual (r, 1.0))
                    rows.push_back (kit::gated (gate, group, item, perVoice, voiceBudget (r), -std::numeric_limits<double>::infinity(), voiceBudget (r),
                                                "cycles/sample", note));
                else
                    rows.push_back (kit::reported (gate, group, item, perVoice, "cycles/sample", note));
            }

        // 64 voices at once, the budget voice at r = 0.5 (the 2x path): PLAN's 6.4 %.
        if (config == Config::budget)
            for (const auto tier : tiers)
            {
                int sounding = 0;
                const auto all = cyclesPerSample (rig, tier, 0.5, 64, runs, frames, &sounding);
                const auto item = kit::format ("%s, 64 voices at r 0.5", tierName (tier));
                if (tier == player::Tier::standard)
                    rows.push_back (kit::gated (gate, "64 voices", item, percentOfCore (all), 6.4, -std::numeric_limits<double>::infinity(), 6.4, "% of a core",
                                                kit::format ("%.0f cycles per sample, the whole engine; %d voices sounding", all, sounding)));
                else
                    rows.push_back (kit::reported (gate, "64 voices", item, percentOfCore (all), "% of a core",
                                                   kit::format ("%.0f cycles per sample; %d voices sounding", all, sounding)));
            }
    }

    auto disk = diskStreaming (o);
    rows.insert (rows.end(), disk.begin(), disk.end());
    return rows;
}

} // namespace agate::measure
