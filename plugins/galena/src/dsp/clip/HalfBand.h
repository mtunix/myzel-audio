#pragma once

#include <array>

// Linear phase's half-band FIRs (NOTES.md, The recommended oversampler, Linear's own stages):
// equiripple (Parks–McClellan) designs at the lengths JUCE's design gives the same specification,
// so the delay is JUCE's to the sample. h = (0, …, 0.5, …) with every other tap zero; only the outer
// taps up to the centre are stored, h[0], h[2], …, h[2P − 2].

namespace galena::dsp::clip
{

/** Stage 1 (host ↔ 2×): 159 taps, transition 0.045, stop band −116.0 dB as float (JUCE's: −109.5). */
inline constexpr std::array<float, 40> halfBandFirst {
    -2.00789304e-06f, 3.76641196e-06f, -7.19821082e-06f, 1.25876486e-05f, -2.06856312e-05f, 3.24340726e-05f,
    -4.89933445e-05f, 7.17701478e-05f, -0.000102445578f, 0.000143002617f, -0.000195752829f, 0.000263362745f,
    -0.00034887917f, 0.000455754809f, -0.000587875198f, 0.000749588246f, -0.000945740088f, 0.00118172041f,
    -0.0014635236f, 0.00179783371f, -0.00219214475f, 0.00265493221f, -0.00319590024f, 0.00382633787f,
    -0.00455963751f, 0.00541205285f, -0.00640382618f, 0.00756088085f, -0.00891743787f, 0.0105201527f,
    -0.0124348979f, 0.0147583596f, -0.0176389273f, 0.0213168953f, -0.0262084827f, 0.0331019089f, -0.0436895005f,
    0.0623767637f, -0.105327569f, 0.318050534f
};

/**
    Stages 2 … 5: 31 taps, transition 0.25, stop band −136.1 dB as float (JUCE's: −87.2 at its stop
    edge, −136.8 above 0.396, where audio folds at stage 2).
*/
inline constexpr std::array<float, 8> halfBandInner {
    -3.48005742e-05f, 0.000318173668f, -0.00156441377f, 0.00545414863f, -0.0151893096f, 0.0368145853f,
    -0.0873450264f, 0.311546564f
};

/**
    One half-band stage, both directions, two channels. Up: n samples in, 2n out, the zero-stuffed
    input filtered at twice its gain. Down: 2n in, n out. Each direction delays by 2P − 1 samples
    of the higher rate. Per-sample state only, so the output does not depend on the block size.
*/
template <const auto& u>
class HalfBand
{
public:
    static constexpr size_t P = u.size();
    static constexpr int taps = 4 * (int) P - 1;

    void reset() noexcept
    {
        for (auto& c : state)
            c = {};
    }

    void up (int channel, const float* in, int n, float* out) noexcept
    {
        auto& s = state[(size_t) channel];
        for (int i = 0; i < n; ++i)
        {
            const auto* x = push (s.up, s.upPos, in[i]);
            out[2 * i] = 2.0f * branch (x);
            out[2 * i + 1] = x[P - 1];  // the centre tap, 2 · 0.5
        }
    }

    void down (int channel, const float* in, int n, float* out) noexcept
    {
        auto& s = state[(size_t) channel];
        for (int i = 0; i < n; ++i)
        {
            const auto* odd = push (s.odd, s.oddPos, in[2 * i + 1]);
            const auto* even = push (s.even, s.evenPos, in[2 * i]);
            out[i] = branch (even) + 0.5f * odd[P];
        }
    }

private:
    static constexpr size_t span = 2 * P;     // the polyphase branch: the newest 2P samples

    // Written twice, so the newest `span` samples are always contiguous from the returned pointer.
    using Ring = std::array<float, 2 * span>;

    struct Channel
    {
        Ring up {}, even {}, odd {};
        size_t upPos = 0, evenPos = 0, oddPos = 0;
    };

    static const float* push (Ring& ring, size_t& pos, float v) noexcept
    {
        pos = pos == 0 ? span - 1 : pos - 1;
        ring[pos] = ring[pos + span] = v;
        return ring.data() + pos;
    }

    float branch (const float* x) const noexcept
    {
        auto acc = 0.0f;
        for (size_t k = 0; k < P; ++k)
            acc += u[k] * (x[k] + x[span - 1 - k]);
        return acc;
    }

    std::array<Channel, 2> state {};
};

} // namespace galena::dsp::clip
