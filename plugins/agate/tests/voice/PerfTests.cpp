// The voice DSP's cost per sample after the player (PLAN.md, Performance budget: a Standard voice
// with two filters and three envelopes ≤ 0.1 % of a core at 48 kHz, 100 cycles with the player's,
// src/dsp/player/NOTES.md). Reports only: cycles per sample from the
// process's own cycle counter where Linux grants it (perf_event_open, user space), wall time
// always, with the load average beside them; the gate is Gate 12's in AgateMeasure. Pin it:
// taskset -c 2 AgateTests_voice "[.perf]"

#include "VoiceHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>

#if defined (__linux__)
 #include <linux/perf_event.h>
 #include <sys/ioctl.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

using namespace agate::voice;
using namespace agate::voice::testing;
using agate::engine::ModSource;
using agate::engine::ModTarget;

namespace
{
    /** User-space CPU cycles of this thread; -1 where the counter is not available. */
    class CycleCounter
    {
    public:
        CycleCounter()
        {
           #if defined (__linux__)
            perf_event_attr attr {};
            attr.type = PERF_TYPE_HARDWARE;
            attr.size = sizeof (attr);
            attr.config = PERF_COUNT_HW_CPU_CYCLES;
            attr.disabled = 1;
            attr.exclude_kernel = 1;
            attr.exclude_hv = 1;
            fd = (int) syscall (SYS_perf_event_open, &attr, 0, -1, -1, 0);
           #endif
        }

        ~CycleCounter()
        {
           #if defined (__linux__)
            if (fd >= 0)
                close (fd);
           #endif
        }

        bool available() const { return fd >= 0; }

        void begin()
        {
           #if defined (__linux__)
            if (fd >= 0)
            {
                ioctl (fd, PERF_EVENT_IOC_RESET, 0);
                ioctl (fd, PERF_EVENT_IOC_ENABLE, 0);
            }
           #endif
        }

        long long end()
        {
            long long count = -1;
           #if defined (__linux__)
            if (fd >= 0)
            {
                ioctl (fd, PERF_EVENT_IOC_DISABLE, 0);
                if (read (fd, &count, sizeof (count)) != (ssize_t) sizeof (count))
                    count = -1;
            }
           #endif
            return count;
        }

    private:
        int fd = -1;
    };

    void printLoadAverage()
    {
       #if defined (__unix__) || defined (__APPLE__)
        double load[3] {};
        if (getloadavg (load, 3) == 3)
            std::printf ("Load average %.2f, %.2f, %.2f (1, 5, 15 min)\n", load[0], load[1], load[2]);
       #endif
    }

    struct Cost
    {
        double cycles = -1.0, nanoseconds = 0.0;
    };

    /**
        One voice rendering a second of a 48 kHz stereo (or mono) signal in the engine's 16-sample
        ticks, the best of 101 runs of 256 samples: a run the OS took the core from, or its other
        hardware thread shared, is not the voice's.
    */
    Cost costOf (const std::function<void (VoiceRig&)>& setUp, int channels)
    {
        const juce::ScopedNoDenormals noDenormals;
        constexpr double rate = 48000.0;
        constexpr int block = 256;

        VoiceRig rig (rate);
        setUp (rig);
        rig.start (channels);

        const auto inL = sine (220.0, 0.5, rate, (int) rate), inR = sine (331.0, 0.5, rate, (int) rate);
        Samples l ((size_t) rate), r ((size_t) rate);
        const float* warm[2] = { inL.data(), inR.data() };
        rig.run (warm, l.data(), r.data(), 4800);

        CycleCounter counter;
        Cost best { 1.0e30, 1.0e30 };

        for (int pass = 0; pass < 101; ++pass)
        {
            const auto at = 4800 + (pass * block) % 38000;
            const float* in[2] = { inL.data() + at, inR.data() + at };
            const auto t0 = std::chrono::steady_clock::now();
            counter.begin();
            rig.run (in, l.data() + at, r.data() + at, block);
            const auto cycles = counter.end();
            const auto ns = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t0).count();

            best.nanoseconds = std::min (best.nanoseconds, ns / block);
            if (cycles >= 0)
                best.cycles = std::min (best.cycles, (double) cycles / block);
        }

        if (! counter.available())
            best.cycles = -1.0;
        return best;
    }

    void report (const char* name, const Cost& c)
    {
        // At 48 kHz one core spends 20 833 ns per sample: the share is ns/20 833.
        const auto percent = 100.0 * c.nanoseconds / (1.0e9 / 48000.0);
        if (c.cycles >= 0.0)
            std::printf ("%-52s %8.1f cycles %7.2f ns  %6.3f %% of a core\n", name, c.cycles, c.nanoseconds, percent);
        else
            std::printf ("%-52s %8s cycles %7.2f ns  %6.3f %% of a core\n", name, "n/a", c.nanoseconds, percent);
    }

    void twoFilters (VoiceRig& rig, agate::engine::FilterMode second, bool slope24)
    {
        auto& v = rig.instrument.voice;
        v.filters[0] = { agate::engine::FilterMode::lowpass, true, 0.0f, 60 };
        v.filters[1] = { second, slope24, 0.0f, 60 };
        v.blend = 1.0f;
        rig.control.cutoffSt = { 100.0f, 110.0f };
        rig.control.resonance = { 0.3f, 0.3f };
        rig.control.envelopes[1] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.5f, 0.2f };
        rig.control.envelopes[2] = { 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, 0.2f };
        // As Gate 12's budget voice (GatePerf.cpp): ENV 2 and ENV 3 each move a cutoff.
        rig.addSlot (ModSource::env2, ModTarget::filter1Cutoff, -24.0f);
        rig.addSlot (ModSource::env3, ModTarget::filter2Cutoff, -12.0f);
        rig.recompile();
    }

    void oneFilter (VoiceRig& rig, bool slope24)
    {
        rig.instrument.voice.filters[0] = { agate::engine::FilterMode::lowpass, slope24, 0.0f, 60 };
        rig.control.cutoffSt = { 100.0f, 110.0f };
        rig.control.resonance = { 0.3f, 0.3f };
    }

    void threeEnvelopes (VoiceRig& rig)
    {
        rig.control.envelopes[0] = { 0.0f, 2.0f, 0.0f, 0.5f, 0.8f, 0.2f };
        rig.control.envelopes[1] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.5f, 0.2f };
        rig.control.envelopes[2] = { 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, 0.2f };
    }

    /** After twoFilters (its two envelope slots): ENV 1 moving, four LFOs and six more slots, as Gate 12's row. */
    void fullModulation (VoiceRig& rig)
    {
        rig.control.envelopes[0] = { 0.0f, 2.0f, 0.0f, 0.5f, 0.8f, 0.2f };      // ENV 1 in its attack: the per-sample path
        for (int i = 0; i < 4; ++i)
            rig.instrument.voice.lfo[(size_t) i].rateHz = 1.0f + (float) i;
        rig.addSlot (ModSource::lfo1, ModTarget::pitch, 0.2f).via.source = ModSource::modWheel;
        rig.addSlot (ModSource::lfo2, ModTarget::filter1Cutoff, 3.0f);
        rig.addSlot (ModSource::lfo3, ModTarget::pan, 0.1f);
        rig.addSlot (ModSource::lfo4, ModTarget::level, 0.1f);
        rig.addSlot (ModSource::velocity, ModTarget::filter1Resonance, 0.2f);
        rig.addSlot (ModSource::modWheel, ModTarget::lfo1Depth, 0.5f);
        rig.recompile();
        rig.sources.modWheel = 0.5f;
    }
} // namespace

TEST_CASE ("Voice cost per sample after the player, 48 kHz", "[.perf]")
{
    using agate::engine::FilterMode;
    std::printf ("\nVoice DSP after the player, 48 kHz, best of 101 runs of 256 samples\n");
    printLoadAverage();

    for (auto channels : { 1, 2 })
    {
        std::printf ("%s\n", channels == 1 ? "Mono sample" : "Stereo sample");
        report ("neutral (the copy path)", costOf ([] (VoiceRig&) {}, channels));
        report ("ENV 1 in its attack (per-sample gains)", costOf ([] (VoiceRig& r) { r.control.envelopes[0].attack = 2.0f; }, channels));
        report ("three envelopes moving, no filter", costOf ([] (VoiceRig& r) { threeEnvelopes (r); }, channels));
        report ("one LP 12", costOf ([] (VoiceRig& r) { oneFilter (r, false); }, channels));
        report ("one LP 24", costOf ([] (VoiceRig& r) { oneFilter (r, true); }, channels));
        report ("two LP 24, three envelopes (the budget's voice)", costOf ([] (VoiceRig& r) { twoFilters (r, FilterMode::lowpass, true); }, channels));
        report ("two LP 24, three envelopes, four LFOs, eight slots",
                costOf ([] (VoiceRig& r) { twoFilters (r, FilterMode::lowpass, true); fullModulation (r); }, channels));
        report ("the same with drive 0.3",
                costOf ([] (VoiceRig& r) { twoFilters (r, FilterMode::lowpass, true); fullModulation (r); r.control.drive = 0.3f; }, channels));
        report ("LP 24 and the ladder, modulated",
                costOf ([] (VoiceRig& r) { twoFilters (r, FilterMode::ladder, false); fullModulation (r); }, channels));
        report ("drive 0.3 alone", costOf ([] (VoiceRig& r) { r.control.drive = 0.3f; }, channels));
    }

    printLoadAverage();
    SUCCEED();
}
