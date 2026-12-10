#pragma once

#include "support/ProcessorHelpers.h"

#include "dsp/chain/SafetyClipProbe.h"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace galena::testing
{

/** Keeps what the safety clip saw, per channel (allocates: not for the realtime tests). */
struct ClipRecorder final : dsp::SafetyClipProbe
{
    void safetyClip (int channel, const float* before, const float* after, const float* ceiling, int n) noexcept override
    {
        auto& c = channels[(size_t) channel];
        c.before.insert (c.before.end(), before, before + n);
        c.after.insert (c.after.end(), after, after + n);
        c.ceiling.insert (c.ceiling.end(), ceiling, ceiling + n);
    }

    struct Channel
    {
        std::vector<float> before, after, ceiling;
    };

    std::array<Channel, 2> channels;
};

inline juce::AudioBuffer<float> sine (int channels, int samples, double frequency, double rate, float amplitude, double phase = 0.0)
{
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, amplitude * (float) std::sin (2.0 * std::numbers::pi * frequency * i / rate + phase + 0.3 * ch));
    return b;
}

inline juce::AudioBuffer<float> scaled (const juce::AudioBuffer<float>& in, float gain)
{
    juce::AudioBuffer<float> b (in);
    b.applyGain (gain);
    return b;
}

inline float peakOf (const juce::AudioBuffer<float>& b, int from = 0)
{
    auto peak = 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = from; i < b.getNumSamples(); ++i)
            peak = std::max (peak, std::abs (b.getSample (ch, i)));
    return peak;
}

/** Largest |x[i] − x[i−1]| from `from` on, every channel. */
inline float largestStep (const juce::AudioBuffer<float>& b, int from = 1)
{
    auto largest = 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = std::max (from, 1); i < b.getNumSamples(); ++i)
            largest = std::max (largest, std::abs (b.getSample (ch, i) - b.getSample (ch, i - 1)));
    return largest;
}

inline const char* modeName (int mode)
{
    static const char* names[] { "Hard", "Soft", "Smooth", "Warm" };
    return names[mode];
}

inline const char* filterName (OversamplingFilter f)
{
    return f == OversamplingFilter::linear ? "Linear" : "Minimum";
}

} // namespace galena::testing
