#include "common/testing/ParameterTextChecks.h"
#include "support/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace agate;
using namespace agate::testing;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

// Everything here is frozen with the IDs (src/plugin/NOTES.md, Parameters): hosts store automation as
// normalised values and sessions and instrument files as plain ones, so a range, mapping, default or
// choice list that moves changes every saved session. The expected values are written out, never read
// from the layout, so that any change fails here.

namespace
{
    float defaultOf (AgateProcessor& p, const char* id)
    {
        auto& rp = parameter (p, id);
        return rp.convertFrom0to1 (rp.getDefaultValue());
    }

    juce::String textAt (AgateProcessor& p, const char* id, float plain)
    {
        auto& rp = parameter (p, id);
        return rp.getText (rp.convertTo0to1 (plain), 32);
    }

    float valueForText (AgateProcessor& p, const char* id, const juce::String& text)
    {
        auto& rp = parameter (p, id);
        return rp.convertFrom0to1 (rp.getValueForText (text));
    }

    juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }

    /** What clap-juce-extensions' paramsTextToValue hands getValueForText: the UTF-8 bytes, one per character. */
    juce::String asClapWrapperReadsIt (const juce::String& text)
    {
        juce::String bytes;
        for (const auto* c = text.toRawUTF8(); *c != 0; ++c)
            bytes += juce::String::charToString ((juce::juce_wchar) (unsigned char) *c);
        return bytes;
    }

    enum class Mapping
    {
        linear,     // linear in its unit, 0.01 steps
        log,        // equal travel per octave
        skewed      // 0 … max, `centre` at half the travel (JUCE's skew: max · x^(1/skew))
    };

    struct Continuous
    {
        const char* id;
        const char* name;
        float min, max, defaultValue;
        const char* unit;
        Mapping mapping;
        float centre = 0.0f;
    };

    struct Choice
    {
        const char* id;
        const char* name;
        juce::StringArray names;
        int defaultIndex;
    };

    const std::vector<Continuous> continuous {
        { "volume",           "Volume",             -60.0f,  12.0f,    0.0f,     "dB", Mapping::linear },
        { "pan",              "Pan",                -100.0f, 100.0f,   0.0f,     "",   Mapping::linear },
        { "tune",             "Tune",               -24.0f,  24.0f,    0.0f,     "st", Mapping::linear },
        { "glide",            "Glide",              0.0f,    5000.0f,  0.0f,     "ms", Mapping::skewed, 200.0f },
        { "macro1",           "Macro 1",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro2",           "Macro 2",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro3",           "Macro 3",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro4",           "Macro 4",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro5",           "Macro 5",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro6",           "Macro 6",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro7",           "Macro 7",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "macro8",           "Macro 8",            0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "filter1Cutoff",    "Filter 1 Cutoff",    20.0f,   20000.0f, 20000.0f, "Hz", Mapping::log },
        { "filter1Resonance", "Filter 1 Resonance", 0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "filter2Cutoff",    "Filter 2 Cutoff",    20.0f,   20000.0f, 20000.0f, "Hz", Mapping::log },
        { "filter2Resonance", "Filter 2 Resonance", 0.0f,    100.0f,   0.0f,     "%",  Mapping::linear },
        { "ampAttack",        "Amp Attack",         0.0f,    20000.0f, 0.0f,     "ms", Mapping::skewed, 300.0f },
        { "ampDecay",         "Amp Decay",          0.0f,    20000.0f, 500.0f,   "ms", Mapping::skewed, 300.0f },
        { "ampSustain",       "Amp Sustain",        0.0f,    100.0f,   100.0f,   "%",  Mapping::linear },
        { "ampRelease",       "Amp Release",        0.0f,    20000.0f, 150.0f,   "ms", Mapping::skewed, 300.0f },
    };

    const std::vector<Choice> choices {
        { "polyMode", "Poly Mode", { "Poly", "Mono", "Legato" }, 0 },
        { "quality",  "Quality",   { "Draft", "Standard", "High" }, 1 },
    };
}

TEST_CASE ("Parameters: the ID set is frozen, in its order", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    // Sessions, instrument files and automation refer to these: never rename or remove one.
    const juce::StringArray expected {
        "volume", "pan", "tune", "glide", "polyMode",
        "macro1", "macro2", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8",
        "filter1Cutoff", "filter1Resonance", "filter2Cutoff", "filter2Resonance",
        "ampAttack", "ampDecay", "ampSustain", "ampRelease",
        "quality"
    };

    juce::StringArray actual;
    for (auto* param : p.getParameters())
        actual.add (idOf (param));

    CHECK (actual == expected);
    CHECK (params::allParameterIds() == expected);

    for (auto* param : p.getParameters())
        CHECK (dynamic_cast<juce::RangedAudioParameter*> (param)->getVersionHint() == 1);

    // Every parameter is covered by exactly one table above.
    CHECK (continuous.size() + choices.size() == (size_t) expected.size());

    // Saved in sessions.
    CHECK (juce::String (params::stateTag) == "AgateState");
    CHECK (p.getState().state.getType().toString() == "AgateState");
    CHECK (stateKeys::instrument.toString() == "Instrument");
}

TEST_CASE ("Parameters: no polyphony cap, no bypass", "[parameters]")
{
    // The voice cap is instrument data, an instrument's bypass is the host's (src/plugin/NOTES.md).
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    for (const auto* id : { "polyphony", "voices", "bypass" })
    {
        INFO (id);
        CHECK (p.getState().getParameter (id) == nullptr);
    }
    CHECK (p.getBypassParameter() == nullptr);
}

TEST_CASE ("Parameters: instrument files store everything but Quality", "[parameters]")
{
    const auto& ids = params::instrumentParameterIds();
    CHECK_FALSE (ids.contains (params::quality));
    CHECK (ids.size() == params::allParameterIds().size() - 1);

    for (const auto& id : params::allParameterIds())
        if (id != params::quality)
            CHECK (ids.contains (id));

    CHECK (params::macroIds() == juce::StringArray { "macro1", "macro2", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8" });
}

TEST_CASE ("Parameters: names, ranges, defaults, units and choice lists", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto& c : continuous)
    {
        INFO (c.id);
        auto* rp = dynamic_cast<juce::AudioParameterFloat*> (&parameter (p, c.id));
        REQUIRE (rp != nullptr);
        CHECK (rp->getName (64) == c.name);
        CHECK (juce::exactlyEqual (rp->range.start, c.min));
        CHECK (juce::exactlyEqual (rp->range.end, c.max));
        CHECK_THAT (defaultOf (p, c.id), WithinAbs (c.defaultValue, 1.0e-4 * std::max (1.0f, std::abs (c.defaultValue))));
        myzel::testing::checkUnit (*rp, c.unit);
        CHECK (juce::exactlyEqual (rp->convertFrom0to1 (0.0f), c.min));
        CHECK (juce::exactlyEqual (rp->convertFrom0to1 (1.0f), c.max));
    }

    for (const auto& c : choices)
    {
        INFO (c.id);
        auto* rp = dynamic_cast<juce::AudioParameterChoice*> (&parameter (p, c.id));
        REQUIRE (rp != nullptr);
        CHECK (rp->getName (64) == c.name);
        CHECK (rp->choices == c.names);
        CHECK (rp->getIndex() == c.defaultIndex);
    }

    // The enums the engine reads are the choices' indices.
    CHECK (params::polyModeNames().size() == numPolyModes);
    CHECK (params::qualityNames().size() == numQualities);
    CHECK (params::polyModeNames()[(int) PolyMode::legato] == "Legato");
    CHECK (params::qualityNames()[(int) Quality::standard] == "Standard");
    CHECK (params::qualityNames()[(int) Quality::high] == "High");
}

TEST_CASE ("Parameters: the identity's values are exact", "[parameters]")
{
    // PLAN.md, Gates, Identity: Volume 0 dB, Pan centre, Tune 0, Attack 0 and Sustain 100 % are exact,
    // so the engine can pass a zone through bit for bit.
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto* id : { params::volume, params::pan, params::tune, params::glide, params::ampAttack })
    {
        INFO (id);
        CHECK (juce::exactlyEqual (defaultOf (p, id), 0.0f));
        CHECK (juce::exactlyEqual (valueForText (p, id, "0"), 0.0f));
    }

    CHECK (juce::exactlyEqual (defaultOf (p, params::ampSustain), 100.0f));
    CHECK (juce::exactlyEqual (valueForText (p, params::ampSustain, "100"), 100.0f));
    CHECK (juce::exactlyEqual (parameter (p, params::pan).convertFrom0to1 (0.5f), 0.0f));
    CHECK (juce::exactlyEqual (parameter (p, params::tune).convertFrom0to1 (0.5f), 0.0f));

    // Volume's gain: exactly 1 at 0 dB, silence at the bottom.
    CHECK (juce::exactlyEqual (params::volumeGain (0.0f), 1.0f));
    CHECK (juce::exactlyEqual (params::volumeGain (-0.0f), 1.0f));
    CHECK (juce::exactlyEqual (params::volumeGain (-60.0f), 0.0f));
    CHECK_THAT (params::volumeGain (-59.99f), WithinRel (std::pow (10.0, -59.99 / 20.0), 1.0e-5));
    CHECK_THAT (params::volumeGain (-6.0f), WithinRel (0.501187, 1.0e-5));
    CHECK_THAT (params::volumeGain (12.0f), WithinRel (3.981072, 1.0e-5));
}

TEST_CASE ("Parameters: everything linear moves in 0.01 steps of its unit", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto& c : continuous)
    {
        if (c.mapping != Mapping::linear)
            continue;

        INFO (c.id);
        auto& rp = parameter (p, c.id);
        const auto range = rp.getNormalisableRange();
        CHECK (juce::exactlyEqual (range.interval, 0.01f));
        CHECK (juce::exactlyEqual (range.skew, 1.0f));

        for (const auto x : { 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        {
            const auto expected = std::round ((c.min + x * (c.max - c.min)) * 100.0) / 100.0;
            CHECK_THAT (rp.convertFrom0to1 (x), WithinAbs (expected, 1.0e-4));
        }
    }
}

TEST_CASE ("Parameters: cutoffs travel equally per octave", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto& c : continuous)
    {
        if (c.mapping != Mapping::log)
            continue;

        INFO (c.id);
        auto& rp = parameter (p, c.id);
        const auto ratio = (double) c.max / c.min;

        for (const auto x : { 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        {
            const auto expected = c.min * std::pow (ratio, (double) x);
            CHECK_THAT (rp.convertFrom0to1 (x), WithinRel (expected, 1.0e-5));
            CHECK_THAT (rp.convertTo0to1 ((float) expected), WithinAbs (x, 1.0e-5));
        }

        CHECK_THAT (rp.getDefaultValue(), WithinAbs (std::log (c.defaultValue / c.min) / std::log (ratio), 1.0e-5));
        // Out-of-range values clamp, never NaN.
        CHECK (juce::exactlyEqual (rp.convertTo0to1 (c.min * 0.5f), 0.0f));
        CHECK_THAT (rp.convertTo0to1 (c.max * 2.0f), WithinAbs (1.0, 1.0e-6));
    }
}

TEST_CASE ("Parameters: times reach 0 and put their centre at half the travel", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    for (const auto& c : continuous)
    {
        if (c.mapping != Mapping::skewed)
            continue;

        INFO (c.id);
        auto& rp = parameter (p, c.id);
        const auto skew = std::log (0.5) / std::log ((double) c.centre / c.max);

        CHECK_THAT (rp.getNormalisableRange().skew, WithinRel (skew, 1.0e-5));
        CHECK_THAT (rp.convertFrom0to1 (0.5f), WithinRel ((double) c.centre, 1.0e-4));

        for (const auto x : { 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        {
            const auto expected = c.max * std::pow ((double) x, 1.0 / skew);
            CHECK_THAT (rp.convertFrom0to1 (x), WithinRel (expected, 1.0e-4));
        }
    }
}

TEST_CASE ("Parameters: read-outs and typed values", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    const auto minusInfinity = utf8 ("-\xe2\x88\x9e dB");

    CHECK (textAt (p, params::volume, 0.0f) == "0.0 dB");
    CHECK (textAt (p, params::volume, -6.5f) == "-6.5 dB");
    CHECK (textAt (p, params::volume, 3.0f) == "+3.0 dB");
    CHECK (textAt (p, params::volume, 0.01f) == "+0.01 dB");
    CHECK (textAt (p, params::volume, -60.0f) == minusInfinity);
    CHECK (textAt (p, params::volume, -59.99f) == "-59.99 dB");
    CHECK (textAt (p, params::pan, 0.0f) == "C");
    CHECK (textAt (p, params::pan, -25.0f) == "L 25");
    CHECK (textAt (p, params::pan, 100.0f) == "R 100");
    CHECK (textAt (p, params::pan, 0.3f) == "R 0.3");
    CHECK (textAt (p, params::pan, -0.04f) == "L 0.04");
    CHECK (textAt (p, params::tune, 0.0f) == "0.00 st");
    CHECK (textAt (p, params::tune, 1.5f) == "+1.50 st");
    CHECK (textAt (p, params::tune, -12.0f) == "-12.00 st");
    CHECK (textAt (p, params::glide, 0.0f) == "Off");
    CHECK (textAt (p, params::glide, 120.0f) == "120 ms");
    CHECK (textAt (p, params::glide, 2500.0f) == "2.50 s");
    CHECK (textAt (p, params::polyMode, 2.0f) == "Legato");
    CHECK (textAt (p, params::macro3, 50.0f) == "50 %");
    CHECK (textAt (p, params::macro3, 0.3f) == "0.3 %");
    CHECK (textAt (p, params::filter1Cutoff, 20000.0f) == "20.0 kHz");
    CHECK (textAt (p, params::filter1Cutoff, 440.0f) == "440 Hz");
    CHECK (textAt (p, params::filter2Cutoff, 2500.0f) == "2.50 kHz");
    CHECK (textAt (p, params::filter1Resonance, 30.0f) == "30 %");
    CHECK (textAt (p, params::ampAttack, 0.0f) == "0 ms");
    CHECK (textAt (p, params::ampAttack, 0.5f) == "0.50 ms");
    CHECK (textAt (p, params::ampAttack, 0.001f) == "0.01 ms");
    CHECK (textAt (p, params::glide, 0.001f) == "0.01 ms");
    CHECK (textAt (p, params::ampAttack, 2.0f) == "2.0 ms");
    CHECK (textAt (p, params::ampDecay, 500.0f) == "500 ms");
    CHECK (textAt (p, params::ampSustain, 100.0f) == "100 %");
    CHECK (textAt (p, params::ampSustain, 99.96f) == "99.96 %");
    CHECK (textAt (p, params::ampRelease, 1500.0f) == "1.50 s");
    CHECK (textAt (p, params::quality, 0.0f) == "Draft");

    CHECK (juce::exactlyEqual (valueForText (p, params::volume, "-inf"), -60.0f));
    CHECK (juce::exactlyEqual (valueForText (p, params::volume, minusInfinity), -60.0f));
    CHECK_THAT (valueForText (p, params::volume, "-12 dB"), WithinAbs (-12.0, 1.0e-4));
    CHECK_THAT (valueForText (p, params::volume, utf8 ("\xe2\x88\x92" "3")), WithinAbs (-3.0, 1.0e-4));   // U+2212
    CHECK_THAT (valueForText (p, params::volume, asClapWrapperReadsIt (utf8 ("\xe2\x88\x92" "3"))), WithinAbs (-3.0, 1.0e-4));
    CHECK (juce::exactlyEqual (valueForText (p, params::volume, asClapWrapperReadsIt (minusInfinity)), -60.0f));
    CHECK (juce::exactlyEqual (valueForText (p, params::pan, "C"), 0.0f));
    CHECK (juce::exactlyEqual (valueForText (p, params::pan, "centre"), 0.0f));
    CHECK_THAT (valueForText (p, params::pan, "L 40"), WithinAbs (-40.0, 1.0e-4));
    CHECK_THAT (valueForText (p, params::pan, "r25"), WithinAbs (25.0, 1.0e-4));
    CHECK_THAT (valueForText (p, params::pan, "-10"), WithinAbs (-10.0, 1.0e-4));
    CHECK_THAT (valueForText (p, params::tune, "7"), WithinAbs (7.0, 1.0e-4));
    CHECK_THAT (valueForText (p, params::tune, "-50 ct"), WithinAbs (-0.5, 1.0e-4));
    CHECK_THAT (valueForText (p, params::tune, "+3.25 st"), WithinAbs (3.25, 1.0e-4));
    CHECK (juce::exactlyEqual (valueForText (p, params::glide, "off"), 0.0f));
    CHECK_THAT (valueForText (p, params::glide, "0.3 s"), WithinRel (300.0f, 1.0e-3f));
    CHECK_THAT (valueForText (p, params::filter1Cutoff, "1.2k"), WithinRel (1200.0f, 1.0e-5f));
    CHECK_THAT (valueForText (p, params::filter2Cutoff, "880 Hz"), WithinRel (880.0f, 1.0e-5f));
    CHECK_THAT (valueForText (p, params::ampRelease, "2 s"), WithinRel (2000.0f, 1.0e-3f));
    CHECK_THAT (valueForText (p, params::ampDecay, "1,5 s"), WithinRel (1500.0f, 1.0e-3f));
    CHECK_THAT (valueForText (p, params::macro1, "35 %"), WithinAbs (35.0, 1.0e-4));

    CHECK_THAT (valueForText (p, params::filter1Cutoff, "1,000 Hz"), WithinRel (1000.0f, 1.0e-5f));

    // Text that does not parse leaves the value where it is.
    setParam (p, params::tune, 2.0f);
    setParam (p, params::pan, -30.0f);
    for (const auto* text : { "", "high", "--3" })
    {
        INFO ("'" << text << "'");
        CHECK_THAT (valueForText (p, params::tune, text), WithinAbs (2.0, 1.0e-4));
        CHECK_THAT (valueForText (p, params::pan, text), WithinAbs (-30.0, 1.0e-4));
    }
    CHECK_THAT (valueForText (p, params::pan, "L -5"), WithinAbs (-30.0, 1.0e-4));
}

TEST_CASE ("Parameters: every read-out parses back to itself", "[parameters]")
{
    // clap-validator's param-conversions: text, then the value that text gives, then its text again,
    // on normalised values as the CLAP wrapper hands them over. Its own points (i / 99) and a fine grid.
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;

    std::vector<float> points;
    for (int i = 0; i <= 99; ++i)
        points.push_back ((float) i / 99.0f);
    for (int i = 0; i <= 20000; ++i)
        points.push_back ((float) i / 20000.0f);

    for (auto* rp : p.getParameters())
    {
        auto mismatches = 0;
        juce::String first;
        for (const auto n : points)
        {
            const auto text = rp->getText (n, 1024);
            const auto again = rp->getText (rp->getValueForText (text), 1024);
            const auto throughClap = rp->getText (rp->getValueForText (asClapWrapperReadsIt (text)), 1024);
            if (text != again || text != throughClap)
            {
                if (mismatches++ == 0)
                    first = juce::String (n, 6) + ": '" + text + "' -> '" + again + "', through CLAP '" + throughClap + "'";
            }
        }
        INFO (rp->getName (64) << ", first " << first);
        CHECK (mismatches == 0);
    }
}

TEST_CASE ("Parameters: what a control shows reads back as itself", "[parameters][text]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    myzel::testing::checkTextRoundTrips (p);
}
