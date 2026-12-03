#pragma once

#include "dsp/engine/voice/VoiceDsp.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

// Helpers for the voice tests: a voice driven the way the engine drives it (tick on the 16-sample
// grid, then render), test signals, the family's click metric, and a filter's measured response.

namespace agate::voice::testing
{

using Samples = std::vector<float>;

/** The engine's control values for a neutral voice: filters open, ENV 1 at full sustain, no drive. */
inline VoiceControl neutralControl()
{
    VoiceControl c;
    c.cutoffSt = { (float) hzToSemitones (20000.0), (float) hzToSemitones (20000.0) };
    c.envelopes[0] = { 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.15f };
    c.envelopes[1] = { 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.15f };
    c.envelopes[2] = c.envelopes[1];
    return c;
}

/** A voice under test with everything the engine would hand it. */
struct VoiceRig
{
    explicit VoiceRig (double sampleRate = 48000.0) : rate (sampleRate)
    {
        voice.prepare (rate, 512);
        matrix = CompiledMatrix::compile (instrument, groupIds());
        note.velocity = 1.0f;
    }

    std::vector<juce::String> groupIds() const
    {
        std::vector<juce::String> ids;
        for (const auto& g : instrument.groups)
            ids.push_back (g.id);
        return ids;
    }

    void recompile() { matrix = CompiledMatrix::compile (instrument, groupIds()); }

    void start (int inputChannels = 1, int startRamp = 0, std::uint32_t seed = 1)
    {
        VoiceStart s;
        s.settings = &instrument.voice;
        s.velocity = note.velocity;
        s.ampVelocityGain = ampVelocityGain;
        s.seed = seed;
        s.inputChannels = inputChannels;
        s.startRampSamples = startRamp;
        s.control = control;
        voice.start (s);
        ticked = 0;
        tick();
        voice.setGains (gainLeft, gainRight);
    }

    void tick()
    {
        voice.tick (control, { &sources, &note }, *matrix, sums);
        voice.setGains (gainLeft, gainRight);
    }

    /**
        Renders x through the voice in segments that never cross a tick, ticking at every grid point
        (the grid starts at the note-on). A tick due at the end of a run waits for the next run, so a
        control changed between runs lands on that grid point.
    */
    void run (const float* const* input, float* left, float* right, int n, bool replace = true, int segment = 16)
    {
        for (int i = 0; i < n;)
        {
            if (ticked == 16)
            {
                ticked = 0;
                tick();
            }

            const auto m = std::min ({ 16 - ticked, segment, n - i });
            const float* in[2] = { input[0] + i, input[1] + i };
            voice.render (in, left + i, right + i, m, replace);
            i += m;
            ticked += m;
        }
    }

    /** The tick a run left due at its end, now. */
    void flushTick()
    {
        if (ticked == 16)
        {
            ticked = 0;
            tick();
        }
    }

    /** Renders silence up to the next grid point and ticks there: the control values of that tick. */
    void nextTick()
    {
        std::array<float, 16> zero {}, l {}, r {};
        const float* in[2] = { zero.data(), zero.data() };
        run (in, l.data(), r.data(), 16 - ticked);
        flushTick();
    }

    /** A slot as the instrument stores it; recompile() after adding. */
    engine::MatrixSlot& addSlot (engine::ModSource source, engine::ModTarget target, float amount)
    {
        engine::MatrixSlot slot;
        slot.source.source = source;
        slot.target = target;
        slot.amount = amount;
        instrument.matrix.push_back (slot);
        return instrument.matrix.back();
    }

    /** run() from sample offset `from` of a whole signal. */
    void runFrom (const Samples& x, Samples& left, Samples& right, int from, int n, bool replace = true, int segment = 16)
    {
        left.resize (x.size());
        right.resize (x.size());
        const float* in[2] = { x.data() + from, x.data() + from };
        run (in, left.data() + from, right.data() + from, n, replace, segment);
    }

    /** Mono in, left and right out. */
    void runMono (const Samples& x, Samples& left, Samples& right, bool replace = true)
    {
        left.resize (x.size());
        right.resize (x.size());
        const float* in[2] = { x.data(), x.data() };
        run (in, left.data(), right.data(), (int) x.size(), replace);
    }

    double rate;
    engine::Instrument instrument;
    std::shared_ptr<const CompiledMatrix> matrix;
    engine::InstrumentSources sources;
    engine::NoteSources note;
    engine::TargetSums sums;
    VoiceControl control = neutralControl();
    float ampVelocityGain = 1.0f, gainLeft = 1.0f, gainRight = 1.0f;
    SamplerVoice voice;
    int ticked = 0;
};

inline Samples sine (double hz, double amplitude, double rate, int n, double phase = 0.0)
{
    Samples x ((size_t) n);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] = (float) (amplitude * std::sin (2.0 * std::numbers::pi * hz * i / rate + phase));
    return x;
}

inline Samples constant (float v, int n) { return Samples ((size_t) n, v); }

/** Peak of the third difference over the steady state's RMS, dB (../../src/dsp/engine/NOTES.md, Click-free events). */
inline double clickCrestDb (const Samples& x, int from, int to, double rms)
{
    auto peak = 0.0;
    for (int i = std::max (from, 3); i < std::min (to, (int) x.size()); ++i)
    {
        const auto d = (double) x[(size_t) i] - 3.0 * x[(size_t) i - 1] + 3.0 * x[(size_t) i - 2] - (double) x[(size_t) i - 3];
        peak = std::max (peak, std::abs (d));
    }
    return 20.0 * std::log10 (std::max (peak, 1.0e-30) / rms);
}

/** The response at f of an impulse response, by direct summation. */
inline std::complex<double> responseAt (const std::vector<double>& h, double f, double rate)
{
    const auto w = 2.0 * std::numbers::pi * f / rate;
    const auto step = std::polar (1.0, -w);
    std::complex<double> z { 1.0, 0.0 }, sum {};
    for (size_t n = 0; n < h.size(); ++n)
    {
        sum += h[n] * z;
        z *= step;
        if ((n & 1023) == 1023)
            z /= std::abs (z);      // keep the rotation on the unit circle
    }
    return sum;
}

inline double toDb (double gain) { return 20.0 * std::log10 (std::max (gain, 1.0e-300)); }

} // namespace agate::voice::testing
