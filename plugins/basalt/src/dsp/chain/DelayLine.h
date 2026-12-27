#pragma once

#include <algorithm>
#include <vector>

// Copied from Halite's src/dsp/chain/DelayLine.h (PLAN.md, Shared infrastructure: Halite's sources stay as they are).

namespace basalt::dsp
{

/** A delay of up to its capacity, read for the samples just written. Samples pass as copies, never through arithmetic. */
class DelayLine
{
public:
    /** Allocates. */
    void prepare (int maxDelay, int maxBlock)
    {
        auto size = 1;
        while (size < maxDelay + maxBlock + 1)
            size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        reset();
    }

    void reset (float value = 0.0f) noexcept
    {
        std::fill (buffer.begin(), buffer.end(), value);
        written = 0;
    }

    /** Writes n samples, then reads the same n samples `delay` earlier into out. */
    void process (const float* in, float* out, int n, int delay) noexcept
    {
        const auto start = (int) (written & mask);
        const auto first = std::min (n, mask + 1 - start);
        std::copy_n (in, first, buffer.data() + start);
        std::copy_n (in + first, n - first, buffer.data());
        written += n;
        read (out, n, delay);
    }

    /** The last n samples written, `delay` earlier: another tap after process(). */
    void read (float* out, int n, int delay) const noexcept
    {
        const auto start = (int) ((written - n - delay) & mask);
        const auto first = std::min (n, mask + 1 - start);
        std::copy_n (buffer.data() + start, first, out);
        std::copy_n (buffer.data(), n - first, out + first);
    }

private:
    std::vector<float> buffer;
    long long written = 0;
    int mask = 0;
};

} // namespace basalt::dsp
