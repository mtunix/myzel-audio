#include "dsp/chain/EngineDesign.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace galena::dsp::design
{

namespace
{
    constexpr int responseLength = 8192;    // host samples: Minimum's 2× tail falls under −100 dB within it
    constexpr int measureBlock = 256;
    constexpr double tailLimit = 1.0e-5;

    struct Measured
    {
        double resamplerLatency = 0.0;
        std::vector<double> impulse;
        int warmUp = 0;
    };

    using Table = std::array<std::array<Measured, (size_t) numOversamplingFactors>, (size_t) numOversamplingFilters>;

    /** Runs an impulse through an engine without pads, below every knee (2⁻¹⁰, exact in float). */
    Measured measure (OversamplingFilter filter, int index)
    {
        Measured m;
        m.impulse.assign ((size_t) responseLength, 0.0);

        if (index == 0)
        {
            m.impulse[0] = 1.0;
            return m;
        }

        Engine engine (filter, index);
        engine.prepare (measureBlock, false);
        engine.setPlan ({});
        clip::StageScratch scratch;
        scratch.allocate (measureBlock * oversamplingFactor (index));
        m.resamplerLatency = engine.resamplerLatency();

        constexpr float scale = 1.0f / 1024.0f;
        std::vector<float> in ((size_t) measureBlock), out ((size_t) measureBlock), ceiling ((size_t) measureBlock + 2, 1.0f);
        clip::CurveBlend blend;
        blend.to = Mode::hard;
        const float* inputs[] { in.data() };
        float* outputs[] { out.data() };

        for (int start = 0; start < responseLength; start += measureBlock)
        {
            std::fill (in.begin(), in.end(), 0.0f);
            if (start == 0)
                in[0] = scale;
            engine.process (inputs, 1, measureBlock, ceiling.data() + 1, blend, outputs, nullptr, scratch);
            for (int i = 0; i < measureBlock; ++i)
                m.impulse[(size_t) (start + i)] = (double) out[(size_t) i] / (double) scale;
        }

        auto total = 0.0;
        for (const auto h : m.impulse)
            total += std::abs (h);

        auto tail = 0.0;
        m.warmUp = responseLength;
        for (int i = responseLength - 1; i >= 0; --i)
        {
            tail += std::abs (m.impulse[(size_t) i]);
            if (tail > tailLimit * total)
            {
                m.warmUp = i + 1;
                break;
            }
        }
        return m;
    }

    const Table& table()
    {
        static const Table t = []
        {
            Table built;
            for (int f = 0; f < numOversamplingFilters; ++f)
                for (int i = 0; i < numOversamplingFactors; ++i)
                    built[(size_t) f][(size_t) i] = measure (static_cast<OversamplingFilter> (f), i);
            return built;
        }();
        return t;
    }

    const Measured& measured (OversamplingFilter f, int index)
    {
        return table()[(size_t) f][(size_t) std::clamp (index, 0, numOversamplingFactors - 1)];
    }
}

int maxFactorIndex (double sampleRate) noexcept
{
    auto index = 0;
    while (index + 1 < numOversamplingFactors && sampleRate * oversamplingFactor (index + 1) <= maxOversampledRate * (1.0 + 1.0e-9))
        ++index;
    return index;
}

int effectiveFactorIndex (int requested, double sampleRate) noexcept
{
    return std::clamp (requested, 0, maxFactorIndex (sampleRate));
}

double groupDelay (const std::vector<double>& impulse, double frequency, double sampleRate) noexcept
{
    const auto w = 2.0 * std::numbers::pi * frequency / sampleRate;
    std::complex<double> h, nh;
    for (size_t n = 0; n < impulse.size(); ++n)
    {
        // The taps are signed: libc++ returns NaN from std::polar for a negative magnitude.
        const auto e = impulse[n] * std::polar (1.0, -w * (double) n);
        h += e;
        nh += (double) n * e;
    }
    return (nh / h).real();
}

const std::vector<double>& impulseResponse (OversamplingFilter f, int factorIndex)
{
    return measured (f, factorIndex).impulse;
}

double engineDelay (OversamplingFilter f, int factorIndex, double sampleRate)
{
    if (factorIndex <= 0)
        return 0.0;

    const auto& m = measured (f, factorIndex);
    if (f == OversamplingFilter::linear)
        return m.resamplerLatency + clip::curveDelayOversampled (factorIndex) / (double) oversamplingFactor (factorIndex);
    return groupDelay (m.impulse, delayFrequency, sampleRate);
}

int latencySamples (OversamplingFilter f, double sampleRate)
{
    auto longest = 0.0;
    for (int i = 1; i <= maxFactorIndex (sampleRate); ++i)
        longest = std::max (longest, engineDelay (f, i, sampleRate));
    return (int) std::ceil (longest - 1.0e-9);
}

int warmUpSamples (OversamplingFilter f, int factorIndex)
{
    return measured (f, factorIndex).warmUp;
}

EnginePlan planFor (OversamplingFilter f, int factorIndex, double sampleRate)
{
    const auto latency = latencySamples (f, sampleRate);
    EnginePlan p;

    if (factorIndex <= 0)
    {
        p.padHost = latency;
        p.curveDelay = latency;
        return p;
    }

    const auto factor = oversamplingFactor (factorIndex);
    p.delay = engineDelay (f, factorIndex, sampleRate);

    // Linear's (T − D) · M is a whole number (D a multiple of 1/M); Minimum's is rounded (≤ 1/(2M) off).
    const auto pad = (int) std::lround ((latency - p.delay) * factor);
    p.padHost = pad / factor;
    p.padOversampled = pad % factor;

    const auto curveStage = clip::curveDelayOversampled (factorIndex) / (double) factor;
    const auto upPath = (double) pad / factor + (p.delay - curveStage) / 2.0 + curveStage;
    p.curveDelay = (int) std::floor (upPath + 1.0e-9);
    p.curvePhase = std::min (0.0, p.curveDelay - upPath);
    return p;
}

} // namespace galena::dsp::design
