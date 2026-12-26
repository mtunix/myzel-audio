#include "dsp/AlgorithmInfo.h"
#include "plugin/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <vector>

using namespace cerulean;

namespace
{
    void setParam (CeruleanProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.getState().getParameter (id);
        REQUIRE (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    juce::AudioProcessor::BusesLayout layout (juce::AudioChannelSet in, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    }

    struct FixedTempo final : juce::AudioPlayHead
    {
        explicit FixedTempo (double b) : bpm (b) {}
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            return info;
        }
        double bpm;
    };

    /** Seconds from the start of a 50 ms noise burst until the wet stays 60 dB under its loudest 10 ms. */
    double measuredTail (CeruleanProcessor& p, double seconds, bool lowNoise = false)
    {
        constexpr int n = 480;
        p.setPlayConfigDetails (2, 2, 48000.0, n);
        p.prepareToPlay (48000.0, n);
        setParam (p, params::wetOnly, 1.0f);

        juce::AudioBuffer<float> buffer (2, n);
        juce::MidiBuffer midi;
        juce::Random random (7);
        std::vector<double> energy;
        std::array<float, 2> lowpassed {};
        for (int block = 0; block < (int) (seconds * 100.0); ++block)
        {
            buffer.clear();
            for (int i = 0; block < 5 && i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto white = 0.5f * random.nextFloat() - 0.25f;
                    auto& low = lowpassed[(size_t) ch];
                    low += 0.02f * (white - low);   // about 150 Hz
                    buffer.setSample (ch, i, lowNoise ? 8.0f * low : white);
                }
            p.processBlock (buffer, midi);

            const auto l = (double) buffer.getRMSLevel (0, 0, n), r = (double) buffer.getRMSLevel (1, 0, n);
            energy.push_back (l * l + r * r);
        }

        const auto floor = *std::max_element (energy.begin(), energy.end()) * 1.0e-6;
        const auto last = std::find_if (energy.rbegin(), energy.rend(), [floor] (double e) { return e > floor; });
        return 0.01 * (double) std::distance (last, energy.rend());
    }
}

TEST_CASE ("Processor: mono -> stereo and stereo -> stereo only", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    using Set = juce::AudioChannelSet;

    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::mono())));
}

TEST_CASE ("Processor: a mono input gives a wide stereo tail", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    p.setBusesLayout (layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()));
    p.prepareToPlay (48000.0, 512);
    setParam (p, params::wetOnly, 1.0f);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    double sumL = 0, sumR = 0, sumLR = 0;

    for (int block = 0; block < 200; ++block)
    {
        buffer.clear();
        if (block == 0)
            buffer.setSample (0, 0, 1.0f);   // impulse on the (only) input channel
        p.processBlock (buffer, midi);

        if (block > 10)
            for (int i = 0; i < 512; ++i)
            {
                const double l = buffer.getSample (0, i), r = buffer.getSample (1, i);
                sumL += l * l; sumR += r * r; sumLR += l * r;
            }
    }

    const auto correlation = sumLR / std::sqrt (sumL * sumR);
    INFO ("L energy " << sumL << ", R energy " << sumR << ", correlation " << correlation);
    CHECK (sumL > 1.0e-6);
    CHECK (sumR > 1.0e-6);
    CHECK (std::abs (correlation) < 0.6);
}

TEST_CASE ("Processor: state round-trips", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor a;
    setParam (a, params::decay, 7.5f);
    setParam (a, params::algorithm, (float) Algorithm::halo);
    setParam (a, params::paramA, 80.0f);
    setParam (a, params::trails, 0.0f);
    setParam (a, params::echoNote, (float) NoteValue::n1_4T);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    CeruleanProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());

    for (auto* param : a.getParameters())
    {
        const auto id = dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID();
        INFO (id);
        CHECK (std::abs (b.getState().getParameter (id)->getValue() - param->getValue()) < 1.0e-6f);
    }
}

TEST_CASE ("Processor: a session keeps the Duck Amount it was saved with", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor saved;
    setParam (saved, params::duckAmount, 12.0f);

    juce::MemoryBlock state;
    saved.getStateInformation (state);

    CeruleanProcessor restored;
    CHECK (std::abs (restored.readSettings (120.0).duckAmountDb - 3.0f) < 1.0e-6f);
    restored.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (std::abs (restored.readSettings (120.0).duckAmountDb - 12.0f) < 1.0e-3f);
}

TEST_CASE ("Processor: restoring a state undoes raw host values on switches", "[processor]")
{
    // Hosts (and pluginval) may set a bool to any value, e.g. 0.76. The session says 1, so
    // restoring it must give exactly 1, although 0.76 already "means" on.
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    juce::MemoryBlock state;
    p.getStateInformation (state);

    for (const auto* id : { params::trails, params::duck, params::freezeLayer })
    {
        auto* param = p.getState().getParameter (id);
        const auto saved = param->getValue();
        param->setValueNotifyingHost (saved > 0.5f ? 0.76f : 0.24f);

        p.setStateInformation (state.getData(), (int) state.getSize());
        INFO (id);
        CHECK (juce::exactlyEqual (param->getValue(), saved));
    }
}

TEST_CASE ("Processor: tempo sync resolves note values", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;

    setParam (p, params::preDelaySync, 1.0f);
    setParam (p, params::preDelayNote, (float) NoteValue::n1_8D);
    setParam (p, params::echoSync, 1.0f);
    setParam (p, params::echoNote, (float) NoteValue::n1_4);

    const auto atHost = p.readSettings (120.0);
    CHECK (std::abs (atHost.preDelayMs - 375.0f) < 0.01f);       // dotted eighth at 120 BPM
    CHECK (std::abs (atHost.engine.echoTimeMs - 500.0f) < 0.01f);

    setParam (p, params::bpm, 60.0f);
    const auto noHost = p.readSettings (0.0);                     // Standalone: the BPM parameter
    CHECK (std::abs (noHost.preDelayMs - 750.0f) < 0.01f);
    CHECK (std::abs (noHost.engine.echoTimeMs - 1000.0f) < 0.01f);

    setParam (p, params::echoNote, (float) NoteValue::n1_1);     // 4 s at 60 BPM: clamped
    CHECK (p.readSettings (0.0).engine.echoTimeMs <= 2500.0f);
}

TEST_CASE ("Processor: tail length follows Decay and is infinite when frozen", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    setParam (p, params::decay, 10.0f);
    CHECK (p.getTailLengthSeconds() >= 15.0);
    setParam (p, params::freeze, 1.0f);
    CHECK (std::isinf (p.getTailLengthSeconds()));
}

TEST_CASE ("Processor: Echo's tail covers its repeats, whatever Echo Time, Repeats, Decay and Tone", "[processor][tail]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto time : { 0.0f, 50.0f, 100.0f })
        for (const auto repeats : { 0.0f, 50.0f, 100.0f })
            for (const auto decay : { 0.3f, 3.0f })
                for (const auto tone : { 0.0f, params::toneRange })
                {
                    CeruleanProcessor p;
                    setParam (p, params::algorithm, (float) Algorithm::echo);
                    setParam (p, params::paramA, time);
                    setParam (p, params::paramB, repeats);
                    setParam (p, params::decay, decay);
                    setParam (p, params::tone, tone);

                    const auto needed = measuredTail (p, 30.0);
                    const auto reported = p.getTailLengthSeconds();
                    INFO ("Echo Time " << time << " %, Repeats " << repeats << " %, Decay " << decay << " s, Tone " << tone
                          << ": " << needed << " s to -60 dB, " << reported << " s reported");
                    CHECK (reported >= needed);
                    CHECK (reported <= 2.0 * needed + 2.5);
                }
}

TEST_CASE ("Processor: with Low End up the tail covers the low band, which rings longest", "[processor][tail]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto algorithm : { Algorithm::plate, Algorithm::echo })
    {
        CeruleanProcessor p;
        setParam (p, params::algorithm, (float) algorithm);
        setParam (p, params::decay, 10.0f);
        setParam (p, params::lowEnd, 2.0f);

        const auto needed = measuredTail (p, 40.0, true);
        const auto reported = p.getTailLengthSeconds();
        INFO (info (algorithm).name << ", Decay 10 s, Low End 2x: " << needed << " s to -60 dB, " << reported << " s reported");
        CHECK (reported >= needed);
        CHECK (reported <= 1.5 * needed);
    }
}

TEST_CASE ("Processor: the reported tail covers every algorithm at the ends of its characters", "[processor][tail]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    const auto check = [] (Algorithm algorithm, float decay, float a, float b, float lowEnd, double atMost)
    {
        CeruleanProcessor p;
        setParam (p, params::algorithm, (float) algorithm);
        setParam (p, params::decay, decay);
        setParam (p, params::paramA, a);
        setParam (p, params::paramB, b);
        setParam (p, params::lowEnd, lowEnd);
        setParam (p, params::size, 100.0f);

        const auto reported = p.getTailLengthSeconds();
        const auto needed = measuredTail (p, reported + 0.5, true);
        INFO (info (algorithm).name << ", Decay " << decay << " s, A " << a << " %, B " << b << " %, Low End " << lowEnd << "x: "
              << needed << " s to -60 dB, " << reported << " s reported");
        CHECK (reported >= needed);
        CHECK (reported <= atMost * needed);
    };

    // At the shortest Decay the diffusers' own ringing is all there is.
    constexpr auto anyLength = 1000.0;
    for (int algorithm = 0; algorithm < numAlgorithms; ++algorithm)
        for (const auto a : { 0.0f, 100.0f })
            for (const auto b : { 0.0f, 100.0f })
                check (static_cast<Algorithm> (algorithm), 0.1f, a, b, 2.0f, anyLength);

    // Among the worst of a survey over Decay, both characters, Low End and Size (Settled 8).
    check (Algorithm::nimbus, 0.6f, 100.0f, 100.0f, 0.5f, 1.5);
    check (Algorithm::nimbus, 2.0f, 100.0f, 100.0f, 2.0f, 1.5);
    check (Algorithm::halo, 10.0f, 100.0f, 50.0f, 1.0f, 1.75);
    check (Algorithm::halo, 10.0f, 100.0f, 50.0f, 1.5f, 1.75);
}

TEST_CASE ("Processor: the tail follows a synced Echo Time and Pre-delay at the host's last tempo", "[processor][tail]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    FixedTempo tempo (60.0);

    CeruleanProcessor echo;
    setParam (echo, params::algorithm, (float) Algorithm::echo);
    setParam (echo, params::paramB, 100.0f);
    setParam (echo, params::echoSync, 1.0f);
    setParam (echo, params::echoNote, (float) NoteValue::n1_2);    // 2 s at 60 BPM, 1 s at the BPM parameter's 120
    const auto atOwnTempo = echo.getTailLengthSeconds();
    echo.setPlayHead (&tempo);
    const auto needed = measuredTail (echo, 30.0);
    INFO ("Echo 1/2 at 60 BPM: " << needed << " s to -60 dB, " << echo.getTailLengthSeconds() << " s reported, " << atOwnTempo << " s before the host's tempo");
    CHECK (echo.getTailLengthSeconds() >= needed);
    CHECK (echo.getTailLengthSeconds() > atOwnTempo);

    CeruleanProcessor hall;
    setParam (hall, params::algorithm, (float) Algorithm::hall);
    setParam (hall, params::decay, 0.1f);
    setParam (hall, params::preDelaySync, 1.0f);
    setParam (hall, params::preDelayNote, (float) NoteValue::n1_2);
    hall.setPlayHead (&tempo);
    const auto hallNeeds = measuredTail (hall, 6.0);
    INFO ("Hall, Decay 0.1 s, 2 s pre-delay: " << hallNeeds << " s to -60 dB, " << hall.getTailLengthSeconds() << " s reported");
    CHECK (hall.getTailLengthSeconds() >= hallNeeds);
}

TEST_CASE ("Processor: preset notifications reach the chain settings", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    const auto before = p.readSettings().presetGeneration;
    p.notifyPresetLoaded();
    CHECK (p.readSettings().presetGeneration == before + 1);
}

TEST_CASE ("Processor: survives every block size and stays finite", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    p.prepareToPlay (44100.0, 4096);
    juce::MidiBuffer midi;
    juce::Random random (3);

    for (const auto n : { 1, 2, 31, 32, 33, 480, 4096 })
    {
        juce::AudioBuffer<float> buffer (2, n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 2.0f - 1.0f);
        p.processBlock (buffer, midi);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                REQUIRE (std::isfinite (buffer.getSample (ch, i)));
    }
}
