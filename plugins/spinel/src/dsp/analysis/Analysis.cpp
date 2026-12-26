#include "dsp/analysis/Analysis.h"

#include "dsp/analysis/Fft.h"

#include <algorithm>
#include <cmath>

namespace spinel::analysis
{

namespace
{
    constexpr double windowSeconds = 0.025;
    constexpr int numBands = 26;            // wide enough at the bottom to blur a voice's harmonics together
    constexpr double lowestHz = 120.0, highestHz = 7000.0;
    constexpr double soundingBelowPeakDb = 40.0;

    double melOf (double hz) { return 2595.0 * std::log10 (1.0 + hz / 700.0); }
    double hzOf (double mel) { return 700.0 * (std::pow (10.0, mel / 2595.0) - 1.0); }

    int frameCount (int numSamples, double sampleRate)
    {
        return numSamples > 0 ? 1 + static_cast<int> (static_cast<double> (numSamples - 1) * framesPerSecond / sampleRate) : 0;
    }

    int centreOf (int frame, double sampleRate)
    {
        return static_cast<int> (std::lround (frame * sampleRate / framesPerSecond));
    }

    /** Triangular mel bands over the FFT's bins. */
    struct Bands
    {
        Bands (std::size_t fftSize, double sampleRate, double voice)
        {
            const auto low = melOf (lowestHz), high = melOf (std::min (highestHz, 0.48 * sampleRate / 1.2));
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

Features computeFeatures (const float* audio, int numSamples, double sampleRate, double voice)
{
    Features f;
    const auto frames = frameCount (numSamples, sampleRate);
    const auto window = static_cast<int> (std::lround (windowSeconds * sampleRate));
    std::size_t fftSize = 512;
    while (fftSize < static_cast<std::size_t> (window))
        fftSize <<= 1;

    const Fft fft (fftSize);
    const Bands bands (fftSize, sampleRate, voice);
    const auto pi = std::acos (-1.0);
    std::vector<double> hann (static_cast<std::size_t> (window));
    double windowPower = 0.0;
    for (int i = 0; i < window; ++i)
    {
        hann[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / window);
        windowPower += hann[static_cast<std::size_t> (i)] * hann[static_cast<std::size_t> (i)];
    }

    f.shape.resize (static_cast<std::size_t> (frames));
    f.levelDb.resize (static_cast<std::size_t> (frames));
    f.onset.assign (static_cast<std::size_t> (frames), 0.0f);
    std::vector<std::array<double, numBands>> logBands (static_cast<std::size_t> (frames));
    std::vector<std::complex<double>> spectrum (fftSize);

    for (int k = 0; k < frames; ++k)
    {
        std::fill (spectrum.begin(), spectrum.end(), std::complex<double> {});
        const auto begin = centreOf (k, sampleRate) - window / 2;
        double power = 0.0;
        for (int i = 0; i < window; ++i)
            if (const auto at = begin + i; at >= 0 && at < numSamples)
            {
                const auto x = static_cast<double> (audio[at]) * hann[static_cast<std::size_t> (i)];
                spectrum[static_cast<std::size_t> (i)] = x;
                power += x * x;
            }
        f.levelDb[static_cast<std::size_t> (k)] = static_cast<float> (10.0 * std::log10 (power / windowPower + 1.0e-10));
        fft.forward (spectrum.data());

        for (std::size_t b = 0; b < numBands; ++b)
        {
            double sum = 0.0;
            for (const auto& [bin, weight] : bands.weights[b])
                sum += weight * std::norm (spectrum[bin]);
            logBands[static_cast<std::size_t> (k)][b] = std::log10 (sum / (windowPower * static_cast<double> (window)) + 1.0e-10);
        }
    }

    const auto peak = frames > 0 ? *std::max_element (f.levelDb.begin(), f.levelDb.end()) : -100.0f;
    const auto floorDb = static_cast<double> (peak) - soundingBelowPeakDb;

    // Every band is floored, so noise far below the voice looks like silence, whatever the room.
    double loudest = -10.0;
    for (const auto& frame : logBands)
        loudest = std::max (loudest, *std::max_element (frame.begin(), frame.end()));
    for (auto& frame : logBands)
        for (auto& band : frame)
            band = std::max (band, loudest - 5.0);

    for (int k = 0; k < frames; ++k)
        for (int c = 0; c < numCoefficients; ++c)
        {
            double sum = 0.0;
            for (int b = 0; b < numBands; ++b)
                sum += logBands[static_cast<std::size_t> (k)][static_cast<std::size_t> (b)] * std::cos (pi * (c + 1) * (b + 0.5) / numBands);
            f.shape[static_cast<std::size_t> (k)][static_cast<std::size_t> (c)] = static_cast<float> (sum);
        }

    // Mean and spread over the sounding frames taken out: another voice, microphone or distance.
    for (std::size_t c = 0; c < numCoefficients; ++c)
    {
        double sum = 0.0, squares = 0.0;
        int count = 0;
        for (int k = 0; k < frames; ++k)
            if (f.levelDb[static_cast<std::size_t> (k)] > floorDb)
            {
                const double v = f.shape[static_cast<std::size_t> (k)][c];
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
    for (int k = 0; k < frames; ++k)
    {
        const auto before = std::max (0, k - 4);
        double rise = 0.0;
        for (std::size_t b = 0; b < numBands; ++b)
            rise += std::max (0.0, logBands[static_cast<std::size_t> (k)][b] - logBands[static_cast<std::size_t> (before)][b]);
        f.onset[static_cast<std::size_t> (k)] = static_cast<float> (rise / (numBands * 1.5));
    }
    return f;
}

std::vector<SpliceFrame> computeSpliceFrames (const float* audio, int numSamples, double sampleRate)
{
    const auto frames = frameCount (numSamples, sampleRate);
    std::vector<SpliceFrame> out (static_cast<std::size_t> (frames));
    const auto sampleAt = [&] (int i) { return i >= 0 && i < numSamples ? static_cast<double> (audio[i]) : 0.0; };

    // Lags are searched at about 12 kHz, then settled to the sample at the full rate.
    const auto step = std::max (1, static_cast<int> (sampleRate / 12000.0));
    const auto coarseSize = numSamples / step;
    std::vector<double> coarse (static_cast<std::size_t> (std::max (0, coarseSize)));
    for (int i = 0; i < coarseSize; ++i)
    {
        double sum = 0.0;
        for (int j = 0; j < step; ++j)
            sum += audio[i * step + j];
        coarse[static_cast<std::size_t> (i)] = sum / step;
    }
    const auto coarseAt = [&] (int i) { return i >= 0 && i < coarseSize ? coarse[static_cast<std::size_t> (i)] : 0.0; };

    const auto correlate = [] (const auto& at, int centre, int lag, int half)
    {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = -half; i < half; ++i)
        {
            const auto x = at (centre + i), y = at (centre + i + lag);
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        // The energies stand separately: a level step across the lag counts against it.
        const auto larger = std::max (xx, yy);
        return larger > 1.0e-9 ? xy / larger : 0.0;
    };

    const auto halfWindow = static_cast<int> (0.006 * sampleRate);
    const auto search = [&] (int centre, double fromSeconds, double toSeconds, std::uint16_t& lagOut, std::uint8_t& matchOut)
    {
        const auto from = static_cast<int> (fromSeconds * sampleRate) / step, to = static_cast<int> (toSeconds * sampleRate) / step;
        int best = from;
        double bestValue = -1.0;
        for (int lag = from; lag <= to; ++lag)
            if (const auto v = correlate (coarseAt, centre / step, lag, halfWindow / step); v > bestValue)
            {
                bestValue = v;
                best = lag;
            }
        int fine = best * step;
        bestValue = -1.0;
        for (int lag = (best - 1) * step; lag <= (best + 1) * step; ++lag)
            if (const auto v = correlate (sampleAt, centre, lag, halfWindow); v > bestValue)
            {
                bestValue = v;
                fine = lag;
            }
        lagOut = static_cast<std::uint16_t> (std::clamp (fine, 1, 65535));
        matchOut = static_cast<std::uint8_t> (std::lround (255.0 * std::clamp (bestValue, 0.0, 1.0)));
    };

    const auto levelHalf = static_cast<int> (0.005 * sampleRate);
    std::vector<double> levels (static_cast<std::size_t> (frames));
    for (int k = 0; k < frames; ++k)
    {
        const auto centre = centreOf (k, sampleRate);
        double power = 0.0;
        for (int i = -levelHalf; i < levelHalf; ++i)
            power += sampleAt (centre + i) * sampleAt (centre + i);
        const auto db = std::clamp (10.0 * std::log10 (power / (2 * levelHalf) + 1.0e-10), -100.0, 0.0);
        levels[static_cast<std::size_t> (k)] = db;
        auto& s = out[static_cast<std::size_t> (k)];
        s.level = static_cast<std::uint8_t> (std::lround (db + 100.0));
        int crossings = 0;
        for (int i = -2 * levelHalf; i < 2 * levelHalf; ++i)
            crossings += (sampleAt (centre + i) >= 0.0) != (sampleAt (centre + i + 1) >= 0.0) ? 1 : 0;
        const auto crossingHz = crossings * sampleRate / (8.0 * levelHalf);
        s.noise = static_cast<std::uint8_t> (std::lround (255.0 * std::clamp ((crossingHz - 1800.0) / 1500.0, 0.0, 1.0)));
        if (db > -80.0)
        {
            search (centre, 0.0025, 0.008, s.shortLag, s.shortMatch);
            search (centre, 0.008, 0.020, s.longLag, s.longMatch);
        }
    }

    for (int k = 0; k < frames; ++k)
    {
        const auto a = levels[static_cast<std::size_t> (std::max (0, k - 2))], b = levels[static_cast<std::size_t> (std::min (frames - 1, k + 2))];
        out[static_cast<std::size_t> (k)].change = static_cast<std::uint8_t> (std::clamp (std::abs (b - a) * 255.0 / 30.0, 0.0, 255.0));
    }
    return out;
}

} // namespace spinel::analysis
