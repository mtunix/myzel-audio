#include "common/testing/ParameterTextChecks.h"
#include "support/Rig.h"

using namespace spinel;
using namespace spinel::testing;

TEST_CASE ("Parameters: the text shown shows the same again when typed back", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    checkTextRoundTrips (p);
}

TEST_CASE ("Parameters: Tightness takes one number, written any way", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    setParam (p, params::tightness, 40.0f);
    auto& tightness = parameter (p, params::tightness);
    const auto read = [&] (const juce::String& typed) { return tightness.convertFrom0to1 (tightness.getValueForText (typed)); };

    for (const auto* text : { "62.5", "62,5 %", " 62.5%", "+62.5" })
    {
        INFO (text);
        CHECK (std::abs (read (text) - 62.5f) < 0.01f);
    }
    CHECK (juce::exactlyEqual (read ("250"), 100.0f));
    CHECK (juce::exactlyEqual (read ("-5"), 0.0f));
    // What is no number, or two, leaves it where it is.
    for (const auto* text : { "", "tight", "5-3", "1e4", "%" })
    {
        INFO (text);
        CHECK (std::abs (read (text) - 40.0f) < 0.01f);
    }
}

TEST_CASE ("Parameters: Range takes its names in any case and stays out of automation", "[parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor p;
    auto& range = parameter (p, params::range);
    CHECK_FALSE (range.isAutomatable());
    CHECK (juce::exactlyEqual (range.convertFrom0to1 (range.getDefaultValue()), static_cast<float> (params::defaultRange)));
    CHECK (juce::exactlyEqual (range.convertFrom0to1 (range.getValueForText ("500 MS")), 2.0f));
    setParam (p, params::range, 2.0f);
    CHECK (juce::exactlyEqual (range.convertFrom0to1 (range.getValueForText ("wide")), 2.0f));
}
