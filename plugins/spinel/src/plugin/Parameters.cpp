#include "plugin/Parameters.h"

#include "common/plugin/TypedNumber.h"

#include <cmath>

namespace spinel::params
{

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    namespace mp = myzel::plugin;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (mp::floatParameter (
        ParameterID { tightness, versionHint }, "Tightness", NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultTightness,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return (std::abs (v - std::round (v)) < 0.05f ? String (roundToInt (v)) : String (v, 1)) + " %"; }),
        mp::onlyNumberIn));

    // Not choiceParameter(): that one is automatable, and Range changes the latency. Its names are read alike.
    const StringArray ranges { "100 ms", "250 ms", "500 ms" };
    const auto readRange = [ranges] (const String& typed) -> std::optional<int>
    {
        const auto index = ranges.indexOf (mp::decodedText (typed).trim(), true);
        return index >= 0 ? std::optional<int> (index) : std::nullopt;
    };
    layout.add (mp::typedParameter<AudioParameterChoice> (AudioParameterChoiceAttributes().withAutomatable (false), readRange,
                                                          ParameterID { range, versionHint }, "Range", ranges, defaultRange));

    layout.add (mp::switchParameter (ParameterID { bypass, versionHint }, "Bypass", false));
    return layout;
}

int latencySamples (int rangeChoice, double sampleRate) noexcept
{
    const auto choice = static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (rangeSeconds.size()) - 1, rangeChoice));
    return static_cast<int> (std::ceil ((rangeSeconds[choice] + spareSeconds) * sampleRate));
}

} // namespace spinel::params
