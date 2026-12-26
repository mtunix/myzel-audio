#include "dsp/analysis/Analysis.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>

namespace spinel::analysis
{

namespace
{
    constexpr double windowSeconds = 0.025;
    constexpr double reachSeconds = 0.058;      // the audio a frame needs on either side of its centre

    double melOf (double hz) { return 2595.0 * std::log10 (1.0 + hz / 700.0); }
    double hzOf (double mel) { return 700.0 * (std::pow (10.0, mel / 2595.0) - 1.0); }

    /** Fine enough to tell the lowest bands apart, whatever the rate. */
    std::size_t fftSizeFor (double rate) { return rate <= 24000.0 ? 2048 : rate <= 50000.0 ? 4096 : 8192; }

    struct Weight
    {
        std::size_t bin;
        double value;
    };

    /** Triangular mel bands over the FFT's bins, each summing to one. */
    std::array<std::vector<Weight>, numBands> melBands (std::size_t fftSize, double sampleRate)
    {
        std::array<std::vector<Weight>, numBands> bands;
        const auto low = melOf (lowestHz), high = melOf (highestHz);
        const auto edge = [&] (std::size_t k) { return hzOf (low + (high - low) * static_cast<double> (k) / (numBands + 1)); };
        for (std::size_t b = 0; b < numBands; ++b)
        {
            const auto from = edge (b), centre = edge (b + 1), to = edge (b + 2);
            double sum = 0.0;
            for (std::size_t bin = 1; bin <= fftSize / 2; ++bin)
            {
                const auto hz = static_cast<double> (bin) * sampleRate / static_cast<double> (fftSize);
                if (hz <= from || hz >= to)
                    continue;
                bands[b].push_back ({ bin, hz < centre ? (hz - from) / (centre - from) : (to - hz) / (to - centre) });
                sum += bands[b].back().value;
            }
            for (auto& w : bands[b])
                w.value /= sum;
        }
        return bands;
    }
}

struct TakeAnalysis::Tables
{
    explicit Tables (double rate)
        : window (2 * static_cast<int> (std::lround (0.5 * windowSeconds * rate))), size (fftSizeFor (rate)), fft (size / 2),
          hann (static_cast<std::size_t> (window)), half (size / 2), power (size / 2 + 1), turns (size / 2 + 1), bands (melBands (size, rate)),
          step (std::max (1, static_cast<int> (rate / 12000.0))), reach (static_cast<int> (std::ceil (reachSeconds * rate)) + 2 * step)
    {
        const auto pi = std::acos (-1.0);
        for (int i = 0; i < window; ++i)
        {
            hann[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / window);
            windowSum += hann[static_cast<std::size_t> (i)];
            windowPower += hann[static_cast<std::size_t> (i)] * hann[static_cast<std::size_t> (i)];
        }
        for (std::size_t k = 0; k < turns.size(); ++k)
            turns[k] = std::polar (1.0, -2.0 * pi * static_cast<double> (k) / static_cast<double> (size));
    }

    /** The spectrum of a real signal, packed as `half` holds it: even samples real, odd ones imaginary. */
    void transform()
    {
        fft.forward (half.data());
        const auto n = half.size();
        for (std::size_t k = 0; k <= n; ++k)
        {
            const auto a = half[k % n], b = std::conj (half[(n - k) % n]);
            const auto even = 0.5 * (a + b), odd = 0.5 * (a - b);           // odd still turned by a quarter
            const auto t = turns[k];
            const std::complex<double> turned (odd.imag() * t.real() + odd.real() * t.imag(), odd.imag() * t.imag() - odd.real() * t.real());
            power[k] = std::norm (even + turned);
        }
    }

    int window;
    std::size_t size;
    Fft fft;
    std::vector<double> hann;
    double windowSum = 0.0, windowPower = 0.0;
    std::vector<std::complex<double>> half;
    std::vector<double> power;
    std::vector<std::complex<double>> turns;
    std::array<std::vector<Weight>, numBands> bands;
    int step, reach;                        // lags are searched at about 12 kHz, `step` samples each
    std::vector<double> coarse, fine;       // the audio around a splice frame, at both rates
};

double spliceLevelDb (double meanPower) noexcept
{
    return std::clamp (10.0 * std::log10 (meanPower + 1.0e-10), -100.0, 0.0);
}

TakeAnalysis::TakeAnalysis (double rate, Kind k)
    : sampleRate (rate), kind (k), tables (std::make_unique<Tables> (rate))
{
}

TakeAnalysis::TakeAnalysis (TakeAnalysis&&) noexcept = default;
TakeAnalysis::~TakeAnalysis() = default;

int TakeAnalysis::numFrames() const noexcept { return static_cast<int> (windowLevels.size()); }

float TakeAnalysis::sampleAt (std::int64_t position) const noexcept
{
    const auto i = position - recentStart;
    return i >= 0 && i < static_cast<std::int64_t> (recent.size()) ? recent[static_cast<std::size_t> (i)] : 0.0f;
}

void TakeAnalysis::push (const float* audio, int numSamples)
{
    recent.insert (recent.end(), audio, audio + numSamples);
    received += numSamples;
    run (false);
}

void TakeAnalysis::finish()
{
    if (finished)
        return;
    finished = true;
    run (true);
    recent = {};

    const auto frames = static_cast<int> (splices.size());
    for (int k = 0; k < frames; ++k)
    {
        const auto a = centreLevels[static_cast<std::size_t> (std::max (0, k - 2))], b = centreLevels[static_cast<std::size_t> (std::min (frames - 1, k + 2))];
        splices[static_cast<std::size_t> (k)].change = static_cast<std::uint8_t> (std::clamp (std::abs (b - a) * 255.0 / 30.0, 0.0, 255.0));
    }
}

void TakeAnalysis::run (bool last)
{
    for (;;)
    {
        const auto frame = numFrames();
        const auto centre = frameCentre (frame, sampleRate);
        if (centre >= received || (! last && centre + tables->reach > received))
            break;
        featureFrame (frame);
        spliceFrame (frame);
    }

    const auto needed = std::max<std::int64_t> (0, frameCentre (numFrames(), sampleRate) - tables->reach);
    if (const auto spare = needed - recentStart; spare > 4096)
    {
        const auto drop = std::min (spare, static_cast<std::int64_t> (recent.size()));
        recent.erase (recent.begin(), recent.begin() + static_cast<std::ptrdiff_t> (drop));
        recentStart += drop;
    }
}

void TakeAnalysis::featureFrame (int frame)
{
    auto& t = *tables;
    const auto begin = frameCentre (frame, sampleRate) - t.window / 2;
    std::fill (t.half.begin(), t.half.end(), std::complex<double> {});
    double power = 0.0;
    for (int i = 0; i < t.window; ++i)
    {
        const auto x = static_cast<double> (sampleAt (begin + i)) * t.hann[static_cast<std::size_t> (i)];
        auto& cell = t.half[static_cast<std::size_t> (i / 2)];
        cell = i % 2 == 0 ? std::complex<double> (x, 0.0) : std::complex<double> (cell.real(), x);
        power += x * x;
    }
    windowLevels.push_back (static_cast<float> (10.0 * std::log10 (power / t.windowPower + 1.0e-10)));
    t.transform();

    auto& out = bandFrames.emplace_back();
    for (std::size_t b = 0; b < numBands; ++b)
    {
        double sum = 0.0;
        for (const auto& w : t.bands[b])
            sum += w.value * t.power[w.bin];
        out[b] = static_cast<float> (10.0 * std::log10 (sum / (t.windowSum * t.windowSum) + 1.0e-12));
    }
}

void TakeAnalysis::spliceFrame (int frame)
{
    auto& t = *tables;
    const auto centre = frameCentre (frame, sampleRate);
    const auto levelHalf = static_cast<int> (0.005 * sampleRate);
    double power = 0.0;
    for (int i = -levelHalf; i < levelHalf; ++i)
        power += static_cast<double> (sampleAt (centre + i)) * sampleAt (centre + i);
    const auto db = spliceLevelDb (power / (2 * levelHalf));
    centreLevels.push_back (db);
    if (kind == Kind::lead)
        return;

    auto& s = splices.emplace_back();
    s.level = static_cast<std::uint8_t> (std::lround (db + 100.0));
    int crossings = 0;
    for (int i = -2 * levelHalf; i < 2 * levelHalf; ++i)
        crossings += (sampleAt (centre + i) >= 0.0f) != (sampleAt (centre + i + 1) >= 0.0f) ? 1 : 0;
    const auto crossingHz = crossings * sampleRate / (8.0 * levelHalf);
    s.noise = static_cast<std::uint8_t> (std::lround (255.0 * std::clamp ((crossingHz - 1800.0) / 1500.0, 0.0, 1.0)));
    if (db <= -80.0)
        return;

    // The audio from 6 ms before to 56 ms after, and the same averaged down to about 12 kHz.
    const auto half = static_cast<int> (0.006 * sampleRate) / t.step * t.step;
    const auto longest = static_cast<int> (0.040 * sampleRate) + 2 * t.step;
    t.fine.resize (static_cast<std::size_t> (3 * half + longest + t.step));
    for (std::size_t i = 0; i < t.fine.size(); ++i)
        t.fine[i] = sampleAt (centre - half + static_cast<std::int64_t> (i));
    t.coarse.resize (t.fine.size() / static_cast<std::size_t> (t.step));
    for (std::size_t i = 0; i < t.coarse.size(); ++i)
    {
        double sum = 0.0;
        for (int j = 0; j < t.step; ++j)
            sum += t.fine[i * static_cast<std::size_t> (t.step) + static_cast<std::size_t> (j)];
        t.coarse[i] = sum / t.step;
    }

    const auto correlate = [] (const std::vector<double>& x, int lag, int length)
    {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const auto a = x[static_cast<std::size_t> (i)], b = x[static_cast<std::size_t> (i + lag)];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        // Against the larger energy, not their mean: a level step across the lag counts against it.
        const auto larger = std::max (xx, yy);
        return larger > 1.0e-9 ? xy / larger : 0.0;
    };
    const auto search = [&] (double fromSeconds, double toSeconds, int length, std::size_t which)
    {
        const auto from = static_cast<int> (fromSeconds * sampleRate) / t.step, to = static_cast<int> (toSeconds * sampleRate) / t.step;
        int best = from;
        double bestValue = -1.0;
        for (int lag = from; lag <= to; ++lag)
            if (const auto v = correlate (t.coarse, lag, length / t.step); v > bestValue)
            {
                bestValue = v;
                best = lag;
            }
        int fine = best * t.step;
        bestValue = -1.0;
        for (int lag = (best - 1) * t.step; lag <= (best + 1) * t.step; ++lag)
            if (const auto v = correlate (t.fine, lag, length); v > bestValue)
            {
                bestValue = v;
                fine = lag;
            }
        s.lag[which] = static_cast<std::uint16_t> (fine);
        s.match[which] = static_cast<std::uint8_t> (std::lround (255.0 * std::clamp (bestValue, 0.0, 1.0)));
    };
    search (0.0025, 0.008, 2 * half, 0);
    search (0.008, 0.020, 2 * half, 1);
    // So far apart the sound must have stood still for longer: compared over 18 ms, not 12.
    search (0.020, 0.040, 3 * half, 2);
}

std::vector<std::uint8_t> TakeAnalysis::levels() const
{
    std::vector<std::uint8_t> out;
    for (const auto db : centreLevels)
        out.push_back (static_cast<std::uint8_t> (std::lround (db + 100.0)));
    return out;
}

std::vector<float> TakeAnalysis::onsets() const
{
    std::vector<float> out (bandFrames.size(), 0.0f);
    // Every band is floored 50 dB under the loudest, so noise far below the voice looks like silence.
    auto floor = -120.0f;
    for (const auto& frame : bandFrames)
        floor = std::max (floor, *std::max_element (frame.begin(), frame.end()) - 50.0f);
    // The bands' rise against 20 ms earlier.
    for (std::size_t k = 4; k < bandFrames.size(); ++k)
    {
        double rise = 0.0;
        for (std::size_t b = 0; b < numBands; ++b)
            rise += std::max (0.0f, std::max (bandFrames[k][b], floor) - std::max (bandFrames[k - 4][b], floor));
        out[k] = static_cast<float> (rise / (numBands * 15.0));
    }
    return out;
}

} // namespace spinel::analysis
