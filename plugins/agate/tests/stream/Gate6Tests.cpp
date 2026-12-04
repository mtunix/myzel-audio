// Gate 6, the stream's rows (../../src/dsp/stream/NOTES.md, Gates): voices streaming 20 s files
// through the fault-injecting reader at 2 ± 2 ms per read, on a real-time paced audio thread, with
// the engine's underrun margin. Nominal: no underrun at all. Stalled: the voices of the stalled file
// fade once each, the others play on, and the file streams again afterwards. Failing: its voices fade
// and count, the instrument plays on. Every frame a voice passes is checked against the file, and the
// audio thread allocates nothing. `-s` prints the measured figures.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <random>
#include <sstream>

#if JUCE_LINUX || JUCE_MAC
 #include <sys/resource.h>
#endif

using namespace agate::stream;
using namespace agate::stream::testing;

namespace
{
    /** Seeded and the same on every platform (std::mt19937 is specified bit for bit). */
    struct Random
    {
        std::mt19937 engine { 2026u };
        double uniform() noexcept { return (double) engine() / 4294967296.0; }
        double uniform (double low, double high) noexcept { return low + (high - low) * uniform(); }
    };

    double processCpuMs()
    {
#if JUCE_LINUX || JUCE_MAC
        rusage u {};
        getrusage (RUSAGE_SELF, &u);
        return 1000.0 * ((double) u.ru_utime.tv_sec + (double) u.ru_stime.tv_sec) + ((double) u.ru_utime.tv_usec + (double) u.ru_stime.tv_usec) / 1000.0;
#else
        return -1.0;
#endif
    }

    struct Config
    {
        int voices = 64;
        double seconds = 8.0;
        std::int64_t head = 32768;
        int workers = 2;
        double semitones = 12.0;            // keys ± this from the root: ratios 2^(±1)
        int files = 8;
        double fileSeconds = 20.0;
        double noteSeconds = 4.0;
        double jitterMs = 4.0;              // 2 ± 2 ms per read
    };

    struct NoteRecord
    {
        int slot = 0, file = 0;
        double start = 0.0;
        bool cut = false;                   // still playing when the run ended
        VoiceCounts counts;
    };

    struct Result
    {
        VoiceCounts total;
        std::vector<NoteRecord> notes;
        long allocations = 0;
        double worstLateMs = 0.0, worstBlockMs = 0.0, worstSecondsToEmpty = 0.0;
        double loaderCpuShare = -1.0;       // of one core, process CPU minus the audio thread's
        double loaderBusyShare = 0.0;       // workers' time in jobs (reader sleeps included), of one core
        std::uint64_t streamJobs = 0, abandoned = 0, readFailures = 0;
    };

    /**
        Runs the voices. chooseFile (slot, time) gives the file of a note starting now, or −1 to
        start none; onBlock (rig, time) runs on the audio thread before the voices of each block.
    */
    Result run (const Config& config, const std::function<int (int slot, double time, Random&)>& chooseFile,
                const std::function<void (Rig&, double time)>& onBlock = {}, const std::function<void (Rig&)>& setup = {})
    {
        LoaderOptions options;
        options.workers = config.workers;
        Rig rig (options);

        std::vector<std::shared_ptr<const SampleData>> data;
        for (int i = 0; i < config.files; ++i)
        {
            auto& f = rig.add (makeTestFile ("gate6-" + juce::String (i), (int) (config.fileSeconds * 48000.0), 2, 600u + (std::uint32_t) i));
            data.push_back (rig.load (f, headPlan (config.head)));
            REQUIRE (data.back()->isReady());
            REQUIRE_FALSE (data.back()->wholeFile);
            f.faults->jitterMs = config.jitterMs;
        }

        if (setup)
            setup (rig);

        auto& pool = rig.makePool (config.voices + 32);
        std::vector<TestVoice> voices ((size_t) config.voices);
        std::vector<int> current ((size_t) config.voices, -1);
        std::vector<double> nextStart ((size_t) config.voices);
        for (int s = 0; s < config.voices; ++s)
            nextStart[(size_t) s] = config.noteSeconds * s / config.voices;

        Result result;
        result.notes.resize ((size_t) (config.voices * (config.seconds / config.noteSeconds + 4.0)));
        size_t numNotes = 0;
        Random random;

        auto close = [&] (int s)
        {
            if (const auto n = current[(size_t) s]; n >= 0)
                result.notes[(size_t) n].counts = voices[(size_t) s].counts();
            current[(size_t) s] = -1;
        };

        PacedRun paced;
        paced.seconds = config.seconds;
        rig.loader->stats().resetWorst();
        const auto cpu0 = processCpuMs();
        const auto busy0 = rig.loader->stats().busyMs.load();
        double audioCpuMs = 0.0;

        paced.run ([&] (int, double t)
                   {
                       const auto c0 = juce::Time::getMillisecondCounterHiRes();
                       if (onBlock)
                           onBlock (rig, t);

                       for (int s = 0; s < config.voices; ++s)
                       {
                           auto& v = voices[(size_t) s];
                           if (! v.active())
                           {
                               close (s);
                               if (t >= nextStart[(size_t) s] && numNotes < result.notes.size())
                               {
                                   const auto file = chooseFile (s, t, random);
                                   if (file >= 0)
                                   {
                                       const auto& f = *rig.files[(size_t) file];
                                       TestVoice::Params p;
                                       p.file = &f;
                                       p.data = data[(size_t) file].get();
                                       p.start = 0;
                                       p.end = f.frames();
                                       p.ratio = std::exp2 (random.uniform (-config.semitones, config.semitones) / 12.0);
                                       p.reach = std::min (392, (int) std::ceil (16.0 * std::max (1.0, p.ratio)));
                                       p.lengthSamples = (int) (config.noteSeconds * 48000.0);
                                       v = TestVoice();
                                       v.start (p, *rig.port, &pool);
                                       result.notes[numNotes] = { s, file, t, false, {} };
                                       current[(size_t) s] = (int) numNotes++;
                                   }
                               }
                           }

                           for (int k = 0; k < paced.blockSamples / TestVoice::tickSamples; ++k)
                               v.tick();
                       }
                       audioCpuMs += juce::Time::getMillisecondCounterHiRes() - c0;
                   });

        for (int s = 0; s < config.voices; ++s)
        {
            if (voices[(size_t) s].active() && current[(size_t) s] >= 0)
                result.notes[(size_t) current[(size_t) s]].cut = true;
            voices[(size_t) s].finish();
            close (s);
        }

        const auto cpu = processCpuMs() - cpu0;
        result.notes.resize (numNotes);
        for (const auto& n : result.notes)
            result.total.add (n.counts);

        auto& stats = rig.loader->stats();
        result.allocations = paced.allocations;
        result.worstLateMs = paced.worstLateMs;
        result.worstBlockMs = paced.worstBlockMs;
        result.worstSecondsToEmpty = stats.worstSecondsToEmpty.load();
        result.loaderCpuShare = cpu >= 0.0 ? (cpu - audioCpuMs) / (1000.0 * config.seconds) : -1.0;
        result.loaderBusyShare = (stats.busyMs.load() - busy0) / (1000.0 * config.seconds);
        result.streamJobs = stats.streamJobs.load();
        result.abandoned = stats.abandonedJobs.load();
        result.readFailures = stats.readFailures.load();

        for (int i = 0; i < 5000 && ! pool.allFree(); ++i)
            sleepMs (1.0);
        CHECK (pool.allFree());
        return result;
    }

    std::string describe (const Config& c, const Result& r)
    {
        std::ostringstream s;
        s << c.voices << " voices, " << c.seconds << " s, head " << c.head << ", " << c.workers << " workers, ±" << c.semitones << " st: "
          << r.notes.size() << " notes, " << r.total.underruns << " underruns, " << r.total.hardUnderruns << " hard, "
          << r.total.noRing << " without a ring, " << r.total.mismatches << " wrong frames of " << r.total.framesChecked
          << "; worst time to empty " << r.worstSecondsToEmpty << " s; loader CPU " << 100.0 * r.loaderCpuShare
          << " % of a core (busy " << 100.0 * r.loaderBusyShare << " %); " << r.streamJobs << " jobs, " << r.abandoned << " abandoned; "
          << "audio block worst " << r.worstBlockMs << " ms, late " << r.worstLateMs << " ms; " << r.allocations << " allocations";
        return s.str();
    }

    int anyFile (int, double, Random& random) { return (int) (random.uniform() * 8.0); }
} // namespace

TEST_CASE ("Gate 6: 64 voices stream with no underrun at nominal settings", "[gate6][paced]")
{
    Config config;
    const auto r = run (config, anyFile);
    INFO (describe (config, r));
    CHECK (r.total.underruns == 0);
    CHECK (r.total.hardUnderruns == 0);
    CHECK (r.total.mismatches == 0);
    CHECK (r.total.noRing == 0);
    CHECK (r.allocations == 0);
    CHECK (r.total.framesChecked > 0);
}

TEST_CASE ("Gate 6: 64 voices for 60 s with no underrun at nominal settings", "[gate6][.slow]")
{
    Config config;
    config.seconds = 60.0;
    const auto r = run (config, anyFile);
    INFO (describe (config, r));
    CHECK (r.total.underruns == 0);
    CHECK (r.total.hardUnderruns == 0);
    CHECK (r.total.mismatches == 0);
    CHECK (r.allocations == 0);
}

TEST_CASE ("Gate 6: a file stalled for 3 s fades each of its 16 voices once; the others and later notes play on", "[gate6][paced]")
{
    Config config;
    config.seconds = 10.0;
    constexpr double stallAt = 2.0, releaseAt = 5.0, againAt = 5.5;

    // Slots 0…15 play file 0: one note each starting in the first second, then new ones after the stall.
    auto choose = [&] (int slot, double t, Random& random)
    {
        if (slot < 16)
            return t < 1.0 || t >= againAt ? 0 : -1;
        return 1 + (int) (random.uniform() * 7.0);
    };

    auto events = [&] (Rig& rig, double t)
    {
        auto& faults = *rig.files[0]->faults;
        if (t >= stallAt && t < releaseAt && ! faults.stallStarted())
        {
            faults.stallFrom = 0;
            faults.stallMs = 0.0;
        }
        if (t >= releaseAt && faults.stallFrom.load() == 0)
        {
            faults.release();
            faults.stallFrom = -1;
        }
    };

    const auto r = run (config, choose, events);
    INFO (describe (config, r));

    long stalledNotes = 0, stalledUnderruns = 0, exactlyOnce = 0, laterUnderruns = 0, laterNotes = 0, otherUnderruns = 0;
    for (const auto& n : r.notes)
    {
        if (n.file != 0)
            otherUnderruns += n.counts.underruns;
        else if (n.start < 1.0)
        {
            ++stalledNotes;
            stalledUnderruns += n.counts.underruns;
            exactlyOnce += n.counts.underruns == 1 ? 1 : 0;
        }
        else
        {
            laterNotes += n.cut ? 0 : 1;
            laterUnderruns += n.counts.underruns;
        }
    }

    INFO (stalledNotes << " notes on the stalled file, " << stalledUnderruns << " underruns; " << laterNotes << " later notes, "
                       << laterUnderruns << " underruns; " << otherUnderruns << " underruns on other files");
    CHECK (stalledNotes == 16);
    CHECK (exactlyOnce == 16);
    CHECK (stalledUnderruns == 16);
    CHECK (r.total.hardUnderruns == 0);
    CHECK (otherUnderruns == 0);
    CHECK (laterNotes == 16);
    CHECK (laterUnderruns == 0);
    CHECK (r.total.mismatches == 0);
    CHECK (r.allocations == 0);
}

TEST_CASE ("Gate 6: a file that fails mid-stream fades its voices and the instrument plays on", "[gate6][paced]")
{
    Config config;
    config.seconds = 6.0;

    auto choose = [] (int slot, double, Random& random) { return slot < 16 ? 0 : 1 + (int) (random.uniform() * 7.0); };
    auto setup = [] (Rig& rig) { rig.files[0]->faults->failFrom = 60000; };

    const auto r = run (config, choose, {}, setup);
    INFO (describe (config, r));

    long failingNotes = 0, faded = 0, twice = 0, otherUnderruns = 0;
    for (const auto& n : r.notes)
    {
        if (n.file == 0 && ! n.cut)
        {
            ++failingNotes;
            faded += n.counts.underruns;
            twice += n.counts.underruns > 1 ? 1 : 0;
        }
        else if (n.file != 0)
            otherUnderruns += n.counts.underruns;
    }

    INFO (failingNotes << " notes on the failing file, " << faded << " faded");
    CHECK (failingNotes >= 16);
    CHECK (faded == failingNotes);
    CHECK (twice == 0);
    CHECK (r.total.hardUnderruns == 0);
    CHECK (otherUnderruns == 0);
    CHECK (r.readFailures > 0);
    CHECK (r.total.mismatches == 0);
    CHECK (r.allocations == 0);
}

TEST_CASE ("Gate 6, reported: 128 and 256 voices, an 8 192-frame head, one worker, ratios up to 4", "[gate6][.report]")
{
    for (const auto& config : { Config { 128, 20.0 }, Config { 256, 20.0 }, Config { 256, 20.0, 32768, 4 }, Config { 64, 20.0, 8192 },
                                Config { 64, 20.0, 32768, 1 }, Config { 64, 20.0, 32768, 2, 24.0 }, Config { 128, 20.0, 8192, 1, 24.0 } })
    {
        const auto r = run (config, anyFile);
        UNSCOPED_INFO (describe (config, r));
        CHECK (r.total.mismatches == 0);
        CHECK (r.total.hardUnderruns == 0);
    }
}
