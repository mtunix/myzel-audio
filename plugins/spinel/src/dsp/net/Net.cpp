#include "dsp/net/Net.h"

#include "SpinelNet.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

// Compiled twice, and the loader picks: AVX2 takes half the time.
#if defined (__x86_64__) && defined (__linux__) && defined (__GNUC__) && ! defined (__clang__)
 #define SPINEL_WIDE_VECTORS __attribute__ ((target_clones ("avx2", "default")))
#else
 #define SPINEL_WIDE_VECTORS
#endif

namespace spinel::net
{

using analysis::numBands;

namespace
{
    constexpr int lanes = 8;            // outputs computed side by side; what every compiler turns into vectors
    constexpr int together = 4;         // frames
    constexpr int stretchFrames = 512;  // a take is run in stretches, so its size does not show in the caches

   #if defined (__GNUC__)
    /** Eight floats the compiler keeps in one register or two; left to itself it vectorises along the inputs, and shuffles. */
    typedef float Eight __attribute__ ((vector_size (lanes * sizeof (float))));
   #else
    struct Eight
    {
        float v[lanes];
        friend Eight operator* (Eight a, float b) { for (auto& x : a.v) x *= b; return a; }
        Eight& operator+= (const Eight& b) { for (int l = 0; l < lanes; ++l) v[l] += b.v[l]; return *this; }
    };
   #endif

    /** `lanes` outputs of a matrix for `count` frames x of `in` values each. Products and sums are never fused: the same
        bits on every processor. */
    template <int count>
    SPINEL_WIDE_VECTORS void addProducts (const float* w, const float* x, int in, float* sums)
    {
        Eight local[static_cast<std::size_t> (count)] {};
        for (int i = 0; i < in; ++i)
        {
            Eight row;
            std::memcpy (&row, w + i * lanes, sizeof (row));
            for (int f = 0; f < count; ++f)
                local[f] += row * x[f * in + i];
        }
        std::memcpy (sums, local, sizeof (local));
    }

    /** y = W x + b, for many frames. */
    struct Dense
    {
        int in = 0, out = 0;
        std::vector<float> weights;     // [block of `lanes` outputs][input][lane]
        std::vector<float> bias;

        void run (const float* x, float* y, int frames) const
        {
            const auto blocks = (out + lanes - 1) / lanes;
            for (int t = 0; t < frames; t += together)
            {
                const auto count = std::min (together, frames - t);
                for (int b = 0; b < blocks; ++b)
                {
                    const auto* w = weights.data() + static_cast<std::ptrdiff_t> (b) * in * lanes;
                    float sums[together * lanes] {};
                    if (count == together)
                        addProducts<together> (w, x + t * in, in, sums);
                    else
                        for (int f = 0; f < count; ++f)
                            addProducts<1> (w, x + (t + f) * in, in, sums + f * lanes);
                    for (int f = 0; f < count; ++f)
                        for (int l = 0; l < std::min (lanes, out - b * lanes); ++l)
                            y[(t + f) * out + b * lanes + l] = sums[f * lanes + l] + bias[static_cast<std::size_t> (b * lanes + l)];
                }
            }
        }
    };

    /** Every channel's own filter along time, silence beyond both ends. */
    struct AlongTime
    {
        int channels = 0, taps = 0, spacing = 1;
        std::vector<float> weights;     // [tap][channel]
        std::vector<float> bias;
        int reach() const noexcept { return spacing * (taps / 2); }

        /** Frames `from` … `from + frames` of x, which holds `total`. */
        void run (const float* x, int total, int from, float* y, int frames) const
        {
            for (int t = 0; t < frames; ++t)
            {
                auto* out = y + t * channels;
                std::copy (bias.begin(), bias.end(), out);
                for (int k = 0; k < taps; ++k)
                    if (const auto s = from + t + (k - taps / 2) * spacing; s >= 0 && s < total)
                    {
                        const auto* in = x + static_cast<std::ptrdiff_t> (s) * channels;
                        const auto* w = weights.data() + k * channels;
                        for (int c = 0; c < channels; ++c)
                            out[c] += w[c] * in[c];
                    }
            }
        }
    };

    struct Norm
    {
        std::vector<float> scale, shift;

        void run (float* x, int frames) const
        {
            const auto n = static_cast<int> (scale.size());
            for (int t = 0; t < frames; ++t, x += n)
            {
                float mean = 0.0f, square = 0.0f;
                for (int c = 0; c < n; ++c)
                    mean += x[c];
                mean /= static_cast<float> (n);
                for (int c = 0; c < n; ++c)
                    square += (x[c] - mean) * (x[c] - mean);
                const auto gain = 1.0f / std::sqrt (square / static_cast<float> (n) + 1.0e-5f);
                for (int c = 0; c < n; ++c)
                    x[c] = (x[c] - mean) * gain * scale[static_cast<std::size_t> (c)] + shift[static_cast<std::size_t> (c)];
            }
        }
    };

    struct Block
    {
        AlongTime filter;
        Norm norm;
        Dense wide, back;
    };

    /** Reads the file; every read is checked. */
    struct Reader
    {
        const std::uint8_t* data;
        std::size_t left;
        bool ok = true;

        bool take (void* to, std::size_t bytes)
        {
            ok = ok && left >= bytes;
            if (ok)
            {
                std::memcpy (to, data, bytes);
                data += bytes;
                left -= bytes;
            }
            return ok;
        }
        int number()
        {
            std::uint8_t b[4] {};
            take (b, 4);
            return static_cast<int> (b[0] | b[1] << 8 | b[2] << 16 | (b[3] & 0x7f) << 24);
        }
        std::vector<float> floats (int count)
        {
            std::vector<float> v (ok && static_cast<std::size_t> (count) * 4 <= left ? static_cast<std::size_t> (count) : 0);
            ok = ok && v.size() == static_cast<std::size_t> (count);
            for (auto& x : v)
            {
                const auto bits = static_cast<std::uint32_t> (data[0]) | static_cast<std::uint32_t> (data[1]) << 8 | static_cast<std::uint32_t> (data[2]) << 16 | static_cast<std::uint32_t> (data[3]) << 24;
                std::memcpy (&x, &bits, 4);
                data += 4;
                left -= 4;
            }
            return v;
        }
        /** Rows of whole numbers -127 … 127, each with its own scale in front. */
        std::vector<float> rows (int count, int length)
        {
            const auto scales = floats (count);
            const auto size = static_cast<std::size_t> (count) * static_cast<std::size_t> (length);
            ok = ok && left >= size;
            std::vector<float> v (ok ? size : 0);
            for (std::size_t i = 0; i < v.size(); ++i)
                v[i] = scales[i / static_cast<std::size_t> (length)] * static_cast<float> (static_cast<std::int8_t> (data[i]));
            data += v.size();
            left -= v.size();
            return v;
        }
    };

    Dense dense (Reader& r, int in, int out)
    {
        Dense d { in, out, {}, {} };
        const auto w = r.rows (out, in);
        d.bias = r.floats (out);
        d.weights.assign (static_cast<std::size_t> ((out + lanes - 1) / lanes * lanes) * static_cast<std::size_t> (in), 0.0f);
        if (r.ok)
            for (int o = 0; o < out; ++o)
                for (int i = 0; i < in; ++i)
                    d.weights[static_cast<std::size_t> ((o / lanes * in + i) * lanes + o % lanes)] = w[static_cast<std::size_t> (o * in + i)];
        return d;
    }
}

struct Net::Layers
{
    int channels = 0, inputTaps = 0;
    Dense input;                        // the taps side by side
    std::vector<Block> blocks;
    Norm norm;
    Dense output;
};

Net::Net (const void* data, std::size_t size)
{
    Reader r { static_cast<const std::uint8_t*> (data), size };
    std::array<char, 4> name {};
    r.take (name.data(), name.size());
    if (! r.ok || name != std::array<char, 4> { 'S', 'P', 'N', '1' })
        return;
    auto made = std::make_unique<Layers>();
    const auto bands = r.number();
    made->channels = r.number();
    const auto out = r.number(), taps = r.number(), count = r.number();
    made->inputTaps = r.number();
    const auto sane = [] (int v, int most) { return v > 0 && v <= most; };
    if (! r.ok || bands != numBands || ! sane (made->channels, 1024) || ! sane (out, 256) || ! sane (taps, 63) || ! sane (count, 64) || ! sane (made->inputTaps, 15))
        return;

    const auto c = made->channels;
    made->input = dense (r, numBands * made->inputTaps, c);
    for (int b = 0; b < count && r.ok; ++b)
    {
        auto& block = made->blocks.emplace_back();
        const auto spacing = r.number();
        if (! sane (spacing, 64))
            return;
        block.filter = { c, taps, spacing, {}, {} };
        block.filter.weights = r.floats (taps * c);
        block.filter.bias = r.floats (c);
        block.norm.scale = r.floats (c);
        block.norm.shift = r.floats (c);
        block.wide = dense (r, c, 2 * c);
        block.back = dense (r, 2 * c, c);
    }
    made->norm.scale = r.floats (c);
    made->norm.shift = r.floats (c);
    made->output = dense (r, c, out);
    if (r.ok && r.left == 0)
        layers = std::move (made);
}

Net::~Net() = default;

const Net& Net::shipped()
{
    static const Net net (SpinelNet::spinel_net, static_cast<std::size_t> (SpinelNet::spinel_netSize));
    return net;
}

Vectors Net::run (const std::vector<analysis::Bands>& take) const
{
    Vectors result;
    if (! valid() || take.empty())
        return result;
    const auto& n = *layers;
    const auto total = static_cast<int> (take.size());
    const auto c = n.channels;
    const auto cells = [] (int frames, int width) { return static_cast<std::size_t> (frames) * static_cast<std::size_t> (width); };

    std::vector<float> x (cells (total, c)), y (x.size()), wide (cells (stretchFrames, 2 * c));
    std::vector<float> seen (cells (stretchFrames, n.input.in));
    for (int from = 0; from < total; from += stretchFrames)
    {
        const auto frames = std::min (stretchFrames, total - from);
        for (int t = 0; t < frames; ++t)
            for (int k = 0; k < n.inputTaps; ++k)
            {
                auto* to = seen.data() + cells (t, n.input.in) + k * numBands;
                if (const auto s = from + t + k - n.inputTaps / 2; s >= 0 && s < total)
                    std::copy (take[static_cast<std::size_t> (s)].begin(), take[static_cast<std::size_t> (s)].end(), to);
                else
                    std::fill (to, to + numBands, 0.0f);
            }
        n.input.run (seen.data(), x.data() + cells (from, c), frames);
    }
    std::vector<float> part (cells (stretchFrames, c)), added (part.size());
    for (const auto& b : n.blocks)
    {
        for (int from = 0; from < total; from += stretchFrames)
        {
            const auto frames = std::min (stretchFrames, total - from);
            b.filter.run (x.data(), total, from, part.data(), frames);
            b.norm.run (part.data(), frames);
            b.wide.run (part.data(), wide.data(), frames);
            for (std::size_t i = 0; i < cells (frames, 2 * c); ++i)
                wide[i] = std::max (0.0f, wide[i]);
            b.back.run (wide.data(), added.data(), frames);
            const auto* old = x.data() + cells (from, c);
            auto* next = y.data() + cells (from, c);
            for (std::size_t i = 0; i < cells (frames, c); ++i)
                next[i] = old[i] + added[i];
        }
        x.swap (y);
    }
    n.norm.run (x.data(), total);
    result.size = n.output.out;
    result.values.resize (cells (total, n.output.out));
    n.output.run (x.data(), result.values.data(), total);
    return result;
}

std::vector<analysis::Bands> prepared (const std::vector<analysis::Bands>& take)
{
    auto out = take;
    if (take.empty())
        return out;
    std::vector<float> levels;
    for (const auto& f : take)
    {
        double sum = 0.0;
        for (const auto db : f)
            sum += std::pow (10.0, db / 10.0);
        levels.push_back (static_cast<float> (10.0 * std::log10 (sum / numBands + 1.0e-12)));
    }
    // The 99.5th percentile, between its two neighbours as numpy has it.
    auto sorted = levels;
    std::sort (sorted.begin(), sorted.end());
    const auto place = 0.995 * static_cast<double> (sorted.size() - 1);
    const auto below = static_cast<std::size_t> (place);
    const auto above = std::min (below + 1, sorted.size() - 1);
    const auto top = static_cast<float> (sorted[below] + (place - static_cast<double> (below)) * (sorted[above] - sorted[below]));

    std::array<double, numBands> mean {};
    int count = 0;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        for (auto& db : out[k])
            db = std::max (db, top - 60.0f);
        if (levels[k] <= top - 40.0f)
            continue;
        for (std::size_t b = 0; b < numBands; ++b)
            mean[b] += out[k][b];
        ++count;
    }
    for (auto& f : out)
        for (std::size_t b = 0; b < numBands; ++b)
            f[b] = (f[b] - static_cast<float> (mean[b] / std::max (1, count))) / 12.0f;
    return out;
}

} // namespace spinel::net
