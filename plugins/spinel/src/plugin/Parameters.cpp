#include "plugin/Parameters.h"

#include <cmath>

namespace spinel::params
{

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { tightness, versionHint }, "Tightness", NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultTightness,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return std::abs (v - std::round (v)) < 0.05f ? String (roundToInt (v)) : String (v, 1); })
            .withValueFromStringFunction ([] (const String& text) { return text.replaceCharacter (',', '.').retainCharacters ("0123456789.").getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { range, versionHint }, "Range", StringArray { "100 ms", "250 ms", "500 ms" }, defaultRange,
        AudioParameterChoiceAttributes().withAutomatable (false)));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, versionHint }, "Bypass", false));
    return layout;
}

int latencySamples (int rangeChoice, double sampleRate) noexcept
{
    const auto choice = static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (rangeSeconds.size()) - 1, rangeChoice));
    return static_cast<int> (std::ceil ((rangeSeconds[choice] + spareSeconds) * sampleRate));
}

} // namespace spinel::params
