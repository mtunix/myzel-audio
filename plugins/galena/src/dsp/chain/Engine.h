#pragma once

#include "dsp/Modes.h"
#include "dsp/clip/CurveStage.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>

namespace galena::dsp
{

/**
    Where an engine sits on the chain's timeline (NOTES.md, Latency, Ceiling automation): its pad,
    whole host samples taken from the input's history plus whole oversampled samples in front of the
    pre-filter, makes it the same delay T as every other engine; its curve reads the Ceiling delayed
    by the up-path's share of that delay, `curveDelay` host samples less `curvePhase` (in (−1, 0]).
*/
struct EnginePlan
{
    int padHost = 0;
    int padOversampled = 0;
    int curveDelay = 0;
    double curvePhase = 0.0;
    double delay = 0.0;     // D(M) without the pad: resampler and curve stage, host samples
};

/**
    Everything that runs at one oversampling factor with one filter (PLAN.md, Signal flow): the up
    path, a curve stage per channel, the down path, and Delta's own decimator, which the Delta path
    drives down-only by writing L − y where the up path would leave its output. Off has no
    resampler: the bare curve on the host-rate input. Pre-allocated, two channels.
*/
class Engine
{
public:
    Engine (OversamplingFilter, int factorIndex);
    ~Engine();

    /** Allocates everything for blocks of up to maxBlock host samples. Not real-time safe. */
    void prepare (int maxBlock, bool withDelta = true);

    /** Not real-time safe (clears the state). */
    void setPlan (const EnginePlan&);
    const EnginePlan& plan() const noexcept { return where; }

    /** Clears every state, Delta's decimator included (it restarts with the next process() asking for it). */
    void reset() noexcept;

    /**
        n ≤ maxBlock host samples. `in`: the input delayed by plan().padHost; `ceiling`: c per host
        sample delayed by plan().curveDelay, from one sample before the block to one after. `out` receives the down-sampled curve output. `delta`, if
        not null, receives down (L − y) (NOTES.md, Delta); null stops Delta's decimator.
    */
    void process (const float* const* in, int numChannels, int n, const float* ceiling, const clip::CurveBlend&,
                  float* const* out, float* const* delta, clip::StageScratch&) noexcept;

    OversamplingFilter filter() const noexcept { return filterType; }
    int factorIndex() const noexcept { return index; }
    int factor() const noexcept { return oversamplingFactor (index); }
    bool isPrepared() const noexcept { return prepared; }

    /** The resampler's own latency, host samples, as JUCE reports it (0 at Off). */
    double resamplerLatency() const noexcept;

private:
    OversamplingFilter filterType;
    int index;
    bool prepared = false, deltaRunning = false;
    EnginePlan where;

    std::unique_ptr<juce::dsp::Oversampling<float>> resampler, deltaResampler;
    std::array<float*, 2> deltaInput {};        // the last up stage's buffer of Delta's resampler
    std::array<clip::CurveStage, 2> stages;
};

} // namespace galena::dsp
