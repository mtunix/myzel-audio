// The measurements on known answers: the click crest on the engine NOTES' reference shapes, the
// spur and gain measures on synthetic sines, the seam metrics on a seamless and a broken loop, the
// allocation and cycle counters. A gate is only as good as its measure.

#include "common/testing/Allocations.h"
#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#include <numbers>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "selftest";

    std::vector<float> sine (double f, double rate, std::int64_t n, double a = 0.5, double phase = 0.0)
    {
        std::vector<float> y ((size_t) n);
        for (std::int64_t i = 0; i < n; ++i)
            y[(size_t) i] = (float) (a * std::sin (2.0 * std::numbers::pi * f * (double) i / rate + phase));
        return y;
    }

    Row near (const std::string& group, const std::string& item, double measured, double expected, double tolerance, const std::string& unit, const std::string& note = {})
    {
        return kit::gated (gate, group, item, measured, expected, expected - tolerance, expected + tolerance, unit, note);
    }

    std::vector<Row> clickRows()
    {
        std::vector<Row> rows;
        const auto rate = 48000.0, rms = 0.5 / std::sqrt (2.0);
        const auto n = (std::int64_t) (0.5 * rate);
        const auto group = std::string ("click crest (engine NOTES, reference figures)");

        // The phase puts a rising zero crossing exactly on sample `zero`.
        const std::int64_t zero = 10000;
        const auto steady = sine (220.0, rate, n, 0.5, -2.0 * std::numbers::pi * 220.0 * (double) zero / rate);
        rows.push_back (near (group, "steady 220 Hz sine, 48 kHz", clickCrestDb (steady, 0, n, rms), -89.4, 0.3, "dB"));

        // A hard cut at that zero crossing: the slope's step, 0.5·ω against the RMS.
        auto cut = steady;
        std::fill (cut.begin() + zero, cut.end(), 0.0f);
        rows.push_back (near (group, "hard cut at a zero crossing", clickCrestDb (cut, zero - 240, zero + 2400, rms), -27.8, 0.3, "dB"));

        // Raised-cosine fades from that zero crossing.
        for (const auto& [ms, expected] : { std::pair { 2.0, -74.5 }, std::pair { 6.0, -87.7 } })
        {
            auto faded = steady;
            const auto len = (std::int64_t) (ms * 0.001 * rate);
            for (std::int64_t i = zero; i < n; ++i)
            {
                const auto t = (double) (i - zero) / (double) len;
                faded[(size_t) i] *= t >= 1.0 ? 0.0f : (float) (0.5 + 0.5 * std::cos (std::numbers::pi * t));
            }
            rows.push_back (near (group, kit::format ("raised-cosine fade %.0f ms from a zero crossing", ms), clickCrestDb (faded, zero - 240, zero + len + 2400, rms),
                                  expected, 0.3, "dB"));
        }
        return rows;
    }

    std::vector<Row> spectrumRows()
    {
        std::vector<Row> rows;
        const auto rate = 48000.0;
        const auto group = std::string ("spur and gain");
        const auto f = 1000.0 * 32768.0 / rate * rate / 32768.0;

        const auto clean = sine (f, rate, 32768);
        rows.push_back (kit::gated (gate, group, "a float32 sine alone: worst spur", worstSpurDb (clean, rate, f), -140.0, -std::numeric_limits<double>::infinity(),
                                    -140.0, "dB", "float32 rounding"));

        auto spurred = clean;
        const auto second = sine (7123.4, rate, 32768, 0.5 * std::pow (10.0, -100.0 / 20.0));
        for (size_t i = 0; i < spurred.size(); ++i)
            spurred[i] += second[i];
        rows.push_back (near (group, "a -100 dB tone beside it", worstSpurDb (spurred, rate, f), -100.0, 0.2, "dB", "the Kaiser window's scalloping is under 0.1 dB at beta 24"));

        const auto quieter = sine (5432.1, rate, 8192, 0.5 * std::pow (10.0, -1.0 / 20.0), 0.7);
        rows.push_back (near (group, "gain of a -1 dB sine (least squares)", fundamentalGainDb (quieter, rate, 5432.1), -1.0, 1.0e-6, "dB"));
        return rows;
    }

    std::vector<Row> seamRows()
    {
        std::vector<Row> rows;
        const auto rate = 44100.0;
        const auto group = std::string ("seam metrics");
        // A tone of exactly 100 samples per period whose third harmonic grows through each pass of `length`.
        // Whole periods with a steady timbre are seamless; 23 samples off the period break the phase (step);
        // the growing harmonic falls back at every seam (jump: timbre, not phase).
        const auto period = 100.0, f = rate / period;
        const auto render = [&] (std::int64_t length, double brightening)
        {
            std::vector<double> m;
            for (int pass = 0; pass < 3; ++pass)
                for (std::int64_t i = 0; i < length; ++i)
                {
                    const auto w = 2.0 * std::numbers::pi * f * (double) i / rate;
                    m.push_back (0.5 * std::sin (w) + brightening * (double) i / (double) length * std::sin (3.0 * w));
                }
            return m;
        };
        const auto seamless = render (8000, 0.0), offPeriod = render (8023, 0.0), brighter = render (8000, 0.3);
        const auto a = seamMetrics (seamless, 8000, 16000, rate);
        const auto b = seamMetrics (offPeriod, 8023, 16046, rate);
        const auto c = seamMetrics (brighter, 8000, 16000, rate);
        const auto inf = std::numeric_limits<double>::infinity();
        rows.push_back (kit::gated (gate, group, "whole periods, steady timbre: step", a.step, 1.0, 0.0, 1.0, ""));
        rows.push_back (kit::gated (gate, group, "23 samples off the period: step", b.step, 1.0, 1.0, inf, ""));
        rows.push_back (kit::reported (gate, group, "23 samples off the period: jump", b.jump, "", "a phase step leaves the spectra on either side alike"));
        rows.push_back (kit::gated (gate, group, "whole periods, the third harmonic falling back at the seam: jump", c.jump, 1.0, 1.0, inf, "",
                                    c.jumpValid ? "" : "too few body frames"));
        return rows;
    }

    std::vector<Row> counterRows()
    {
        std::vector<Row> rows;
        long counted = 0;
        static int* volatile sink = nullptr;
        {
            const myzel::testing::CountAllocations count;
            sink = new int (3);
            counted = count.count();
        }
        delete sink;
        rows.push_back (kit::gated (gate, "counters", "the allocation counter sees one new", (double) counted, 1.0, 1.0, 1.0, ""));

        const kit::CycleCounter cycles;
        volatile double x = 1.0;
        const auto c0 = cycles.read();
        for (int i = 0; i < 1000000; ++i)
            x = x * 1.0000001;
        const auto spent = (double) (cycles.read() - c0);
        rows.push_back (kit::reported (gate, "counters", cycles.cycles() ? "cycles for a million dependent multiplies" : "nanoseconds for a million dependent multiplies",
                                       spent, cycles.cycles() ? "cycles" : "ns", "about 4 per multiply (its latency) on the reference"));
        return rows;
    }

    /** The engine keeps a file's −0.0 (FTZ and DAZ on): the identity's sign check has something to find. */
    std::vector<Row> signRows()
    {
        MemoryFiles files;
        juce::AudioBuffer<float> x (1, 4000);
        for (int i = 0; i < 4000; ++i)
            x.setSample (0, i, 0.25f * std::sin (0.01f * (float) i));
        x.setSample (0, 1000, -0.0f);
        x.setSample (0, 1001, 1.0e-40f);
        const auto path = files.add ("sign", x, 48000.0);

        RigSetup s;
        s.readers = files.source();
        EngineRig rig (s);
        auto in = bareInstrument();
        in.samples.push_back (sampleOf ("s00000001", path));
        in.groups[0].zones.push_back (wholeZone ("z00000001", "s00000001", 60));
        rig.load (in);
        const auto r = rig.render ({ events::on (0, 60) }, 4100);
        const auto negativeZero = std::signbit (r.main (0)[1000]) && juce::exactlyEqual (r.main (0)[1000], 0.0f);
        const auto denormal = juce::exactlyEqual (r.main (0)[1001], 1.0e-40f);
        return { kit::gated (gate, "identity", "a file's -0.0 and a denormal come out unchanged", (negativeZero ? 1.0 : 0.0) + (denormal ? 1.0 : 0.0), 2.0, 2.0, 2.0,
                             "of 2") };
    }
} // namespace

std::vector<Row> selfTest (const Options&)
{
    std::vector<Row> rows;
    for (auto part : { clickRows(), spectrumRows(), seamRows(), counterRows(), signRows() })
        rows.insert (rows.end(), part.begin(), part.end());
    return rows;
}

} // namespace agate::measure
