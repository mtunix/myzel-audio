#include "dsp/clip/Resampler.h"

#include "dsp/clip/HalfBand.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>
#include <vector>

namespace galena::dsp::clip
{

namespace
{
    constexpr int numChannels = 2;

    /** Linear: stage 1, then up to four inner stages; buffers[s] holds stage s + 1's higher rate. */
    class HalfBandCascade final : public Resampler
    {
    public:
        HalfBandCascade (int factorIndex, int maxBlock) : stages (factorIndex)
        {
            for (int s = 0; s < stages; ++s)
                for (auto& b : buffers[(size_t) s])
                    b.assign ((size_t) (maxBlock << (s + 1)), 0.0f);
        }

        void up (const float* const* in, int channels, int n) noexcept override
        {
            for (int c = 0; c < channels; ++c)
            {
                first.up (c, in[c], n, buffer (0, c));
                for (int s = 1; s < stages; ++s)
                    inner[(size_t) s - 1].up (c, buffer (s - 1, c), n << s, buffer (s, c));
            }
        }

        void down (float* const* out, int channels, int n) noexcept override
        {
            for (int c = 0; c < channels; ++c)
            {
                for (int s = stages - 1; s >= 1; --s)
                    inner[(size_t) s - 1].down (c, buffer (s, c), n << s, buffer (s - 1, c));
                first.down (c, buffer (0, c), n, out[c]);
            }
        }

        float* top (int channel) noexcept override { return buffer (stages - 1, channel); }

        double latency() const noexcept override
        {
            auto d = (HalfBand<halfBandFirst>::taps - 1) / 2.0;
            for (int s = 2; s <= stages; ++s)
                d += (HalfBand<halfBandInner>::taps - 1) / std::ldexp (1.0, s);
            return d;
        }

        void reset() noexcept override
        {
            first.reset();
            for (auto& s : inner)
                s.reset();
        }

        int factor() const noexcept override { return oversamplingFactor (stages); }

    private:
        float* buffer (int stage, int channel) noexcept { return buffers[(size_t) stage][(size_t) channel].data(); }

        int stages;
        HalfBand<halfBandFirst> first;
        std::array<HalfBand<halfBandInner>, 4> inner;
        std::array<std::array<std::vector<float>, numChannels>, 5> buffers;
    };

    /** Minimum: JUCE's cascade. Its down path reads only the last up stage's buffer, which stays put. */
    class JuceResampler final : public Resampler
    {
    public:
        JuceResampler (int factorIndex, int maxBlock) : os ((size_t) numChannels)
        {
            os.clearOversamplingStages();
            for (int stage = 1; stage <= factorIndex; ++stage)
            {
                const auto width = transitionWidth (OversamplingFilter::minimum, stage);
                os.addOversamplingStage (juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, width, stopBandDb, width, stopBandDb);
            }
            os.setUsingIntegerLatency (false);
            os.initProcessing ((size_t) maxBlock);

            juce::AudioBuffer<float> silence (numChannels, maxBlock);
            silence.clear();
            const auto block = os.processSamplesUp (juce::dsp::AudioBlock<const float> (silence));
            for (size_t c = 0; c < (size_t) numChannels; ++c)
                buffers[c] = block.getChannelPointer (c);
            os.reset();
        }

        void up (const float* const* in, int channels, int n) noexcept override
        {
            os.processSamplesUp (juce::dsp::AudioBlock<const float> (in, (size_t) channels, (size_t) n));
        }

        void down (float* const* out, int channels, int n) noexcept override
        {
            juce::dsp::AudioBlock<float> block (out, (size_t) channels, (size_t) n);
            os.processSamplesDown (block);
        }

        float* top (int channel) noexcept override { return buffers[(size_t) channel]; }
        double latency() const noexcept override { return (double) os.getLatencyInSamples(); }
        void reset() noexcept override { os.reset(); }
        int factor() const noexcept override { return (int) os.getOversamplingFactor(); }

    private:
        juce::dsp::Oversampling<float> os;
        std::array<float*, numChannels> buffers {};
    };
}

float transitionWidth (OversamplingFilter filter, int stage) noexcept
{
    if (stage <= 1)
        return 0.045f;
    // An inner stage need only pass what stage 1 passes (0.4535 fs). Linear's taps were designed at 0.25,
    // which fixes their length and so the latency (Settled 18, 121).
    if (filter == OversamplingFilter::linear)
        return 0.25f;
    return (float) (0.9 * (0.5 - 0.4535 / std::ldexp (1.0, stage - 1)));
}

std::unique_ptr<Resampler> makeResampler (OversamplingFilter filter, int factorIndex, int maxBlock)
{
    if (filter == OversamplingFilter::linear)
        return std::make_unique<HalfBandCascade> (factorIndex, maxBlock);
    return std::make_unique<JuceResampler> (factorIndex, maxBlock);
}

} // namespace galena::dsp::clip
