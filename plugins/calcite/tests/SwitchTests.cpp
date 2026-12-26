// Calcite Switch: parameters, buses, identity on Mix, its session state (PLAN.md, The two plugins).

#include "common/testing/ParameterTextChecks.h"
#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Switch: metadata", "[switch]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;

    CHECK (p.getName() == "Calcite Switch");
    CHECK_FALSE (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK_FALSE (p.isMidiEffect());
    CHECK (juce::exactlyEqual (p.getTailLengthSeconds(), 0.0));
    CHECK (p.hasEditor());
    CHECK (p.getBypassParameter() == p.getState().getParameter (params::bypass));
    CHECK (p.getLatencySamples() == 0);
}

TEST_CASE ("Switch: the frozen parameter IDs, order, names, ranges and defaults", "[switch][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    const auto& list = p.getParameters();

    REQUIRE (list.size() == params::allParameterIds().size());
    for (int i = 0; i < list.size(); ++i)
        CHECK (idOf (list[i]) == params::allParameterIds()[i]);
    juce::StringArray expected { "listen", "reference", "match" };
    for (int k = 1; k <= 16; ++k)
        expected.add ("trim" + juce::String (k));
    expected.add ("bypass");
    CHECK (params::allParameterIds() == expected);

    auto& s = p.getState();
    CHECK (s.getParameter (params::listen)->getName (64) == "Listen");
    CHECK (s.getParameter (params::reference)->getName (64) == "Reference");
    CHECK (s.getParameter (params::match)->getName (64) == "Match");
    CHECK (s.getParameter (params::bypass)->getName (64) == "Bypass");

    CHECK (juce::exactlyEqual (plainValue (s, params::listen), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (s, params::reference), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (s, params::match), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (s, params::bypass), 0.0f));
    CHECK (s.getParameter (params::reference)->getNumSteps() == 16);

    for (int k = 0; k < SwitchProcessor::numReferences; ++k)
    {
        CHECK (s.getParameter (params::trims[k])->getName (64) == "Trim " + juce::String (k + 1));
        CHECK (juce::exactlyEqual (plainValue (s, params::trims[k]), 0.0f));
        const auto& trim = s.getParameter (params::trims[k])->getNormalisableRange();
        CHECK (juce::exactlyEqual (trim.start, -12.0f));
        CHECK (juce::exactlyEqual (trim.end, 12.0f));
        CHECK (juce::exactlyEqual (trim.interval, 0.1f));
        CHECK (juce::exactlyEqual (trim.skew, 1.0f));
    }

    for (auto* param : list)
    {
        const auto id = idOf (param);
        const auto slotParameter = id == params::reference || id.startsWith ("trim");
        CHECK (dynamic_cast<juce::RangedAudioParameter*> (param)->getVersionHint() == (slotParameter ? params::slotsVersionHint : params::versionHint));
    }
}

TEST_CASE ("Switch: read-outs and typed values", "[switch][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    auto* listen = p.getState().getParameter (params::listen);
    auto* match = p.getState().getParameter (params::match);
    auto* trim = p.getState().getParameter (params::trims[0]);

    CHECK (listen->getText (0.0f, 32) == "Mix");
    CHECK (listen->getText (1.0f, 32) == "Reference");
    CHECK (juce::exactlyEqual (listen->getValueForText ("reference"), 1.0f));
    CHECK (juce::exactlyEqual (listen->getValueForText ("Mix"), 0.0f));
    auto* reference = p.getState().getParameter (params::reference);
    CHECK (reference->getText (reference->convertTo0to1 (1.0f), 32) == "Ref 2");
    CHECK (juce::exactlyEqual (reference->convertFrom0to1 (reference->getValueForText ("3")), 2.0f));
    CHECK (juce::exactlyEqual (reference->convertFrom0to1 (reference->getValueForText ("ref 1")), 0.0f));
    CHECK (match->getText (1.0f, 32) == "On");
    CHECK (match->getText (0.0f, 32) == "Off");

    CHECK (trim->getText (trim->convertTo0to1 (0.0f), 32) == "0.0 dB");
    CHECK (trim->getText (trim->convertTo0to1 (-4.3f), 32) == "-4.3 dB");
    CHECK (trim->getText (trim->convertTo0to1 (12.0f), 32) == "+12.0 dB");
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    CHECK_THAT (trim->convertFrom0to1 (trim->getValueForText (minus + "3,5 dB")), WithinAbs (-3.5, 1.0e-5));

    // Text that does not parse leaves the value where it is.
    setParam (p.getState(), params::trims[0], 2.0f);
    CHECK_THAT (trim->convertFrom0to1 (trim->getValueForText ("loud")), WithinAbs (2.0, 1.0e-5));
    CHECK (juce::exactlyEqual (listen->getValueForText ("maybe"), 0.0f));
}

TEST_CASE ("Switch: what a control shows reads back as itself", "[switch][parameters][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    myzel::testing::checkTextRoundTrips (p);
}

TEST_CASE ("Switch: buses are Input and Output, mono -> mono or stereo -> stereo", "[switch][buses]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;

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

TEST_CASE ("Switch: on Mix the output is the input bit for bit, Match on or off", "[switch][identity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            for (const auto& sizes : std::vector<std::vector<int>> { { 1 }, { 64 }, { 4096 }, randomBlockSizes (5u) })
                for (const auto match : { 0.0f, 1.0f })
                    for (const auto trim : { 0.0f, -12.0f, 7.5f })
                    {
                        INFO (main.getDescription() << ", " << rate << " Hz, first block " << sizes.front() << ", Match " << match << ", Trim " << trim);
                        SwitchProcessor p;
                        REQUIRE (p.setBusesLayout (layout (main, main)));
                        setParam (p.getState(), params::match, match);
                        setParam (p.getState(), params::trims[0], trim);
                        p.prepareToPlay (rate, 4096);

                        const auto in = noise (main.size(), 12000, 13u);
                        CHECK (identical (run (p, in, sizes), in));
                    }
}

TEST_CASE ("Switch: Match, the slot, the Trims and the slots' Taps round-trip through the session", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap, other;
    SwitchProcessor a;
    setParam (a.getState(), params::match, 1.0f);
    setParam (a.getState(), params::reference, 2.0f);
    setParam (a.getState(), params::trims[0], -3.4f);
    setParam (a.getState(), params::trims[2], 1.5f);
    a.setReferenceId (2, tap.getLinkId());
    a.setReferenceId (0, other.getLinkId());
    a.setReferenceId (1, {});
    const auto saved = stateOf (a);

    const auto tree = treeOf (saved);
    CHECK (tree.hasType (params::stateTag));
    CHECK ((int) tree.getProperty ("stateVersion") == SwitchProcessor::stateVersion);
    CHECK (tree.getProperty (params::referenceIds[2]).toString() == tap.getLinkId());
    CHECK (tree.getProperty (params::referenceIds[0]).toString() == other.getLinkId());

    SwitchProcessor b;
    restore (b, saved);
    CHECK (juce::exactlyEqual (plainValue (b.getState(), params::match), 1.0f));
    CHECK (b.getSelectedReference() == 2);
    CHECK_THAT (plainValue (b.getState(), params::trims[0]), WithinAbs (-3.4, 1.0e-5));
    CHECK_THAT (plainValue (b.getState(), params::trims[2]), WithinAbs (1.5, 1.0e-5));
    CHECK (b.getReferenceId (2) == tap.getLinkId());
    CHECK (b.getReferenceId (0) == other.getLinkId());
    CHECK (b.getReferenceId (1).isEmpty());
    CHECK (stateOf (b) == saved);
}

TEST_CASE ("Switch: a session from before the slots gives its Tap and its Trim to Ref 1", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap;
    SwitchProcessor p;
    auto tree = treeOf (stateOf (p));
    for (const auto& id : params::referenceIds)
        tree.removeProperty (id, nullptr);
    tree.setProperty (params::legacyReferenceId, tap.getLinkId(), nullptr);
    for (const auto* id : params::trims)
        tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
    tree.appendChild (juce::ValueTree ("PARAM", { { "id", params::legacyTrim }, { "value", -2.5f } }), nullptr);

    SwitchProcessor restored;
    restored.setReferenceId (0, {});
    restore (restored, save (tree));
    CHECK (restored.getReferenceId (0) == tap.getLinkId());
    CHECK_THAT (plainValue (restored.getState(), params::trims[0]), WithinAbs (-2.5, 1.0e-5));
    CHECK (juce::exactlyEqual (plainValue (restored.getState(), params::trims[1]), 0.0f));
    CHECK_FALSE (treeOf (stateOf (restored)).hasProperty (params::legacyReferenceId));
}

TEST_CASE ("Switch: a session 0.2.0 saved loads as it was and saves the same text", "[switch][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::String text (R"(<CalciteSwitchState referenceId1="0123456789abcdef" referenceId2="" referenceId3="fedcba9876543210" referenceId4="" referenceId5="" referenceId6="" referenceId7="" referenceId8="" referenceId9="" referenceId10="" referenceId11="" referenceId12="" referenceId13="" referenceId14="" referenceId15="" referenceId16="" anyTrack="1" stateVersion="1"><PARAM id="bypass" value="0.0"/><PARAM id="listen" value="0.0"/><PARAM id="match" value="1.0"/><PARAM id="reference" value="2.0"/><PARAM id="trim1" value="-3.399999618530273"/><PARAM id="trim10" value="0.0"/><PARAM id="trim11" value="0.0"/><PARAM id="trim12" value="0.0"/><PARAM id="trim13" value="0.0"/><PARAM id="trim14" value="0.0"/><PARAM id="trim15" value="0.0"/><PARAM id="trim16" value="0.0"/><PARAM id="trim2" value="0.0"/><PARAM id="trim3" value="0.0"/><PARAM id="trim4" value="0.0"/><PARAM id="trim5" value="0.0"/><PARAM id="trim6" value="0.0"/><PARAM id="trim7" value="0.0"/><PARAM id="trim8" value="0.0"/><PARAM id="trim9" value="0.0"/></CalciteSwitchState>)");
    juce::MemoryBlock saved;
    juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (text), saved);

    SwitchProcessor p;
    restore (p, saved);
    CHECK (p.getReferenceId (0) == "0123456789abcdef");
    CHECK (p.getReferenceId (1).isEmpty());
    CHECK (p.getReferenceId (2) == "fedcba9876543210");
    CHECK (p.isAnyTrack());
    CHECK (p.getSelectedReference() == 2);
    CHECK (juce::exactlyEqual (plainValue (p.getState(), params::match), 1.0f));
    CHECK_THAT (plainValue (p.getState(), params::trims[0]), WithinAbs (-3.4, 1.0e-5));
    CHECK ((stateOf (p) == saved));

    // The Taps this Switch took out of its slots: only valid IDs no slot holds, each once.
    auto tree = treeOf (saved);
    tree.setProperty (params::unplacedTaps, "00000000000000aa junk 0123456789abcdef 00000000000000aa 00000000000000bb", nullptr);
    restore (p, save (tree));
    CHECK (treeOf (stateOf (p)).getProperty (params::unplacedTaps).toString() == "00000000000000aa 00000000000000bb");
}

TEST_CASE ("Switch: a session always opens on Mix", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor a;
    setParam (a.getState(), params::listen, 1.0f);
    const auto saved = stateOf (a);

    SwitchProcessor b;
    restore (b, saved);
    CHECK (juce::exactlyEqual (plainValue (b.getState(), params::listen), 0.0f));

    // Also when this instance was on Reference before the restore.
    setParam (b.getState(), params::listen, 1.0f);
    restore (b, saved);
    CHECK (juce::exactlyEqual (plainValue (b.getState(), params::listen), 0.0f));
}

TEST_CASE ("Switch: no Tap is chosen by default, and a malformed choice is none", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    CHECK (p.getReferenceId (0).isEmpty());

    p.setReferenceId (0, "not an id");
    CHECK (p.getReferenceId (0).isEmpty());

    auto tree = treeOf (stateOf (p));
    tree.setProperty (params::referenceIds[0], "0123456789ABCDEF", nullptr);
    p.setReferenceId (0, "0123456789abcdef");
    restore (p, save (tree));
    CHECK (p.getReferenceId (0).isEmpty());
}

TEST_CASE ("Switch: a session without a parameter loads its default", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    auto tree = treeOf (stateOf (p));
    tree.removeChild (tree.getChildWithProperty ("id", params::match), nullptr);
    tree.removeChild (tree.getChildWithProperty ("id", params::trims[0]), nullptr);

    setParam (p.getState(), params::match, 1.0f);
    setParam (p.getState(), params::trims[0], 5.0f);
    restore (p, save (tree));
    CHECK (juce::exactlyEqual (plainValue (p.getState(), params::match), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (p.getState(), params::trims[0]), 0.0f));
}

TEST_CASE ("Switch: foreign or broken state is ignored", "[switch][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor p;
    setParam (p.getState(), params::trims[0], -6.0f);
    const auto before = stateOf (p);

    TapProcessor other;
    restore (p, stateOf (other));
    CHECK (stateOf (p) == before);

    const char garbage[] = "not a state at all";
    p.setStateInformation (garbage, (int) sizeof garbage);
    p.setStateInformation (nullptr, 0);
    CHECK (stateOf (p) == before);
}
