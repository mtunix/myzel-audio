// The chain end to end through the processor (PLAN.md, Signal flow, Latency, Gates;
// src/dsp/clip/NOTES.md): idle identity, the Ceiling, Auto Gain, Delta, switches, block sizes.

#include "support/ChainHelpers.h"

#include "dsp/chain/EngineDesign.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <random>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;
using Set = juce::AudioChannelSet;

namespace
{
    constexpr OversamplingFilter bothFilters[] { OversamplingFilter::linear, OversamplingFilter::minimum };

    std::vector<int> variableBlocks()
    {
        std::mt19937 rng (4096u);
        std::uniform_int_distribution<int> size (1, 4096);
        std::vector<int> sizes { 1, 4096, 2, 4095, 257, 255 };
        for (int i = 0; i < 40; ++i)
            sizes.push_back (size (rng));
        return sizes;
    }

    struct Setup
    {
        int mode = 0;
        int factor = 2;
        OversamplingFilter filter = OversamplingFilter::linear;
        float ceilingDb = 0.0f;
        bool autoGain = true;
        bool delta = false;
        float inputDb = 0.0f;
    };

    void apply (GalenaProcessor& p, const Setup& s)
    {
        setParam (p, params::mode, (float) s.mode);
        setParam (p, params::input, s.inputDb);
        setParam (p, params::ceiling, s.ceilingDb);
        setParam (p, params::autoGain, s.autoGain ? 1.0f : 0.0f);
        setParam (p, params::delta, s.delta ? 1.0f : 0.0f);
        p.getOversampling().setLive (s.factor);
        p.getOversampling().setFilter (s.filter);
    }

    /** NOTES.md, Overshoot after down-sampling: the pre-clip peak's bound, dB re Ceiling, at 48 kHz. */
    double preClipBoundDb (int mode, int factor, OversamplingFilter filter)
    {
        const double linear[] { 0.0, 5.75, 6.62, 6.81, 6.86, 6.87 }, minimum[] { 0.0, 11.74, 11.92, 11.94, 11.95, 11.95 };
        const double warmLinear[] { 6.02, 9.33, 9.90, 10.03, 10.06, 10.07 }, warmMinimum[] { 6.02, 13.63, 13.75, 13.77, 13.77, 13.77 };
        const auto f = (size_t) factor;
        if (mode == 3)
            return filter == OversamplingFilter::linear ? warmLinear[f] : warmMinimum[f];
        return filter == OversamplingFilter::linear ? linear[f] : minimum[f];
    }
}

TEST_CASE ("Chain: Off below the knee is the input delayed by T, bit for bit", "[chain][identity]")
{
    // PLAN.md, The lane, applied: Hard, Soft and Smooth at Off, nothing over the knee. Every layout,
    // rate, filter and block size; denormals and signed zeros pass untouched.
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto variable = variableBlocks();

    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const auto filter : bothFilters)
                for (int mode = 0; mode < 3; ++mode)
                    for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 333 }, { 4096 }, variable })
                    {
                        INFO (main.getDescription() << ", " << rate << " Hz, " << filterName (filter) << ", " << modeName (mode)
                                                    << ", first block " << sizes.front());
                        GalenaProcessor p;
                        REQUIRE (p.setBusesLayout (layout (main, main)));
                        apply (p, { mode, 0, filter });
                        p.prepareToPlay (rate, 4096);
                        const auto t = p.getLatencySamples();
                        REQUIRE (t == dsp::GalenaChain::latencySamples (filter, rate));

                        // Smooth's knee starts at a quarter of the Ceiling.
                        auto in = scaled (noise (main.size(), 12000, 7u), 0.24f);
                        const float specials[] { std::numeric_limits<float>::denorm_min(), -0.0f, 0.0f, 1.0e-40f, -1.0e-39f, 0.25f, -0.25f };
                        for (int ch = 0; ch < main.size(); ++ch)
                            for (int i = 0; i < 700; i += 7)
                                in.setSample (ch, 3000 + i, specials[(size_t) (i / 7) % std::size (specials)]);

                        const auto out = run (p, in, sizes);
                        auto firstDifference = -1;
                        for (int ch = 0; ch < main.size(); ++ch)
                            for (int i = 0; i < in.getNumSamples() && firstDifference < 0; ++i)
                            {
                                const auto expected = i < t ? 0.0f : in.getSample (ch, i - t);
                                if (std::memcmp (&expected, out.getReadPointer (ch, i), sizeof (float)) != 0)
                                {
                                    firstDifference = i;
                                    UNSCOPED_INFO ("sample " << i << ": " << out.getSample (ch, i) << " for " << expected);
                                }
                            }
                        CHECK (firstDifference < 0);
                    }
}

TEST_CASE ("Chain: oversampled, below the knee, Linear is the input delayed by T within the passband", "[chain][identity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (int factor = 1; factor <= dsp::design::maxFactorIndex (rate); ++factor)
        {
            INFO (rate << " Hz, factor index " << factor);
            GalenaProcessor p;
            apply (p, { 0, factor, OversamplingFilter::linear });
            p.prepareToPlay (rate, 512);
            const auto t = p.getLatencySamples();

            // Tones under 20 kHz, 0.2 in all: Hard's knee is the Ceiling, the pre-filter lifts at most 2.4 dB.
            juce::AudioBuffer<float> in (2, 24000);
            in.clear();
            for (const auto f : { 97.0, 1003.0, 7001.0, 15013.0, 19001.0 })
            {
                const auto tone = sine (2, in.getNumSamples(), f, rate, 0.04f);
                for (int ch = 0; ch < 2; ++ch)
                    in.addFrom (ch, 0, tone, ch, 0, in.getNumSamples());
            }

            const auto out = run (p, in, { 512 });
            auto worst = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 4000; i < in.getNumSamples(); ++i)
                    worst = std::max (worst, std::abs (out.getSample (ch, i) - in.getSample (ch, i - t)));
            INFO ("largest difference " << worst);
            CHECK (worst < 1.0e-4f);
        }
}

TEST_CASE ("Chain: the Ceiling holds before Auto Gain and Output, every mode, factor and filter", "[chain][ceiling]")
{
    // PLAN.md, Gates, Ceiling: compared with the float c the safety clip used, zero exceptions; hot
    // sines, noise and a Ceiling swept across its range; the pre-clip peak under NOTES's bound.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;

    for (const auto filter : bothFilters)
        for (int factor = 0; factor < numOversamplingFactors; ++factor)
            for (int mode = 0; mode < numModes; ++mode)
            {
                INFO (filterName (filter) << ", factor index " << factor << ", " << modeName (mode));
                GalenaProcessor p;
                apply (p, { mode, factor, filter, -6.0f });
                p.prepareToPlay (rate, 512);
                ClipRecorder probe;
                p.getChain().setSafetyClipProbe (&probe);

                juce::AudioBuffer<float> in (2, 0);
                std::vector<juce::AudioBuffer<float>> parts;
                for (const auto overDb : { 6.0f, 12.0f, 24.0f })
                {
                    const auto amplitude = 0.5f * juce::Decibels::decibelsToGain (overDb);
                    for (const auto f : { 61.0, 997.0, 9001.0, 15001.0 })
                        parts.push_back (sine (2, 3000, f, rate, amplitude));
                    parts.push_back (scaled (noise (2, 3000, (unsigned) overDb), amplitude));
                }

                for (const auto& part : parts)
                    run (p, part, { 512 });

                // The Ceiling swept 0 → −24 → 0 dB in steps, under hot noise.
                const auto hot = scaled (noise (2, 512, 99u), 4.0f);
                for (int k = 0; k <= 48; ++k)
                {
                    setParam (p, params::ceiling, -24.0f * (float) (k <= 24 ? k : 48 - k) / 24.0f);
                    run (p, hot, { 512 });
                }

                const auto bound = juce::Decibels::decibelsToGain (preClipBoundDb (mode, factor, filter));
                auto exceptions = 0;
                auto worstPre = 0.0;
                for (const auto& ch : probe.channels)
                {
                    REQUIRE (ch.after.size() == ch.before.size());
                    for (size_t i = 0; i < ch.after.size(); ++i)
                    {
                        exceptions += std::abs (ch.after[i]) > ch.ceiling[i] ? 1 : 0;
                        worstPre = std::max (worstPre, (double) std::abs (ch.before[i]) / ch.ceiling[i]);
                    }
                }
                INFO ("pre-clip peak " << juce::Decibels::gainToDecibels (worstPre) << " dB re Ceiling");
                CHECK (exceptions == 0);
                CHECK (worstPre <= bound * 1.0001);
                p.getChain().setSafetyClipProbe (nullptr);
            }
}

TEST_CASE ("Chain: Auto Gain is exactly -Ceiling dB and keeps the peak under automation", "[chain][ceiling]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;

    SECTION ("Off, Hard, a 0 dBFS sine: the output peaks at 1, the gain exactly 1/c")
    {
        GalenaProcessor p;
        apply (p, { 0, 0, OversamplingFilter::linear, -6.0f });
        p.prepareToPlay (rate, 512);
        const auto out = run (p, sine (2, 9600, 101.0, rate, 1.0f), { 512 });
        const auto c = dsp::GalenaChain::ceilingFor (plainValue (p, params::ceiling));
        CHECK_THAT (20.0 * std::log10 (1.0 / c), WithinAbs (6.0, 1.0e-5));
        CHECK (juce::exactlyEqual (peakOf (out, 2000), c * (1.0f / c)));
    }

    for (const auto filter : bothFilters)
        for (int factor = 0; factor < numOversamplingFactors; ++factor)
        {
            INFO (filterName (filter) << ", factor index " << factor);
            GalenaProcessor p;
            apply (p, { 0, factor, filter });
            p.prepareToPlay (rate, 256);
            const auto in = sine (2, 256, 997.0, rate, 1.0f);
            auto worst = 0.0f;
            for (int k = 0; k < 400; ++k)
            {
                setParam (p, params::ceiling, (k / 40) % 2 == 0 ? -24.0f : 0.0f);
                worst = std::max (worst, peakOf (run (p, in, { 256 })));
            }
            // The gain and the clip read the same delayed Ceiling: no overshoot of the 0 dB reference.
            CHECK (worst <= 1.0f + 1.0e-6f);
        }
}

TEST_CASE ("Chain: a Ceiling moving up never passes the user's Ceiling", "[chain][ceiling]")
{
    // The c the clip uses is bounded by the Ceilings asked for, not only by itself: JUCE's float
    // multiplicative ramp drifts past its target before it lands, by up to 2·10⁻⁴ relative at 192 kHz.
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        INFO (rate << " Hz");
        GalenaProcessor p;
        apply (p, { 0, 0, OversamplingFilter::linear, 0.0f, false });
        p.prepareToPlay (rate, 512);
        ClipRecorder probe;
        p.getChain().setSafetyClipProbe (&probe);

        juce::AudioBuffer<float> hot (2, 512);
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::fill (hot.getWritePointer (ch), ch == 0 ? 2.0f : -2.0f, 512);

        const auto settle = (int) std::ceil (0.03 * rate / 512.0) + 1;
        auto worstOut = 0.0f;
        for (int step = 1; step <= 240; step += 7)
        {
            setParam (p, params::ceiling, -0.1f * (float) step);
            for (int k = 0; k < settle; ++k)
                run (p, hot, { 512 });
            setParam (p, params::ceiling, 0.0f);
            for (int k = 0; k < settle; ++k)
                worstOut = std::max (worstOut, peakOf (run (p, hot, { 512 })));
        }

        auto worstCeiling = 0.0f;
        for (const auto& ch : probe.channels)
            for (const auto c : ch.ceiling)
                worstCeiling = std::max (worstCeiling, c);
        INFO ("largest c " << (double) worstCeiling << ", largest output " << (double) worstOut);
        CHECK (worstCeiling <= 1.0f);
        CHECK (worstOut <= 1.0f);
        p.getChain().setSafetyClipProbe (nullptr);
    }
}

TEST_CASE ("Chain: Delta plus the output is the linear part, within -100 dB", "[chain][delta]")
{
    // PLAN.md, Gates, Delta: from reset, both at the same gain; the reference is the chain's own
    // linear response (the input 2⁻¹⁰ as loud, below every knee, scaled back: exact in float).
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = scaled (noise (2, 16384, 5u), 2.0f);

    for (const auto filter : bothFilters)
        for (int factor = 0; factor < numOversamplingFactors; ++factor)
            for (int mode = 0; mode < numModes; ++mode)
            {
                INFO (filterName (filter) << ", factor index " << factor << ", " << modeName (mode));
                const auto render = [&] (bool delta, const juce::AudioBuffer<float>& signal)
                {
                    GalenaProcessor p;
                    apply (p, { mode, factor, filter, -6.0f, false, delta });
                    setParam (p, params::output, -3.0f);
                    p.prepareToPlay (rate, 512);
                    return run (p, signal, { 512 });
                };

                const auto clipped = render (false, in), removed = render (true, in);
                const auto reference = scaled (render (false, scaled (in, 1.0f / 1024.0f)), 1024.0f);

                auto worst = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < in.getNumSamples(); ++i)
                        worst = std::max (worst, std::abs (clipped.getSample (ch, i) + removed.getSample (ch, i) - reference.getSample (ch, i)));
                const auto db = juce::Decibels::gainToDecibels (worst / peakOf (reference), -400.0f);
                INFO ("Output + Delta − L: " << db << " dB");
                CHECK (db < -100.0f);
                CHECK (peakOf (removed, 2000) > 0.01f);
            }
}

TEST_CASE ("Chain: Delta is exactly 0 with nothing over the knee", "[chain][delta]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto filter : bothFilters)
        for (int factor = 0; factor < numOversamplingFactors; ++factor)
            for (int mode = 0; mode < numModes; ++mode)
            {
                INFO (filterName (filter) << ", factor index " << factor << ", " << modeName (mode));
                GalenaProcessor p;
                apply (p, { mode, factor, filter, 0.0f, true, true });
                p.prepareToPlay (48000.0, 512);
                const auto out = run (p, scaled (noise (2, 8192, 3u), 0.05f), { 512 });
                CHECK (juce::exactlyEqual (peakOf (out), 0.0f));
            }
}

TEST_CASE ("Chain: factor and Live/Render switches cross between engines that agree", "[chain][switch]")
{
    // Every engine is the same delay T: below the knee a switch leaves a sine where it was (Linear),
    // while the incoming engine warms up unheard and then crossfades in over 20 ms.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = sine (2, 256 * 190, 997.0, rate, 0.5f);

    for (const auto filter : bothFilters)
    {
        INFO (filterName (filter));
        GalenaProcessor p;
        apply (p, { 0, 2, filter });
        p.getOversampling().setRender (5);
        p.prepareToPlay (rate, 256);
        const auto t = p.getLatencySamples();

        auto out = in;
        juce::MidiBuffer midi;
        for (int pos = 0, block = 0; pos < in.getNumSamples(); pos += 256, ++block)
        {
            if (block == 20)
                p.getOversampling().setLive (4);
            if (block == 50)
                p.getOversampling().setLive (0);
            if (block == 80)
                p.setNonRealtime (true);
            if (block == 110)
                p.setNonRealtime (false);
            if (block == 140)
                p.getOversampling().setLive (1);
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, 256);
            p.processBlock (view, midi);
            if (block == 30)
                CHECK (p.getChain().status().runningFactor.load() == 4);
            if (block == 90)
                CHECK (p.getChain().status().runningFactor.load() == 5);
        }

        auto worst = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 2000; i < in.getNumSamples(); ++i)
                worst = std::max (worst, std::abs (out.getSample (ch, i) - in.getSample (ch, i - t)));
        INFO ("largest difference from the delayed input " << worst);
        // Minimum's engines differ by up to 0.09 samples of delay at low frequencies, about 0.006 at 1 kHz.
        CHECK (worst < (filter == OversamplingFilter::linear ? 1.0e-4f : 0.01f));
    }
}

TEST_CASE ("Chain: mode, Filter, Bypass, Delta and Auto Gain switches glide", "[chain][switch]")
{
    // A basic click check (the clicks gate is GalenaMeasure's): a 1 kHz sine, the largest sample step
    // through each switch stays near the steady signal's.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = sine (2, 24000, 1000.0, rate, 1.5f);

    struct Switch
    {
        const char* name;
        std::function<void (GalenaProcessor&)> before, change;
    };

    const std::vector<Switch> switches {
        { "Hard to Warm", [] (auto& p) { setParam (p, params::mode, 0.0f); }, [] (auto& p) { setParam (p, params::mode, 3.0f); } },
        { "Warm to Smooth", [] (auto& p) { setParam (p, params::mode, 3.0f); }, [] (auto& p) { setParam (p, params::mode, 2.0f); } },
        { "Filter", [] (auto&) {}, [] (auto& p) { p.getOversampling().setFilter (OversamplingFilter::minimum); } },
        { "Bypass", [] (auto&) {}, [] (auto& p) { setParam (p, params::bypass, 1.0f); } },
        { "Delta", [] (auto&) {}, [] (auto& p) { setParam (p, params::delta, 1.0f); } },
        { "Auto Gain", [] (auto&) {}, [] (auto& p) { setParam (p, params::autoGain, 0.0f); } },
        { "Ceiling", [] (auto&) {}, [] (auto& p) { setParam (p, params::ceiling, -18.0f); } },
        { "Input", [] (auto&) {}, [] (auto& p) { setParam (p, params::input, 12.0f); } },
        { "Input, Auto Gain off", [] (auto& p) { setParam (p, params::autoGain, 0.0f); }, [] (auto& p) { setParam (p, params::input, -12.0f); } },
    };

    for (const auto& s : switches)
    {
        INFO (s.name);
        GalenaProcessor p;
        setParam (p, params::ceiling, -3.0f);
        s.before (p);
        p.prepareToPlay (rate, 480);
        const auto steady = largestStep (run (p, in, { 480 }), 4000);
        s.change (p);
        const auto during = run (p, in, { 480 });
        const auto after = largestStep (during, 12000);
        INFO ("steady " << steady << ", during " << largestStep (during) << ", after " << after);
        CHECK (largestStep (during) <= std::max (steady, after) * 1.3f);
    }
}

TEST_CASE ("Chain: the same output at every block size while everything moves", "[chain]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto in = scaled (noise (2, 60000, 12u), 1.5f);

    struct Change
    {
        int at;
        std::function<void (GalenaProcessor&)> apply;
    };

    const std::vector<Change> changes {
        { 3000, [] (auto& p) { setParam (p, params::ceiling, -9.5f); } },
        { 6000, [] (auto& p) { setParam (p, params::mode, 3.0f); } },
        { 9000, [] (auto& p) { p.getOversampling().setLive (4); } },
        { 11000, [] (auto& p) { setParam (p, params::input, 8.0f); } },
        { 14000, [] (auto& p) { setParam (p, params::delta, 1.0f); } },
        { 17000, [] (auto& p) { setParam (p, params::output, 4.0f); } },
        { 20000, [] (auto& p) { p.getOversampling().setFilter (OversamplingFilter::minimum); } },
        { 26000, [] (auto& p) { p.setNonRealtime (true); } },
        { 30000, [] (auto& p) { setParam (p, params::autoGain, 0.0f); } },
        { 33000, [] (auto& p) { setParam (p, params::delta, 0.0f); } },
        { 36000, [] (auto& p) { setParam (p, params::bypass, 1.0f); setParam (p, params::input, -5.5f); } },
        { 40000, [] (auto& p) { setParam (p, params::mode, 0.0f); setParam (p, params::ceiling, -20.0f); } },
        { 43000, [] (auto& p) { setParam (p, params::bypass, 0.0f); p.getOversampling().setLive (0); } },
        { 48000, [] (auto& p) { p.setNonRealtime (false); setParam (p, params::ceiling, 0.0f); } },
    };

    const auto render = [&in, &changes] (const std::vector<int>& sizes)
    {
        GalenaProcessor p;
        p.prepareToPlay (48000.0, 4096);
        auto out = in;
        juce::MidiBuffer midi;
        int pos = 0;
        size_t k = 0;
        while (pos < in.getNumSamples())
        {
            auto next = in.getNumSamples();
            for (const auto& c : changes)
            {
                if (c.at == pos)
                    c.apply (p);
                else if (c.at > pos)
                    next = std::min (next, c.at);
            }
            const auto n = std::min (sizes[k++ % sizes.size()], next - pos);
            juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (block, midi);
            pos += n;
        }
        return out;
    };

    const auto reference = render ({ 4096 });
    for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 7 }, { 256 }, { 1000 }, variableBlocks() })
    {
        INFO ("first block " << sizes.front());
        const auto out = render (sizes);
        for (int i = 0; i < out.getNumSamples(); ++i)
            if (! juce::exactlyEqual (out.getSample (0, i), reference.getSample (0, i)) || ! juce::exactlyEqual (out.getSample (1, i), reference.getSample (1, i)))
            {
                UNSCOPED_INFO ("first difference at " << i << ": " << out.getSample (0, i) << " for " << reference.getSample (0, i));
                break;
            }
        CHECK (identical (out, reference));
    }
}

TEST_CASE ("Chain: non-finite and absurd input cannot poison the state", "[chain]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto factor : { 0, 2, 5 })
    {
        INFO ("factor index " << factor);
        auto in = scaled (noise (2, 20000, 4u), 0.8f);
        auto tamed = in;
        const float bad[] { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                            -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::max(), -1.0e30f };
        const float taken[] { 0.0f, dsp::GalenaChain::maxInput, -dsp::GalenaChain::maxInput, dsp::GalenaChain::maxInput, -dsp::GalenaChain::maxInput };
        for (int i = 0; i < 200; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                in.setSample (ch, 5000 + i * 3, bad[(size_t) i % 5]);
                tamed.setSample (ch, 5000 + i * 3, taken[(size_t) i % 5]);
            }

        const auto render = [factor] (const juce::AudioBuffer<float>& signal)
        {
            GalenaProcessor p;
            apply (p, { 3, factor, OversamplingFilter::minimum, -6.0f });
            p.prepareToPlay (48000.0, 512);
            return run (p, signal, { 512 });
        };

        const auto out = render (in);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                REQUIRE (std::isfinite (out.getSample (ch, i)));
        CHECK (identical (out, render (tamed)));
    }
}

TEST_CASE ("Chain: mono runs as stereo's first channel", "[chain]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto stereo = scaled (noise (2, 8000, 8u), 2.0f);
    juce::AudioBuffer<float> mono (1, 8000);
    mono.copyFrom (0, 0, stereo, 0, 0, 8000);

    GalenaProcessor a, b;
    REQUIRE (b.setBusesLayout (layout (Set::mono(), Set::mono())));
    for (auto* p : { &a, &b })
    {
        apply (*p, { 3, 2, OversamplingFilter::linear, -6.0f, true, false });
        p->prepareToPlay (48000.0, 512);
    }
    const auto outStereo = run (a, stereo, { 512 }), outMono = run (b, mono, { 512 });
    CHECK (std::memcmp (outStereo.getReadPointer (0), outMono.getReadPointer (0), sizeof (float) * 8000) == 0);
}

//==============================================================================
// Input (PLAN.md, Settled 108): Input g and Ceiling c fold into c' = c / g on the raw input; after the
// clip the gain is 1/c with Auto Gain on (−Ceiling − Input dB on the Input-scaled signal), g with it off.

TEST_CASE ("Chain: Auto Gain is -Ceiling - Input dB on the Input-scaled signal, Input alone with it off", "[chain][input]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = scaled (noise (2, 4096, 31u), 2.0f);

    for (const auto factor : { 0, 2 })
        for (const auto autoGain : { true, false })
        {
            auto worst = 0.0, worstAt = 0.0;
            for (const auto inputDb : { -24.0f, -13.7f, -6.0f, 0.0f, 0.1f, 6.0f, 10.0f, 17.3f, 24.0f })
                for (const auto ceilingDb : { 0.0f, -0.1f, -6.0f, -12.5f, -24.0f })
                {
                    GalenaProcessor p;
                    apply (p, { 0, factor, OversamplingFilter::linear, ceilingDb, autoGain, false, inputDb });
                    p.prepareToPlay (rate, 512);
                    ClipRecorder probe;
                    p.getChain().setSafetyClipProbe (&probe);
                    const auto out = run (p, in, { 512 });
                    p.getChain().setSafetyClipProbe (nullptr);

                    const auto inputPlain = plainValue (p, params::input), ceilingPlain = plainValue (p, params::ceiling);
                    const auto g = (double) dsp::GalenaChain::gainFor (inputPlain);
                    const auto expected = autoGain ? (double) params::autoGainDb (ceilingPlain, inputPlain) : 0.0;
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 2000; i < in.getNumSamples(); ++i)
                        {
                            const auto kept = (double) probe.channels[(size_t) ch].after[(size_t) i];
                            if (std::abs (kept * g) < 1.0e-3)
                                continue;
                            const auto error = std::abs (20.0 * std::log10 ((double) out.getSample (ch, i) / (kept * g)) - expected);
                            if (error > worst)
                            {
                                worst = error;
                                worstAt = inputPlain;
                            }
                        }
                }
            INFO ("factor index " << factor << ", Auto Gain " << (autoGain ? "on" : "off") << ": worst " << worst << " dB at Input " << worstAt);
            CHECK (worst < 1.0e-5);
        }
}

TEST_CASE ("Chain: with Auto Gain on, a clipped bus comes out at its own peak (the user's case)", "[chain][input]")
{
    // A bus peaking at −10 dBFS, Input +10 dB (Learn's), Ceiling −6 dB: clipped by 6 dB, the output
    // peaks where the input did. Auto Gain off: at the Ceiling. Bypass: the input's peak.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto peakIn = juce::Decibels::decibelsToGain (-10.0f);
    const auto in = sine (2, 24000, 97.0, rate, peakIn);

    for (const auto filter : bothFilters)
        for (const auto factor : { 0, 1, 2, 4 })
            for (int mode = 0; mode < numModes; ++mode)
            {
                INFO (filterName (filter) << ", factor index " << factor << ", " << modeName (mode));
                const auto render = [&] (bool autoGain, bool bypass)
                {
                    GalenaProcessor p;
                    apply (p, { mode, factor, filter, -6.0f, autoGain, false, 10.0f });
                    setParam (p, params::bypass, bypass ? 1.0f : 0.0f);
                    p.prepareToPlay (rate, 512);
                    return peakOf (run (p, in, { 512 }), 6000);
                };

                const auto on = juce::Decibels::gainToDecibels (render (true, false));
                const auto off = juce::Decibels::gainToDecibels (render (false, false));
                const auto bypassed = juce::Decibels::gainToDecibels (render (true, true));
                INFO ("Auto Gain on " << on << " dBFS, off " << off << " dBFS, Bypass " << bypassed << " dBFS");
                // The safety clip holds every peak at c'; Warm's DC blocker tilts the flat tops by a hair.
                const auto tolerance = factor == 0 && mode != 3 ? 1.0e-5 : 0.01;
                CHECK_THAT (on, WithinAbs (-10.0, tolerance));
                CHECK_THAT (off, WithinAbs (-6.0, tolerance));
                CHECK_THAT (bypassed, WithinAbs (-10.0, 1.0e-5));
            }
}

TEST_CASE ("Chain: g times c' never passes c, and c' is c / g to one float step", "[chain][input]")
{
    using dsp::GalenaChain;
    auto over = 0, stepped = 0, far = 0;
    const auto test = [&] (float c, float g)
    {
        const auto cp = GalenaChain::quotientCeiling (c, g);
        over += cp * g > c ? 1 : 0;
        stepped += juce::exactlyEqual (cp, c / g) ? 0 : 1;
        far += juce::exactlyEqual (cp, c / g) || juce::exactlyEqual (cp, std::nextafter (c / g, 0.0f)) ? 0 : 1;
    };

    // Every static pair on the parameters' 0.1 dB grids, as JUCE snaps them, then random floats in range.
    for (int k = 0; k <= 240; ++k)
        for (int j = 0; j <= 480; ++j)
            test (GalenaChain::ceilingFor (-24.0f + 0.1f * (float) k), GalenaChain::gainFor (-24.0f + 0.1f * (float) j));

    std::mt19937 random (5u);
    std::uniform_real_distribution<float> ceilings (GalenaChain::ceilingFor (-24.0f), 1.0f), gains (GalenaChain::gainFor (-24.0f), GalenaChain::gainFor (24.0f));
    for (int i = 0; i < 200000; ++i)
        test (ceilings (random), gains (random));

    INFO (stepped << " quotients stepped down");
    CHECK (over == 0);
    CHECK (far == 0);
    CHECK (stepped > 0);

    for (int k = 0; k <= 240; ++k)
    {
        const auto c = GalenaChain::ceilingFor (-0.1f * (float) k);
        CHECK (juce::exactlyEqual (GalenaChain::quotientCeiling (c, 1.0f), c));
    }
}

TEST_CASE ("Chain: Input g with the Ceiling c is the input times g clipped at c", "[chain][input]")
{
    // Clipping g·x at c is g times clipping x at c / g: the same output to float precision, Auto Gain
    // off (Input as drive), every mode, with and without oversampling.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = scaled (noise (2, 12000, 41u), 0.5f);

    for (const auto factor : { 0, 1, 2 })
        for (int mode = 0; mode < numModes; ++mode)
            for (const auto inputDb : { -12.0f, 9.0f, 24.0f })
            {
                INFO ("factor index " << factor << ", " << modeName (mode) << ", Input " << inputDb);
                const auto render = [&] (float input, const juce::AudioBuffer<float>& signal)
                {
                    GalenaProcessor p;
                    apply (p, { mode, factor, OversamplingFilter::linear, -6.0f, false, false, input });
                    p.prepareToPlay (rate, 512);
                    return run (p, signal, { 512 });
                };
                const auto viaInput = render (inputDb, in);
                const auto viaSignal = render (0.0f, scaled (in, dsp::GalenaChain::gainFor (inputDb)));
                auto worst = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < in.getNumSamples(); ++i)
                        worst = std::max (worst, std::abs (viaInput.getSample (ch, i) - viaSignal.getSample (ch, i)));
                const auto scale = std::max (peakOf (viaSignal), 1.0e-6f);
                INFO ("largest difference " << worst / scale << " of the peak");
                CHECK (worst <= 2.0e-6f * scale);
            }
}

TEST_CASE ("Chain: with Auto Gain on, Input under every knee changes nothing", "[chain][input]")
{
    // Below the knee the output is x / c whatever c' is, so a moving Input is inaudible there.
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto in = scaled (noise (2, 20000, 51u), 0.004f);

    for (const auto factor : { 0, 2, 4 })
    {
        INFO ("factor index " << factor);
        const auto render = [&] (bool moving)
        {
            GalenaProcessor p;
            apply (p, { 2, factor, OversamplingFilter::linear, -6.0f, true });
            p.prepareToPlay (48000.0, 500);
            auto out = in;
            juce::MidiBuffer midi;
            for (int pos = 0, k = 0; pos < in.getNumSamples(); pos += 500, ++k)
            {
                if (moving)
                    setParam (p, params::input, (float) ((k * 7) % 49) - 24.0f);
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, 500);
                p.processBlock (view, midi);
            }
            return out;
        };
        CHECK (identical (render (true), render (false)));
    }
}

TEST_CASE ("Chain: under Input automation the Ceiling holds on the Input-scaled signal", "[chain][input]")
{
    // Auto Gain off, Output 0 dB: the output is g times the clipped signal, never past c, while Input
    // sweeps its whole range under hot noise; the clip's c' stays within c / g of the Inputs asked for.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;

    for (const auto filter : bothFilters)
        for (const auto factor : { 0, 1, 2, 5 })
            for (const auto mode : { 0, 3 })
            {
                INFO (filterName (filter) << ", factor index " << factor << ", " << modeName (mode));
                GalenaProcessor p;
                apply (p, { mode, factor, filter, -6.0f, false });
                p.prepareToPlay (rate, 512);
                const auto latency = p.getLatencySamples();
                ClipRecorder probe;
                p.getChain().setSafetyClipProbe (&probe);

                const auto hot = scaled (noise (2, 512, 77u), 0.5f);
                auto worstOut = 0.0f;
                for (int k = 0; k <= 96; ++k)
                {
                    setParam (p, params::input, 24.0f - (float) std::abs (k - 48));
                    worstOut = std::max (worstOut, peakOf (run (p, hot, { 512 })));
                }
                p.getChain().setSafetyClipProbe (nullptr);

                const auto c = dsp::GalenaChain::ceilingFor (-6.0f);
                auto exceptions = 0, outside = 0;
                for (const auto& ch : probe.channels)
                    for (size_t i = 0; i < ch.after.size(); ++i)
                    {
                        exceptions += std::abs (ch.after[i]) > ch.ceiling[i] ? 1 : 0;
                        outside += ch.ceiling[i] < dsp::GalenaChain::effectiveCeilingFor (-6.0f, 24.0f)
                                           || ch.ceiling[i] > dsp::GalenaChain::effectiveCeilingFor (-6.0f, -24.0f) ? 1 : 0;
                    }
                INFO ("largest output " << worstOut << " against c " << c);
                CHECK (exceptions == 0);
                CHECK (outside == 0);
                CHECK (worstOut <= c);
                CHECK (p.getLatencySamples() == latency);
            }
}

TEST_CASE ("Chain: Delta plus the output is the linear part at the main gain, Input set", "[chain][delta][input]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double rate = 48000.0;
    const auto in = scaled (noise (2, 16384, 6u), 1.0f);

    for (const auto factor : { 0, 2 })
        for (const auto mode : { 0, 3 })
            for (const auto autoGain : { true, false })
            {
                INFO ("factor index " << factor << ", " << modeName (mode) << ", Auto Gain " << (autoGain ? "on" : "off"));
                const auto render = [&] (bool delta, const juce::AudioBuffer<float>& signal)
                {
                    GalenaProcessor p;
                    apply (p, { mode, factor, OversamplingFilter::linear, -6.0f, autoGain, delta, 7.5f });
                    setParam (p, params::output, -3.0f);
                    p.prepareToPlay (rate, 512);
                    return run (p, signal, { 512 });
                };

                const auto clipped = render (false, in), removed = render (true, in);
                const auto reference = scaled (render (false, scaled (in, 1.0f / 1024.0f)), 1024.0f);

                auto worst = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < in.getNumSamples(); ++i)
                        worst = std::max (worst, std::abs (clipped.getSample (ch, i) + removed.getSample (ch, i) - reference.getSample (ch, i)));
                const auto db = juce::Decibels::gainToDecibels (worst / peakOf (reference), -400.0f);
                INFO ("Output + Delta − L: " << db << " dB");
                CHECK (db < -100.0f);
                CHECK (peakOf (removed, 2000) > 0.01f);
            }
}
