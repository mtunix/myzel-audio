#include "common/testing/ParameterTextChecks.h"
#include "dsp/Mappings.h"
#include "plugin/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

using namespace cerulean;

TEST_CASE ("Parameters: the ID set is frozen", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;

    // Saved sessions and automation refer to these: never rename or remove one.
    const juce::StringArray expected {
        "algorithm", "decay", "freeze", "preDelay", "size", "mod", "tone", "paramA", "paramB", "mix",
        "output", "duck", "wetOnly", "bypass", "lowEnd", "diffusion", "modRate", "width", "inLowCut",
        "inHighCut", "duckAmount", "duckThreshold", "duckRelease", "preDelaySync", "preDelayNote",
        "echoSync", "echoNote", "bpm", "freezeMode", "trails",
        // Added later: new IDs go on the end.
        "freezeLayer"
    };

    juce::StringArray actual;
    for (auto* param : p.getParameters())
        actual.add (dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID());

    CHECK (actual == expected);
}

TEST_CASE ("Parameters: presets store the sound, not the performance switches", "[parameters]")
{
    const auto& ids = params::soundParameterIds();
    for (const auto* excluded : { params::bypass, params::freeze, params::bpm, params::freezeMode })
    {
        INFO (excluded);
        CHECK_FALSE (ids.contains (excluded));
    }
    CHECK (ids.contains (params::algorithm));
    CHECK (ids.contains (params::trails));
}

TEST_CASE ("Parameters: defaults and mappings", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    const auto s = p.readSettings();

    CHECK (s.algorithm == Algorithm::hall);
    CHECK (std::abs (s.engine.decaySeconds - 3.0f) < 1.0e-4f);
    CHECK (std::abs (s.engine.sizeScale - 1.0f) < 1.0e-6f);
    CHECK (std::abs (s.mix - 0.35f) < 1.0e-6f);
    CHECK (s.trails);
    CHECK_FALSE (s.duck);

    // Duck Amount starts shallow: 3 dB is audible without hollowing out the wet.
    CHECK (std::abs (s.duckAmountDb - 3.0f) < 1.0e-6f);
    CHECK (p.getState().getParameter (params::duckAmount)->getCurrentValueAsText() == "-3.0 dB");

    CHECK (std::abs (dsp::maps::sizeToScale (0.0f) - 0.3f) < 1.0e-5f);
    CHECK (std::abs (dsp::maps::sizeToScale (1.0f) - 2.0f) < 1.0e-5f);

    // Decay is exponential: the middle of the knob is the geometric mean.
    auto* decay = p.getState().getParameter (params::decay);
    CHECK (std::abs (decay->convertFrom0to1 (0.5f) - std::sqrt (0.1f * 60.0f)) < 0.01f);
}

TEST_CASE ("Parameters: Param A/B read out per algorithm", "[parameters]")
{
    CHECK (params::characterText (Algorithm::halo, false, 100.0f) == "+12/+19");
    CHECK (params::characterText (Algorithm::halo, false, 0.0f) == "-12");
    CHECK (params::characterText (Algorithm::spring, false, 0.0f) == "1 spring");
    CHECK (params::characterText (Algorithm::spring, false, 100.0f) == "3 springs");
    CHECK (params::characterText (Algorithm::choir, false, 0.0f) == "A");
    CHECK (params::characterText (Algorithm::choir, false, 100.0f) == "U");
    CHECK (params::characterText (Algorithm::rise, true, 0.0f) == "Wet only");
    CHECK (params::characterText (Algorithm::echo, false, 0.0f) == "20 ms");
    CHECK (params::characterText (Algorithm::hall, true, 42.0f) == "42 %");

    for (int a = 0; a < numAlgorithms; ++a)
    {
        const auto [legendA, legendB] = params::characterLegends (static_cast<Algorithm> (a));
        CHECK (legendA.isNotEmpty());
        CHECK (legendB.isNotEmpty());
    }
}

TEST_CASE ("Parameters: what a control shows reads back as itself", "[parameters][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    myzel::testing::checkTextRoundTrips (p);

    // Param A and B as the editor shows them; a host sees the plain percentage.
    for (int a = 0; a < numAlgorithms; ++a)
        for (const auto isParamB : { false, true })
        {
            const auto algorithm = static_cast<Algorithm> (a);
            myzel::testing::checkTextRoundTrip (juce::String (info (algorithm).name) + (isParamB ? " B" : " A"),
                                                [&] (float x) { return params::characterText (algorithm, isParamB, 100.0f * x); },
                                                [&] (const juce::String& s) { return params::characterPercentFromText (algorithm, isParamB, s) / 100.0f; },
                                                { 0.5f });
        }
}

TEST_CASE ("Parameters: typed text parses with or without units, with a comma, a printed minus, in any case", "[parameters][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    CeruleanProcessor p;
    const auto minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
    const auto typed = [&p] (const char* id, const juce::String& text)
    {
        auto* rp = p.getState().getParameter (id);
        return rp->convertFrom0to1 (rp->getValueForText (text));
    };
    const auto near = [] (float a, float b) { return std::abs (a - b) <= 1.0e-3f * std::max (1.0f, std::abs (b)); };

    for (const auto* text : { "1.5", "1.5 s", "1,5 S", "1500 ms" })
        CHECK (near (typed (params::decay, text), 1.5f));
    for (const auto* text : { "250", "250 ms", "250MS", "0.25 s", "0,25 s" })
        CHECK (near (typed (params::preDelay, text), 250.0f));
    CHECK (near (typed (params::duckRelease, "1.20 s"), 1200.0f));
    for (const auto* text : { "1500", "1500 Hz", "1.5k", "1,5 KHZ", "1,500 Hz" })
        CHECK (near (typed (params::inHighCut, text), 1500.0f));
    CHECK (near (typed (params::inLowCut, "OFF"), params::inLowCutMinHz));
    CHECK (near (typed (params::inLowCut, "20 Hz"), params::inLowCutMinHz));
    CHECK (near (typed (params::inHighCut, "off"), params::inHighCutMaxHz));
    CHECK (near (typed (params::tone, "dark 3,5"), -3.5f));
    CHECK (near (typed (params::tone, minus + "3.5"), -3.5f));
    CHECK (near (typed (params::tone, "FLAT"), 0.0f));
    CHECK (near (typed (params::output, "-3,5"), -3.5f));
    CHECK (near (typed (params::output, minus + "3.5 dB"), -3.5f));
    CHECK (near (typed (params::duckAmount, "-6.0 dB"), 6.0f));
    CHECK (near (typed (params::duckAmount, "6"), 6.0f));
    CHECK (near (typed (params::lowEnd, "1,50X"), 1.5f));
    CHECK (near (params::characterPercentFromText (Algorithm::hall, false, "35,5 %"), 35.5f));
}
