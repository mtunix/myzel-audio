#include "dsp/clip/Resampler.h"

#include <cmath>

namespace galena::dsp::clip
{

float transitionWidth (OversamplingFilter filter, int stage) noexcept
{
    if (stage <= 1)
        return 0.045f;
    // An inner stage need only pass what stage 1 passes (0.4535 fs); FIR designs break above 0.25.
    if (filter == OversamplingFilter::linear)
        return 0.25f;
    return (float) (0.9 * (0.5 - 0.4535 / std::ldexp (1.0, stage - 1)));
}

std::unique_ptr<juce::dsp::Oversampling<float>> makeResampler (OversamplingFilter filter, int factorIndex, int maxBlock)
{
    using Os = juce::dsp::Oversampling<float>;
    const auto type = filter == OversamplingFilter::linear ? Os::filterHalfBandFIREquiripple : Os::filterHalfBandPolyphaseIIR;

    auto os = std::make_unique<Os> ((size_t) 2);
    os->clearOversamplingStages();
    for (int stage = 1; stage <= factorIndex; ++stage)
    {
        const auto width = transitionWidth (filter, stage);
        os->addOversamplingStage (type, width, stopBandDb, width, stopBandDb);
    }
    os->setUsingIntegerLatency (false);
    os->initProcessing ((size_t) maxBlock);
    return os;
}

} // namespace galena::dsp::clip
