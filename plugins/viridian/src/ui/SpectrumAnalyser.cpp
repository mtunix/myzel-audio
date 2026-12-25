#include "ui/SpectrumAnalyser.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <cmath>

namespace viridian::ui
{

namespace
{
    constexpr float idleAfterSeconds = 0.25f;   // a stopped transport may leave the last block standing

    struct Ballistics
    {
        float riseSeconds, fallDbPerSecond;
    };

    constexpr std::array<Ballistics, 3> ballistics { { { 0.16f, 12.0f }, { 0.06f, 28.0f }, { 0.02f, 70.0f } } };
}

SpectrumAnalyser::SpectrumAnalyser()
{
    for (auto& c : shown)
        c.fill (floorDb);
    for (auto& c : targets)
        c.fill (floorDb);
}

void SpectrumAnalyser::prepare (double sampleRate)
{
    rate = sampleRate;
    // About 6 Hz between bins at every rate up to 96 kHz.
    const auto order = sampleRate > 50000.0 ? 14 : 13;
    size = 1 << order;
    static_assert ((std::size_t { 1 } << 14) <= AnalyserFeed::capacity);
    fft = std::make_unique<juce::dsp::FFT> (order);
    window.resize ((size_t) size);
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
    samples.resize ((size_t) size);
    scratch.resize ((size_t) size * 2);
}

void SpectrumAnalyser::transform (const AnalyserFeed& feed, AnalyserFeed::Signal s, Curve& target)
{
    feed.readLatest (s, samples.data(), (size_t) size);
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    for (size_t i = 0; i < (size_t) size; ++i)
        scratch[i] = samples[i] * window[i];
    fft->performFrequencyOnlyForwardTransform (scratch.data(), true);

    // The window's mean is 1/2 and a sine splits over two sides: 4 / N brings its peak to 1.
    const auto scale = 4.0f / (float) size;
    const auto binsPerHz = (float) ((double) size / rate);
    const auto lastBin = size / 2 - 1;
    const auto halfStep = std::pow (CurveModel::maxHz / CurveModel::minHz, 0.5f / (float) (CurveModel::numPoints - 1));

    for (int i = 0; i < CurveModel::numPoints; ++i)
    {
        const auto hz = CurveModel::frequencyAt (i);
        const auto low = hz / halfStep * binsPerHz, high = hz * halfStep * binsPerHz;
        auto magnitude = 0.0f;

        if (hz * binsPerHz <= (float) lastBin)
        {
            if (high - low < 1.5f)
            {
                const auto at = hz * binsPerHz;
                const auto b = juce::jlimit (0, lastBin - 1, (int) at);
                const auto t = juce::jlimit (0.0f, 1.0f, at - (float) b);
                magnitude = scratch[(size_t) b] + t * (scratch[(size_t) b + 1] - scratch[(size_t) b]);
            }
            else
            {
                for (int b = juce::jlimit (0, lastBin, juce::roundToInt (low)); b <= juce::jlimit (0, lastBin, juce::roundToInt (high)); ++b)
                    magnitude = std::max (magnitude, scratch[(size_t) b]);
            }
        }

        const auto level = juce::Decibels::gainToDecibels (magnitude * scale, floorDb);
        target[(size_t) i] = level <= floorDb ? floorDb : level + tiltDbPerOctave * std::log2 (hz / tiltCentreHz);
    }
}

bool SpectrumAnalyser::update (const AnalyserFeed& feed, double sampleRate, float dt, AnalyserSpeed speed, bool wantPre, bool wantPost)
{
    if (sampleRate > 0.0 && ! myzel::dsp::isExactly (sampleRate, rate))
        prepare (sampleRate);

    const auto written = feed.written();
    const auto fresh = written != lastWritten;
    lastWritten = written;
    idleSeconds = fresh ? 0.0f : idleSeconds + dt;

    const std::array<bool, 2> wanted { wantPre, wantPost };
    const auto& b = ballistics[(size_t) speed];
    const auto rise = 1.0f - std::exp (-dt / b.riseSeconds);
    auto moved = false;

    for (size_t s = 0; s < wanted.size(); ++s)
    {
        if (! wanted[s] || size == 0 || idleSeconds > idleAfterSeconds)
            targets[s].fill (floorDb);
        else if (fresh)
            transform (feed, static_cast<AnalyserFeed::Signal> (s), targets[s]);

        for (size_t i = 0; i < shown[s].size(); ++i)
        {
            const auto target = targets[s][i];
            auto& v = shown[s][i];
            const auto before = v;
            if (! wanted[s])
                v = floorDb;
            else if (target > v)
                v += rise * (target - v);
            else
                v = std::max (target, v - b.fallDbPerSecond * dt);
            moved = moved || std::abs (v - before) > 0.02f;
        }
    }
    return moved;
}

} // namespace viridian::ui
