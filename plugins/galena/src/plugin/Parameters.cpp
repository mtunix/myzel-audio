#include "plugin/Parameters.h"

#include <cmath>
#include <functional>
#include <optional>

namespace galena
{

namespace params
{

// The read-out and typed-entry helpers follow Basalt's src/plugin/Parameters.cpp.
namespace
{
    using namespace juce;
    using Layout = AudioProcessorValueTreeState::ParameterLayout;

    ParameterID pid (const char* id) { return { id, versionHint }; }

    /** An optional sign (ASCII or U+2212, as the docs print it), digits with one decimal point or
        comma, then only a unit. A comma before exactly three digits ("4,500") could be a thousands
        separator, so it does not parse: text that could be misread leaves the value where it is. */
    std::optional<float> numberIn (const String& typed)
    {
        const auto text = typed.replaceCharacter ((juce_wchar) 0x2212, '-');
        const auto length = text.length();
        auto i = 0;
        String number;

        if (i < length && (text[i] == '+' || text[i] == '-'))
            number << (text[i++] == '-' ? "-" : "");

        auto digits = 0, decimals = 0;
        juce_wchar separator = 0;

        for (; i < length; ++i)
        {
            const auto c = text[i];

            if (CharacterFunctions::isDigit (c))
            {
                number << String::charToString (c);
                ++digits;
                decimals += separator != 0 ? 1 : 0;
            }
            else if ((c == '.' || c == ',') && separator == 0)
            {
                separator = c;
                number << ".";
            }
            else
            {
                break;
            }
        }

        if (digits == 0 || (separator == ',' && decimals == 3) || text.substring (i).containsAnyOf ("0123456789+-.,"))
            return std::nullopt;

        return number.getFloatValue();
    }

    float roundedTo (float value, int decimals)
    {
        const auto scale = std::pow (10.0f, (float) decimals);
        return std::round (value * scale) / scale;
    }

    /** Never "0.0" for a value that is not exactly 0: Input and Output are bit-transparent only there,
        and a Ceiling below 0 clips. */
    String dbText (float db)
    {
        if (exactlyEqual (db, 0.0f))
            return "0.0 dB";
        const auto decimals = exactlyEqual (roundedTo (db, 1), 0.0f) ? 2 : 1;
        return (db > 0.0f ? "+" : "") + String (db, decimals) + " dB";
    }

    /** Linear in dB, 0.1 dB steps (PLAN.md, Parameter IDs). Typed text that does not parse leaves it where it is. */
    void addDb (Layout& layout, const char* id, const char* name, float min, float max, float defaultValue)
    {
        const auto self = std::make_shared<const AudioParameterFloat*>();
        auto parameter = std::make_unique<AudioParameterFloat> (
            pid (id), name, NormalisableRange<float> { min, max, dbStep }, defaultValue,
            AudioParameterFloatAttributes()
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float v, int) { return dbText (v); })
                .withValueFromStringFunction ([self] (const String& s)
                {
                    if (const auto v = numberIn (s.trim().toLowerCase()))
                        return *v;
                    return (*self)->get();
                }));
        *self = parameter.get();
        layout.add (std::move (parameter));
    }

    void addChoice (Layout& layout, const char* id, const char* name, const StringArray& choices, int defaultIndex)
    {
        layout.add (std::make_unique<AudioParameterChoice> (pid (id), name, choices, defaultIndex));
    }

    /** On/off, 1/0, true/false; anything else leaves the switch where it is. */
    void addBool (Layout& layout, const char* id, const char* name, bool defaultValue)
    {
        const auto on = StringArray { "on", "1", "true" };
        const auto off = StringArray { "off", "0", "false" };
        const auto self = std::make_shared<const AudioParameterBool*>();
        auto parameter = std::make_unique<AudioParameterBool> (
            pid (id), name, defaultValue,
            AudioParameterBoolAttributes()
                .withStringFromValueFunction ([] (bool v, int) { return v ? String ("On") : String ("Off"); })
                .withValueFromStringFunction ([on, off, self] (const String& s)
                {
                    const auto t = s.trim().toLowerCase();
                    if (on.contains (t))
                        return true;
                    if (off.contains (t))
                        return false;
                    return (*self)->get();
                }));
        *self = parameter.get();
        layout.add (std::move (parameter));
    }
}

juce::StringArray modeNames() { return { "Hard", "Soft", "Smooth", "Warm" }; }

const juce::StringArray& allParameterIds()
{
    static const juce::StringArray ids { input, ceiling, mode, autoGain, output, delta, bypass };
    return ids;
}

const juce::StringArray& soundParameterIds()
{
    static const juce::StringArray ids = []
    {
        auto s = allParameterIds();
        s.removeString (delta);
        s.removeString (bypass);
        return s;
    }();
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout layout;

    addDb (layout, input, "Input", -inputRangeDb, inputRangeDb, 0.0f);
    addDb (layout, ceiling, "Ceiling", ceilingMinDb, 0.0f, 0.0f);
    addChoice (layout, mode, "Mode", modeNames(), static_cast<int> (Mode::soft));
    addBool (layout, autoGain, "Auto Gain", true);
    addDb (layout, output, "Output", -outputRangeDb, outputRangeDb, 0.0f);
    addBool (layout, delta, "Delta", false);
    addBool (layout, bypass, "Bypass", false);

    return layout;
}

std::optional<float> inputForPeak (float peak)
{
    if (! (peak >= juce::Decibels::decibelsToGain (learnFloorDb, -1000.0f)))
        return std::nullopt;
    const auto db = 20.0 * std::log10 ((double) std::min (peak, 1.0e6f));
    // Down to the step: a Hard 0 dB Ceiling never shaves the learned peak. The 10⁻⁴ dB keeps an exact
    // −10 dBFS, read through log10's rounding, at +10.0 rather than +9.9.
    const auto steps = std::floor (-db / (double) dbStep + 1.0e-3);
    return juce::jlimit (-inputRangeDb, inputRangeDb, (float) (steps / 10.0)) + 0.0f;   // + 0 turns −0 into 0
}

float autoGainDb (float ceilingDb, float inputDb)
{
    return -std::min (ceilingDb, 0.0f) - inputDb;
}

} // namespace params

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
    : input    (raw (apvts, params::input)),
      ceiling  (raw (apvts, params::ceiling)),
      mode     (raw (apvts, params::mode)),
      autoGain (raw (apvts, params::autoGain)),
      output   (raw (apvts, params::output)),
      delta    (raw (apvts, params::delta)),
      bypass   (dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::bypass)))
{
    jassert (bypass != nullptr);
}

} // namespace galena
