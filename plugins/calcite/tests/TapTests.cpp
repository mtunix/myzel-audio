// Calcite Tap: metadata, buses, silence on every path, its session state (PLAN.md, The two plugins).

#include "dsp/link/LinkId.h"
#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;

TEST_CASE ("Tap: metadata, no parameters", "[tap]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;

    CHECK (p.getName() == "Calcite Tap");
    CHECK_FALSE (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK_FALSE (p.isMidiEffect());
    CHECK (juce::exactlyEqual (p.getTailLengthSeconds(), 0.0));
    CHECK (p.hasEditor());
    CHECK (p.getParameters().isEmpty());
    CHECK (p.getBypassParameter() == nullptr);
    CHECK (p.getLatencySamples() == 0);
}

TEST_CASE ("Tap: buses are Input and Output, mono -> mono or stereo -> stereo", "[tap][buses]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;

    REQUIRE (p.getBusCount (true) == 1);
    REQUIRE (p.getBusCount (false) == 1);
    CHECK (p.getBus (true, 0)->getName() == "Input");
    CHECK (p.getBus (false, 0)->getName() == "Output");
    CHECK (p.getBus (false, 0)->getDefaultLayout() == Set::stereo());

    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1(), Set::create5point1())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::disabled(), Set::disabled())));

    auto withKey = layout (Set::stereo(), Set::stereo());
    withKey.inputBuses.add (Set::stereo());
    CHECK_FALSE (p.checkBusesLayoutSupported (withKey));
    CHECK_FALSE (p.canAddBus (true));
}

TEST_CASE ("Tap: the output is exactly 0, every layout, rate, block size, bypassed or not, live or rendering", "[tap][silence]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 64 }, { 4096 }, randomBlockSizes (3u) })
                for (const auto offline : { false, true })
                {
                    INFO (main.getDescription() << ", " << rate << " Hz, first block " << sizes.front() << (offline ? ", rendering" : ""));
                    TapProcessor p;
                    REQUIRE (p.setBusesLayout (layout (main, main)));
                    p.setNonRealtime (offline);
                    p.prepareToPlay (rate, 4096);

                    const auto in = noise (main.size(), 12000, 11u);
                    CHECK (silent (run (p, in, sizes)));
                    CHECK (silent (run (in, sizes, [&p] (auto& block, auto& midi) { p.processBlockBypassed (block, midi); })));
                }
}

TEST_CASE ("Tap: denormals, infinities and NaN in, still exactly 0 out", "[tap][silence]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;
    p.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> in (2, 4);
    in.setSample (0, 0, std::numeric_limits<float>::denorm_min());
    in.setSample (0, 1, std::numeric_limits<float>::infinity());
    in.setSample (1, 2, std::numeric_limits<float>::quiet_NaN());
    in.setSample (1, 3, -0.0f);

    CHECK (silent (run (p, in, { 4 })));
}

TEST_CASE ("Tap: a new Tap is called Reference and has a fresh link ID", "[tap][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::set<juce::String> ids;

    for (int i = 0; i < 200; ++i)
    {
        TapProcessor p;
        CHECK (p.getTapName() == "Reference");
        REQUIRE (link::isValidId (p.getLinkId()));
        ids.insert (p.getLinkId());
    }

    CHECK (ids.size() == 200);
}

TEST_CASE ("Tap: names are trimmed to one line of at most 64 characters, never empty", "[tap][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;

    p.setTapName ("  Drums ref  ");
    CHECK (p.getTapName() == "Drums ref");
    p.setTapName ("Two\nlines\t");
    CHECK (p.getTapName() == "Twolines");
    p.setTapName ("   ");
    CHECK (p.getTapName() == "Reference");
    p.setTapName (juce::String::repeatedString ("x", 100));
    CHECK (p.getTapName().length() == tapState::maxNameLength);
}

TEST_CASE ("Tap: the name and link ID round-trip through the session", "[tap][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock saved;
    juce::String id;

    {
        TapProcessor a;
        a.setTapName ("Album master");
        saved = stateOf (a);
        id = a.getLinkId();
    }

    const auto tree = treeOf (saved);
    CHECK (tree.hasType (tapState::stateTag));
    CHECK ((int) tree.getProperty ("stateVersion") == TapProcessor::stateVersion);
    CHECK (tree.getProperty (tapState::name).toString() == "Album master");
    CHECK (tree.getProperty (tapState::linkId).toString() == id);

    // The session reopened: the Tap that saved it is gone.
    TapProcessor b;
    restore (b, saved);
    CHECK (b.getTapName() == "Album master");
    CHECK (b.getLinkId() == id);
    CHECK (stateOf (b) == saved);
}

TEST_CASE ("Tap: a copy of a live Tap (a duplicated track) takes a link ID of its own", "[tap][state][pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor original;
    original.setTapName ("Album master");

    TapProcessor copy;
    restore (copy, stateOf (original));
    CHECK (copy.getTapName() == "Album master");
    CHECK (link::isValidId (copy.getLinkId()));
    CHECK (copy.getLinkId() != original.getLinkId());
    CHECK (treeOf (stateOf (copy)).getProperty (tapState::linkId).toString() == copy.getLinkId());
}

TEST_CASE ("Tap: a damaged session keeps the Tap's own link ID and a usable name", "[tap][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor source;
    auto tree = treeOf (stateOf (source));

    for (const auto& badId : { juce::String(), juce::String ("xyz"), juce::String ("0123456789ABCDEF"), juce::String ("0123456789abcdef0"), juce::String ("0000000000000000") })
    {
        INFO ("ID \"" << badId << "\"");
        tree.setProperty (tapState::linkId, badId, nullptr);
        tree.setProperty (tapState::name, "", nullptr);

        TapProcessor p;
        const auto own = p.getLinkId();
        restore (p, save (tree));
        CHECK (p.getLinkId() == own);
        CHECK (p.getTapName() == "Reference");
    }
}

TEST_CASE ("Tap: foreign or broken state is ignored", "[tap][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor p;
    p.setTapName ("Mine");
    const auto before = stateOf (p);

    SwitchProcessor other;
    restore (p, stateOf (other));
    CHECK (stateOf (p) == before);

    const char garbage[] = "not a state at all";
    p.setStateInformation (garbage, (int) sizeof garbage);
    p.setStateInformation (nullptr, 0);
    CHECK (stateOf (p) == before);
}
