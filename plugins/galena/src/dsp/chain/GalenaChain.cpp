#include "dsp/chain/GalenaChain.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>

namespace galena::dsp
{

using myzel::dsp::isExactly;

int GalenaChain::latencySamples (OversamplingFilter, double) noexcept
{
    return 0;
}

float GalenaChain::gainFor (float db) noexcept
{
    return isExactly (db, 0.0) ? 1.0f : std::pow (10.0f, db / 20.0f);
}

void GalenaChain::prepare (double rate, int /*maximumBlockSize*/, int /*numChannels*/)
{
    bypassFade.setLength (std::max (1, (int) std::lround (bypassSeconds * rate)));
    outputGain.setTime (outputPoleMs, rate);
    reset();
}

void GalenaChain::reset() noexcept
{
    primed = false;
}

void GalenaChain::process (float* const* channels, int numChannels, int numSamples, const ChainSettings& s) noexcept
{
    // The first block after prepare or reset takes its settings at once; later changes glide.
    if (! primed)
    {
        bypassFade.jumpTo (s.bypass);
        outputGain.jumpTo (gainFor (s.outputDb));
        primed = true;
    }

    outputGain.setTarget (gainFor (s.outputDb));
    bypassFade.moveTo (s.bypass);

    if (bypassFade.atOne())
    {
        // The input passes untouched; Output still glides, so un-bypassing lands where it should.
        for (int i = 0; i < numSamples && outputGain.moving(); ++i)
            outputGain.next();
        return;
    }

    if (bypassFade.atZero())
    {
        if (outputGain.moving())
        {
            for (int i = 0; i < numSamples; ++i)
                if (const auto g = outputGain.next(); ! isExactly (g, 1.0))
                    for (int c = 0; c < numChannels; ++c)
                        channels[c][i] *= g;
        }
        else if (const auto g = outputGain.current(); ! isExactly (g, 1.0))
        {
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (channels[c], g, numSamples);
        }
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = outputGain.next();
        const auto b = bypassFade.next();

        for (int c = 0; c < numChannels; ++c)
        {
            const auto x = channels[c][i];
            const auto wet = isExactly (g, 1.0) ? x : x * g;
            channels[c][i] = b >= 1.0f ? x : (b <= 0.0f ? wet : wet + b * (x - wet));
        }
    }
}

} // namespace galena::dsp
