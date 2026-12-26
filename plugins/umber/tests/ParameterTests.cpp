#include "common/testing/ParameterTextChecks.h"
#include "plugin/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace umber;
using Catch::Matchers::WithinAbs;

namespace
{
    juce::RangedAudioParameter& param (UmberProcessor& p, const char* id)
    {
        auto* rp = p.getState().getParameter (id);
        REQUIRE (rp != nullptr);
        return *rp;
    }

    float defaultValue (UmberProcessor& p, const char* id)
    {
        auto& rp = param (p, id);
        return rp.convertFrom0to1 (rp.getDefaultValue());
    }
}

TEST_CASE ("All parameters exist with stable IDs", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    for (auto* id : { params::drive, params::model, params::slam, params::tone, params::lowCut,
                      params::weight, params::highCut, params::autoGain, params::mix, params::output,
                      params::quality, params::renderQuality, params::bypass, params::delta,
                      params::stereoMode, params::emphasis, params::bias, params::sideDrive })
    {
        INFO (id);
        CHECK (p.getState().getParameter (id) != nullptr);
    }

    CHECK (p.getParameters().size() == 18);
}

TEST_CASE ("Defaults are neutral and sensible", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    CHECK_THAT (defaultValue (p, params::drive), WithinAbs (3.0, 1e-4));
    CHECK_THAT (defaultValue (p, params::tone), WithinAbs (0.0, 1e-4));
    CHECK_THAT (defaultValue (p, params::output), WithinAbs (0.0, 1e-4));
    CHECK_THAT (defaultValue (p, params::mix), WithinAbs (100.0, 1e-4));
    CHECK (params::isLowCutOff (defaultValue (p, params::lowCut)));
    CHECK (params::isHighCutOff (defaultValue (p, params::highCut)));
    CHECK (defaultValue (p, params::autoGain) > 0.5f);
    CHECK (defaultValue (p, params::slam) < 0.5f);
    CHECK (defaultValue (p, params::bypass) < 0.5f);
    CHECK (defaultValue (p, params::delta) < 0.5f);
    CHECK_THAT (defaultValue (p, params::stereoMode), WithinAbs ((float) StereoMode::stereo, 1e-4));
    CHECK_THAT (defaultValue (p, params::emphasis), WithinAbs (0.0, 1e-4));
    CHECK_THAT (defaultValue (p, params::bias), WithinAbs (0.0, 1e-4));
    CHECK_THAT (defaultValue (p, params::sideDrive), WithinAbs (0.0, 1e-4));
}

TEST_CASE ("Emphasis and Bias text round-trips", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    auto& emphasis = param (p, params::emphasis);
    CHECK (emphasis.getText (0.5f, 32) == "Flat");
    CHECK (emphasis.getText (1.0f, 32) == "Highs 10.0");
    CHECK (emphasis.getText (0.0f, 32) == "Lows 10.0");
    CHECK_THAT (emphasis.convertFrom0to1 (emphasis.getValueForText ("Lows 4")), WithinAbs (-4.0, 0.01));
    CHECK_THAT (emphasis.convertFrom0to1 (emphasis.getValueForText ("flat")), WithinAbs (0.0, 0.01));

    auto& bias = param (p, params::bias);
    CHECK (bias.getText (0.5f, 32) == "Nominal");
    CHECK (bias.getText (0.75f, 32) == "Hot 5.0");
    CHECK_THAT (bias.convertFrom0to1 (bias.getValueForText ("Cold 2.5")), WithinAbs (-2.5, 0.01));

    CHECK (params::stereoModeNames() == juce::StringArray { "Stereo", "Mid", "Side", "M/S" });
}

TEST_CASE ("Stereo keeps its indices; M/S and Side Drive come after them", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    CHECK ((int) StereoMode::stereo == 0);
    CHECK ((int) StereoMode::mid == 1);
    CHECK ((int) StereoMode::side == 2);
    CHECK ((int) StereoMode::midSide == 3);

    auto* stereo = dynamic_cast<juce::AudioParameterChoice*> (&param (p, params::stereoMode));
    REQUIRE (stereo != nullptr);
    CHECK (stereo->choices.size() == 4);
    CHECK (stereo->getVersionHint() == params::versionHintV2);

    auto& sideDrive = param (p, params::sideDrive);
    CHECK (sideDrive.getVersionHint() == params::versionHintV3);
    CHECK (sideDrive.getName (32) == "Side Drive");
    CHECK_THAT (sideDrive.convertFrom0to1 (0.0f), WithinAbs (-12.0, 1e-4));
    CHECK_THAT (sideDrive.convertFrom0to1 (1.0f), WithinAbs (12.0, 1e-4));
    CHECK (sideDrive.getText (0.5f, 32) == "0.0 dB");
    CHECK (sideDrive.getText (1.0f, 32) == "+12.0 dB");
    CHECK (sideDrive.getText (0.0f, 32) == "-12.0 dB");
    CHECK_THAT (sideDrive.convertFrom0to1 (sideDrive.getValueForText ("+6 dB")), WithinAbs (6.0, 0.01));
    CHECK_THAT (sideDrive.convertFrom0to1 (sideDrive.getValueForText ("-3.5")), WithinAbs (-3.5, 0.01));
}

TEST_CASE ("Negative values parse with the printed minus and typographic dashes", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    const juce::String minus = juce::CharPointer_UTF8 ("\xe2\x88\x92"),        // U+2212, printed on the scales
                       enDash = juce::CharPointer_UTF8 ("\xe2\x80\x93"),       // U+2013
                       figureDash = juce::CharPointer_UTF8 ("\xe2\x80\x92");   // U+2012

    int negativeRanges = 0;
    for (auto* ap : p.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (ap);
        if (ranged == nullptr || ranged->getNormalisableRange().start >= 0.0f)
            continue;

        ++negativeRanges;
        const auto ascii = ranged->convertFrom0to1 (ranged->getValueForText ("-3"));
        INFO (ranged->getParameterID() << ": \"-3\" parses as " << ascii);
        CHECK_THAT (ascii, WithinAbs (-3.0, 0.01));

        for (const auto& dash : { minus, enDash, figureDash })
        {
            const auto typed = ranged->convertFrom0to1 (ranged->getValueForText (dash + "3"));
            CHECK_THAT (typed, WithinAbs (-3.0, 0.01));
        }
    }

    CHECK (negativeRanges == 5);   // Tone, Output, Emphasis, Bias, Side Drive

    auto& sideDrive = param (p, params::sideDrive);
    CHECK_THAT (sideDrive.convertFrom0to1 (sideDrive.getValueForText (minus + "6 dB")), WithinAbs (-6.0, 0.01));
    auto& output = param (p, params::output);
    CHECK_THAT (output.convertFrom0to1 (output.getValueForText (minus + "4.5 dB")), WithinAbs (-4.5, 0.01));
}

TEST_CASE ("Filter extremes display as Off and parse back", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    auto& lowCut = param (p, params::lowCut);
    CHECK (lowCut.getText (0.0f, 32) == "Off");
    CHECK (lowCut.getText (1.0f, 32) == "500 Hz");
    CHECK_THAT (lowCut.getValueForText ("off"), WithinAbs (0.0, 1e-4));
    CHECK_THAT (lowCut.convertFrom0to1 (lowCut.getValueForText ("120 Hz")), WithinAbs (120.0, 0.5));

    auto& highCut = param (p, params::highCut);
    CHECK (highCut.getText (1.0f, 32) == "Off");
    CHECK (highCut.getText (0.0f, 32) == "2.00 kHz");
    CHECK_THAT (highCut.getValueForText ("Off"), WithinAbs (1.0, 1e-4));
    CHECK_THAT (highCut.convertFrom0to1 (highCut.getValueForText ("8k")), WithinAbs (8000.0, 1.0));
}

TEST_CASE ("Tone text round-trips", "[params]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;

    auto& tone = param (p, params::tone);
    CHECK (tone.getText (0.5f, 32) == "Flat");

    for (auto text : { "Dark 4.0", "Bright 7.5", "-2.5", "3" })
    {
        INFO (text);
        const auto normalised = tone.getValueForText (text);
        const auto value = tone.convertFrom0to1 (normalised);
        const auto expected = juce::String (text).startsWith ("Dark") || juce::String (text).startsWith ("-")
                                  ? -std::abs (juce::String (text).retainCharacters ("0123456789.").getFloatValue())
                                  : juce::String (text).retainCharacters ("0123456789.").getFloatValue();
        CHECK_THAT (value, WithinAbs (expected, 0.01));
    }
}

TEST_CASE ("Model names match the enum order", "[params]")
{
    const auto names = params::modelNames();
    REQUIRE (names.size() == numModels);
    CHECK (names[static_cast<int> (Model::reel)] == "Reel");
    CHECK (names[static_cast<int> (Model::valve)] == "Valve");
    CHECK (names[static_cast<int> (Model::fuzz)] == "Fuzz");
}

TEST_CASE ("What a control shows reads back as itself", "[params][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;
    myzel::testing::checkTextRoundTrips (p);
}

TEST_CASE ("Typed text parses with a decimal comma, and just above Off reads apart from it", "[params][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    UmberProcessor p;
    const auto typed = [&p] (const char* id, const char* text) { return param (p, id).convertFrom0to1 (param (p, id).getValueForText (text)); };
    const auto shown = [&p] (const char* id, float value) { return param (p, id).getText (param (p, id).convertTo0to1 (value), 32); };

    CHECK_THAT (typed (params::output, "-3,5 dB"), WithinAbs (-3.5, 0.01));
    CHECK_THAT (typed (params::drive, "4,5"), WithinAbs (4.5, 0.01));
    CHECK_THAT (typed (params::mix, "35 %"), WithinAbs (35.0, 0.01));
    CHECK_THAT (typed (params::tone, "DARK 2,5"), WithinAbs (-2.5, 0.01));
    CHECK_THAT (typed (params::highCut, "8,5 KHZ"), WithinAbs (8500.0, 1.0));
    CHECK_THAT (typed (params::highCut, "8,500 Hz"), WithinAbs (8500.0, 1.0));
    CHECK_THAT (typed (params::lowCut, "20 Hz"), WithinAbs (params::lowCutMinHz, 1.0e-3));

    CHECK (shown (params::lowCut, 20.3f) == "20.3 Hz");
    CHECK (shown (params::lowCut, 21.0f) == "21 Hz");
    CHECK (shown (params::highCut, 19998.0f) == "19.998 kHz");
    CHECK (shown (params::output, 0.02f) == "0.0 dB");
    CHECK (shown (params::output, -0.1f) == "-0.1 dB");
}
