// Character's gates through the processor (src/dsp/character/NOTES.md, Gates): `aliasing`, with
// the perceptual measure above 5 kHz (The ANMR procedure), and `character`, the transparency, Mix
// and each mode's own laws. The dynamics stay at a gain of exactly 1 (Ratio 1).

#include "support/GateKit.h"

#include "support/CharacterGates.h"

#include <array>
#include <cmath>

namespace basalt::measure
{

using namespace kit;

namespace
{
    constexpr CharacterMode modes[] { CharacterMode::warm, CharacterMode::iron, CharacterMode::edge };

    const char* nameOf (CharacterMode m)
    {
        constexpr const char* names[] { "Off", "Warm", "Iron", "Edge" };
        return names[static_cast<int> (m)];
    }

    Settings base (LatencyMode latency, CharacterMode mode, double driveDb)
    {
        auto s = measurementBase (Model::clean);
        s.latency = latency;
        s.ratio = 1.0;
        s.character = mode;
        s.driveDb = driveDb;
        return s;
    }

    struct Path
    {
        Samples out;
        int latency = 0;
    };

    Path run (const Options& o, const Settings& s, const Samples& in)
    {
        auto device = makeDevice (o.device);
        auto r = render (*device, s, { { in }, {} }, { o.rate, { 512 }, {}, {} });
        return { std::move (r.main[0]), r.latency };
    }

    /** The complex amplitude at hz over the last `length` samples (whole periods), phase zero at sample 0. */
    std::complex<double> toneOf (const Samples& x, double hz, double rate, int length)
    {
        std::complex<double> sum {};
        const auto from = (int) x.size() - length;
        for (int i = from; i < from + length; ++i)
            sum += (double) x[(size_t) i] * std::polar (1.0, -2.0 * std::numbers::pi * std::fmod (hz * i, rate) / rate);
        return 2.0 * sum / (double) length;
    }

    /** The settled response to a sine at `amplitude`, against that sine, the reported latency taken out. */
    std::complex<double> responseAt (const Options& o, const Settings& s, double hz, double amplitude)
    {
        const auto length = samplesFor (0.5, o.rate);
        const auto in = sine (hz, 3 * length, o.rate, amplitude);
        const auto r = run (o, s, in);
        return toneOf (r.out, hz, o.rate, length) / toneOf (in, hz, o.rate, length) * std::polar (1.0, 2.0 * std::numbers::pi * std::fmod (hz * r.latency, o.rate) / o.rate);
    }

    /** Edge's shelf as specified: 1 + (10^(t/20) - 1) · HP(4 kHz), t = Drive / 8 dB. */
    std::complex<double> tiltAt (CharacterMode mode, double driveDb, double hz, double rate)
    {
        if (mode != CharacterMode::edge)
            return 1.0;
        const auto g = std::tan (std::numbers::pi * 4000.0 / rate);
        const std::complex<double> s { 0.0, std::tan (std::numbers::pi * hz / rate) };
        return 1.0 + (gainOf (driveDb / 8.0) - 1.0) * s / (s + g);
    }

    double aWeightDb (double f)
    {
        const auto f2 = f * f;
        const auto a = 12194.0 * 12194.0 * f2 * f2
                     / ((f2 + 20.6 * 20.6) * std::sqrt ((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
        return 20.0 * std::log10 (std::max (a, 1.0e-30)) + 2.0;
    }

    double barkOf (double f) { return 13.0 * std::atan (0.00076 * f) + 3.5 * std::atan (f * f / (7500.0 * 7500.0)); }

    double spreadingDb (double dz)
    {
        const auto x = dz + 0.474;
        return 15.81 + 7.5 * x - 17.5 * std::sqrt (1.0 + x * x);
    }

    double quietThresholdDb (double f)
    {
        const auto k = std::max (f, 20.0) / 1000.0;
        return 3.64 * std::pow (k, -0.8) - 6.5 * std::exp (-0.6 * (k - 3.3) * (k - 3.3)) + 1.0e-3 * k * k * k * k;
    }

    constexpr int fftSize = 1 << 16;

    /** Half the spectrum's bins as power (|Y|²/2, Y the amplitude) of the last fftSize samples. */
    std::vector<double> powers (const Samples& x)
    {
        std::vector<std::complex<double>> a ((size_t) fftSize);
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = (double) x[x.size() - a.size() + i];
        fft (a, -1);
        std::vector<double> p ((size_t) fftSize / 2);
        for (size_t k = 0; k < p.size(); ++k)
            p[k] = 0.5 * std::norm (a[k] * (2.0 / fftSize));
        return p;
    }
}

double worstAliasDbc (const std::vector<double>& power, int fundamentalBin, double rate, double* atHz)
{
    auto worst = 0.0;
    const auto n = 2 * (int) power.size();
    for (int k = 1; k < (int) power.size() && k * rate / n <= 20000.0; ++k)
        if (k % fundamentalBin != 0 && power[(size_t) k] > worst)
        {
            worst = power[(size_t) k];
            if (atHz != nullptr)
                *atHz = k * rate / n;
        }
    return 10.0 * std::log10 (std::max (worst, 1.0e-40) / power[(size_t) fundamentalBin]);
}

double anmrDb (const std::vector<double>& power, int fundamentalBin, double rate, double fullScaleSpl)
{
    const auto n = 2 * (int) power.size();
    const auto calibration = std::pow (10.0, fullScaleSpl / 10.0);
    const auto top = barkOf (20000.0);
    const auto bands = (int) std::ceil (top);

    struct Harmonic
    {
        double z, power;
    };
    std::vector<Harmonic> masker;
    std::vector<double> noise ((size_t) bands, 0.0), hzSum ((size_t) bands, 0.0);
    std::vector<int> count ((size_t) bands, 0);
    for (int k = 1; k < (int) power.size(); ++k)
    {
        const auto hz = k * rate / n;
        const auto z = barkOf (hz);
        const auto harmonic = k % fundamentalBin == 0;
        if (! harmonic && z >= top)
            continue;
        const auto p = power[(size_t) k] * calibration * std::pow (10.0, aWeightDb (hz) / 10.0);
        if (harmonic)
            masker.push_back ({ z, p });
        if (z < top)
        {
            const auto j = (size_t) z;
            if (! harmonic)
                noise[j] += p;
            hzSum[j] += hz;
            ++count[j];
        }
    }

    auto sum = 0.0;
    for (int j = 0; j < bands; ++j)
    {
        const auto centre = 0.5 * (j + std::min (j + 1.0, top));
        const auto offset = 14.5 + centre;
        auto mask = std::pow (10.0, quietThresholdDb (hzSum[(size_t) j] / std::max (count[(size_t) j], 1)) / 10.0);
        for (const auto& h : masker)
            mask += h.power * std::pow (10.0, (spreadingDb (centre - h.z) - offset) / 10.0);
        sum += noise[(size_t) j] / mask;
    }
    return 10.0 * std::log10 (std::max (sum / bands, 1.0e-40));
}

//==============================================================================
std::vector<Row> aliasing (const Options& o)
{
    std::vector<double> drives, low, high;
    for (auto d = 0.0; d <= 24.0; d += o.quick ? 12.0 : 3.0)
        drives.push_back (d);
    for (auto f = 200.0; f <= 5000.0; f += o.quick ? 800.0 : 100.0)
        low.push_back (f);
    for (auto f = 5250.0; f <= 12000.0; f += o.quick ? 1250.0 : 250.0)
        high.push_back (f);
    if (o.quick)
        low.push_back (4500.0);     // M0's worst

    std::vector<Job> jobs;
    for (const auto latency : o.latencies)
        for (const auto mode : modes)
            for (const auto drive : drives)
                jobs.push_back ([=, &o]
                {
                    const auto s = base (latency, mode, drive);
                    const auto group = format ("%s, %s", nameOf (mode), latencyName (latency));
                    const auto spectrum = [&] (double hz, int& bin)
                    {
                        // An odd bin, so no alias folds onto a harmonic.
                        bin = 2 * (int) std::lround (0.5 * (hz * fftSize / o.rate - 1.0)) + 1;
                        const auto k = (std::int64_t) bin;
                        Samples x ((size_t) (samplesFor (0.5, o.rate) + fftSize));
                        for (size_t i = 0; i < x.size(); ++i)
                            x[i] = (float) std::sin (2.0 * std::numbers::pi * (double) ((k * (std::int64_t) i) % fftSize) / fftSize);
                        return powers (run (o, s, x).out);
                    };

                    auto worst = -400.0, worstHz = 0.0, worstAt = 0.0;
                    for (const auto hz : low)
                    {
                        auto bin = 0;
                        auto at = 0.0;
                        const auto p = spectrum (hz, bin);
                        if (const auto db = worstAliasDbc (p, bin, o.rate, &at); db > worst)
                        {
                            worst = db;
                            worstHz = bin * o.rate / fftSize;
                            worstAt = at;
                        }
                    }

                    std::array<double, 3> anmr { -400.0, -400.0, -400.0 };
                    auto anmrHz = 0.0, highest = -400.0;
                    for (const auto hz : high)
                    {
                        auto bin = 0;
                        const auto p = spectrum (hz, bin);
                        highest = std::max (highest, worstAliasDbc (p, bin, o.rate));
                        for (size_t i = 0; i < 3; ++i)
                            if (const auto db = anmrDb (p, bin, o.rate, 60.0 + 15.0 * (double) i); db > anmr[i])
                            {
                                anmr[i] = db;
                                if (i == 0)
                                    anmrHz = bin * o.rate / fftSize;
                            }
                    }

                    return std::vector<Row> {
                        atMost ("aliasing", group, format ("Drive %g dB, full-scale sines 200 Hz ... 5 kHz: the worst alias up to 20 kHz", drive), worst, -80.0, "dBc",
                                format ("%.0f Hz, alias at %.0f Hz", worstHz, worstAt)),
                        atMost ("aliasing", group, format ("Drive %g dB, 5 ... 12 kHz: A-weighted noise-to-mask ratio at 60 dB SPL", drive), anmr[0], -20.0, "dB",
                                format ("%.0f Hz; at 75 and 90 dB SPL %.1f and %.1f dB; the worst alias %.1f dBc", anmrHz, anmr[1], anmr[2], highest)),
                    };
                });
    return runJobs (jobs, o.jobs);
}

//==============================================================================
std::vector<Row> character (const Options& o)
{
    const std::vector<double> drives = o.quick ? std::vector<double> { 0.0, 6.0, 24.0 } : std::vector<double> { 0.0, 3.0, 6.0, 9.0, 12.0, 15.0, 18.0, 21.0, 24.0 };
    std::vector<double> sweep { 20.0, 60.0, 200.0, 1000.0, 4000.0, 10000.0, 16000.0, 20000.0 };
    if (! o.quick)
        sweep.insert (sweep.end(), { 30.0, 40.0, 120.0, 400.0, 700.0, 2000.0, 3000.0, 6000.0, 8000.0, 12000.0, 14000.0, 18000.0, 19000.0 });
    const auto rate = o.rate;

    std::vector<Job> jobs;
    for (const auto mode : modes)
    {
        const std::string group = nameOf (mode);

        for (const auto drive : drives)
            for (const auto post : { true, false })
                jobs.push_back ([=, &o]
                {
                    // Character off is the pure delay (the identity gate), so the response is read against the input.
                    auto s = base (LatencyMode::normal, mode, drive);
                    s.charPost = post;
                    auto worstDb = 0.0, worstDegrees = 0.0;
                    for (const auto hz : sweep)
                    {
                        const auto h = responseAt (o, s, hz, gainOf (-60.0)) / tiltAt (mode, drive, hz, rate);
                        worstDb = std::max (worstDb, std::abs (dbOf (std::abs (h))));
                        worstDegrees = std::max (worstDegrees, std::abs (std::arg (h)) * 180.0 / std::numbers::pi);
                    }
                    const auto where = format ("%s, Drive %g dB, -60 dBFS, 20 Hz ... 20 kHz, against Character off%s", post ? "Post" : "Pre", drive,
                                               mode == CharacterMode::edge ? " with its tilt" : "");
                    return std::vector<Row> { atMost ("character", group, where + ": level", worstDb, 0.01, "dB"),
                                              atMost ("character", group, where + ": phase", worstDegrees, 0.5, "degrees") };
                });

        for (const auto latency : o.latencies)
            jobs.push_back ([=, &o]
            {
                auto s = base (latency, mode, 0.0);
                auto worst = 0.0, worstHz = 0.0;
                for (const auto hz : sweep)
                {
                    s.mixPercent = 100.0;
                    const auto wet = std::abs (responseAt (o, s, hz, gainOf (-40.0)));
                    s.mixPercent = 50.0;
                    if (const auto db = std::abs (dbOf (std::abs (responseAt (o, s, hz, gainOf (-40.0))) / wet)); db > worst)
                    {
                        worst = db;
                        worstHz = hz;
                    }
                }
                return std::vector<Row> { atMost ("character", group, format ("%s, Mix 50 %% against 100 %%, Drive 0, -40 dBFS, 20 Hz ... 20 kHz", latencyName (latency)), worst, 0.1,
                                                  "dB", format ("at %.0f Hz", worstHz)) };
            });

        jobs.push_back ([=, &o]
        {
            const auto s = base (LatencyMode::normal, mode, 0.0);     // where Edge's shelf is flat and adds no delay of its own
            auto x = silence (samplesFor (0.1, rate));
            x[1000] = (float) gainOf (-60.0);
            const auto r = run (o, s, x);
            // The centre of gravity: without oversampling the response has two equal peaks around its middle.
            auto sum = 0.0, moment = 0.0;
            for (int i = -200; i <= 200; ++i)
            {
                const auto v = (double) r.out[(size_t) (1000 + r.latency + i)];
                sum += v;
                moment += i * v;
            }
            return std::vector<Row> { gated ("character", group, "an impulse at -60 dBFS arrives at the reported latency", r.latency + moment / sum, r.latency, r.latency - 0.05,
                                             r.latency + 0.05, "samples") };
        });
    }

    const auto harmonics = [&o, rate] (const Settings& s, double hz, double amplitude)
    {
        const auto length = samplesFor (1.0, rate);
        const auto r = run (o, s, sine (hz, 2 * length, rate, amplitude));
        std::array<double, 11> h {};
        for (int k = 1; k <= 10; ++k)
            h[(size_t) k] = k * hz < 0.5 * rate ? std::abs (toneOf (r.out, k * hz, rate, length)) : 0.0;
        return h;
    };
    const auto thdDb = [] (const std::array<double, 11>& h)
    {
        auto sum = 0.0;
        for (size_t k = 2; k < h.size(); ++k)
            sum += h[k] * h[k];
        return 10.0 * std::log10 (sum / (h[1] * h[1]));
    };

    for (const auto latency : o.latencies)
    {
        const std::string which = latencyName (latency);

        for (const auto drive : { 6.0, 12.0 })
            jobs.push_back ([=]
            {
                auto least = 1000.0, at = 0.0;
                for (auto level = -30.0; level <= -6.0; level += 3.0)
                {
                    const auto h = harmonics (base (latency, CharacterMode::warm, drive), 1000.0, gainOf (level));
                    if (const auto lead = dbOf (h[2] / h[3]); lead < least)
                    {
                        least = lead;
                        at = level;
                    }
                }
                return std::vector<Row> { gated ("character", "Warm", format ("%s, Drive %g dB, 1 kHz at -30 ... -6 dBFS: the second harmonic over the third, at least", which.c_str(), drive),
                                                 least, 0.0, 0.0, std::numeric_limits<double>::infinity(), "dB", format ("at %g dBFS", at)) };
            });

        jobs.push_back ([=, &o]
        {
            // 200 ms of 1 kHz, then what is left under 20 Hz.
            const auto from = samplesFor (0.1, rate), length = samplesFor (0.2, rate);
            auto x = silence (from);
            append (x, sine (1000.0, length, rate, gainOf (-6.0)));
            append (x, silence (samplesFor (0.6, rate)));
            const auto r = run (o, base (latency, CharacterMode::warm, 12.0), x);
            auto peak = 0.0;
            for (const auto v : r.out)
                peak = std::max (peak, (double) std::abs (v));
            const auto pole = 1.0 - std::exp (-2.0 * std::numbers::pi * 20.0 / rate);
            auto y = 0.0;
            const auto end = from + length + r.latency;
            auto last = end;
            for (int i = 0; i < (int) r.out.size(); ++i)
            {
                y += (r.out[(size_t) i] - y) * pole;
                if (i >= end && std::abs (y) > 0.001 * peak)
                    last = i;
            }
            return std::vector<Row> { atMost ("character", "Warm", which + ", 200 ms burst at -6 dBFS, Drive 12: the tail under 20 Hz stays over -60 dB for", 1000.0 * (last - end) / rate,
                                              60.0, "ms") };
        });

        jobs.push_back ([=]
        {
            const auto s = base (latency, CharacterMode::iron, 6.0);
            const auto at60 = thdDb (harmonics (s, 60.0, gainOf (-18.0) * std::numbers::sqrt2)), at240 = thdDb (harmonics (s, 240.0, gainOf (-18.0) * std::numbers::sqrt2));
            return std::vector<Row> { gated ("character", "Iron", which + ", Drive 6, -18 dBFS RMS: THD at 60 Hz over THD at 240 Hz", at60 - at240, 24.0, 22.0, 26.0, "dB",
                                             format ("%.1f and %.1f dBc", at60, at240)) };
        });

        jobs.push_back ([=, &o]
        {
            const auto n = samplesFor (2.0, rate), second = samplesFor (0.1, rate), settled = samplesFor (0.05, rate);
            auto x = sine (1000.0, n, rate, 0.5);
            for (auto& v : x)
                v += 0.5f;
            const auto r = run (o, base (latency, CharacterMode::iron, 6.0), x);
            // The filters ring at the input's own step, so the peak is read once it has passed.
            auto peak = 0.0;
            for (int i = r.latency + settled; i < n; ++i)
                peak = std::max (peak, (double) std::abs (r.out[(size_t) i]));
            const std::vector<double> y (r.out.begin(), r.out.end());
            const auto late = mean (y, n - second, n), early = mean (y, n / 2, n / 2 + second);
            return std::vector<Row> { atMost ("character", "Iron", which + ", 0.5 of DC under a 0.5 sine, Drive 6: the peak", peak, 1.0, ""),
                                      gated ("character", "Iron", which + ", 0.5 of DC under a 0.5 sine, Drive 6: the DC that comes out", late, 0.29, 0.0, 0.5, ""),
                                      gated ("character", "Iron", which + ", 0.5 of DC under a 0.5 sine, Drive 6: its drift over the second second", late - early, 0.0, -1.0e-4, 1.0e-4, "") };
        });

        jobs.push_back ([=]
        {
            auto worst = -400.0, at = 0.0;
            for (const auto drive : drives)
            {
                const auto h = harmonics (base (latency, CharacterMode::edge, drive), 1000.0, 1.0);
                for (size_t k = 2; k <= 10; k += 2)
                    if (const auto db = dbOf (std::max (h[k], 1.0e-20) / h[1]); db > worst)
                    {
                        worst = db;
                        at = drive;
                    }
            }
            return std::vector<Row> { atMost ("character", "Edge", which + ", full-scale 1 kHz, every Drive: the largest even harmonic", worst, -120.0, "dBc", format ("at Drive %g dB", at)) };
        });
    }

    for (const auto& [drive, tilt] : { std::pair { 0.0, 0.0 }, std::pair { 12.0, 1.5 }, std::pair { 24.0, 3.0 } })
        jobs.push_back ([=, &o, d = drive, t = tilt]
        {
            const auto s = base (LatencyMode::normal, CharacterMode::edge, d);
            auto worst = 0.0;
            for (const auto hz : sweep)
                worst = std::max (worst, std::abs (dbOf (std::abs (responseAt (o, s, hz, gainOf (-60.0)) / tiltAt (CharacterMode::edge, d, hz, rate)))));
            return std::vector<Row> { atMost ("character", "Edge", format ("Drive %g dB: the tilt against a %g dB shelf at 4 kHz", d, t), worst, 0.05, "dB") };
        });
    return runJobs (jobs, o.jobs);
}

//==============================================================================
std::vector<Row> characterSelfTest()
{
    std::vector<Row> rows;

    // IEC 61672-1's table, a tenth of a dB.
    for (const auto& [hz, db] : { std::pair { 31.5, -39.4 }, std::pair { 100.0, -19.1 }, std::pair { 1000.0, 0.0 }, std::pair { 4000.0, 1.0 }, std::pair { 10000.0, -2.5 }, std::pair { 16000.0, -6.6 } })
        rows.push_back (gated ("selftest", "A-weighting against the standard's table", format ("%g Hz", hz), aWeightDb (hz), db, db - 0.15, db + 0.15, "dB"));

    // character/NOTES.md, The ANMR procedure: a 12 kHz tone and one alias, as M0 read them at 44.1 kHz.
    struct Case
    {
        double aliasHz, aliasDb, spl, expected;
    };
    const auto bin = [] (double hz) { return 2 * (int) std::lround (0.5 * (hz * fftSize / 44100.0 - 1.0)) + 1; };
    for (const auto& c : { Case { 3000.0, -80.0, 60.0, -31.3 }, Case { 3000.0, -100.0, 60.0, -51.3 }, Case { 11000.0, -80.0, 60.0, -55.2 }, Case { 3000.0, -80.0, 90.0, -1.3 },
                           Case { 11000.0, -80.0, 90.0, -52.5 } })
    {
        std::vector<double> p ((size_t) fftSize / 2, 0.0);
        p[(size_t) bin (12000.0)] = 0.5;
        p[(size_t) bin (c.aliasHz)] = 0.5 * std::pow (10.0, c.aliasDb / 10.0);
        rows.push_back (gated ("selftest", "ANMR against M0's figures", format ("an alias at %g Hz, %g dBc, %g dB SPL", c.aliasHz, c.aliasDb, c.spl),
                               anmrDb (p, bin (12000.0), 44100.0, c.spl), c.expected, c.expected - 0.15, c.expected + 0.15, "dB"));
        rows.push_back (gated ("selftest", "ANMR against M0's figures", format ("the worst alias of %g Hz at %g dBc", c.aliasHz, c.aliasDb),
                               worstAliasDbc (p, bin (12000.0), 44100.0), c.aliasDb, c.aliasDb - 0.01, c.aliasDb + 0.01, "dBc"));
    }
    return rows;
}

} // namespace basalt::measure
