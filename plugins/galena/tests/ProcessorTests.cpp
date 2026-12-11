#include "support/ProcessorHelpers.h"

#include "common/plugin/SessionState.h"
#include "common/plugin/UiState.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <random>
#include <thread>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;
using Set = juce::AudioChannelSet;

// Idle is the input delayed by the latency (PLAN.md, The lane, applied): bit for bit at Live Off with
// nothing over the knee, so these tests run there; ChainTests covers the oversampled chain.

namespace
{
    /** Blocks of 1 … 4096 samples in an order no host would pick. */
    std::vector<int> variableBlocks()
    {
        std::mt19937 rng (4096u);
        std::uniform_int_distribution<int> size (1, 4096);
        std::vector<int> sizes { 1, 4096, 2, 4095 };
        for (int i = 0; i < 60; ++i)
            sizes.push_back (size (rng));
        return sizes;
    }

    float largestStep (const juce::AudioBuffer<float>& out, int channel = 0)
    {
        auto largest = 0.0f;
        for (int i = 1; i < out.getNumSamples(); ++i)
            largest = std::max (largest, std::abs (out.getSample (channel, i) - out.getSample (channel, i - 1)));
        return largest;
    }

    /** Whether out[i] is in[i − delay] bit for bit from sample delay on. */
    bool delayedBy (const juce::AudioBuffer<float>& out, const juce::AudioBuffer<float>& in, int delay, float gain = 1.0f)
    {
        for (int ch = 0; ch < in.getNumChannels(); ++ch)
            for (int i = delay; i < in.getNumSamples(); ++i)
            {
                const auto expected = juce::exactlyEqual (gain, 1.0f) ? in.getSample (ch, i - delay) : in.getSample (ch, i - delay) * gain;
                if (std::memcmp (&expected, out.getReadPointer (ch, i), sizeof (float)) != 0)
                    return false;
            }
        return true;
    }

    /** Live Off and Hard: the curve is linear up to the Ceiling, so idle is exact. */
    void exactIdle (GalenaProcessor& p)
    {
        setParam (p, params::mode, 0.0f);
        p.getOversampling().setLive (0);
    }

    juce::AudioBuffer<float> constant (int channels, int samples, float value)
    {
        juce::AudioBuffer<float> b (channels, samples);
        for (int ch = 0; ch < channels; ++ch)
            juce::FloatVectorOperations::fill (b.getWritePointer (ch), value, samples);
        return b;
    }
}

TEST_CASE ("Processor: identity and metadata", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    CHECK (p.getName() == "Galena");
    CHECK_FALSE (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK_FALSE (p.isMidiEffect());
    CHECK (juce::exactlyEqual (p.getTailLengthSeconds(), 0.0));
    CHECK (p.hasEditor());
    CHECK (p.getBypassParameter() == p.getState().getParameter (params::bypass));
}

TEST_CASE ("Processor: buses are Input and Output, mono -> mono or stereo -> stereo, no side chain", "[processor][buses]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    REQUIRE (p.getBusCount (true) == 1);
    REQUIRE (p.getBusCount (false) == 1);
    CHECK (p.getBus (true, 0)->getName() == "Input");
    CHECK (p.getBus (false, 0)->getName() == "Output");
    CHECK (p.getBus (true, 0)->getDefaultLayout() == Set::stereo());
    CHECK (p.getBus (false, 0)->getDefaultLayout() == Set::stereo());
    CHECK (p.getTotalNumInputChannels() == 2);
    CHECK (p.getTotalNumOutputChannels() == 2);

    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1(), Set::create5point1())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::createLCR(), Set::createLCR())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::disabled())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::stereo())));

    // No side chain: a second input bus is refused, and the host cannot add one.
    auto withKey = layout (Set::stereo(), Set::stereo());
    withKey.inputBuses.add (Set::stereo());
    CHECK_FALSE (p.checkBusesLayoutSupported (withKey));
    CHECK_FALSE (p.canAddBus (true));
    CHECK_FALSE (p.canAddBus (false));

    REQUIRE (p.setBusesLayout (layout (Set::mono(), Set::mono())));
    CHECK (p.getTotalNumInputChannels() == 1);
    CHECK (p.getTotalNumOutputChannels() == 1);
    REQUIRE (p.setBusesLayout (layout (Set::stereo(), Set::stereo())));
    CHECK (p.getTotalNumInputChannels() == 2);
}

TEST_CASE ("Processor: at Live Off, nothing over the knee, the output is the input delayed by the latency, bit for bit",
           "[processor][identity]")
{
    // Every layout, rate and block size from 1 to 4096, fixed and variable; the rest at the defaults (Soft).
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto variable = variableBlocks();

    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 2 }, { 3 }, { 64 }, { 333 }, { 4096 },
                                                                     { 1, 4096, 17, 512, 2, 999 }, variable })
            {
                INFO (main.getDescription() << ", " << rate << " Hz, first block " << sizes.front() << " of " << sizes.size());
                GalenaProcessor p;
                REQUIRE (p.setBusesLayout (layout (main, main)));
                p.getOversampling().setLive (0);
                p.prepareToPlay (rate, 4096);
                const auto t = p.getLatencySamples();
                REQUIRE (t == dsp::GalenaChain::latencySamples (OversamplingFilter::linear, rate));

                // Soft's knee starts at half the Ceiling.
                auto in = noise (main.size(), 20000, 7u);
                in.applyGain (0.49f);
                const auto out = run (p, in, sizes);
                CHECK (delayedBy (out, in, t));
                CHECK (juce::exactlyEqual (out.getMagnitude (0, t), 0.0f));
            }
}

TEST_CASE ("Processor: below the knee at Live Off, Auto Gain at 0 dB changes nothing and Delta is silence", "[processor][identity]")
{
    // Warm is left out: its DC blocker is a filter, so it is never bit-exact (NOTES.md, DC blocker).
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto variable = variableBlocks();

    for (int mode = 0; mode < 3; ++mode)
        for (const auto autoGain : { false, true })
            for (const auto delta : { false, true })
            {
                INFO (params::modeNames()[mode] << ", Auto Gain " << autoGain << ", Delta " << delta);
                GalenaProcessor p;
                setParam (p, params::mode, (float) mode);
                setParam (p, params::autoGain, autoGain ? 1.0f : 0.0f);
                setParam (p, params::delta, delta ? 1.0f : 0.0f);
                // Render oversampled while playing: Live's Off is what runs, bit for bit.
                p.getOversampling().setLive (0);
                p.getOversampling().setRender (mode + 1);
                p.getOversampling().setFilter (autoGain ? OversamplingFilter::minimum : OversamplingFilter::linear);
                p.prepareToPlay (48000.0, 4096);

                // Smooth's knee starts at a quarter of the Ceiling.
                auto in = noise (2, 20000, 31u);
                in.applyGain (0.24f);
                const auto out = run (p, in, variable);
                if (delta)
                    CHECK (juce::exactlyEqual (out.getMagnitude (0, out.getNumSamples()), 0.0f));
                else
                    CHECK (delayedBy (out, in, p.getLatencySamples()));
            }
}

TEST_CASE ("Processor: idle leaves denormals and signed zeros untouched, and clips extreme values to the Ceiling", "[processor][identity]")
{
    // A multiply by 1, or min and max, under flush-to-zero would zero a denormal: idle must not touch the samples.
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    exactIdle (p);
    p.prepareToPlay (48000.0, 256);
    const auto t = p.getLatencySamples();

    juce::AudioBuffer<float> in (2, 2048), expected (2, 2048);
    const float specials[] { std::numeric_limits<float>::denorm_min(), -std::numeric_limits<float>::denorm_min(),
                             1.0e-40f, -0.0f, 0.0f, std::numeric_limits<float>::max(), 8.0f, -8.0f };
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            const auto x = specials[(size_t) (i + ch) % std::size (specials)];
            in.setSample (ch, i, x);
            expected.setSample (ch, i, std::abs (x) > 1.0f ? std::copysign (1.0f, x) : x);
        }

    const auto out = run (p, in, { 64 });
    CHECK (delayedBy (out, expected, t));
}

TEST_CASE ("Processor: Output gain is applied, Bypass returns the input", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    constexpr double rate = 48000.0;
    exactIdle (p);
    p.prepareToPlay (rate, 512);
    const auto t = p.getLatencySamples();

    // The first block after prepare takes its settings at once; later changes glide. Hard at Off:
    // noise within ±1 passes the curve and the safety clip untouched.
    setParam (p, params::output, -6.0f);
    const auto in = noise (2, 2048, 3u);
    const auto out = run (p, in, { 512 });
    const auto g = dsp::GalenaChain::gainFor (plainValue (p, params::output));
    REQUIRE_THAT (g, WithinAbs (0.501187, 1.0e-6));
    CHECK (delayedBy (out, in, t, g));

    // Bypass is the dry input, delayed by the same latency.
    setParam (p, params::bypass, 1.0f);
    run (p, noise (2, (int) (rate * 0.05), 4u), { 256 });
    const auto in2 = noise (2, 2048, 5u);
    CHECK (delayedBy (run (p, in2, { 256 }), in2, t));

    // And back: Output 0 dB is idle again once the glides end.
    setParam (p, params::bypass, 0.0f);
    setParam (p, params::output, 0.0f);
    run (p, noise (2, (int) (rate * 0.2), 6u), { 256 });
    const auto in3 = noise (2, 2048, 8u);
    CHECK (delayedBy (run (p, in3, { 256 }), in3, t));
}

TEST_CASE ("Processor: Bypass and Output glide without steps", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    constexpr double rate = 48000.0;
    exactIdle (p);
    p.prepareToPlay (rate, 512);

    // A constant through a fixed delay is the same constant, so the latency drops out of the checks below.
    const auto dc = constant (2, (int) (rate * 0.3), 0.5f);
    setParam (p, params::output, -12.0f);
    run (p, dc, { 512 });

    SECTION ("Bypass on: a 20 ms raised-cosine crossfade")
    {
        setParam (p, params::bypass, 1.0f);
        const auto out = run (p, dc, { 512 });
        const auto g = dsp::GalenaChain::gainFor (-12.0f);
        // The steepest step of a raised cosine over N samples is π / 2 times a linear fade's.
        const auto linear = 0.5f * (1.0f - g) / (float) (rate * dsp::GalenaChain::fadeSeconds);
        CHECK (largestStep (out) <= linear * 1.5708f * 1.01f);
        CHECK (largestStep (out) >= linear);
        const auto fadeEnd = (int) std::lround (rate * dsp::GalenaChain::fadeSeconds);
        CHECK (out.getSample (0, fadeEnd - 2) < 0.5f);
        for (int i = fadeEnd; i < out.getNumSamples(); ++i)
            REQUIRE (juce::exactlyEqual (out.getSample (0, i), 0.5f));
    }

    SECTION ("Output to +12 dB: two one-poles, 99 % of the way within 20 ms, landing on the target")
    {
        setParam (p, params::output, 12.0f);
        const auto out = run (p, dc, { 512 });
        const auto from = dsp::GalenaChain::gainFor (-12.0f), to = dsp::GalenaChain::gainFor (plainValue (p, params::output));
        // A critically damped pair rises fastest at t = τ, by Δ / (e τ) per second.
        const auto tau = dsp::GalenaChain::outputPoleMs * 0.001 * rate;
        CHECK (largestStep (out) <= 0.5f * (to - from) / (float) (std::exp (1.0) * tau) * 1.01f);
        for (int i = 1; i < out.getNumSamples(); ++i)
            REQUIRE (out.getSample (0, i) >= out.getSample (0, i - 1));
        const auto at20ms = out.getSample (0, (int) (rate * 0.02));
        CHECK ((at20ms - 0.5f * from) / (0.5f * (to - from)) >= 0.99f);
        CHECK (juce::exactlyEqual (out.getSample (0, out.getNumSamples() - 1), 0.5f * to));
    }

    SECTION ("Bypass during an Output glide: both move, and the end is the input")
    {
        setParam (p, params::output, 6.0f);
        setParam (p, params::bypass, 1.0f);
        const auto out = run (p, dc, { 512 });
        CHECK (largestStep (out) < 0.01f);
        CHECK (juce::exactlyEqual (out.getSample (1, out.getNumSamples() - 1), 0.5f));
    }

    SECTION ("Output glides on while bypassed, so leaving Bypass lands on the new gain")
    {
        setParam (p, params::bypass, 1.0f);
        run (p, dc, { 512 });
        setParam (p, params::output, 0.0f);
        run (p, dc, { 512 });
        setParam (p, params::bypass, 0.0f);
        run (p, dc, { 512 });
        const auto in = noise (2, 2048, 9u);
        CHECK (delayedBy (run (p, in, { 512 }), in, p.getLatencySamples()));
    }
}

TEST_CASE ("Processor: the same output at every block size", "[processor]")
{
    // Output and Bypass glide per sample, so the host's blocks change nothing.
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto in = noise (2, 48000, 12u);

    struct Change
    {
        int at;
        const char* id;
        float value;
    };

    const std::vector<Change> changes { { 6000, params::output, -9.5f }, { 20000, params::bypass, 1.0f },
                                        { 21000, params::output, 4.0f }, { 30000, params::bypass, 0.0f } };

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
            // Changes take effect at a block's start, so no block straddles one.
            auto next = in.getNumSamples();
            for (const auto& c : changes)
            {
                if (c.at == pos)
                    setParam (p, c.id, c.value);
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
    for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 7 }, { 64 }, { 1000 }, variableBlocks() })
    {
        INFO ("first block " << sizes.front());
        CHECK (identical (render (sizes), reference));
    }
}

TEST_CASE ("Processor: the latency is the table's at every rate and filter, whatever the factor", "[processor][latency]")
{
    // PLAN.md, Latency: one T per Filter and rate, so a factor change never moves it.
    const juce::ScopedJuceInitialiser_GUI juce;
    const std::pair<double, int> linear[] { { 44100.0, 94 }, { 48000.0, 94 }, { 88200.0, 93 }, { 96000.0, 93 }, { 192000.0, 91 } };

    for (const auto filter : { OversamplingFilter::linear, OversamplingFilter::minimum })
        for (const auto& [rate, linearT] : linear)
        {
            INFO (rate << " Hz");
            const auto t = filter == OversamplingFilter::linear ? linearT : 7;
            CHECK (dsp::GalenaChain::latencySamples (filter, rate) == t);

            GalenaProcessor p;
            p.getOversampling().setFilter (filter);
            CHECK (p.getLatencySamples() == dsp::GalenaChain::latencySamples (filter, 48000.0));
            p.prepareToPlay (rate, 512);
            CHECK (p.getLatencySamples() == t);
            for (int factor = 0; factor < numOversamplingFactors; ++factor)
            {
                p.getOversampling().setLive (factor);
                p.getOversampling().setRender (numOversamplingFactors - 1 - factor);
                CHECK (p.getLatencySamples() == t);
            }
        }
}

TEST_CASE ("Processor: the latency follows the Filter, a restored session and the prepared rate, also before prepareToPlay",
           "[processor][latency]")
{
    // A host may ask for the latency before it prepares; a restore or a Filter change reports at once.
    struct LatencyCounter final : juce::AudioProcessorListener
    {
        int changes = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
        {
            changes += details.latencyChanged ? 1 : 0;
        }
    };

    const juce::ScopedJuceInitialiser_GUI juce;
    const auto expected = [] (OversamplingFilter f, double rate) { return dsp::GalenaChain::latencySamples (f, rate); };

    GalenaProcessor linear, minimum;
    minimum.getOversampling().setFilter (OversamplingFilter::minimum);
    const auto linearState = stateOf (linear), minimumState = stateOf (minimum);

    GalenaProcessor p;
    LatencyCounter counter;
    p.addListener (&counter);
    auto expectedChanges = 0;
    auto reported = p.getLatencySamples();
    CHECK (reported == expected (OversamplingFilter::linear, 48000.0));

    const auto step = [&] (OversamplingFilter f, double rate)
    {
        expectedChanges += expected (f, rate) != reported ? 1 : 0;
        reported = expected (f, rate);
        CHECK (p.getLatencySamples() == reported);
        CHECK (counter.changes == expectedChanges);
    };

    restore (p, minimumState);
    step (OversamplingFilter::minimum, 48000.0);
    restore (p, linearState);
    step (OversamplingFilter::linear, 48000.0);

    for (const auto rate : { 44100.0, 96000.0, 192000.0 })
    {
        INFO (rate << " Hz");
        p.prepareToPlay (rate, 512);
        step (OversamplingFilter::linear, rate);
        p.getOversampling().setFilter (OversamplingFilter::minimum);
        step (OversamplingFilter::minimum, rate);
        restore (p, linearState);
        step (OversamplingFilter::linear, rate);
    }

    p.removeListener (&counter);
}

TEST_CASE ("Processor: the oversampling state announces a Filter change, and only that", "[processor][latency][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor minimum;
    minimum.getOversampling().setFilter (OversamplingFilter::minimum);
    const auto minimumState = stateOf (minimum);

    GalenaProcessor p;
    const auto linearState = stateOf (p);
    auto calls = 0;
    p.getOversampling().onFilterChanged = [&calls] { ++calls; };

    p.getOversampling().setLive (5);
    p.getOversampling().setRender (0);
    p.getOversampling().setFilter (OversamplingFilter::linear);
    CHECK (calls == 0);

    p.getOversampling().setFilter (OversamplingFilter::minimum);
    CHECK (calls == 1);
    p.getUndoManager().undo();
    CHECK (calls == 2);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);

    restore (p, minimumState);
    CHECK (calls == 3);
    restore (p, minimumState);
    CHECK (calls == 3);
    restore (p, linearState);
    CHECK (calls == 4);
}

TEST_CASE ("Processor: the chain reads every control", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    auto s = p.readSettings();
    CHECK (juce::exactlyEqual (s.inputDb, 0.0f));
    CHECK (juce::exactlyEqual (s.ceilingDb, 0.0f));
    CHECK (s.mode == Mode::soft);
    CHECK (s.autoGain);
    CHECK (juce::exactlyEqual (s.outputDb, 0.0f));
    CHECK_FALSE (s.delta);
    CHECK_FALSE (s.bypass);
    CHECK (s.oversampling.live == 2);
    CHECK (s.oversampling.render == 4);
    CHECK (s.oversampling.filter == OversamplingFilter::linear);
    CHECK_FALSE (s.offline);

    setParam (p, params::input, -13.4f);
    setParam (p, params::ceiling, -7.5f);
    setParam (p, params::mode, 3.0f);
    setParam (p, params::autoGain, 0.0f);
    setParam (p, params::output, 2.2f);
    setParam (p, params::delta, 1.0f);
    setParam (p, params::bypass, 1.0f);
    p.getOversampling().setLive (0);
    p.getOversampling().setRender (5);
    p.getOversampling().setFilter (OversamplingFilter::minimum);
    p.setNonRealtime (true);

    s = p.readSettings();
    CHECK_THAT (s.inputDb, WithinAbs (-13.4, 1.0e-5));
    CHECK_THAT (s.ceilingDb, WithinAbs (-7.5, 1.0e-5));
    CHECK (s.mode == Mode::warm);
    CHECK_FALSE (s.autoGain);
    CHECK_THAT (s.outputDb, WithinAbs (2.2, 1.0e-5));
    CHECK (s.delta);
    CHECK (s.bypass);
    CHECK (s.oversampling.live == 0);
    CHECK (s.oversampling.render == 5);
    CHECK (s.oversampling.filter == OversamplingFilter::minimum);
    CHECK (s.offline);

    // The factor indices: Off, 2x, 4x, 8x, 16x, 32x.
    CHECK (numOversamplingFactors == 6);
    for (int i = 0; i < numOversamplingFactors; ++i)
        CHECK (oversamplingFactor (i) == (1 << i));
}

TEST_CASE ("Processor: the oversampling state is one undo step per change, and clamps", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    auto& os = p.getOversampling();
    auto& undo = p.getUndoManager();
    undo.clearUndoHistory();

    os.setLive (2);     // no change: no step
    CHECK_FALSE (undo.canUndo());

    os.setLive (5);
    os.setRender (1);
    os.setFilter (OversamplingFilter::minimum);
    CHECK (os.current().live == 5);
    CHECK (os.current().render == 1);
    CHECK (os.current().filter == OversamplingFilter::minimum);

    REQUIRE (undo.undo());
    CHECK (os.current().filter == OversamplingFilter::linear);
    CHECK (os.current().render == 1);
    REQUIRE (undo.undo());
    CHECK (os.current().render == 4);
    REQUIRE (undo.undo());
    CHECK (os.current().live == 2);
    CHECK_FALSE (undo.canUndo());
    REQUIRE (undo.redo());
    CHECK (os.current().live == 5);

    os.setLive (9);
    CHECK (os.current().live == 5);
    os.setRender (-3);
    CHECK (os.current().render == 0);

    // Delta and Bypass are never recorded.
    undo.clearUndoHistory();
    for (const auto* id : { params::delta, params::bypass })
    {
        auto* param = p.getState().getParameter (id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (1.0f);
        param->endChangeGesture();
    }
    CHECK_FALSE (undo.canUndo());

    // The sound parameters are.
    auto* ceiling = p.getState().getParameter (params::ceiling);
    ceiling->beginChangeGesture();
    ceiling->setValueNotifyingHost (ceiling->convertTo0to1 (-3.0f));
    ceiling->endChangeGesture();
    CHECK (undo.canUndo());
}

TEST_CASE ("Processor: state round-trips, the oversampling state included", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    auto roundTrip = [] (auto&& setUp)
    {
        GalenaProcessor a;
        setUp (a);
        const auto saved = stateOf (a);

        GalenaProcessor b;
        restore (b, saved);

        // Compared as plain values: a switch a host left at a raw 0.37 is saved as what it means, off.
        for (auto* param : a.getParameters())
        {
            auto* source = dynamic_cast<juce::RangedAudioParameter*> (param);
            auto* restored = b.getState().getParameter (idOf (param));
            INFO (idOf (param));
            CHECK (juce::exactlyEqual (restored->convertFrom0to1 (restored->getValue()),
                                       source->convertFrom0to1 (source->getValue())));
        }

        const auto sa = a.getOversampling().current(), sb = b.getOversampling().current();
        CHECK (sb.live == sa.live);
        CHECK (sb.render == sa.render);
        CHECK (sb.filter == sa.filter);
        CHECK (b.readSettings().oversampling.live == sa.live);
        CHECK (treeOf (saved)[myzel::plugin::sessionState::versionId].equals (GalenaProcessor::stateVersion));
    };

    SECTION ("defaults")
    {
        roundTrip ([] (GalenaProcessor&) {});
    }

    SECTION ("everything at its minimum, oversampling Off, Linear")
    {
        roundTrip ([] (GalenaProcessor& p)
        {
            for (auto* param : p.getParameters())
                param->setValueNotifyingHost (0.0f);
            p.getOversampling().setLive (0);
            p.getOversampling().setRender (0);
        });
    }

    SECTION ("everything at its maximum, 32x, Minimum")
    {
        roundTrip ([] (GalenaProcessor& p)
        {
            for (auto* param : p.getParameters())
                param->setValueNotifyingHost (1.0f);
            p.getOversampling().setLive (5);
            p.getOversampling().setRender (5);
            p.getOversampling().setFilter (OversamplingFilter::minimum);
        });
    }

    SECTION ("random positions")
    {
        roundTrip ([] (GalenaProcessor& p)
        {
            std::mt19937 rng (2026u);
            std::uniform_real_distribution<float> dist (0.0f, 1.0f);
            for (auto* param : p.getParameters())
                param->setValueNotifyingHost (dist (rng));
            p.getOversampling().setLive (3);
            p.getOversampling().setRender (1);
        });
    }
}

TEST_CASE ("Processor: the stored values are the plain ones, the oversampling state under its frozen keys", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    setParam (p, params::ceiling, -6.3f);
    setParam (p, params::mode, 2.0f);
    p.getOversampling().setLive (1);
    p.getOversampling().setRender (3);
    p.getOversampling().setFilter (OversamplingFilter::minimum);

    const auto tree = treeOf (stateOf (p));
    CHECK (tree.getType().toString() == "GalenaState");
    const auto stored = [&tree] (const char* id) { return (float) tree.getChildWithProperty ("id", id)["value"]; };
    CHECK_THAT (stored (params::ceiling), WithinAbs (-6.3, 1.0e-5));
    CHECK (juce::exactlyEqual (stored (params::mode), 2.0f));
    CHECK (juce::exactlyEqual (stored (params::autoGain), 1.0f));

    CHECK (stateKeys::osLive.toString() == "osLive");
    CHECK (stateKeys::osRender.toString() == "osRender");
    CHECK (stateKeys::osFilter.toString() == "osFilter");
    CHECK ((int) tree["osLive"] == 1);
    CHECK ((int) tree["osRender"] == 3);
    CHECK ((int) tree["osFilter"] == 1);
    for (const auto* key : { "osLive", "osRender", "osFilter" })
        CHECK_FALSE (tree.getChildWithProperty ("id", key).isValid());

    // A fresh instance saves the defaults.
    GalenaProcessor fresh;
    const auto defaults = treeOf (stateOf (fresh));
    CHECK ((int) defaults["osLive"] == 2);
    CHECK ((int) defaults["osRender"] == 4);
    CHECK ((int) defaults["osFilter"] == 0);
}

TEST_CASE ("Processor: a reloaded state saves the same bytes", "[processor][state]")
{
    // clap-validator's state-reproducibility-binary: hosts compare saved chunks to detect a change.
    const juce::ScopedJuceInitialiser_GUI juce;

    GalenaProcessor a;
    setParam (a, params::ceiling, -10.5f);
    setParam (a, params::mode, 0.0f);
    a.getOversampling().setRender (5);
    const auto saved = stateOf (a);
    const auto savedXml = treeOf (saved).toXmlString();

    GalenaProcessor b;
    restore (b, saved);
    const auto fromB = stateOf (b);
    INFO ("saved:    " << savedXml << "\nreloaded: " << treeOf (fromB).toXmlString());
    CHECK (fromB == saved);

    restore (a, saved);
    CHECK (stateOf (a) == saved);
}

TEST_CASE ("Processor: a session without the oversampling state, or with values this version does not know, loads the defaults",
           "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    GalenaProcessor source;
    source.getOversampling().setLive (5);
    source.getOversampling().setRender (0);
    source.getOversampling().setFilter (OversamplingFilter::minimum);
    setParam (source, params::ceiling, -4.0f);
    const auto tree = treeOf (stateOf (source));

    for (const auto& value : { juce::var(), juce::var (6), juce::var (-1), juce::var ("fast"), juce::var (2.5), juce::var ("") })
    {
        INFO (value.toString());
        auto edited = tree.createCopy();
        for (const auto* key : { "osLive", "osRender", "osFilter" })
        {
            if (value.isVoid())
                edited.removeProperty (key, nullptr);
            else
                edited.setProperty (key, value, nullptr);
        }

        GalenaProcessor p;
        p.getOversampling().setLive (1);
        p.getOversampling().setRender (1);
        p.getOversampling().setFilter (OversamplingFilter::minimum);
        restore (p, save (edited));
        CHECK (p.getOversampling().current().live == 2);
        CHECK (p.getOversampling().current().render == 4);
        CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);
        CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-4.0, 1.0e-5));

        // The repaired values are what the next save holds.
        const auto resaved = treeOf (stateOf (p));
        CHECK ((int) resaved["osLive"] == 2);
        CHECK ((int) resaved["osRender"] == 4);
        CHECK ((int) resaved["osFilter"] == 0);
    }

    // One value out of range leaves the others as saved.
    auto partial = tree.createCopy();
    partial.setProperty ("osFilter", 2, nullptr);
    GalenaProcessor p;
    restore (p, save (partial));
    CHECK (p.getOversampling().current().live == 5);
    CHECK (p.getOversampling().current().render == 0);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);
}

TEST_CASE ("Processor: restoring a state undoes raw host values on switches and clears the undo history", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    setParam (p, params::delta, 1.0f);
    const auto saved = stateOf (p);

    for (const auto* id : { params::autoGain, params::delta, params::bypass })
    {
        auto* param = p.getState().getParameter (id);
        const auto value = param->getValue();
        param->setValueNotifyingHost (value > 0.5f ? 0.76f : 0.24f);
        restore (p, saved);
        INFO (id);
        CHECK (juce::exactlyEqual (param->getValue(), value));
    }

    p.getOversampling().setLive (4);
    REQUIRE (p.getUndoManager().canUndo());
    restore (p, saved);
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK (p.getOversampling().current().live == 2);
}

TEST_CASE ("Processor: restoring a session off the message thread clears the undo history on the message thread", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor source;
    source.getOversampling().setRender (1);
    setParam (source, params::ceiling, -9.0f);
    const auto saved = stateOf (source);

    GalenaProcessor p;
    p.getOversampling().setLive (0);
    REQUIRE (p.getUndoManager().canUndo());

    // A host's loader thread: the state applies there, the history clears once the message thread runs.
    std::thread loader ([&] { restore (p, saved); });
    loader.join();
    CHECK (p.getUndoManager().canUndo());
    p.processPendingRequests();
    CHECK_FALSE (p.getUndoManager().canUndo());

    CHECK (p.getOversampling().current().live == 2);
    CHECK (p.getOversampling().current().render == 1);
    CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-9.0, 1.0e-5));
}

TEST_CASE ("Processor: the UI state is saved with the session", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor a;
    a.getUiState().setProperty (myzel::plugin::uistate::scale, 1.5f, nullptr);
    a.getUiState().setProperty ("galenaTestKey", "kept", nullptr);

    GalenaProcessor b;
    restore (b, stateOf (a));
    CHECK (juce::exactlyEqual ((float) b.getUiState().getProperty (myzel::plugin::uistate::scale, 1.0f), 1.5f));
    CHECK (b.getUiState().getProperty ("galenaTestKey").toString() == "kept");
}

TEST_CASE ("Processor: sessions from other versions load", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    GalenaProcessor source;
    setParam (source, params::ceiling, -15.0f);
    const auto tree = treeOf (stateOf (source));

    SECTION ("a newer session's parameters are ignored")
    {
        auto newer = tree.createCopy();
        newer.appendChild (juce::ValueTree ("PARAM", { { "id", "knee" }, { "value", 3.0f } }), nullptr);

        GalenaProcessor p;
        restore (p, save (newer));
        CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-15.0, 1.0e-5));
    }

    SECTION ("a parameter missing from an older session takes its default")
    {
        auto older = tree.createCopy();
        older.removeChild (older.getChildWithProperty ("id", params::output), nullptr);

        GalenaProcessor p;
        setParam (p, params::output, 12.0f);
        restore (p, save (older));
        CHECK (juce::exactlyEqual (plainValue (p, params::output), 0.0f));
        CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-15.0, 1.0e-5));
    }

    SECTION ("a session from before Input loads with Input at 0 dB")
    {
        auto older = tree.createCopy();
        older.removeChild (older.getChildWithProperty ("id", params::input), nullptr);
        REQUIRE_FALSE (older.getChildWithProperty ("id", params::input).isValid());

        GalenaProcessor p;
        setParam (p, params::input, 9.0f);
        restore (p, save (older));
        CHECK (juce::exactlyEqual (plainValue (p, params::input), 0.0f));
        CHECK (juce::exactlyEqual (p.readSettings().inputDb, 0.0f));
        CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-15.0, 1.0e-5));
        CHECK (treeOf (stateOf (p)).getChildWithProperty ("id", params::input).isValid());
    }
}

TEST_CASE ("Processor: foreign or broken state is ignored", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    setParam (p, params::ceiling, -22.0f);
    p.getOversampling().setLive (5);

    const auto unchanged = [&p]
    {
        CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-22.0, 1.0e-5));
        CHECK (p.getOversampling().current().live == 5);
    };

    SECTION ("bytes that are not a state at all")
    {
        const char junk[] = "definitely not a plugin state";
        p.setStateInformation (junk, (int) sizeof (junk));
        unchanged();
        p.setStateInformation (nullptr, 0);
        unchanged();
    }

    SECTION ("another plugin's state, an oversampling key included")
    {
        juce::ValueTree foreign ("BasaltState");
        foreign.appendChild (juce::ValueTree ("PARAM", { { "id", params::ceiling }, { "value", -3.0f } }), nullptr);
        foreign.setProperty ("osLive", 0, nullptr);
        restore (p, save (foreign));
        unchanged();
    }
}

TEST_CASE ("Processor: a value that is not finite in a session restores as the default", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto* bad : { "nan", "inf", "-inf" })
    {
        INFO (bad);
        GalenaProcessor source;
        auto tree = source.getState().copyState();
        for (auto child : tree)
            if (child.hasType ("PARAM"))
                child.setProperty ("value", bad, nullptr);

        GalenaProcessor p;
        for (auto* param : p.getParameters())
            param->setValueNotifyingHost (0.7f);
        restore (p, save (tree));

        for (auto* param : p.getParameters())
        {
            INFO (idOf (param));
            CHECK (juce::exactlyEqual (param->getValue(), param->getDefaultValue()));
        }
    }
}
