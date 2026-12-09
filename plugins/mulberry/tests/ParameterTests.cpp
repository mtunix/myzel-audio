#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace mulberry;

TEST_CASE ("Parameters: the ID set is frozen", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;

    // Saved sessions and automation refer to these: never rename or remove one.
    juce::StringArray expected {
        "machine", "mode", "time", "sync", "note", "hold", "feedback", "drive", "wobble", "diffuse",
        "lowCut", "highCut", "paramA", "paramB", "timeRight", "noteRight", "width", "steps", "mix",
        "output", "duck", "wetOnly", "bypass", "groove", "feel", "crossFeed", "panRule", "wobbleRate",
        "wobbleShape", "noise", "driveCircuit", "trails", "duckAmount", "duckThreshold", "duckRelease", "bpm", "holdMode"
    };
    for (int i = 1; i <= 16; ++i)
        expected.add ("step" + juce::String (i));
    expected.add ("clear");

    juce::StringArray actual;
    for (auto* param : p.getParameters())
        actual.add (dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID());

    CHECK (actual == expected);
}

TEST_CASE ("Parameters: presets store the sound, not the performance switches", "[parameters]")
{
    const auto& ids = params::soundParameterIds();
    for (const auto* excluded : { params::bypass, params::hold, params::bpm, params::holdMode, params::clear })
    {
        INFO (excluded);
        CHECK_FALSE (ids.contains (excluded));
    }
    CHECK (ids.contains (params::machine));
    CHECK (ids.contains (params::driveCircuit));
    CHECK (ids.contains ("step16"));
}

TEST_CASE ("Parameters: Circuit is By machine, then each circuit by its name", "[parameters]")
{
    using dsp::drive::Circuit;
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    auto* circuit = dynamic_cast<juce::AudioParameterChoice*> (p.getState().getParameter (params::driveCircuit));
    REQUIRE (circuit != nullptr);

    CHECK (circuit->choices == juce::StringArray { "By machine", "Desk", "Class A", "Valve" });
    CHECK (circuit->getName (32) == "Circuit");
    CHECK (circuit->isAutomatable());
    CHECK (circuit->getIndex() == 0);
    CHECK (p.readSettings (120.0).driveCircuit < 0);

    for (const auto& [name, expected] : { std::pair { "Desk", Circuit::desk }, std::pair { "Class A", Circuit::classA },
                                          std::pair { "Valve", Circuit::valve } })
    {
        INFO (name);
        const auto index = circuit->choices.indexOf (name);
        REQUIRE (index > 0);
        circuit->setValueNotifyingHost (circuit->convertTo0to1 ((float) index));
        const auto s = p.readSettings (120.0);
        CHECK (s.driveCircuit == (int) expected);
        CHECK (juce::String (dsp::drive::circuitLabel (expected)) == name);
        for (const auto& m : machineInfos)
            CHECK (dsp::drive::circuitInUse (s.driveCircuit, m.machine) == expected);
    }

    // By machine: the circuit that suits the machine (PLAN.md, Drive stage).
    circuit->setValueNotifyingHost (circuit->convertTo0to1 (0.0f));
    const auto byMachine = p.readSettings (120.0).driveCircuit;
    for (const auto& [m, expected] : { std::pair { Machine::clean, Circuit::desk }, std::pair { Machine::rack, Circuit::desk },
                                       std::pair { Machine::reel, Circuit::desk }, std::pair { Machine::bucket, Circuit::classA },
                                       std::pair { Machine::loop, Circuit::classA }, std::pair { Machine::oilCan, Circuit::valve },
                                       std::pair { Machine::drum, Circuit::valve }, std::pair { Machine::delta, Circuit::desk } })
    {
        INFO (info (m).name);
        CHECK (dsp::drive::circuitFor (m) == expected);
        CHECK (dsp::drive::circuitInUse (byMachine, m) == expected);
    }

    // Typed: every choice by name, any case, spaces optional; nothing else.
    for (int i = 0; i < circuit->choices.size(); ++i)
    {
        CHECK (params::driveCircuitFromText (circuit->choices[i]) == i);
        CHECK (params::driveCircuitFromText (circuit->choices[i].toUpperCase().removeCharacters (" ")) == i);
    }
    CHECK (params::driveCircuitFromText (" class a ") == 2);
    CHECK (params::driveCircuitFromText ("machine") == 0);
    for (const auto* refused : { "", "Fuzz", "2", "by", "class", "valves" })
        CHECK (params::driveCircuitFromText (refused) == -1);
}

TEST_CASE ("Parameters: defaults are Reel, Single, 1/8D synced", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    const auto s = p.readSettings (120.0);

    CHECK (s.machine == Machine::reel);
    CHECK (s.plan.mode == Mode::single);
    CHECK (std::abs (s.timeMs[0] - 375.0f) < 1.0e-3f);
    CHECK (std::abs (s.feedback - 0.35f) < 1.0e-6f);
    CHECK (s.noise == 0.0f);
    CHECK (s.trails);
    CHECK (std::abs (maps::wobbleScale (s.wobble) - 1.0f) < 1.0e-6f);
    CHECK_FALSE (s.duck);

    // Duck Amount starts shallow: 3 dB is audible without hollowing out the wet.
    CHECK (std::abs (s.duckAmountDb - 3.0f) < 1.0e-6f);
    CHECK (p.getState().getParameter (params::duckAmount)->getCurrentValueAsText() == "-3.0 dB");

    // Time is exponential: the middle of the knob is the geometric mean.
    auto* time = p.getState().getParameter (params::time);
    CHECK (std::abs (time->convertFrom0to1 (0.5f) - std::sqrt (1.0f * 4000.0f)) < 0.01f);
}

TEST_CASE ("Parameters: note values and folding", "[parameters]")
{
    CHECK (notes::count == 21);
    CHECK (std::string (notes::names[(size_t) notes::index1_8D]) == "1/8D");
    CHECK (notes::beats (notes::index1_4) == 1.0);
    CHECK (std::abs (notes::beats (0) - 1.0 / 24.0) < 1.0e-12);     // 1/64T
    CHECK (notes::beats (20) == 6.0);                               // 1/1D
    CHECK (std::abs (notes::lengthMs (notes::index1_8D, 120.0) - 375.0) < 1.0e-9);

    // 1/1D at 60 BPM is 6 s: folded once to 3 s.
    const auto folded = notes::fold (notes::lengthMs (20, 60.0), 4000.0);
    CHECK (folded.octaves == 1);
    CHECK (std::abs (folded.ms - 3000.0) < 1.0e-9);
}

TEST_CASE ("Parameters: Param A/B read out per machine", "[parameters]")
{
    CHECK (params::characterText (Machine::reel, false, 50.0f) == "15 ips");
    CHECK (params::characterText (Machine::reel, false, 0.0f) == "7.5 ips");
    CHECK (params::characterText (Machine::reel, true, 50.0f) == "Nominal");
    CHECK (params::characterText (Machine::loop, false, 100.0f) == "1+2+3");
    CHECK (params::characterText (Machine::loop, false, 0.0f) == "1");
    CHECK (params::characterText (Machine::drum, false, 0.0f) == "1");
    CHECK (params::characterText (Machine::drum, false, 100.0f) == "1+2+3+4");
    CHECK (params::characterText (Machine::drum, true, 0.0f) == "Off");
    CHECK (params::characterText (Machine::delta, false, 0.0f) == "64k");
    CHECK (params::characterText (Machine::delta, false, 62.5f) == "256k");
    CHECK (params::characterText (Machine::delta, false, 100.0f) == "512k");
    CHECK (params::characterText (Machine::delta, true, 0.0f) == "Syllabic");
    CHECK (params::characterText (Machine::delta, true, 0.4f) == "Syllabic");
    CHECK (params::characterText (Machine::delta, true, 0.6f) == "1 %");
    CHECK (params::characterText (Machine::delta, true, 50.0f) == "50 %");
    CHECK (params::characterText (Machine::delta, true, 99.4f) == "99 %");
    CHECK (params::characterText (Machine::delta, true, 99.6f) == "Instant");
    CHECK (params::characterText (Machine::rack, false, 0.0f) == "8 bits");
    CHECK (params::characterText (Machine::rack, false, 100.0f) == "16 bits");
    CHECK (params::characterText (Machine::bucket, false, 0.0f) == "1024 stages");
    CHECK (params::characterText (Machine::bucket, false, 100.0f) == "8192 stages");
    CHECK (params::characterText (Machine::clean, true, 0.0f) == "Off");
    CHECK (params::characterText (Machine::clean, true, 0.4f) == "Off");
    CHECK (params::characterText (Machine::clean, true, 0.6f) == "1 %");
    CHECK (params::characterText (Machine::clean, true, 50.0f) == "50 %");
    CHECK (params::characterText (Machine::clean, true, 99.5f) == "99 %");
    CHECK (params::characterText (Machine::clean, true, 99.6f) == "Reverse");
    CHECK (params::characterText (Machine::clean, true, 100.0f) == "Reverse");

    // Typed values find their position; Clean's Off and Reverse are its exact ends.
    CHECK (params::characterPercentFromText (Machine::clean, true, "off") == Catch::Approx (0.0f));
    CHECK (params::characterPercentFromText (Machine::clean, true, "Reverse") == Catch::Approx (100.0f));
    CHECK (params::characterPercentFromText (Machine::clean, true, "35 %") == Catch::Approx (35.0f));
    CHECK (params::characterPercentFromText (Machine::clean, true, "35") == Catch::Approx (35.0f));
    CHECK (params::characterPercentFromText (Machine::clean, true, "backwards") < 0.0f);
    CHECK (character::bits (params::characterPercentFromText (Machine::rack, false, "12") / 100.0f) == 12);
    CHECK (character::speedIps (params::characterPercentFromText (Machine::reel, false, "30 ips") / 100.0f) == 30.0f);
    CHECK (character::headMask (params::characterPercentFromText (Machine::loop, false, "2+3") / 100.0f) == 0b110);
    CHECK (character::drumHeadMask (params::characterPercentFromText (Machine::drum, false, "1+3+4") / 100.0f) == 0b1101);
    CHECK (character::drumHeadMask (params::characterPercentFromText (Machine::drum, false, "4") / 100.0f) == 0b1000);
    CHECK (character::memoryBits (params::characterPercentFromText (Machine::delta, false, "128k") / 100.0f) == 131072);
    CHECK (character::memoryBits (params::characterPercentFromText (Machine::delta, false, "512") / 100.0f) == 524288);
    CHECK (character::memoryBits (params::characterPercentFromText (Machine::delta, false, "64k bits") / 100.0f) == 65536);
    CHECK (character::adapt (params::characterPercentFromText (Machine::delta, true, "syllabic") / 100.0f) == 0.0f);
    CHECK (character::adapt (params::characterPercentFromText (Machine::delta, true, "Instant") / 100.0f) == 1.0f);
    CHECK (params::characterPercentFromText (Machine::oilCan, true, "42 %") == 42.0f);
    CHECK (params::characterPercentFromText (Machine::oilCan, true, "nonsense") < 0.0f);
}
