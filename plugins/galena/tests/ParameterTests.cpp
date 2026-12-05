#include "support/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;

// Everything here is frozen with the IDs (PLAN.md, Parameter IDs): hosts store automation as
// normalised values and sessions as plain ones, so a range, step, default or choice list that
// moves changes every saved session. The expected values are written out, never read from the
// layout, so that any change fails here.

namespace
{
    juce::RangedAudioParameter& parameter (GalenaProcessor& p, const char* id)
    {
        auto* rp = p.getState().getParameter (id);
        REQUIRE (rp != nullptr);
        return *rp;
    }

    float defaultOf (GalenaProcessor& p, const char* id)
    {
        auto& rp = parameter (p, id);
        return rp.convertFrom0to1 (rp.getDefaultValue());
    }

    juce::String textAt (GalenaProcessor& p, const char* id, float plain)
    {
        auto& rp = parameter (p, id);
        return rp.getText (rp.convertTo0to1 (plain), 32);
    }

    float valueForText (GalenaProcessor& p, const char* id, const juce::String& text)
    {
        auto& rp = parameter (p, id);
        return rp.convertFrom0to1 (rp.getValueForText (text));
    }

    struct Continuous
    {
        const char* id;
        const char* name;
        float min, max, defaultValue;
    };

    struct Switch
    {
        const char* id;
        const char* name;
        bool defaultValue;
    };

    // PLAN.md, Controls and Parameter IDs.
    const std::vector<Continuous> continuous {
        { params::ceiling, "Ceiling", -24.0f, 0.0f,  0.0f },
        { params::output,  "Output",  -24.0f, 24.0f, 0.0f },
    };

    const std::vector<Switch> switches {
        { params::autoGain, "Auto Gain", true  },
        { params::delta,    "Delta",     false },
        { params::bypass,   "Bypass",    false },
    };
}

TEST_CASE ("Parameters: the ID set is frozen, in the plan's order, with its host names", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    // PLAN.md, Parameter IDs, in its order. Sessions and automation refer to these: never rename or remove one.
    const juce::StringArray expected { "ceiling", "mode", "autoGain", "output", "delta", "bypass" };
    const juce::StringArray names { "Ceiling", "Mode", "Auto Gain", "Output", "Delta", "Bypass" };

    juce::StringArray actual, actualNames;
    for (auto* param : p.getParameters())
    {
        actual.add (idOf (param));
        actualNames.add (param->getName (64));
    }

    CHECK (actual == expected);
    CHECK (actualNames == names);
    CHECK (params::allParameterIds() == expected);

    for (auto* param : p.getParameters())
    {
        INFO (idOf (param));
        CHECK (dynamic_cast<juce::RangedAudioParameter*> (param)->getVersionHint() == 1);
        CHECK (param->isAutomatable());
    }

    // Every parameter is covered by exactly one table above, or is Mode.
    CHECK (continuous.size() + switches.size() + 1 == (size_t) expected.size());

    // Saved in sessions and preset files.
    CHECK (juce::String (params::stateTag) == "GalenaState");
    CHECK (juce::String (params::presetTag) == "GalenaPreset");
    CHECK (p.getState().state.getType().toString() == "GalenaState");
}

TEST_CASE ("Parameters: the oversampling state is not a host parameter", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    for (const auto* id : { "osLive", "osRender", "osFilter", "live", "render", "filter", "oversampling", "latency" })
    {
        INFO (id);
        CHECK (p.getState().getParameter (id) == nullptr);
    }
}

TEST_CASE ("Parameters: presets store the sound, not Delta or Bypass", "[parameters]")
{
    const juce::StringArray expected { "ceiling", "mode", "autoGain", "output" };
    CHECK (params::soundParameterIds() == expected);
}

TEST_CASE ("Parameters: ranges, defaults, 0.1 dB steps and the choice list", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    for (const auto& c : continuous)
    {
        INFO (c.id);
        auto* rp = dynamic_cast<juce::AudioParameterFloat*> (&parameter (p, c.id));
        REQUIRE (rp != nullptr);
        CHECK (rp->getName (64) == c.name);
        CHECK (juce::exactlyEqual (rp->range.start, c.min));
        CHECK (juce::exactlyEqual (rp->range.end, c.max));
        CHECK (juce::exactlyEqual (rp->range.interval, 0.1f));
        CHECK (juce::exactlyEqual (rp->range.skew, 1.0f));
        CHECK (juce::exactlyEqual (defaultOf (p, c.id), c.defaultValue));
        CHECK (juce::exactlyEqual (rp->get(), c.defaultValue));
        CHECK (rp->getLabel() == "dB");
        CHECK (juce::exactlyEqual (rp->convertFrom0to1 (0.0f), c.min));
        CHECK (juce::exactlyEqual (rp->convertFrom0to1 (1.0f), c.max));

        // Linear in dB, every position on a 0.1 dB step.
        for (int k = 0; k <= 1000; ++k)
        {
            const auto x = (float) k / 1000.0f;
            const auto v = (double) rp->convertFrom0to1 (x);
            const auto expected = std::round ((c.min + x * (c.max - c.min)) * 10.0) / 10.0;
            INFO ("x = " << x);
            REQUIRE_THAT (v, WithinAbs (expected, 1.0e-5));
        }
    }

    auto* mode = dynamic_cast<juce::AudioParameterChoice*> (&parameter (p, params::mode));
    REQUIRE (mode != nullptr);
    CHECK (mode->getName (64) == "Mode");
    CHECK (mode->choices == juce::StringArray { "Hard", "Soft", "Smooth", "Warm" });
    CHECK (mode->getIndex() == 1);
    CHECK (juce::exactlyEqual (defaultOf (p, params::mode), 1.0f));

    // The enum the DSP reads is the choice's index.
    CHECK (params::modeNames().size() == numModes);
    CHECK (params::modeNames()[(int) Mode::hard] == "Hard");
    CHECK (params::modeNames()[(int) Mode::soft] == "Soft");
    CHECK (params::modeNames()[(int) Mode::smooth] == "Smooth");
    CHECK (params::modeNames()[(int) Mode::warm] == "Warm");

    for (const auto& s : switches)
    {
        INFO (s.id);
        auto* rp = dynamic_cast<juce::AudioParameterBool*> (&parameter (p, s.id));
        REQUIRE (rp != nullptr);
        CHECK (rp->getName (64) == s.name);
        CHECK (rp->get() == s.defaultValue);
        CHECK (parameter (p, s.id).getText (0.0f, 32) == "Off");
        CHECK (parameter (p, s.id).getText (1.0f, 32) == "On");
    }
}

TEST_CASE ("Parameters: 0 dB is exact where it is the default, the midpoint or typed", "[parameters]")
{
    // Output is bit-transparent only at exactly 0 dB, and the Ceiling clips nothing only there.
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    CHECK (juce::exactlyEqual (parameter (p, params::output).convertFrom0to1 (0.5f), 0.0f));
    CHECK (juce::exactlyEqual (parameter (p, params::ceiling).convertFrom0to1 (1.0f), 0.0f));
    for (const auto* id : { params::ceiling, params::output })
        for (const auto* text : { "0", "0.0 dB", "-0", "+0.0", "0,0" })
        {
            INFO (id << " '" << text << "'");
            CHECK (juce::exactlyEqual (valueForText (p, id, text), 0.0f));
        }
}

TEST_CASE ("Parameters: read-outs and typed values", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;

    CHECK (textAt (p, params::ceiling, 0.0f) == "0.0 dB");
    CHECK (textAt (p, params::ceiling, -6.0f) == "-6.0 dB");
    CHECK (textAt (p, params::ceiling, -0.1f) == "-0.1 dB");
    CHECK (textAt (p, params::ceiling, -24.0f) == "-24.0 dB");
    CHECK (textAt (p, params::output, 0.0f) == "0.0 dB");
    CHECK (textAt (p, params::output, 3.5f) == "+3.5 dB");
    CHECK (textAt (p, params::output, -12.3f) == "-12.3 dB");
    CHECK (textAt (p, params::output, 24.0f) == "+24.0 dB");
    CHECK (textAt (p, params::mode, 0.0f) == "Hard");
    CHECK (textAt (p, params::mode, 3.0f) == "Warm");

    // Typed values snap to the 0.1 dB step and clamp to the range.
    CHECK_THAT (valueForText (p, params::ceiling, "-6"), WithinAbs (-6.0, 1.0e-5));
    CHECK_THAT (valueForText (p, params::ceiling, "-6.04 dB"), WithinAbs (-6.0, 1.0e-5));
    CHECK_THAT (valueForText (p, params::ceiling, "-30"), WithinAbs (-24.0, 1.0e-5));
    CHECK (juce::exactlyEqual (valueForText (p, params::ceiling, "3"), 0.0f));
    CHECK_THAT (valueForText (p, params::output, "+2,5"), WithinAbs (2.5, 1.0e-5));
    CHECK_THAT (valueForText (p, params::output, "-7.26"), WithinAbs (-7.3, 1.0e-5));

    // The minus sign the docs print (U+2212).
    const auto minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
    CHECK_THAT (valueForText (p, params::ceiling, minus + "9 dB"), WithinAbs (-9.0, 1.0e-5));

    // Text that does not parse, or could be misread, leaves the value where it is.
    setParam (p, params::output, -4.0f);
    for (const auto* text : { "loud", "", "-", "+", "1e1", "1.2.3", "4,500" })
    {
        INFO ("'" << text << "'");
        CHECK_THAT (valueForText (p, params::output, text), WithinAbs (-4.0, 1.0e-5));
    }

    // Switches take on/off, 1/0, true/false; anything else leaves them alone.
    for (const auto& sw : switches)
        for (const auto value : { false, true })
        {
            INFO (sw.id << " at " << (value ? "on" : "off"));
            setParam (p, sw.id, value ? 1.0f : 0.0f);
            for (const auto* text : { "maybe", "", "2", "-1", "yes", "no" })
            {
                INFO ("'" << text << "'");
                CHECK (juce::exactlyEqual (valueForText (p, sw.id, text), value ? 1.0f : 0.0f));
            }
            for (const auto* text : { "on", "1", "TRUE", " On " })
                CHECK (juce::exactlyEqual (valueForText (p, sw.id, text), 1.0f));
            for (const auto* text : { "off", "0", "false", "Off" })
                CHECK (juce::exactlyEqual (valueForText (p, sw.id, text), 0.0f));
        }
}

TEST_CASE ("Parameters: every read-out parses back to itself, and 0.0 dB means exactly 0", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    GalenaProcessor p;
    constexpr int steps = 20000;

    for (const auto& c : continuous)
    {
        auto& rp = parameter (p, c.id);
        auto mismatches = 0, zeros = 0;

        for (int k = 0; k <= steps; ++k)
        {
            const auto x = (float) k / (float) steps;
            const auto text = rp.getText (x, 32);
            const auto back = rp.getText (rp.getValueForText (text), 32);

            if (back != text && ++mismatches <= 5)
                FAIL_CHECK (c.id << " at " << rp.convertFrom0to1 (x) << ": '" << text << "' reads back as '" << back << "'");

            if (text == "0.0 dB")
            {
                ++zeros;
                INFO (c.id << " at x = " << x);
                CHECK (juce::exactlyEqual (rp.convertFrom0to1 (x), 0.0f));
            }
            else
            {
                INFO (c.id << " at x = " << x << ": '" << text << "'");
                CHECK_FALSE (juce::exactlyEqual (rp.convertFrom0to1 (x), 0.0f));
            }
        }

        INFO (c.id);
        CHECK (mismatches == 0);
        CHECK (zeros > 0);
    }
}
