#include "dsp/learn/KeyCapture.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace basalt::dsp
{

bool KeySettings::sameKey (const KeySettings& other) const noexcept
{
    using myzel::dsp::isExactly;
    const auto& a = eq;
    const auto& b = other.eq;
    const auto bell = ! isExactly (a.bellDb, 0.0);
    return stereo == other.stereo && source == other.source
        && a.highPass == b.highPass && (! a.highPass || isExactly (a.highPassHz, b.highPassHz))
        && a.lowPass == b.lowPass && (! a.lowPass || isExactly (a.lowPassHz, b.lowPassHz))
        && isExactly (a.bellDb, b.bellDb) && (! bell || (isExactly (a.bellHz, b.bellHz) && isExactly (a.bellQ, b.bellQ)));
}

void KeyCapture::prepare (double sampleRate) noexcept
{
    const auto before = std::exchange (samplesPerFrame, sampleRate / framesPerSecond);
    if (phase() == Phase::capturing && ! myzel::dsp::isExactly (before, samplesPerFrame))
        begin (channels, settings);
}

void KeyCapture::begin (int detectorChannels, const KeySettings& s) noexcept
{
    channels = std::clamp (detectorChannels, 1, 2);
    settings = s;
    written = inFrame = 0;
    position = 0;
    frameEnd = std::llround (samplesPerFrame);
    peak = sum = {};
    done.store (0, std::memory_order_relaxed);
}

void KeyCapture::closeFrame() noexcept
{
    auto& f = frames[(size_t) written];
    for (size_t c = 0; c < 2; ++c)
    {
        f.peak[c] = (float) peak[c];
        f.meanSquare[c] = (float) (sum[c] / inFrame);
    }
    peak = sum = {};
    inFrame = 0;
    ++written;
    // Rounded from the start each time, so 44.1 samples a frame stay a millisecond over the whole capture.
    frameEnd = std::llround ((written + 1) * samplesPerFrame);
    done.store (written, std::memory_order_relaxed);
}

void KeyCapture::process (const double* const* key, int detectorChannels, const KeySettings& s, int n) noexcept
{
    if (const auto wanted = requests.load (std::memory_order_acquire); wanted != served.load (std::memory_order_relaxed))
    {
        stopRequested.store (false, std::memory_order_relaxed);
        state.store (static_cast<int> (Phase::capturing), std::memory_order_release);
        begin (detectorChannels, s);
        served.store (wanted, std::memory_order_release);
    }

    if (phase() != Phase::capturing)
        return;

    if (detectorChannels != channels || ! s.sameKey (settings))
        begin (detectorChannels, s);

    for (int i = 0; i < n && written < numFrames; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            const auto x = std::abs (key[c][i]);
            peak[(size_t) c] = std::max (peak[(size_t) c], x);
            sum[(size_t) c] += x * x;
        }
        ++inFrame;
        if (++position >= frameEnd)
            closeFrame();
    }

    if (written >= numFrames || stopRequested.load (std::memory_order_acquire))
        state.store (static_cast<int> (Phase::captured), std::memory_order_release);
}

} // namespace basalt::dsp
