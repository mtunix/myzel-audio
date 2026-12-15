// GalenaMeasure's self-test: every measurement primitive of Galena's own on a signal with a known
// answer, so a gate's figure is the chain's and not the method's; and the curves' ADAA against an
// exact reference (src/dsp/clip/NOTES.md, Gates), which every gate's oversampled figure stands on.
// The click metric and the golden check are the gate kit's, checked in GateKitTests.cpp.

#include "support/AdaaCheck.h"
#include "support/MeasureKit.h"
#include "support/Signals.h"

namespace galena::measure
{

namespace
{
    constexpr const char* gate = "selftest";

    Samples binTone (int k, int n, double amplitude, double phase = 0.0)
    {
        Samples x ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * (double) (((std::int64_t) k * i) % n) / n + phase));
        return x;
    }

    std::vector<Row> spectrumRows()
    {
        std::vector<Row> rows;
        constexpr int n = 16384;
        constexpr double rate = 48000.0;
        const auto group = "the aliasing measure";
        const auto k = aliasingBin (3000.0, n, rate);
        rows.push_back (kit::gated (gate, group, "the bin of 3 kHz is odd and nearest", (double) k, 1025.0, 1025.0, 1025.0, ""));

        // Harmonics only: excluded, whatever their level.
        auto harmonic = binTone (k, n, 0.5);
        const auto third = binTone (3 * k, n, 0.1), fifth = binTone (5 * k, n, 0.05);
        for (int i = 0; i < n; ++i)
            harmonic[(size_t) i] += third[(size_t) i] + fifth[(size_t) i];
        rows.push_back (kit::atMost (gate, group, "a sine with its 3rd and 5th harmonics reads no aliasing", aliasingOf (harmonic.data(), n, k, rate).nonHarmonicDb,
                                     -140.0, "dBc", "the test signal's float32 rounding reads about -150"));

        // A spur 80 dB down on a non-harmonic bin, and a second 90 dB down: −80 + 10 log10 (1 + 0.1) together.
        auto spurred = binTone (k, n, 0.5);
        const auto spur = binTone (3001, n, 0.5e-4, 0.3), spur2 = binTone (4123, n, 0.5e-4 * std::pow (10.0, -0.5), 1.1);
        for (int i = 0; i < n; ++i)
            spurred[(size_t) i] += spur[(size_t) i] + spur2[(size_t) i];
        const auto s = aliasingOf (spurred.data(), n, k, rate);
        const auto expected = -80.0 + 10.0 * std::log10 (1.1);
        rows.push_back (kit::gated (gate, group, "two spurs at -80 and -90 dBc sum to -79.59 dBc", s.nonHarmonicDb, expected, expected - 0.01, expected + 0.01, "dBc"));
        rows.push_back (kit::gated (gate, group, "the worst single bin is the -80 dBc spur", s.worstBinDb, -80.0, -80.01, -79.99, "dBc"));

        // A spur under 20 Hz or above 20 kHz is outside the band.
        auto outside = binTone (k, n, 0.5);
        const auto low = binTone (5, n, 0.1), high = binTone (7000, n, 0.1);
        for (int i = 0; i < n; ++i)
            outside[(size_t) i] += low[(size_t) i] + high[(size_t) i];
        rows.push_back (kit::atMost (gate, group, "spurs at 14.6 Hz and 20.5 kHz are outside the band", aliasingOf (outside.data(), n, k, rate).nonHarmonicDb, -140.0, "dBc",
                                     "the test signal's float32 rounding reads about -150"));
        return rows;
    }

    std::vector<Row> responseRows()
    {
        std::vector<Row> rows;
        constexpr double rate = 48000.0;
        const auto group = "the response measure";

        std::vector<double> delay (16384, 0.0);
        delay[94] = 1.0;
        const auto pure = responseOf (delay, rate, 94.0);
        rows.push_back (kit::atMost (gate, group, "a delay of 94 samples: magnitude", pure.magnitudeDb, 1.0e-12, "dB"));
        rows.push_back (kit::atMost (gate, group, "a delay of 94 samples: phase against 94", pure.phaseDegrees, 1.0e-6, "degrees"));
        rows.push_back (kit::gated (gate, group, "a delay of 94 samples: group delay at 10 kHz", pure.delay10k, 94.0, 94.0 - 1.0e-9, 94.0 + 1.0e-9, "samples"));
        rows.push_back (kit::gated (gate, group, "against a delay of 93: 20 kHz is 150 degrees off", responseOf (delay, rate, 93.0).phaseDegrees, 150.0,
                                    149.9, 150.0, "degrees", "the largest deviation at 20 kHz or the band edge below it"));

        auto louder = delay;
        louder[94] = 1.001;
        rows.push_back (kit::gated (gate, group, "a gain of 1.001: magnitude", responseOf (louder, rate, 94.0).magnitudeDb, 20.0 * std::log10 (1.001),
                                    20.0 * std::log10 (1.001) - 1.0e-9, 20.0 * std::log10 (1.001) + 1.0e-9, "dB"));

        // A windowed-sinc fractional delay of 40.25 samples.
        std::vector<double> sinc (16384, 0.0);
        for (int i = 0; i <= 80; ++i)
        {
            const auto t = i - 40.25;
            const auto window = 0.5 + 0.5 * std::cos (std::numbers::pi * t / 41.0);
            sinc[(size_t) i] = window * std::sin (std::numbers::pi * t) / (std::numbers::pi * t);
        }
        rows.push_back (kit::gated (gate, group, "a fractional delay of 40.25: group delay at 100 Hz", groupDelayOf (sinc, 100.0, rate), 40.25, 40.25 - 1.0e-3,
                                    40.25 + 1.0e-3, "samples"));
        return rows;
    }

    std::vector<Row> boundRows()
    {
        std::vector<Row> rows;
        rows.push_back (kit::gated (gate, "the overshoot bound", "[-0.1, 1.2, -0.1]: 20 log10 (1.4 - 1)", overshootBoundDb ({ -0.1, 1.2, -0.1 }),
                                    20.0 * std::log10 (0.4), 20.0 * std::log10 (0.4) - 1.0e-9, 20.0 * std::log10 (0.4) + 1.0e-9, "dB"));
        rows.push_back (kit::gated (gate, "the overshoot bound", "[0.25, 0.25] at a DC gain of 0.5 normalises to 0", overshootBoundDb ({ 0.25, 0.25 }), -400.0,
                                    -400.0, -400.0, "dB"));
        return rows;
    }

    std::vector<Row> adaaRows()
    {
        struct Worst
        {
            double error = 0.0;
            Mode mode = Mode::hard;
        };
        Worst first[3], second[4];
        auto largest = 0.0;
        const auto keep = [] (Worst& w, double error, Mode m)
        {
            if (error >= w.error)
                w = { error, m };
        };
        for (const auto m : { Mode::hard, Mode::soft, Mode::smooth, Mode::warm })
        {
            const auto a1 = adaa1Errors (m), a2 = adaa2Errors (m);
            keep (first[0], a1.uniform, m);
            keep (first[1], a1.nearBoundaries, m);
            keep (first[2], a1.nearEpsilon, m);
            keep (second[0], a2.uniform, m);
            keep (second[1], a2.nearBoundaries, m);
            keep (second[2], a2.fallback, m);
            keep (second[3], a2.nearEpsilon, m);
            largest = std::max ({ largest, a1.largest, a2.largest });
        }

        std::vector<Row> rows;
        const auto group = "ADAA against the exact mean (20 000 draws per mode)";
        const auto row = [&] (const char* item, const Worst& w, double limit)
        {
            rows.push_back (kit::atMost (gate, group, item, w.error, limit, "re c", kit::format ("worst in %s", modeName (w.mode))));
        };
        row ("ADAA1: inputs uniform in [-3, 3]", first[0], 1.0e-12);
        row ("ADAA1: near the breaks t, e, 1, 0 (10^-12 ... 10^-2)", first[1], 1.0e-5);
        row ("ADAA1: spacings either side of eps1 (10^-8 ... 10^-4)", first[2], 1.0e-5);
        row ("ADAA2: inputs uniform in [-3, 3]", second[0], 1.0e-9);
        row ("ADAA2: near the breaks t, e, 1, 0 (10^-12 ... 10^-2)", second[1], 1.0e-5);
        row ("ADAA2: the fallback, |d - a| under 10^-7", second[2], 1.0e-5);
        row ("ADAA2: spacings either side of eps2 (10^-7 ... 10^-3)", second[3], 1.0e-5);
        rows.push_back (kit::atMost (gate, group, "the largest |value| near the breaks and eps: within the Ceiling", largest, 1.0, "re c"));
        return rows;
    }
}

std::vector<Row> selfTest (const Options&)
{
    std::vector<Row> rows;
    for (auto part : { spectrumRows(), responseRows(), boundRows(), adaaRows() })
        rows.insert (rows.end(), part.begin(), part.end());
    return rows;
}

} // namespace galena::measure
