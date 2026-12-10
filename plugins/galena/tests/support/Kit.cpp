#include "support/MeasureKit.h"
#include "support/Signals.h"

#include "common/dsp/FloatCompare.h"
#include "dsp/chain/EngineDesign.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>

namespace galena::measure
{

const char* verdictName (Verdict v)
{
    switch (v)
    {
        case Verdict::pass: return "pass";
        case Verdict::fail: return "FAIL";
        case Verdict::reported: return "reported";
        case Verdict::voided: return "void";
    }
    return "?";
}

bool passed (const std::vector<Row>& rows)
{
    return std::none_of (rows.begin(), rows.end(), [] (const Row& r) { return r.verdict == Verdict::fail; });
}

std::string boundsText (const Row& r)
{
    const auto lowSet = std::isfinite (r.low), highSet = std::isfinite (r.high);
    if (lowSet && highSet && myzel::dsp::isExactly (r.low, r.high))
        return kit::format ("= %g", r.low);
    if (lowSet && highSet)
        return kit::format ("[%g, %g]", r.low, r.high);
    if (highSet)
        return kit::format ("<= %g", r.high);
    if (lowSet)
        return kit::format (">= %g", r.low);
    return "";
}

std::string describe (const Row& r)
{
    return kit::format ("%s | %s | %s | %.6g %s (target %.6g, %s) | %s%s%s", r.gate.c_str(), r.group.c_str(), r.item.c_str(), r.measured,
                        r.unit.c_str(), r.target, boundsText (r).c_str(), verdictName (r.verdict), r.note.empty() ? "" : " | ", r.note.c_str());
}

const Row* worstRow (const std::vector<Row>& rows)
{
    // How far a row is from failing: a fraction of its bounds' half-width (two-sided) or of its limit
    // (one-sided, or dB past a dB limit); an exact check that holds (a count of 0, an equality) is never the closest.
    const auto margin = [] (const Row& r)
    {
        if (std::isnan (r.measured))
            return -std::numeric_limits<double>::infinity();
        const auto lowSet = std::isfinite (r.low), highSet = std::isfinite (r.high);
        const auto distance = std::min (lowSet ? r.measured - r.low : std::numeric_limits<double>::infinity(),
                                        highSet ? r.high - r.measured : std::numeric_limits<double>::infinity());
        if (distance < 0.0)
            return distance / std::max ({ std::abs (r.low), std::abs (r.high), 1.0e-12 }) - 1.0;
        if (lowSet && highSet && r.high > r.low)
            return distance / (0.5 * (r.high - r.low));
        const auto limit = highSet ? r.high : r.low;
        if (myzel::dsp::isExactly (distance, 0.0) && (myzel::dsp::isExactly (limit, 0.0) || (lowSet && highSet)))
            return std::numeric_limits<double>::infinity();
        // Decibels compare in decibels; anything else as a fraction of its limit.
        return r.unit.rfind ("dB", 0) == 0 ? distance : distance / std::max (std::abs (limit), 1.0e-12);
    };

    const Row* worst = nullptr;
    auto worstMargin = std::numeric_limits<double>::infinity();
    for (const auto& r : rows)
    {
        if (r.verdict != Verdict::pass && r.verdict != Verdict::fail)
            continue;
        const auto m = margin (r);
        if (worst == nullptr || m < worstMargin)
        {
            worst = &r;
            worstMargin = m;
        }
    }
    return worst;
}

namespace kit
{

std::vector<Row> runJobs (const std::vector<Job>& jobs, int threads)
{
    std::vector<std::vector<Row>> results (jobs.size());
    std::atomic<size_t> next { 0 };
    const auto work = [&]
    {
        for (auto i = next++; i < jobs.size(); i = next++)
        {
            try
            {
                results[i] = jobs[i]();
            }
            catch (const std::exception& e)
            {
                results[i] = { gated ("error", "error", e.what(), std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0, 0.0, "") };
            }
        }
    };

    std::vector<std::thread> pool;
    for (int t = 1; t < std::min<int> (threads, (int) jobs.size()); ++t)
        pool.emplace_back (work);
    work();
    for (auto& t : pool)
        t.join();

    std::vector<Row> rows;
    for (auto& r : results)
        rows.insert (rows.end(), std::make_move_iterator (r.begin()), std::make_move_iterator (r.end()));
    return rows;
}

std::string format (const char* text, ...)
{
    char buffer[1024];
    va_list args;
    va_start (args, text);
    std::vsnprintf (buffer, sizeof (buffer), text, args);
    va_end (args);
    return buffer;
}

Row gated (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, double low, double high,
           const std::string& unit, const std::string& note)
{
    Row r { gate, group, item, measured, target, low, high, unit, Verdict::pass, note };
    r.verdict = (measured >= low && measured <= high) ? Verdict::pass : Verdict::fail;
    return r;
}

Row reported (const std::string& gate, const std::string& group, const std::string& item, double measured, double target, const std::string& unit,
              const std::string& note)
{
    return { gate, group, item, measured, target, -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), unit,
             Verdict::reported, note };
}

Row atMost (const std::string& gate, const std::string& group, const std::string& item, double measured, double limit, const std::string& unit,
            const std::string& note)
{
    return gated (gate, group, item, measured, limit, -std::numeric_limits<double>::infinity(), limit, unit, note);
}

double loadAverage()
{
#if defined(__unix__) || defined(__APPLE__)
    double load[3] {};
    if (getloadavg (load, 3) == 3)
        return load[0];
#endif
    return std::numeric_limits<double>::quiet_NaN();
}

std::vector<double> ratesFor (const Options& o, const std::vector<double>& full, const std::vector<double>& quick)
{
    if (! o.rates.empty())
        return o.rates;
    return o.quick ? quick : full;
}

std::vector<OversamplingFilter> filtersFor (const Options& o)
{
    if (! o.filters.empty())
        return o.filters;
    return { OversamplingFilter::linear, OversamplingFilter::minimum };
}

std::vector<Mode> modesFor (const Options& o)
{
    if (! o.modes.empty())
        return o.modes;
    return { Mode::hard, Mode::soft, Mode::smooth, Mode::warm };
}

std::vector<int> factorsFor (const Options& o, double rate, const std::vector<int>& quick)
{
    const auto top = dsp::design::maxFactorIndex (rate);
    std::vector<int> all;
    for (int i = 0; i <= top; ++i)
        all.push_back (i);
    const auto& wanted = ! o.factors.empty() ? o.factors : (o.quick ? quick : all);
    std::vector<int> out;
    for (const auto i : wanted)
        if (i >= 0 && i <= top)
            out.push_back (i);
    return out;
}

std::string rateName (double rate)
{
    return format ("%g kHz", rate / 1000.0);
}

double db (double ratio)
{
    return ratio > 0.0 ? 20.0 * std::log10 (ratio) : -400.0;
}

} // namespace kit

int aliasingBin (double hz, int n, double rate)
{
    auto k = (int) std::lround (hz * n / rate);
    if (k % 2 == 0)
        k += (hz * n / rate >= k) ? 1 : -1;
    return k;
}

Spectrum aliasingOf (const float* x, int n, int bin, double rate)
{
    std::vector<std::complex<double>> a ((size_t) n);
    for (int i = 0; i < n; ++i)
        a[(size_t) i] = x[i];
    fft (a, -1);

    const auto power = [&a] (int b) { return std::norm (a[(size_t) b]); };
    const auto fundamental = power (bin);
    const auto first = (int) std::ceil (20.0 * n / rate), last = (int) std::floor (20000.0 * n / rate);

    Spectrum s;
    auto sum = 0.0, worst = 0.0;
    auto worstBin = -1;
    for (int b = std::max (first, 1); b <= std::min (last, n / 2); ++b)
    {
        if (b % bin == 0)
            continue;   // a harmonic h·k ≤ N/2
        sum += power (b);
        if (power (b) > worst)
        {
            worst = power (b);
            worstBin = b;
        }
    }
    s.nonHarmonicDb = 10.0 * std::log10 (std::max (sum, 1.0e-300) / std::max (fundamental, 1.0e-300));
    s.worstBinDb = 10.0 * std::log10 (std::max (worst, 1.0e-300) / std::max (fundamental, 1.0e-300));
    s.worstBinHz = worstBin * rate / n;
    return s;
}

double groupDelayOf (const std::vector<double>& impulse, double hz, double rate)
{
    return dsp::design::groupDelay (impulse, hz, rate);
}

Response responseOf (const std::vector<double>& impulse, double rate, double delay)
{
    auto n = (size_t) 1;
    while (n < impulse.size())
        n <<= 1;
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < impulse.size(); ++i)
        a[i] = impulse[i];
    fft (a, -1);

    Response r;
    const auto top = (rate >= 44100.0 ? 20000.0 : 0.45 * rate);
    for (size_t b = 1; b <= n / 2; ++b)
    {
        const auto hz = (double) b * rate / (double) n;
        if (hz < 20.0 || hz > top)
            continue;
        const auto h = a[b];
        r.magnitudeDb = std::max (r.magnitudeDb, std::abs (20.0 * std::log10 (std::abs (h))));
        const auto w = 2.0 * std::numbers::pi * hz / rate;
        const auto deviation = std::arg (h * std::polar (1.0, w * delay));
        r.phaseDegrees = std::max (r.phaseDegrees, std::abs (deviation) * 180.0 / std::numbers::pi);
    }
    r.delay100 = groupDelayOf (impulse, 100.0, rate);
    r.delay10k = groupDelayOf (impulse, 10000.0, rate);
    r.delay20k = groupDelayOf (impulse, (rate >= 44100.0 ? 20000.0 : 0.45 * rate), rate);
    return r;
}

namespace
{
    std::vector<double> thirdDifference (const std::vector<float>& x, std::int64_t from, std::int64_t to)
    {
        std::vector<double> d ((size_t) std::max<std::int64_t> (to - from, 0), 0.0);
        for (auto i = std::max<std::int64_t> (from, 3); i < to; ++i)
            d[(size_t) (i - from)] = (double) x[(size_t) i] - 3.0 * x[(size_t) i - 1] + 3.0 * x[(size_t) i - 2] - (double) x[(size_t) i - 3];
        return d;
    }
}

double clickExcessDb (const std::vector<float>& y, const std::vector<float>& a, const std::vector<float>& b, std::int64_t from, std::int64_t to)
{
    constexpr int reach = 2;
    constexpr double allowance = 2.0;
    to = std::min<std::int64_t> ({ to, (std::int64_t) y.size(), (std::int64_t) a.size(), (std::int64_t) b.size() });
    const auto dy = thirdDifference (y, from, to), da = thirdDifference (a, from, to), db = thirdDifference (b, from, to);
    auto excess = 0.0;
    const auto count = (std::int64_t) dy.size();
    for (std::int64_t i = 0; i < count; ++i)
    {
        auto steady = 0.0;
        for (auto j = std::max<std::int64_t> (0, i - reach); j <= std::min (count - 1, i + reach); ++j)
            steady = std::max ({ steady, std::abs (da[(size_t) j]), std::abs (db[(size_t) j]) });
        excess = std::max (excess, std::abs (dy[(size_t) i]) - allowance * steady);
    }
    const auto rms = rmsOf (y, (size_t) std::max<std::int64_t> (from, 0), (size_t) to);
    return 20.0 * std::log10 (std::max (excess, 1.0e-30) / std::max (rms, 1.0e-30));
}

double clickCrestDb (const std::vector<float>& x, std::int64_t from, std::int64_t to)
{
    to = std::min<std::int64_t> (to, (std::int64_t) x.size());
    auto peak = 0.0;
    for (const auto d : thirdDifference (x, from, to))
        peak = std::max (peak, std::abs (d));
    const auto rms = rmsOf (x, (size_t) std::max<std::int64_t> (from, 0), (size_t) to);
    return 20.0 * std::log10 (std::max (peak, 1.0e-30) / std::max (rms, 1.0e-30));
}

double overshootBoundDb (const std::vector<double>& h)
{
    auto sum = 0.0, l1 = 0.0;
    for (const auto v : h)
    {
        sum += v;
        l1 += std::abs (v);
    }
    return kit::db (l1 / sum - 1.0);
}

double goldenErrorDb (const std::vector<float>& out, const std::vector<float>& golden, const std::vector<float>& reference)
{
    if (out.size() != golden.size() || out.size() != reference.size())
        return std::numeric_limits<double>::infinity();
    double errorSq = 0.0, changedSq = 0.0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const auto e = (double) out[i] - golden[i];
        const auto changed = (double) reference[i] - golden[i];
        errorSq += e * e;
        changedSq += changed * changed;
    }
    return 10.0 * std::log10 ((errorSq + 1.0e-30) / std::max (changedSq, 1.0e-30));
}

double aliasingLimitDb (Mode mode, int factorIndex)
{
    // NOTES.md, Aliasing, Gate limits: each mode's worst over 44.1, 48, 96 kHz and both filters, plus 3 dB;
    // where the resampler's stop band sets the figure (16×, 32×, and 8× but Hard), the product's.
    static constexpr double limits[numModes][numOversamplingFactors] {
        { -6.0, -26.0, -67.0, -95.0, -107.0, -107.0 },     // Hard
        { -6.0, -27.0, -71.0, -107.0, -108.0, -108.0 },    // Soft
        { -6.0, -27.0, -76.0, -107.0, -108.0, -108.0 },    // Smooth
        { -6.0, -27.0, -73.0, -107.0, -108.0, -108.0 },    // Warm
    };
    return limits[(int) mode][std::clamp (factorIndex, 0, numOversamplingFactors - 1)];
}

int tabledLatency (OversamplingFilter f, double rate)
{
    if (f == OversamplingFilter::minimum)
        return 7;
    return rate < 60000.0 ? 94 : (rate < 120000.0 ? 93 : 91);
}

double tabledEngineDelay (OversamplingFilter f, int factorIndex)
{
    static constexpr double linear[] { 0.0, 81.0, 87.25, 90.625, 92.3125, 93.15625 };
    static constexpr double minimum[] { 0.0, 6.087, 6.188, 6.363, 6.454, 6.461 };
    const auto i = (size_t) std::clamp (factorIndex, 0, numOversamplingFactors - 1);
    return f == OversamplingFilter::linear ? linear[i] : minimum[i];
}

const char* modeName (Mode m)
{
    static const char* names[] { "Hard", "Soft", "Smooth", "Warm" };
    return names[(int) m];
}

const char* filterName (OversamplingFilter f)
{
    return f == OversamplingFilter::linear ? "Linear" : "Minimum";
}

const char* factorName (int factorIndex)
{
    static const char* names[] { "Off", "2x", "4x", "8x", "16x", "32x" };
    return names[std::clamp (factorIndex, 0, numOversamplingFactors - 1)];
}

} // namespace galena::measure
