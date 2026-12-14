#include "switch/Parameters.h"

#include <cmath>
#include <optional>

namespace calcite
{

namespace params
{

// The read-out and typed-entry helpers follow Galena's src/plugin/Parameters.cpp.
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

    /** Never "0.0" for a value that is not exactly 0: Trim is bit-transparent only there. */
    String dbText (float db)
    {
        if (exactlyEqual (db, 0.0f))
            return "0.0 dB";
        const auto decimals = exactlyEqual (roundedTo (db, 1), 0.0f) ? 2 : 1;
        return (db > 0.0f ? "+" : "") + String (db, decimals) + " dB";
    }

    /** Linear in dB, 0.1 dB steps. Typed text that does not parse leaves it where it is. */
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

    /** A two-state switch with its own words for off and on; those, on/off, 1/0 and true/false
        parse, anything else leaves the switch where it is. */
    void addBool (Layout& layout, const char* id, const char* name, bool defaultValue, const String& offText, const String& onText)
    {
        const auto on = StringArray { onText.toLowerCase(), "on", "1", "true" };
        const auto off = StringArray { offText.toLowerCase(), "off", "0", "false" };
        const auto self = std::make_shared<const AudioParameterBool*>();
        auto parameter = std::make_unique<AudioParameterBool> (
            pid (id), name, defaultValue,
            AudioParameterBoolAttributes()
                .withStringFromValueFunction ([offText, onText] (bool v, int) { return v ? onText : offText; })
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

const juce::StringArray& allParameterIds()
{
    static const juce::StringArray ids { listen, match, trim, bypass };
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout layout;

    addBool (layout, listen, "Listen", false, "Mix", "Reference");
    addBool (layout, match, "Match", false, "Off", "On");
    addDb (layout, trim, "Trim", -trimRangeDb, trimRangeDb, 0.0f);
    addBool (layout, bypass, "Bypass", false, "Off", "On");

    return layout;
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
    : listen (raw (apvts, params::listen)),
      match  (raw (apvts, params::match)),
      trim   (raw (apvts, params::trim)),
      bypass (dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::bypass)))
{
    jassert (bypass != nullptr);
}

} // namespace calcite
