#include "support/ProcessorHelpers.h"

#include "common/plugin/SessionState.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <limits>

using namespace agate;
using namespace agate::testing;
using Catch::Matchers::WithinAbs;
using Set = juce::AudioChannelSet;

namespace
{
    constexpr unsigned allAux = 0xffu;

    /** A state's parameter value as stored (the plain value). */
    juce::var storedValue (const juce::ValueTree& state, const char* id)
    {
        return state.getChildWithProperty ("id", id).getProperty ("value");
    }
}

TEST_CASE ("Processor: identity and metadata", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    CHECK (p.getName() == "Agate");
    CHECK (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK_FALSE (p.isMidiEffect());
    CHECK (p.supportsMPE());         // Agate decodes MPE itself (src/plugin/NOTES.md, (b))
    CHECK_THAT (p.getTailLengthSeconds(), WithinAbs (0.15, 1.0e-6));    // Amp Release's default, no offsets
    CHECK (p.hasEditor());
    CHECK (p.getBypassParameter() == nullptr);

    // Record is never a main input, in CLAP or VST3.
    CHECK_FALSE (p.isInputMain (0));
    REQUIRE (p.getVST3ClientExtensions() != nullptr);
    CHECK_FALSE (p.getVST3ClientExtensions()->getPluginHasMainInput());
}

TEST_CASE ("Processor: Record in, Main out and eight aux outs, only Main on by default", "[processor][buses]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    REQUIRE (p.getBusCount (true) == 1);
    REQUIRE (p.getBusCount (false) == 9);

    CHECK (p.getBus (true, 0)->getName() == "Record");
    CHECK (p.getBus (true, 0)->getDefaultLayout() == Set::stereo());
    CHECK_FALSE (p.getBus (true, 0)->isEnabledByDefault());
    CHECK_FALSE (p.getBus (true, 0)->isEnabled());

    CHECK (p.getBus (false, 0)->getName() == "Main");
    CHECK (p.getBus (false, 0)->isMain());
    CHECK (p.getBus (false, 0)->getDefaultLayout() == Set::stereo());
    CHECK (p.getBus (false, 0)->isEnabledByDefault());

    for (int i = 1; i < 9; ++i)
    {
        INFO ("output bus " << i);
        CHECK (p.getBus (false, i)->getName() == "Out " + juce::String (i + 1));
        CHECK (p.getBus (false, i)->getDefaultLayout() == Set::stereo());
        CHECK_FALSE (p.getBus (false, i)->isEnabledByDefault());
        CHECK_FALSE (p.getBus (false, i)->isEnabled());
    }

    CHECK (p.getTotalNumInputChannels() == 0);
    CHECK (p.getTotalNumOutputChannels() == 2);
}

TEST_CASE ("Processor: Main is stereo, each aux and Record off or stereo", "[processor][buses]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto& record : { Set::disabled(), Set::stereo() })
        for (const auto aux : { 0u, 1u, 0x80u, 0x55u, allAux })
        {
            INFO ("record " << record.getDescription() << ", aux mask " << (int) aux);
            CHECK (p.checkBusesLayoutSupported (layout (record, Set::stereo(), aux)));
        }

    // Not supported: a main that is not stereo, a mono or surround aux, a mono Record.
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::disabled())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::create5point1())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));

    auto monoAux = layout (Set::disabled(), Set::stereo());
    monoAux.outputBuses.getReference (4) = Set::mono();
    CHECK_FALSE (p.checkBusesLayoutSupported (monoAux));

    auto quadAux = layout (Set::disabled(), Set::stereo());
    quadAux.outputBuses.getReference (8) = Set::quadraphonic();
    CHECK_FALSE (p.checkBusesLayoutSupported (quadAux));

    // Buses are never added or removed.
    auto fewer = layout (Set::disabled(), Set::stereo());
    fewer.outputBuses.removeLast();
    CHECK_FALSE (p.checkBusesLayoutSupported (fewer));
    auto more = layout (Set::disabled(), Set::stereo());
    more.inputBuses.add (Set::stereo());
    CHECK_FALSE (p.checkBusesLayoutSupported (more));

    // A host can switch every bus on, as the CLAP and LV2 wrappers do.
    REQUIRE (p.setBusesLayout (layout (Set::stereo(), Set::stereo(), allAux)));
    CHECK (p.getTotalNumInputChannels() == 2);
    CHECK (p.getTotalNumOutputChannels() == 18);
}

TEST_CASE ("Processor: every output is silent, whatever comes in", "[processor][silence]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& record : { Set::disabled(), Set::stereo() })
        for (const auto aux : { 0u, 0x21u, allAux })
        {
            INFO ("record " << record.getDescription() << ", aux mask " << (int) aux);
            AgateProcessor p;
            REQUIRE (p.setBusesLayout (layout (record, Set::stereo(), aux)));
            p.prepareToPlay (48000.0, 512);

            const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            for (int block = 0; block < 8; ++block)
            {
                // Noise on every channel stands for the host's input on Record and the garbage a host may
                // leave in output buffers; notes, bend, pressure and CCs arrive all the while.
                auto buffer = noise (channels, 512, 100u + (unsigned) block);
                auto midi = busyMidi (512, 7u + (unsigned) block);
                p.processBlock (buffer, midi);
                CHECK (allZero (buffer));
            }

            p.releaseResources();
        }
}

TEST_CASE ("Processor: silent at every block size, rate and parameter value", "[processor][silence]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    REQUIRE (p.setBusesLayout (layout (Set::stereo(), Set::stereo(), allAux)));

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        p.prepareToPlay (rate, 4096);
        for (const auto size : { 1, 7, 64, 512, 4096 })
        {
            INFO (rate << " Hz, " << size << " samples");
            for (auto* param : p.getParameters())
                param->setValueNotifyingHost (param->getValue() < 0.5f ? 1.0f : 0.0f);

            auto buffer = noise (18, size, (unsigned) size);
            auto midi = busyMidi (size, 3u);
            p.processBlock (buffer, midi);
            CHECK (allZero (buffer));
        }
    }
}

TEST_CASE ("Processor: a new session has an empty instrument", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    const auto instrument = p.getInstrument();
    REQUIRE (instrument.isValid());
    CHECK (instrument.getNumChildren() == 0);
    CHECK (instrument.getNumProperties() == 0);

    const auto state = treeOf (stateOf (p));
    CHECK (state.getType().toString() == "AgateState");
    CHECK ((int) state.getProperty (myzel::plugin::sessionState::versionId) == AgateProcessor::stateVersion);
    CHECK (AgateProcessor::stateVersion == 1);
    CHECK (state.getChildWithName ("Instrument").isValid());
}

TEST_CASE ("Processor: state round-trips, including the extremes", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto end : { 0.0f, 1.0f, 0.37f })
    {
        INFO ("normalised " << end);
        AgateProcessor a;
        for (auto* param : a.getParameters())
            param->setValueNotifyingHost (end);

        AgateProcessor b;
        restore (b, stateOf (a));

        for (const auto& id : params::allParameterIds())
        {
            INFO (id);
            CHECK (juce::exactlyEqual (plainValue (a, id.toRawUTF8()), plainValue (b, id.toRawUTF8())));
        }
    }
}

TEST_CASE ("Processor: the stored values are the plain ones", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    setParam (p, params::volume, -6.0f);
    setParam (p, params::filter1Cutoff, 1000.0f);
    setParam (p, params::polyMode, 2.0f);
    setParam (p, params::ampRelease, 800.0f);

    const auto state = treeOf (stateOf (p));
    CHECK_THAT ((double) storedValue (state, params::volume), WithinAbs (-6.0, 1.0e-4));
    CHECK_THAT ((double) storedValue (state, params::filter1Cutoff), WithinAbs (1000.0, 1.0e-2));
    CHECK_THAT ((double) storedValue (state, params::polyMode), WithinAbs (2.0, 1.0e-6));
    CHECK_THAT ((double) storedValue (state, params::ampRelease), WithinAbs (800.0, 1.0e-2));
}

TEST_CASE ("Processor: a reloaded state saves the same bytes", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor a;
    setParam (a, params::tune, -3.5f);
    setParam (a, params::macro4, 42.0f);
    a.getInstrument().setProperty ("name", "Test", nullptr);

    const auto first = stateOf (a);
    AgateProcessor b;
    restore (b, first);
    CHECK (stateOf (b) == first);
}

TEST_CASE ("Processor: the instrument document travels with the session, untouched", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    // M1 fills the document; whatever a session holds is kept as it is, so a newer session saved by
    // this build loses nothing.
    juce::ValueTree group ("Group", { { "name", "Kick" }, { "voices", 4 } });
    group.appendChild (juce::ValueTree ("Zone", { { "file", "kick.wav" }, { "root", 36 } }), nullptr);

    AgateProcessor a;
    a.getInstrument().setProperty ("documentVersion", 7, nullptr);
    a.getInstrument().appendChild (group.createCopy(), nullptr);

    AgateProcessor b;
    restore (b, stateOf (a));

    const auto instrument = b.getInstrument();
    CHECK ((int) instrument.getProperty ("documentVersion") == 7);
    REQUIRE (instrument.getNumChildren() == 1);
    CHECK (instrument.getChild (0).isEquivalentTo (group));

    // Exactly one instrument after the restore.
    int count = 0;
    for (const auto& child : b.getState().state)
        count += child.hasType (stateKeys::instrument) ? 1 : 0;
    CHECK (count == 1);
}

TEST_CASE ("Processor: sessions without an instrument or with missing parameters load", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    AgateProcessor source;
    setParam (source, params::glide, 250.0f);
    setParam (source, params::filter2Resonance, 60.0f);
    auto state = treeOf (stateOf (source));
    state.removeChild (state.getChildWithName (stateKeys::instrument), nullptr);
    state.removeChild (state.getChildWithProperty ("id", params::filter2Resonance), nullptr);
    state.setProperty (myzel::plugin::sessionState::versionId, 0, nullptr);

    AgateProcessor p;
    setParam (p, params::filter2Resonance, 90.0f);
    p.getInstrument().setProperty ("name", "stale", nullptr);
    restore (p, save (state));

    CHECK_THAT (plainValue (p, params::glide), WithinAbs (250.0, 1.0e-2));
    // Missing from the session: its default, not what this instance had.
    CHECK (juce::exactlyEqual (plainValue (p, params::filter2Resonance), 0.0f));
    // No instrument in the session: an empty one, not the stale one.
    REQUIRE (p.getInstrument().isValid());
    CHECK (p.getInstrument().getNumProperties() == 0);
}

TEST_CASE ("Processor: foreign or broken state is ignored", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    setParam (p, params::volume, -9.0f);
    p.getInstrument().setProperty ("name", "Kept", nullptr);
    const auto before = stateOf (p);

    restore (p, save (juce::ValueTree ("BasaltState", { { "stateVersion", 1 } })));
    CHECK (stateOf (p) == before);

    const char garbage[] = "not a state at all";
    p.setStateInformation (garbage, (int) sizeof (garbage));
    CHECK (stateOf (p) == before);

    p.setStateInformation (nullptr, 0);
    CHECK (stateOf (p) == before);
}

TEST_CASE ("Processor: a value that is not finite in a session restores as the default", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor source;
    auto state = treeOf (stateOf (source));
    state.getChildWithProperty ("id", params::tune).setProperty ("value", std::numeric_limits<double>::quiet_NaN(), nullptr);
    state.getChildWithProperty ("id", params::volume).setProperty ("value", std::numeric_limits<double>::infinity(), nullptr);

    AgateProcessor p;
    setParam (p, params::tune, 5.0f);
    setParam (p, params::volume, 6.0f);
    restore (p, save (state));

    CHECK (juce::exactlyEqual (plainValue (p, params::tune), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (p, params::volume), 0.0f));
}
