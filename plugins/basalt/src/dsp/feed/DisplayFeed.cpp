#include "dsp/feed/DisplayFeed.h"

#include "common/dsp/FloatCompare.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>

namespace basalt::dsp
{

int DisplayFeed::columnSamplesFor (double sampleRate) noexcept
{
    auto samples = 32;
    while (sampleRate / samples > 1562.5 && samples < 4096)
        samples *= 2;
    return samples;
}

void DisplayFeed::prepare (double sampleRate, int numChannels) noexcept
{
    if (! myzel::dsp::isExactly (sampleRate, rate.load (std::memory_order_relaxed)))
    {
        length = columnSamplesFor (sampleRate);
        columnLength.store (length, std::memory_order_relaxed);
        rate.store (sampleRate, std::memory_order_relaxed);
        ring.restart();
        keys.restart();
        restarts.fetch_add (1, std::memory_order_release);
    }

    channelCount.store (std::clamp (numChannels, 1, 2), std::memory_order_relaxed);
    fill = 0;
}

namespace
{
    /** Every sample to the lane its place in the column gives it, four at a time where they line up. */
    template <typename Sample, typename One, typename Four>
    void inFours (const Sample* x, int count, int position, One&& one, Four&& four)
    {
        auto i = 0;
        for (; i < count && (position + i) % 4 != 0; ++i)
            one ((size_t) ((position + i) % 4), (float) x[i]);
        const auto whole = (count - i) / 4;
        four (x + i, whole);
        for (i += 4 * whole; i < count; ++i)
            one ((size_t) ((position + i) % 4), (float) x[i]);
    }
}

template <typename Sample>
void DisplayFeed::Level::add (const Sample* x, int count, int position) noexcept
{
    inFours (x, count, position,
             [this] (size_t lane, float v)
             {
                 peaks[lane] = std::max (peaks[lane], std::abs (v));
                 sums[lane] += v * v;
             },
             [this] (const Sample* v, int fours)
             {
                 auto [p0, p1, p2, p3] = peaks;
                 auto [s0, s1, s2, s3] = sums;
                 for (int k = 0; k < fours; ++k, v += 4)
                 {
                     const auto a = (float) v[0], b = (float) v[1], c = (float) v[2], d = (float) v[3];
                     p0 = std::max (p0, std::abs (a));
                     p1 = std::max (p1, std::abs (b));
                     p2 = std::max (p2, std::abs (c));
                     p3 = std::max (p3, std::abs (d));
                     s0 += a * a;
                     s1 += b * b;
                     s2 += c * c;
                     s3 += d * d;
                 }
                 peaks = { p0, p1, p2, p3 };
                 sums = { s0, s1, s2, s3 };
             });
}

float DisplayFeed::Level::peak() const noexcept
{
    return std::max (std::max (peaks[0], peaks[1]), std::max (peaks[2], peaks[3]));
}

float DisplayFeed::Level::power (int length) const noexcept
{
    return ((sums[0] + sums[1]) + (sums[2] + sums[3])) / (float) length;
}

void DisplayFeed::write (const float* const* input, const float* const* output, int numChannels,
                         const double* const* key, const double* const* reductions, int detectorChannels, int n) noexcept
{
    for (int start = 0; start < n;)
    {
        if (fill == 0)
        {
            inLevel = outLevel = keyLevel = {};
            most = least = 0.0;
        }

        const auto take = std::min (n - start, length - fill);
        for (size_t c = 0; c < (size_t) numChannels; ++c)
        {
            inLevel[c].add (input[c] + start, take, fill);
            outLevel[c].add (output[c] + start, take, fill);
        }

        for (size_t c = 0; c < (size_t) detectorChannels; ++c)
        {
            keyLevel[c].add (key[c] + start, take, fill);
            const auto range = juce::FloatVectorOperations::findMinAndMax (reductions[c] + start, take);
            most = std::max (most, range.getEnd());
            least = std::min (least, range.getStart());
        }

        fill += take;
        start += take;
        if (fill < length)
            continue;

        DisplayColumn column;
        for (size_t c = 0; c < 2; ++c)
        {
            const auto from = numChannels == 1 ? (size_t) 0 : c;
            column.inPeak[c] = inLevel[from].peak();
            column.inPower[c] = inLevel[from].power (length);
            column.outPeak[c] = outLevel[from].peak();
            column.outPower[c] = outLevel[from].power (length);
        }
        column.keyPeak = std::max (keyLevel[0].peak(), keyLevel[1].peak());
        column.keyPower = std::max (keyLevel[0].power (length), keyLevel[1].power (length));
        column.reductionDb = (float) most;
        column.liftDb = (float) -least;
        ring.push (column);
        fill = 0;
    }
}

void DisplayFeed::writeKey (const double* const* key, int numChannels, int n) noexcept
{
    const auto* left = key[0];
    const auto* right = key[numChannels - 1];
    for (int i = 0; i < n; ++i)
        keys.push ({ { (float) left[i], (float) right[i] } });
}

} // namespace basalt::dsp
