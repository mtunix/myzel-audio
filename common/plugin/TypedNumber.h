#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace myzel::plugin
{

/** The text as typed: a CLAP host's arrives as its UTF-8 read one byte per character ("\u221e" as three). */
inline juce::String decodedText (const juce::String& typed)
{
    std::string bytes;
    auto wide = false;
    for (auto p = typed.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (c > 0xff)
            return typed;
        wide = wide || c > 0x7f;
        bytes.push_back ((char) (unsigned char) c);
    }
    if (! wide || ! juce::CharPointer_UTF8::isValidString (bytes.data(), (int) bytes.size()))
        return typed;
    return juce::String::fromUTF8 (bytes.data(), (int) bytes.size());
}

/**
    Typed text with its numbers as getFloatValue reads them: a printed minus (U+2212) or a dash as '-', a
    decimal comma as a point, separators of thousands gone. Everything else stays, words and units too.

    With both a comma and a point, the last one is the decimal ("1.000,5" and "1,000.5" are 1000.5). A comma
    alone separates thousands only where a thousands separator can stand: one to three digits before it, not
    just zeros, and three after ("1,000 Hz"; "0,125 s" is a decimal). A point alone is always a decimal.
*/
inline juce::String plainNumber (const juce::String& typed)
{
    const auto text = decodedText (typed)
                          .replaceCharacter ((juce::juce_wchar) 0x2212, '-')
                          .replaceCharacter ((juce::juce_wchar) 0x2013, '-')
                          .replaceCharacter ((juce::juce_wchar) 0x2012, '-');
    if (! text.containsChar (','))
        return text;

    const juce::String numberCharacters ("0123456789.,");

    const auto plain = [] (const juce::String& number)
    {
        const auto comma = number.lastIndexOfChar (','), point = number.lastIndexOfChar ('.');
        if (comma < 0)
            return number;
        if (point > comma)
            return number.removeCharacters (",");
        if (point >= 0)
            return number.removeCharacters (".").replaceCharacter (',', '.');

        const auto groups = juce::StringArray::fromTokens (number, ",", "");
        auto thousands = groups[0].length() <= 3 && groups[0].containsAnyOf ("123456789");
        for (int i = 1; i < groups.size(); ++i)
            thousands = thousands && groups[i].length() == 3;
        return thousands ? number.removeCharacters (",") : number.replaceCharacter (',', '.');
    };

    juce::String result;
    for (int i = 0; i < text.length();)
    {
        auto end = i;
        while (end < text.length() && numberCharacters.containsChar (text[end]))
            ++end;
        if (end == i)
        {
            result << text.substring (i, i + 1);
            ++i;
            continue;
        }
        // A separator after the last digit is punctuation: "1,000." and "1, 3".
        const auto run = text.substring (i, end);
        const auto number = run.trimCharactersAtEnd (".,");
        result << plain (number) << run.substring (number.length());
        i = end;
    }
    return result;
}

/** The number typed text starts with; nothing without one. */
inline std::optional<float> numberIn (const juce::String& typed)
{
    const auto text = plainNumber (typed).trim();
    const auto unsign = text.startsWithChar ('+') || text.startsWithChar ('-') ? text.substring (1) : text;
    if (! juce::CharacterFunctions::isDigit (unsign[0]) && ! (unsign[0] == '.' && juce::CharacterFunctions::isDigit (unsign[1])))
        return std::nullopt;
    return text.getFloatValue();
}

/** The number anywhere in typed text ("dark 40" is 40); nothing without a digit. */
inline std::optional<float> numberAnywhereIn (const juce::String& typed)
{
    const auto text = plainNumber (typed);
    if (! text.containsAnyOf ("0123456789"))
        return std::nullopt;
    return text.retainCharacters ("0123456789.+-").getFloatValue();
}

/** An amount and its side: negative with a minus or the word `negative` (in lower case) in front ("dark 3.5", "-3.5"). */
inline std::optional<float> sidedNumberIn (const juce::String& typed, const juce::String& negative)
{
    const auto amount = numberAnywhereIn (typed);
    if (! amount)
        return std::nullopt;
    const auto text = plainNumber (typed).trim().toLowerCase();
    return text.startsWith (negative) || text.startsWithChar ('-') ? -std::abs (*amount) : std::abs (*amount);
}

/** A number and the text after it, in lower case; nothing if that holds another number or sign ("5-3", "1e4", "4.5.1"). */
struct NumberAndUnit
{
    float number = 0.0f;
    juce::String unit;
};

inline std::optional<NumberAndUnit> numberAndUnitIn (const juce::String& typed)
{
    const auto text = plainNumber (typed).trim().toLowerCase();
    auto end = text.startsWithChar ('+') || text.startsWithChar ('-') ? 1 : 0;
    auto digits = 0, points = 0;
    for (; end < text.length(); ++end)
    {
        if (juce::CharacterFunctions::isDigit (text[end]))
            ++digits;
        else if ((text[end] != '.' && text[end] != ',') || points++ > 0)    // a comma left here stands after the number
            break;
    }

    const auto rest = text.substring (end);
    if (digits == 0 || rest.containsAnyOf ("0123456789+-.,"))
        return std::nullopt;
    return NumberAndUnit { text.substring (0, end).getFloatValue(), rest.trim() };
}

/** The one number typed, whatever unit stands after it. */
inline std::optional<float> onlyNumberIn (const juce::String& typed)
{
    if (const auto v = numberAndUnitIn (typed))
        return v->number;
    return std::nullopt;
}

/** Hertz, or kilohertz with a k: "4500", "4.5 kHz", "4,5k". */
inline std::optional<float> hertzIn (const juce::String& typed)
{
    const auto v = numberAndUnitIn (typed);
    if (! v)
        return std::nullopt;
    return v->unit.containsChar ('k') ? v->number * 1000.0f : v->number;
}

/** Milliseconds, or the unit typed: "\u00b5s" (the micro sign or the Greek mu) or "us", "ms", "s". */
inline std::optional<float> millisecondsIn (const juce::String& typed)
{
    const auto v = numberAndUnitIn (typed);
    if (! v)
        return std::nullopt;
    const auto first = v->unit[0];
    if (first == 'u' || first == 0x00b5 || first == 0x03bc)
        return v->number * 0.001f;
    return first == 's' ? v->number * 1000.0f : v->number;
}

/**
    A parameter whose typed text goes through `read` (std::optional of its value) and leaves it where it is when
    that reads nothing: JUCE alone would take 0, Off or the first choice.
*/
template <typename Parameter, typename Attributes, typename Read, typename... Arguments>
std::unique_ptr<Parameter> typedParameter (const Attributes& attributes, Read read, Arguments&&... arguments)
{
    const auto self = std::make_shared<const Parameter*>();
    auto parameter = std::make_unique<Parameter> (
        std::forward<Arguments> (arguments)...,
        attributes.withValueFromStringFunction ([read, self] (const juce::String& typed)
        {
            const auto value = read (typed);
            if constexpr (std::is_same_v<Parameter, juce::AudioParameterChoice>)
                return value ? *value : (*self)->getIndex();
            else
                return value ? *value : (*self)->get();
        }));
    *self = parameter.get();
    return parameter;
}

/** `read` gets the text decoded, trimmed and in lower case. `first`: what a Parameter of the plugin's own takes before the ID. */
template <typename Parameter = juce::AudioParameterFloat, typename Read, typename... First>
std::unique_ptr<Parameter> floatParameter (const juce::ParameterID& id, const juce::String& name, juce::NormalisableRange<float> range,
                                           float defaultValue, const juce::AudioParameterFloatAttributes& attributes, Read read, First... first)
{
    const auto readPlain = [read] (const juce::String& typed) -> std::optional<float> { return read (decodedText (typed).trim().toLowerCase()); };
    return typedParameter<Parameter> (attributes, readPlain, first..., id, name, range, defaultValue);
}

/** Takes its names in any case. */
inline std::unique_ptr<juce::AudioParameterChoice> choiceParameter (const juce::ParameterID& id, const juce::String& name,
                                                                    const juce::StringArray& names, int defaultIndex)
{
    const auto read = [names] (const juce::String& typed) -> std::optional<int>
    {
        const auto index = names.indexOf (decodedText (typed).trim(), true);
        return index >= 0 ? std::optional<int> (index) : std::nullopt;
    };
    return typedParameter<juce::AudioParameterChoice> (juce::AudioParameterChoiceAttributes(), read, id, name, names, defaultIndex);
}

/** Takes its own two words, on/off, yes/no, true/false in any case, or a number (0 is off). */
inline std::unique_ptr<juce::AudioParameterBool> switchParameter (const juce::ParameterID& id, const juce::String& name, bool defaultValue,
                                                                  const juce::String& offText = "Off", const juce::String& onText = "On")
{
    const auto read = [offText, onText] (const juce::String& typed) -> std::optional<bool>
    {
        const auto text = typed.trim();
        if (juce::StringArray { onText, "on", "yes", "true" }.contains (text, true))
            return true;
        if (juce::StringArray { offText, "off", "no", "false" }.contains (text, true))
            return false;
        if (text.containsAnyOf ("0123456789") && text.containsOnly ("0123456789.+-"))
            return text.getIntValue() != 0;
        return std::nullopt;
    };
    const auto show = [offText, onText] (bool on, int) { return on ? onText : offText; };
    return typedParameter<juce::AudioParameterBool> (juce::AudioParameterBoolAttributes().withStringFromValueFunction (show), read, id, name, defaultValue);
}

} // namespace myzel::plugin
