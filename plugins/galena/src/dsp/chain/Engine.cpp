#include "dsp/chain/Engine.h"

#include "dsp/clip/Resampler.h"

#include <algorithm>

namespace galena::dsp
{

Engine::Engine (OversamplingFilter f, int factorIndex) : filterType (f), index (factorIndex) {}

Engine::~Engine() = default;

void Engine::prepare (int maxBlock, bool withDelta)
{
    for (auto& s : stages)
        s.prepare (index);

    if (index > 0)
    {
        resampler = clip::makeResampler (filterType, index, maxBlock);

        if (withDelta)
        {
            // JUCE has no down-only path, but its down path reads only the last up stage's buffer,
            // which stays where initProcessing put it: Delta writes there and runs the down half.
            deltaResampler = clip::makeResampler (filterType, index, maxBlock);
            juce::AudioBuffer<float> silence (2, maxBlock);
            silence.clear();
            const auto top = deltaResampler->processSamplesUp (juce::dsp::AudioBlock<const float> (silence));
            for (size_t c = 0; c < 2; ++c)
                deltaInput[c] = top.getChannelPointer (c);
        }
    }

    prepared = true;
    reset();
}

void Engine::setPlan (const EnginePlan& p)
{
    where = p;
    for (auto& s : stages)
    {
        s.setPad (index > 0 ? p.padOversampled : 0);
        if (index > 0)
            s.setCeilingPhase (p.curvePhase);
    }
    reset();
}

void Engine::reset() noexcept
{
    if (resampler != nullptr)
        resampler->reset();
    if (deltaResampler != nullptr)
        deltaResampler->reset();
    for (auto& s : stages)
        s.reset();
    deltaRunning = false;
}

double Engine::resamplerLatency() const noexcept
{
    return resampler != nullptr ? (double) resampler->getLatencyInSamples() : 0.0;
}

void Engine::process (const float* const* in, int numChannels, int n, const float* ceiling, const clip::CurveBlend& blend,
                      float* const* out, float* const* delta, clip::StageScratch& scratch) noexcept
{
    const auto wantDelta = delta != nullptr && (index == 0 || deltaResampler != nullptr);
    if (wantDelta && ! deltaRunning && deltaResampler != nullptr)
        deltaResampler->reset();
    deltaRunning = wantDelta;

    if (index == 0)
    {
        for (int c = 0; c < numChannels; ++c)
        {
            std::copy (in[c], in[c] + n, out[c]);
            stages[(size_t) c].process (out[c], ceiling, n, blend, wantDelta ? delta[c] : nullptr, scratch);
            if (wantDelta)
                for (int i = 0; i < n; ++i)
                    delta[c][i] -= out[c][i];
        }
        return;
    }

    const auto top = resampler->processSamplesUp (juce::dsp::AudioBlock<const float> (in, (size_t) numChannels, (size_t) n));
    const auto total = n * factor();

    for (int c = 0; c < numChannels; ++c)
    {
        auto* y = top.getChannelPointer ((size_t) c);
        auto* linear = wantDelta ? deltaInput[(size_t) c] : nullptr;
        stages[(size_t) c].process (y, ceiling, n, blend, linear, scratch);
        if (wantDelta)
            for (int i = 0; i < total; ++i)
                linear[i] -= y[i];
    }

    juce::dsp::AudioBlock<float> down (out, (size_t) numChannels, (size_t) n);
    resampler->processSamplesDown (down);

    if (wantDelta)
    {
        juce::dsp::AudioBlock<float> deltaDown (delta, (size_t) numChannels, (size_t) n);
        deltaResampler->processSamplesDown (deltaDown);
    }
}

} // namespace galena::dsp
