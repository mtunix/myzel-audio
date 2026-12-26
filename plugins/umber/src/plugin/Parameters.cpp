#include "plugin/Parameters.h"

#include "common/plugin/TypedNumber.h"

namespace umber::params
{

namespace
{
    using myzel::plugin::choiceParameter, myzel::plugin::floatParameter, myzel::plugin::switchParameter;
    using myzel::plugin::numberAnywhereIn, myzel::plugin::numberIn;

    juce::ParameterID pid (const char* id) { return { id, versionHint }; }
    juce::ParameterID pid2 (const char* id) { return { id, versionHintV2 }; }
    juce::ParameterID pid3 (const char* id) { return { id, versionHintV3 }; }

    using FloatAttrs = juce::AudioParameterFloatAttributes;

    /** "Flat" at the centre, otherwise the side's name and the amount (e.g. "Highs 3.5"). */
    std::unique_ptr<juce::AudioParameterFloat> bipolar (const juce::ParameterID& id, const juce::String& name, float range,
                                                        const juce::String& centre, const juce::String& negative, const juce::String& positive)
    {
        return floatParameter (id, name, juce::NormalisableRange<float> { -range, range, 0.01f }, 0.0f,
                               FloatAttrs().withStringFromValueFunction ([centre, negative, positive] (float v, int)
                               {
                                   if (std::abs (v) < 0.05f)
                                       return centre;
                                   return (v < 0.0f ? negative : positive) + " " + juce::String (std::abs (v), 1);
                               }),
                               [centre, negative] (const juce::String& s)
                               {
                                   return s == centre.toLowerCase() ? 0.0f : myzel::plugin::sidedNumberIn (s, negative.toLowerCase());
                               });
    }

    /** The value with `decimals` places, or as many more as it takes that the number typed back is not
        Off: just above it, Low Cut reads "20.3 Hz", as "20 Hz" is Off. */
    template <typename IsOff>
    juce::String numberBesideOff (float value, int decimals, IsOff&& isOff)
    {
        auto text = decimals > 0 ? juce::String (value, decimals) : juce::String (juce::roundToInt (value));
        while (decimals < 6 && isOff (text.getFloatValue()))
            text = juce::String (value, ++decimals);
        return text;
    }

    juce::String formatHz (float hz, bool (*isOff) (float))
    {
        if (juce::roundToInt (hz) < 1000)
            return numberBesideOff (hz, 0, isOff) + " Hz";
        return numberBesideOff (hz / 1000.0f, 2, [isOff] (float k) { return isOff (k * 1000.0f); }) + " kHz";
    }

    std::optional<float> parseHz (const juce::String& text, float offValue)
    {
        if (text == "off")
            return offValue;
        const auto value = numberIn (text);
        return value && text.containsChar ('k') ? *value * 1000.0f : value;
    }

    juce::NormalisableRange<float> frequencyRange (float min, float max, float centre)
    {
        juce::NormalisableRange<float> range { min, max };
        range.setSkewForCentre (centre);
        return range;
    }
}

juce::StringArray modelNames()
{
    return { "Reel", "Desk", "Class A", "Valve", "Fuzz" };
}

juce::StringArray stereoModeNames()
{
    // Appended only: sessions store the index.
    return { "Stereo", "Mid", "Side", "M/S" };
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (floatParameter (
        pid (drive), "Drive",
        NormalisableRange<float> { 0.0f, driveMax, 0.01f }, 3.0f,
        FloatAttrs()
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1); }),
        numberIn));

    layout.add (choiceParameter (
        pid (model), "Model", modelNames(), static_cast<int> (Model::classA)));

    layout.add (switchParameter (pid (slam), "Slam", false));

    layout.add (bipolar (pid (tone), "Tone", toneRange, "Flat", "Dark", "Bright"));

    layout.add (floatParameter (
        pid (lowCut), "Low Cut",
        frequencyRange (lowCutMinHz, lowCutMaxHz, 100.0f), lowCutMinHz,
        FloatAttrs().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return isLowCutOff (v) ? String ("Off") : formatHz (v, isLowCutOff); }),
        [] (const String& s) { return parseHz (s, lowCutMinHz); }));

    layout.add (switchParameter (pid (weight), "Weight", false));

    layout.add (floatParameter (
        pid (highCut), "High Cut",
        frequencyRange (highCutMinHz, highCutMaxHz, 6000.0f), highCutMaxHz,
        FloatAttrs().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return isHighCutOff (v) ? String ("Off") : formatHz (v, isHighCutOff); }),
        [] (const String& s) { return parseHz (s, highCutMaxHz); }));

    layout.add (switchParameter (pid (autoGain), "Auto Gain", true));

    layout.add (floatParameter (
        pid (mix), "Mix",
        NormalisableRange<float> { 0.0f, 100.0f, 0.1f }, 100.0f,
        FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " %"; }),
        numberIn));

    layout.add (floatParameter (
        pid (output), "Output",
        NormalisableRange<float> { -outputRangeDb, outputRangeDb, 0.01f }, 0.0f,
        FloatAttrs().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int)
            {
                // What rounds to zero has no sign.
                const auto text = String (std::abs (v), 1);
                return (text == "0.0" ? "" : v > 0.0f ? "+" : "-") + text + " dB";
            }),
        numberIn));

    layout.add (choiceParameter (
        pid (quality), "Quality",
        StringArray { "Eco (2x)", "Standard (4x)", "High (8x)" },
        static_cast<int> (Quality::standard)));

    layout.add (choiceParameter (
        pid (renderQuality), "Render Quality",
        StringArray { "Same as realtime", "High (8x)", "Ultra (16x)" },
        static_cast<int> (RenderQuality::ultra)));

    layout.add (switchParameter (pid (bypass), "Bypass", false));

    layout.add (switchParameter (pid2 (delta), "Delta", false));

    layout.add (choiceParameter (
        pid2 (stereoMode), "Stereo Mode", stereoModeNames(), static_cast<int> (StereoMode::stereo)));

    layout.add (bipolar (pid2 (emphasis), "Emphasis", emphasisRange, "Flat", "Lows", "Highs"));

    layout.add (bipolar (pid2 (bias), "Bias", biasRange, "Nominal", "Cold", "Hot"));

    layout.add (floatParameter (
        pid3 (sideDrive), "Side Drive",
        NormalisableRange<float> { -sideDriveRangeDb, sideDriveRangeDb, 0.01f }, 0.0f,
        FloatAttrs().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int)
            {
                const auto tenths = std::round (v * 10.0f) / 10.0f;
                return (tenths > 0.0f ? "+" : "") + String (std::abs (tenths) < 0.05f ? 0.0f : tenths, 1) + " dB";
            }),
        numberAnywhereIn));

    return layout;
}

} // namespace umber::params

namespace umber
{

namespace
{
    std::atomic<float>* raw (juce::AudioProcessorValueTreeState& apvts, const char* id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    }
}

ParameterRefs::ParameterRefs (juce::AudioProcessorValueTreeState& apvts)
    : drive         (raw (apvts, params::drive)),
      model         (raw (apvts, params::model)),
      slam          (raw (apvts, params::slam)),
      tone          (raw (apvts, params::tone)),
      lowCut        (raw (apvts, params::lowCut)),
      weight        (raw (apvts, params::weight)),
      highCut       (raw (apvts, params::highCut)),
      autoGain      (raw (apvts, params::autoGain)),
      mix           (raw (apvts, params::mix)),
      output        (raw (apvts, params::output)),
      quality       (raw (apvts, params::quality)),
      renderQuality (raw (apvts, params::renderQuality)),
      delta         (raw (apvts, params::delta)),
      stereoMode    (raw (apvts, params::stereoMode)),
      emphasis      (raw (apvts, params::emphasis)),
      bias          (raw (apvts, params::bias)),
      sideDrive     (raw (apvts, params::sideDrive)),
      bypass        (dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::bypass)))
{
    jassert (bypass != nullptr);
}

} // namespace umber
