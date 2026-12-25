#pragma once

#include "plugin/AnalyserFeed.h"
#include "ui/CurveModel.h"

#include <juce_dsp/juce_dsp.h>

#include <memory>
#include <vector>

namespace viridian::ui
{

enum class AnalyserSpeed
{
    slow = 0,
    medium,
    fast
};

/**
    The spectra behind the curve: a Hann-windowed FFT of the feed's latest samples on the curve's
    own frequency points, with a fast rise and a slower fall. A sine at 0 dBFS reads 0 dB at
    tiltCentreHz; the display leans up by tiltDbPerOctave. Message thread only.
*/
class SpectrumAnalyser
{
public:
    static constexpr float floorDb = -120.0f, tiltDbPerOctave = 4.5f, tiltCentreHz = 1000.0f;

    using Curve = CurveModel::Curve;

    SpectrumAnalyser();

    /** Reads the feed and moves the spectra by dt seconds; with no new samples they fall to the floor. True when one moved. */
    bool update (const AnalyserFeed& feed, double sampleRate, float dt, AnalyserSpeed speed, bool wantPre, bool wantPost);

    const Curve& get (AnalyserFeed::Signal s) const noexcept { return shown[(size_t) s]; }

private:
    void prepare (double sampleRate);
    void transform (const AnalyserFeed& feed, AnalyserFeed::Signal s, Curve& target);

    double rate = 0.0;
    int size = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, scratch, samples;
    std::array<Curve, (size_t) AnalyserFeed::numSignals> shown {}, targets {};
    std::uint64_t lastWritten = 0;
    float idleSeconds = 0.0f;
};

} // namespace viridian::ui
