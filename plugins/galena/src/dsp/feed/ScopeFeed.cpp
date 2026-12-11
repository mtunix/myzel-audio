#include "dsp/feed/ScopeFeed.h"

#include "common/dsp/FloatCompare.h"

#include <cmath>
#include <limits>

namespace galena::dsp
{

namespace
{
    constexpr float highest = std::numeric_limits<float>::max();
}

int ScopeFeed::columnSamplesFor (double sampleRate) noexcept
{
    auto samples = 32;
    while (sampleRate / samples > 1562.5 && samples < 4096)
        samples *= 2;
    return samples;
}

void ScopeFeed::prepare (double sampleRate, int numChannels) noexcept
{
    if (! myzel::dsp::isExactly (sampleRate, rate.load (std::memory_order_relaxed)))
    {
        length = columnSamplesFor (sampleRate);
        columnLength.store (length, std::memory_order_relaxed);
        rate.store (sampleRate, std::memory_order_relaxed);
        ring.restart();
        restarts.fetch_add (1, std::memory_order_release);
    }

    channelCount.store (std::clamp (numChannels, 1, 2), std::memory_order_relaxed);
    fill = 0;
}

void ScopeFeed::write (const float* const* input, const float* const* kept, const float* const* output, const float* ceiling,
                       const float* inputGain, int numChannels, int n) noexcept
{
    numChannels = std::clamp (numChannels, 1, 2);

    for (int start = 0; start < n;)
    {
        if (fill == 0)
        {
            inputMax.fill (-highest);
            inputMin.fill (highest);
            keptMax.fill (-highest);
            keptMin.fill (highest);
            outputPeak.fill (0.0f);
            keptSquares.fill (0.0);
            outputSquares.fill (0.0);
        }

        const auto take = std::min (n - start, length - fill);
        for (int c = 0; c < numChannels; ++c)
        {
            const auto ch = (size_t) c;
            auto inHigh = inputMax[ch], inLow = inputMin[ch], keptHigh = keptMax[ch], keptLow = keptMin[ch], outPeak = outputPeak[ch];
            auto keptSum = keptSquares[ch], outSum = outputSquares[ch];
            const auto* in = input[c] + start;
            const auto* k = kept[c] + start;
            const auto* out = output[c] + start;
            const auto* g = inputGain + start;

            for (int i = 0; i < take; ++i)
            {
                // Times exactly 1 at Input 0 dB: the raw samples bit for bit.
                const auto x = in[i] * g[i], y = k[i] * g[i];
                inHigh = std::max (inHigh, x);
                inLow = std::min (inLow, x);
                keptHigh = std::max (keptHigh, y);
                keptLow = std::min (keptLow, y);
                outPeak = std::max (outPeak, std::abs (out[i]));
                keptSum += (double) y * (double) y;
                outSum += (double) out[i] * (double) out[i];
            }

            inputMax[ch] = inHigh;
            inputMin[ch] = inLow;
            keptMax[ch] = keptHigh;
            keptMin[ch] = keptLow;
            outputPeak[ch] = outPeak;
            keptSquares[ch] = keptSum;
            outputSquares[ch] = outSum;
        }

        fill += take;
        start += take;
        lastCeiling = ceiling[start - 1];

        if (fill == length)
        {
            if (numChannels == 1)
            {
                inputMax[1] = inputMax[0];
                inputMin[1] = inputMin[0];
                keptMax[1] = keptMax[0];
                keptMin[1] = keptMin[0];
                outputPeak[1] = outputPeak[0];
                keptSquares[1] = keptSquares[0];
                outputSquares[1] = outputSquares[0];
            }
            close();
            fill = 0;
        }
    }
}

void ScopeFeed::close() noexcept
{
    ScopeColumn c;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        c.inputMax[ch] = inputMax[ch];
        c.inputMin[ch] = inputMin[ch];
        c.keptMax[ch] = keptMax[ch];
        c.keptMin[ch] = keptMin[ch];
        c.keptRms[ch] = (float) std::sqrt (keptSquares[ch] / length);
        c.outputPeak[ch] = outputPeak[ch];
        c.outputRms[ch] = (float) std::sqrt (outputSquares[ch] / length);
    }
    c.ceiling = lastCeiling;
    ring.push (c);
}

float ScopeFeed::clipDb (const ScopeColumn& c) noexcept
{
    auto largest = 0.0f;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        const auto in = std::max (std::abs (c.inputMax[ch]), std::abs (c.inputMin[ch]));
        const auto kept = std::max (std::abs (c.keptMax[ch]), std::abs (c.keptMin[ch]));
        if (in <= kept || in <= 0.0f)
            continue;
        largest = std::max (largest, kept > 0.0f ? 20.0f * std::log10 (in / kept) : 60.0f);
    }
    return std::min (largest, 60.0f);
}

} // namespace galena::dsp
