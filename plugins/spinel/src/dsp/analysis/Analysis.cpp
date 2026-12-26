#include "dsp/analysis/Analysis.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>

namespace spinel::analysis
{

namespace
{
    constexpr double windowSeconds = 0.025;
    constexpr double lowestHz = 120.0, highestHz = 7000.0;
    constexpr double soundingBelowPeakDb = 40.0;
    constexpr double reachSeconds = 0.058;      // the audio a frame needs on either side of its centre

    double melOf (double hz) { return 2595.0 * std::log10 (1.0 + hz / 700.0); }
    double hzOf (double mel) { return 700.0 * (std::pow (10.0, mel / 2595.0) - 1.0); }

    std::size_t fftSizeFor (int window)
    {
        std::size_t size = 512;
        while (size < static_cast<std::size_t> (window))
            size <<= 1;
        return size;
    }

    /** Triangular mel bands over the FFT's bins. */
    struct Bands
    {
        Bands (std::size_t fftSize, double sampleRate, double voice)
        {
            const auto low = melOf (lowestHz), high = melOf (std::min (highestHz, 0.48 * sampleRate / voices.back()));
            for (int b = 0; b < numBands; ++b)
            {
                const auto edge = [&] (int k) { return voice * hzOf (low + (high - low) * k / (numBands + 1)); };
                const auto from = edge (b), centre = edge (b + 1), to = edge (b + 2);
                for (std::size_t bin = 1; bin < fftSize / 2; ++bin)
                {
                    const auto hz = static_cast<double> (bin) * sampleRate / static_cast<double> (fftSize);
                    if (hz > from && hz < to)
                        weights[static_cast<std::size_t> (b)].push_back ({ bin, hz < centre ? (hz - from) / (centre - from) : (to - hz) / (to - centre) });
                }
            }
        }
        std::array<std::vector<std::pair<std::size_t, double>>, numBands> weights;
    };
}

struct TakeAnalysis::Tables
{
    Tables (double rate, Kind kind)
        : window (static_cast<int> (std::lround (windowSeconds * rate))), fft (fftSizeFor (window)), hann (static_cast<std::size_t> (window)),
          spectrum (fft.size()), power (fft.size() / 2), step (std::max (1, static_cast<int> (rate / 12000.0))),
          reach (static_cast<int> (std::ceil (reachSeconds * rate)) + 2 * step)
    {
        const auto pi = std::acos (-1.0);
        for (int i = 0; i < window; ++i)
        {
            hann[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / window);
            windowPower += hann[static_cast<std::size_t> (i)] * hann[static_cast<std::size_t> (i)];
        }
        if (kind == Kind::lead)
            bands.emplace_back (fft.size(), rate, 1.0);
        else
            for (const auto voice : voices)
                bands.emplace_back (fft.size(), rate, voice);
        for (std::size_t c = 0; c < numCoefficients; ++c)
            for (std::size_t b = 0; b < numBands; ++b)
                cosines[c][b] = std::cos (pi * static_cast<double> (c + 1) * (static_cast<double> (b) + 0.5) / numBands);
    }

    int window;
    Fft fft;
    std::vector<double> hann;
    double windowPower = 0.0;
    std::vector<std::complex<double>> spectrum;
    std::vector<double> power;
    std::vector<Bands> bands;
    std::array<std::array<double, numBands>, numCoefficients> cosines {};
    int step, reach;                        // lags are searched at about 12 kHz, `step` samples each
    std::vector<double> coarse, fine;       // the audio around a splice frame, at both rates
};

double spliceLevelDb (double meanPower) noexcept
{
    return std::clamp (10.0 * std::log10 (meanPower + 1.0e-10), -100.0, 0.0);
}

TakeAnalysis::TakeAnalysis (double rate, Kind k)
    : sampleRate (rate), kind (k), tables (std::make_unique<Tables> (rate, k)), logBands (tables->bands.size())
{
}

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
    std::fill (t.spectrum.begin(), t.spectrum.end(), std::complex<double> {});
    double power = 0.0;
    for (int i = 0; i < t.window; ++i)
    {
        const auto x = static_cast<double> (sampleAt (begin + i)) * t.hann[static_cast<std::size_t> (i)];
        t.spectrum[static_cast<std::size_t> (i)] = x;
        power += x * x;
    }
    windowLevels.push_back (static_cast<float> (10.0 * std::log10 (power / t.windowPower + 1.0e-10)));
    t.fft.forward (t.spectrum.data());
    for (std::size_t bin = 0; bin < t.power.size(); ++bin)
        t.power[bin] = std::norm (t.spectrum[bin]);

    for (std::size_t v = 0; v < t.bands.size(); ++v)
    {
        auto& out = logBands[v].emplace_back();
        for (std::size_t b = 0; b < numBands; ++b)
        {
            double sum = 0.0;
            for (const auto& [bin, weight] : t.bands[v].weights[b])
                sum += weight * t.power[bin];
            out[b] = static_cast<float> (std::log10 (sum / (t.windowPower * t.window) + 1.0e-10));
        }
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

Features TakeAnalysis::features (std::size_t voice) const
{
    Features f;
    f.levelDb = windowLevels;
    const auto& bands = logBands[voice];
    const auto frames = bands.size();
    f.shape.resize (frames);
    f.onset.assign (frames, 0.0f);
    if (frames == 0)
        return f;

    // Every band is floored, so noise far below the voice looks like silence, whatever the room.
    auto loudest = -10.0f;
    for (const auto& frame : bands)
        loudest = std::max (loudest, *std::max_element (frame.begin(), frame.end()));
    const auto floor = loudest - 5.0f;
    const auto bandAt = [&] (std::size_t k, std::size_t b) { return static_cast<double> (std::max (bands[k][b], floor)); };

    for (std::size_t k = 0; k < frames; ++k)
        for (std::size_t c = 0; c < numCoefficients; ++c)
        {
            double sum = 0.0;
            for (std::size_t b = 0; b < numBands; ++b)
                sum += bandAt (k, b) * tables->cosines[c][b];
            f.shape[k][c] = static_cast<float> (sum);
        }

    // Mean and spread over the sounding frames taken out: another voice, microphone or distance.
    const auto quietest = static_cast<double> (*std::max_element (f.levelDb.begin(), f.levelDb.end())) - soundingBelowPeakDb;
    for (std::size_t c = 0; c < numCoefficients; ++c)
    {
        double sum = 0.0, squares = 0.0;
        int count = 0;
        for (std::size_t k = 0; k < frames; ++k)
            if (f.levelDb[k] > quietest)
            {
                const double v = f.shape[k][c];
                sum += v;
                squares += v * v;
                ++count;
            }
        if (count < 2)
            continue;
        const auto mean = sum / count;
        const auto spread = std::sqrt (std::max (1.0e-6, squares / count - mean * mean));
        for (auto& frame : f.shape)
            frame[c] = static_cast<float> ((frame[c] - mean) / spread);
    }

    // An onset: the bands' rise against 20 ms earlier, summed, on the same floor.
    for (std::size_t k = 4; k < frames; ++k)
    {
        double rise = 0.0;
        for (std::size_t b = 0; b < numBands; ++b)
            rise += std::max (0.0, bandAt (k, b) - bandAt (k - 4, b));
        f.onset[k] = static_cast<float> (rise / (numBands * 1.5));
    }
    return f;
}

} // namespace spinel::analysis
