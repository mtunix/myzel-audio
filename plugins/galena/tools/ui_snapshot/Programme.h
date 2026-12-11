#pragma once

#include "plugin/PluginProcessor.h"

#include <cmath>

/**
    A synthetic mix bus for the snapshot tool, played through the real processor so the scope feed holds real
    data: a two-bar groove at 120 bpm of kick, snare and hats over a bass line, its drums peaking about +3 … +6 dBFS
    so the defaults (Ceiling 0 dB, Soft) clip them. `level` scales it all (0.18: peaks about −9 dBFS, under Soft's knee at a 0 dB Ceiling).
    Deterministic: the same audio on every run; play() continues where it stopped.
*/
class Programme final
{
public:
    explicit Programme (double sampleRate = 48000.0) : rate (sampleRate) {}

    void setLevel (float l) { level = l; }

    /** A steady sine at `hz` in place of the groove (0: the groove again), both channels, its peak at the level. */
    void setTone (double hz) { tone = hz; }

    void prepare (galena::GalenaProcessor& p, int blockSize = 512, int channels = 2)
    {
        block = blockSize;
        if (channels == 1)
        {
            juce::AudioProcessor::BusesLayout mono;
            mono.inputBuses.add (juce::AudioChannelSet::mono());
            mono.outputBuses.add (juce::AudioChannelSet::mono());
            p.setBusesLayout (mono);
        }
        p.setPlayConfigDetails (channels, channels, rate, block);
        p.prepareToPlay (rate, block);
        buffer.setSize (channels, block);
    }

    /** Plays whole blocks until `seconds` more have gone through. */
    void play (galena::GalenaProcessor& p, double seconds)
    {
        juce::MidiBuffer midi;
        target += seconds * rate;
        while ((double) played < target)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto [l, r] = next();
                buffer.setSample (0, i, l);
                if (buffer.getNumChannels() > 1)
                    buffer.setSample (1, i, r);
            }
            p.processBlock (buffer, midi);
            played += block;
        }
    }

private:
    std::pair<float, float> next()
    {
        const auto t = (double) sample++ / rate;
        if (tone > 0.0)
        {
            const auto v = (float) (level * std::sin (juce::MathConstants<double>::twoPi * tone * t));
            return { v, v };
        }

        const auto beat = 0.5;                              // 120 bpm
        const auto inBar = std::fmod (t, 4.0 * beat);
        const auto inBeat = std::fmod (t, beat);
        const auto inEighth = std::fmod (t, beat * 0.5);
        const auto twoPi = juce::MathConstants<double>::twoPi;

        // Kick on 1 and 3 and the "and" of 4, a falling sine with a click.
        auto kick = 0.0;
        for (const auto at : { 0.0, 2.0 * beat, 3.5 * beat })
        {
            const auto k = inBar - at;
            if (k >= 0.0 && k < 0.45)
            {
                kickPhase += twoPi * (45.0 + 110.0 * std::exp (-k * 28.0)) / rate;
                kick += 1.55 * std::sin (kickPhase) * std::exp (-k * 7.0) * std::min (1.0, k * 2000.0);
            }
        }

        // Snare on 2 and 4: a tone and noise.
        auto snare = 0.0;
        if (const auto s = std::fmod (t + beat, 2.0 * beat); s < 0.25)
            snare = (0.55 * std::sin (twoPi * 190.0 * s) + 0.9 * noise()) * std::exp (-s * 18.0) * std::min (1.0, s * 3000.0);

        // Hats on the eighths, left of centre.
        const auto hat = inEighth < 0.06 ? 0.22 * highNoise() * std::exp (-inEighth * 70.0) : 0.0;

        // The bass: a rounded saw on a two-bar line, a little under the drums.
        static constexpr double notes[] { 41.2, 41.2, 49.0, 36.7, 41.2, 55.0, 49.0, 43.65 };
        const auto note = notes[(int) std::fmod (t / beat, 8.0)];
        bassPhase += note / rate;
        bassPhase -= std::floor (bassPhase);
        const auto saw = 2.0 * bassPhase - 1.0;
        bassLow += (saw - bassLow) * 0.02;
        const auto bass = 0.55 * bassLow * (0.6 + 0.4 * std::exp (-inBeat * 4.0));

        const auto mid = kick + snare + bass;
        return { (float) (level * (mid + hat)), (float) (level * (mid + 0.4 * hat)) };
    }

    double noise() { return random.nextDouble() * 2.0 - 1.0; }

    double highNoise()
    {
        const auto n = noise();
        const auto high = n - previousNoise;
        previousNoise = n;
        return high;
    }

    double rate;
    int block = 512;
    juce::AudioBuffer<float> buffer;
    std::int64_t sample = 0, played = 0;
    double target = 0.0, kickPhase = 0.0, bassPhase = 0.0, bassLow = 0.0, previousNoise = 0.0, tone = 0.0;
    float level = 1.0f;
    juce::Random random { 0x6a1e };
};
