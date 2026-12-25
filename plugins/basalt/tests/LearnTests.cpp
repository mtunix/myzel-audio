// Learn (PLAN.md, Learn; src/dsp/learn/NOTES.md): the capture on the audio thread, the solve, and
// Threshold moving as one undo step. Its accuracy is the `learn` gate's (support/LearnGates.cpp).

#include "common/testing/Allocations.h"
#include "support/Corpus.h"
#include "support/ProcessorHelpers.h"
#include "support/Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <functional>
#include <thread>

using namespace basalt;
using namespace basalt::testing;
using Catch::Matchers::WithinAbs;
using basalt::measure::Samples;

namespace
{
    /** Runs audio through the processor's main bus, both channels alike. */
    void play (BasaltProcessor& p, const Samples& x, int block = 512)
    {
        juce::MidiBuffer midi;
        for (size_t at = 0; at < x.size(); at += (size_t) block)
        {
            const auto n = std::min ((size_t) block, x.size() - at);
            juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), (int) n);
            b.clear();
            for (int c = 0; c < 2; ++c)
                b.copyFrom (c, 0, x.data() + at, (int) n);
            p.processBlock (b, midi);
        }
    }

    void finish (BasaltProcessor& p)
    {
        for (int i = 0; i < 1000 && (p.getLearn().state() == LearnState::listening || p.getLearn().state() == LearnState::solving); ++i)
            p.getLearn().service();
    }

    /** Speech-like: pink noise swelling 12 dB three times a second. */
    Samples programme (double seconds, double rmsDb)
    {
        auto x = measure::pink ((int) (seconds * 48000.0), 48000.0, 7u, rmsDb);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] *= (float) measure::gainOf (6.0 * std::sin (2.0 * std::numbers::pi * 3.0 * (double) i / 48000.0));
        return x;
    }

    struct Gestures final : juce::AudioProcessorParameter::Listener
    {
        int begun = 0, ended = 0, changed = 0;
        void parameterValueChanged (int, float) override { ++changed; }
        void parameterGestureChanged (int, bool starting) override { ++(starting ? begun : ended); }
    };
}

TEST_CASE ("Learn: sets Threshold for the Target as one gesture, one undo step, and stays until the next edit", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    p.getUndoManager().clearUndoHistory();

    Gestures heard;
    auto* threshold = p.getState().getParameter (params::threshold);
    threshold->addListener (&heard);

    auto& learn = p.getLearn();
    CHECK (learn.state() == LearnState::idle);
    learn.start();
    play (p, programme (4.0, -30.0));
    learn.service();
    CHECK (learn.state() == LearnState::listening);
    CHECK_THAT ((double) learn.progress(), WithinAbs (0.5, 0.01));
    play (p, programme (4.1, -30.0));
    finish (p);

    REQUIRE (learn.state() == LearnState::learned);
    CHECK (learn.result().outcome == dsp::LearnOutcome::solved);
    CHECK_THAT (learn.result().reductionDb, WithinAbs (3.0, 0.1));
    CHECK ((int) learn.capturedLevels().size() == dsp::KeyCapture::numFrames);
    const auto set = plainValue (p, params::threshold);
    CHECK_THAT ((double) set, WithinAbs (learn.result().thresholdDb, 0.006));
    CHECK (set < -20.0f);
    CHECK (heard.begun == 1);
    CHECK (heard.ended == 1);

    CHECK (p.getUndoManager().getUndoDescription() == "Learn");
    REQUIRE (p.getUndoManager().undo());
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK (learn.state() == LearnState::idle);      // the undo is an edit
    threshold->removeListener (&heard);
}

TEST_CASE ("Learn: too quiet a capture or a Target out of reach leaves Threshold, and says which", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);

    p.getLearn().start();
    auto x = programme (1.5, -24.0);
    x.resize ((size_t) (8.1 * 48000.0), 0.0f);
    play (p, x);
    finish (p);
    CHECK (p.getLearn().state() == LearnState::tooQuiet);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));

    setParam (p, params::ratio, 1.0f);
    p.getLearn().start();
    play (p, programme (8.1, -24.0));
    finish (p);
    CHECK (p.getLearn().state() == LearnState::outOfReach);
    CHECK_THAT (p.getLearn().result().reductionDb, WithinAbs (0.0, 1.0e-9));
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
    CHECK_FALSE (p.getUndoManager().canUndo());
}

TEST_CASE ("Learn: a capture starts over when the detectors' channels change or it is asked again, and nothing is stored", "[learn][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    const auto before = stateOf (p);

    p.getLearn().start();
    play (p, programme (4.0, -24.0));
    p.getLearn().start();
    play (p, programme (1.0, -24.0));
    CHECK (p.getLearn().progress() < 0.13f);
    CHECK (stateOf (p) == before);

    setParam (p, params::stereo, (float) static_cast<int> (StereoMode::midSide));
    play (p, programme (1.0, -24.0));
    CHECK (p.getLearn().progress() < 0.13f);
    CHECK (p.getChain().capture().phase() == dsp::KeyCapture::Phase::capturing);

    // A host preparing again at the same rate lets it run on.
    p.prepareToPlay (48000.0, 256);
    play (p, programme (1.0, -24.0));
    CHECK (p.getLearn().progress() > 0.2f);
}

TEST_CASE ("Learn: a steady tone, all its frames alike, gets a Threshold too", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);

    p.getLearn().start();
    play (p, measure::sine (1000.0, (int) (8.1 * 48000.0), 48000.0, 0.25));
    finish (p);
    REQUIRE (p.getLearn().state() == LearnState::learned);
    CHECK_THAT (p.getLearn().result().reductionDb, WithinAbs (3.0, 0.1));
}

TEST_CASE ("Learn: a capture starts over when its key becomes another source", "[learn]")
{
    dsp::KeyCapture c;
    c.prepare (48000.0);
    c.request();
    const std::vector<double> x (4800, 0.25);
    const std::array<const double*, 2> k { x.data(), x.data() };
    c.process (k.data(), 2, { StereoMode::linked, KeySource::internal, {} }, 4800);
    CHECK_THAT ((double) c.progress(), WithinAbs (100.0 / dsp::KeyCapture::numFrames, 1.0e-6));
    c.process (k.data(), 2, { StereoMode::linked, KeySource::external, {} }, 480);
    CHECK_THAT ((double) c.progress(), WithinAbs (10.0 / dsp::KeyCapture::numFrames, 1.0e-6));
}

TEST_CASE ("Learn: waits while a control is held, then solves for what was set, each its own undo step", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    p.getUndoManager().clearUndoHistory();
    p.getLearn().start();

    auto* ratio = p.getState().getParameter (params::ratio);
    p.getUndoManager().beginNewTransaction ("Ratio");
    ratio->beginChangeGesture();
    play (p, programme (8.1, -30.0));
    for (int i = 0; i < 50; ++i)
        p.getLearn().service();
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
    ratio->setValueNotifyingHost (ratio->convertTo0to1 (2.0f));
    ratio->endChangeGesture();

    finish (p);
    REQUIRE (p.getLearn().state() == LearnState::learned);
    const auto forTwoToOne = plainValue (p, params::threshold);
    REQUIRE (p.getUndoManager().undo());
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
    CHECK_THAT ((double) plainValue (p, params::ratio), WithinAbs (2.0, 0.001));

    p.getLearn().start();
    play (p, programme (8.1, -30.0));
    finish (p);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (forTwoToOne, 0.11));
}

TEST_CASE ("Learn: a restored session ends it, listening or done", "[learn][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    const auto saved = stateOf (p);

    p.getLearn().start();
    play (p, programme (4.0, -30.0));
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (p.getLearn().state() == LearnState::idle);
    play (p, programme (5.0, -30.0));
    finish (p);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));

    p.getLearn().start();
    play (p, programme (8.1, -30.0));
    finish (p);
    REQUIRE (p.getLearn().state() == LearnState::learned);
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (p.getLearn().state() == LearnState::idle);
}

TEST_CASE ("Learn: the capture is the peak and the mean square of each millisecond, whatever the blocks, and allocates nothing", "[learn][realtime]")
{
    const auto x = measure::whiteNoise (44100, 0.5, 3u);
    std::vector<double> key (x.begin(), x.end());

    std::vector<dsp::KeyFrame> first;
    for (const auto block : { 1, 97, 256 })
    {
        dsp::KeyCapture c;
        c.prepare (44100.0);
        const auto id = c.request();
        {
            const myzel::testing::CountAllocations counter;
            for (int at = 0; at < (int) key.size(); at += block)
            {
                if (at + block >= (int) key.size())
                    c.finishEarly();
                const std::array<const double*, 2> k { key.data() + at, key.data() + at };
                c.process (k.data(), 2, { StereoMode::linked, KeySource::internal, {} }, std::min (block, (int) key.size() - at));
            }
            CHECK (counter.count() == 0);
        }
        REQUIRE (c.captureId() == id);
        REQUIRE (c.phase() == dsp::KeyCapture::Phase::captured);
        CHECK (c.info().frames == 1000);
        if (first.empty())
        {
            first = c.captured();
            // Frame 500 holds samples 22050 to 22093.
            auto peak = 0.0, sum = 0.0;
            for (int i = 22050; i < 22094; ++i)
            {
                peak = std::max (peak, std::abs (key[(size_t) i]));
                sum += key[(size_t) i] * key[(size_t) i];
            }
            CHECK_THAT ((double) first[500].peak[0], WithinAbs (peak, 1.0e-6));
            CHECK_THAT ((double) first[500].meanSquare[1], WithinAbs (sum / 44.0, 1.0e-6));
        }
        auto same = true;
        for (size_t i = 0; i < 1000; ++i)
            same = same && c.captured()[i].peak == first[i].peak && c.captured()[i].meanSquare == first[i].meanSquare;
        CHECK (same);
    }
}

namespace
{
    using Setup = std::vector<std::pair<const char*, float>>;

    void configure (BasaltProcessor& p, const Setup& settings)
    {
        for (const auto& [id, value] : settings)
            setParam (p, id, value);
    }

    /** A loud bass under a swelling noise: a key filter changes what the detector hears by a lot. */
    Samples bassAndHighs (double seconds)
    {
        auto x = programme (seconds, -30.0);
        const auto bass = measure::sine (60.0, (int) x.size(), 48000.0, 0.4);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] += bass[i];
        return x;
    }

    /** The left output for a mono-as-stereo input, the latency taken off. */
    Samples heard (const Setup& settings, const Samples& x, LatencyMode mode)
    {
        BasaltProcessor p;
        p.setLatencyMode (mode);
        configure (p, settings);
        p.prepareToPlay (48000.0, 512);
        const auto latency = (size_t) p.getLatencySamples();
        auto in = x;
        in.resize (x.size() + latency, 0.0f);
        Samples out;
        juce::MidiBuffer midi;
        for (size_t at = 0; at < in.size(); at += 512)
        {
            const auto n = std::min<size_t> (512, in.size() - at);
            juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), (int) n);
            b.clear();
            for (int c = 0; c < 2; ++c)
                b.copyFrom (c, 0, in.data() + at, (int) n);
            p.processBlock (b, midi);
            out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + n);
        }
        return { out.begin() + (std::ptrdiff_t) latency, out.end() };
    }

    std::vector<double> levels (const Samples& x)
    {
        std::vector<double> db;
        for (size_t at = 0; at + 48 <= x.size(); at += 48)
        {
            auto sum = 0.0;
            for (size_t i = at; i < at + 48; ++i)
                sum += (double) x[i] * x[i];
            db.push_back (10.0 * std::log10 (sum / 48.0 + 1.0e-20));
        }
        return db;
    }

    /** The manual's sentence, apart from the solver: the mean reduction over the louder half of the milliseconds the detector heard. */
    double reductionOfLouderHalf (Setup settings, const Samples& x, LatencyMode mode)
    {
        const auto in = levels (x), out = levels (heard (settings, x, mode));
        settings.push_back ({ params::listen, (float) static_cast<int> (Listen::key) });
        const auto key = levels (heard (settings, x, mode));

        std::vector<size_t> order (key.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::stable_sort (order.begin(), order.end(), [&key] (size_t a, size_t b) { return key[a] > key[b]; });
        auto sum = 0.0;
        for (size_t i = 0; i < order.size() / 2; ++i)
            sum += in[order[i]] - out[order[i]];
        return sum / (double) (order.size() / 2);
    }
}

TEST_CASE ("Learn: through the plugin, the louder half of what the detector hears comes down by Target", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    const auto noise = programme (8.0, -24.0), bass = bassAndHighs (8.0);
    const auto normal = LatencyMode::normal, live = LatencyMode::live;

    const auto check = [&] (const Samples& x, float target, LatencyMode latency, Setup settings)
    {
        BasaltProcessor p;
        p.setLatencyMode (latency);
        settings.push_back ({ params::target, target });
        configure (p, settings);
        p.prepareToPlay (48000.0, 512);
        p.getLearn().start();
        play (p, x);
        play (p, Samples (4800, 0.0f));
        finish (p);
        REQUIRE (p.getLearn().state() == LearnState::learned);
        settings.push_back ({ params::threshold, plainValue (p, params::threshold) });
        CHECK_THAT (reductionOfLouderHalf (settings, x, latency), WithinAbs ((double) target, 0.35));
    };

    for (const auto target : { 1.0f, 6.0f, 12.0f })
    {
        INFO ("Target " << target);
        check (noise, target, normal, { { params::ratio, 8.0f } });
    }
    check (noise, 3.0f, normal, { { params::lookahead, 10.0f }, { params::attack, 30.0f } });
    check (noise, 3.0f, live, { { params::lookahead, 10.0f }, { params::attack, 30.0f } });
    check (bass, 3.0f, normal, { { params::keyHpf, 1000.0f } });
}

TEST_CASE ("Learn: the frames that count are above the median, or for a lift the ones up to it above Floor", "[learn]")
{
    using dsp::LearnSolver;
    using Counted = std::vector<bool>;
    CHECK (LearnSolver::counted ({ -50.0, -40.0, -30.0, -20.0, -10.0 }, false, -70.0) == Counted { false, false, false, true, true });
    CHECK (LearnSolver::counted ({ -50.0, -40.0, -30.0, -20.0, -10.0 }, true, -45.0) == Counted { false, true, true, true, false });
    CHECK (LearnSolver::counted ({ -20.0, -20.0, -20.0 }, false, -70.0) == Counted { true, true, true });
}

TEST_CASE ("Learn: a key filter or stereo mode changed under it starts the capture over, at its end too", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    const auto x = bassAndHighs (8.2);

    const auto learned = [&x] (const std::function<void (BasaltProcessor&)>& listen)
    {
        BasaltProcessor p;
        p.prepareToPlay (48000.0, 512);
        p.getLearn().start();
        listen (p);
        play (p, x);
        finish (p);
        REQUIRE (p.getLearn().state() == LearnState::learned);
        return (double) plainValue (p, params::threshold);
    };

    const auto filter = [] (BasaltProcessor& p) { setParam (p, params::keyHpf, 1000.0f); };
    const auto right = learned (filter);
    CHECK (std::abs (right - learned ([] (BasaltProcessor&) {})) > 6.0);

    CHECK_THAT (learned ([&] (BasaltProcessor& p) { play (p, Samples (x.begin(), x.begin() + 240000)); filter (p); }), WithinAbs (right, 0.3));

    // Held while the capture fills, moved, let go: the answer is for the filter that was set.
    const auto held = learned ([&] (BasaltProcessor& p)
    {
        auto* hpf = p.getState().getParameter (params::keyHpf);
        hpf->beginChangeGesture();
        play (p, x);
        for (int i = 0; i < 5; ++i)
            p.getLearn().service();
        filter (p);
        hpf->endChangeGesture();
        p.getLearn().service();
        CHECK (p.getLearn().state() == LearnState::listening);
    });
    CHECK_THAT (held, WithinAbs (right, 0.3));

    // A filter that is off has no frequency, a flat bell neither: moving those changes nothing it hears.
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    p.getLearn().start();
    play (p, Samples (x.begin(), x.begin() + 96000));
    setParam (p, params::keyBellFreq, 5000.0f);
    play (p, Samples (x.begin(), x.begin() + 96000));
    CHECK (p.getLearn().progress() > 0.45f);
}

TEST_CASE ("Learn: it finishes on a mono bus and with a side chain that is off", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    REQUIRE (p.setBusesLayout (layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
    setParam (p, params::stereo, (float) static_cast<int> (StereoMode::midSide));
    setParam (p, params::key, (float) static_cast<int> (KeySource::external));
    p.prepareToPlay (48000.0, 512);
    p.getLearn().start();
    auto x = programme (8.1, -24.0);
    juce::MidiBuffer midi;
    for (size_t at = 0; at + 512 <= x.size(); at += 512)
    {
        juce::AudioBuffer<float> b (1, 512);
        b.copyFrom (0, 0, x.data() + at, 512);
        p.processBlock (b, midi);
    }
    finish (p);
    CHECK (p.getLearn().state() == LearnState::learned);
}

TEST_CASE ("Learn: Threshold stays when every one gives more than Target, or Target is Range itself", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);

    p.getLearn().start();
    play (p, measure::sine (1000.0, (int) (8.1 * 48000.0), 48000.0, 10.0));
    finish (p);
    CHECK (p.getLearn().state() == LearnState::tooMuch);
    CHECK (p.getLearn().result().reductionDb > 10.0);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));

    // Quiet, then loud: every frame that counts comes long after the attack, so the mean lands on Range itself,
    // and a Range a hair over Target would be met only by a Threshold far under everything.
    auto steps = programme (4.1, -30.0);
    const auto loud = programme (4.1, -12.0);
    steps.insert (steps.end(), loud.begin(), loud.end());
    for (const auto range : { 3.0f, 3.03f, 6.0f })
        for (const auto model : { Model::clean, Model::fet, Model::vca })
        {
            CAPTURE (range, (int) model);
            setParam (p, params::range, range);
            setParam (p, params::target, std::floor (range));
            setParam (p, params::model, (float) static_cast<int> (model));
            p.getLearn().start();
            play (p, steps);
            finish (p);
            CHECK (p.getLearn().state() == LearnState::outOfReach);
            CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
        }
}

TEST_CASE ("Learn: a session restored off the message thread is never answered by a capture from before it", "[learn][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    setParam (p, params::threshold, -40.0f);
    const auto saved = stateOf (p);
    setParam (p, params::threshold, -18.0f);

    p.getLearn().start();
    play (p, programme (8.1, -24.0));
    std::thread ([&] { p.setStateInformation (saved.getData(), (int) saved.getSize()); }).join();
    // Learn's timer may tick before the message that clears the history arrives.
    p.getLearn().service();
    CHECK (p.getLearn().state() == LearnState::idle);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-40.0, 0.006));
}

TEST_CASE ("Learn: cancelled it sets nothing, and without audio it says it waits", "[learn]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (48000.0, 512);
    auto& learn = p.getLearn();

    learn.start();
    learn.service();
    CHECK_FALSE (learn.isWaitingForAudio());
    juce::Thread::sleep ((int) LearnControl::waitingAfterMs + 50);
    learn.service();
    CHECK (learn.isWaitingForAudio());
    play (p, programme (0.1, -24.0));
    learn.service();
    CHECK_FALSE (learn.isWaitingForAudio());

    learn.cancel();
    CHECK (learn.state() == LearnState::idle);
    play (p, programme (8.1, -24.0));
    learn.service();
    CHECK (learn.state() == LearnState::idle);
    CHECK_THAT ((double) plainValue (p, params::threshold), WithinAbs (-18.0, 0.006));
}
