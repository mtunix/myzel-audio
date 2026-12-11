#include "dsp/chain/Engine.h"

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
            deltaResampler = clip::makeResampler (filterType, index, maxBlock);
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
    return resampler != nullptr ? resampler->latency() : 0.0;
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

    resampler->up (in, numChannels, n);
    const auto total = n * factor();

    for (int c = 0; c < numChannels; ++c)
    {
        auto* y = resampler->top (c);
        auto* linear = wantDelta ? deltaResampler->top (c) : nullptr;
        stages[(size_t) c].process (y, ceiling, n, blend, linear, scratch);
        if (wantDelta)
            for (int i = 0; i < total; ++i)
                linear[i] -= y[i];
    }

    resampler->down (out, numChannels, n);
    if (wantDelta)
        deltaResampler->down (delta, numChannels, n);
}

} // namespace galena::dsp
