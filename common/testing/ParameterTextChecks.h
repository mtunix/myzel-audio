#pragma once

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

/**
    What a parameter shows and what may be typed into it. The text shown must show the same again when typed back
    (issue #103): a host turns values into text and typed text into values, and clap-validator's
    param-conversions compares the two. No text has more decimals than its plugin means to show, text that
    says nothing leaves the value where it is, and a choice takes its names in any case (issue #107).
*/
namespace myzel::testing
{

/** The text's form with its numbers blanked: words, units, signs and the count of digits. */
inline juce::String textShape (const juce::String& text)
{
    juce::String shape;
    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        shape << juce::String::charToString (juce::CharacterFunctions::isDigit (*p) ? (juce::juce_wchar) '#' : *p);
    return shape;
}

/** The text as clap-juce-extensions hands it to getValueForText: its UTF-8 bytes, one per character. */
inline juce::String asClapWrapperReadsIt (const juce::String& text)
{
    juce::String read;
    for (auto* p = text.toRawUTF8(); *p != 0; ++p)
        read << juce::String::charToString ((juce::juce_wchar) (juce::uint8) *p);
    return read;
}

/**
    Positions 0 to 1 at which to read a control: the ends, `marks` (its default), 100 even steps, and both sides of
    every place between them where the text changes its form (a word's threshold, a unit, a decimal less).
*/
inline std::vector<float> textPositions (const std::function<juce::String (float)>& toText, std::vector<float> marks)
{
    constexpr int steps = 100;
    for (int i = 0; i <= steps; ++i)
        marks.push_back ((float) i / (float) steps);
    std::sort (marks.begin(), marks.end());

    auto positions = marks;
    // The edge of `from`'s form on the way to `to`: the last position with it and the first without.
    const auto addEdge = [&] (float from, float to)
    {
        const auto shape = textShape (toText (from));
        for (int i = 0; i < 40; ++i)
        {
            const auto middle = 0.5f * (from + to);
            (textShape (toText (middle)) == shape ? from : to) = middle;
        }
        positions.push_back (from);
        positions.push_back (to);
    };

    for (size_t i = 1; i < marks.size(); ++i)
        if (textShape (toText (marks[i - 1])) != textShape (toText (marks[i])))
        {
            addEdge (marks[i - 1], marks[i]);
            addEdge (marks[i], marks[i - 1]);
        }
    return positions;
}

/**
    What is wrong with the decimals of the texts one control shows at evenly spaced positions, empty if nothing.
    String (x, 0) prints as many decimals as x needs ("38.028 ms"), which still reads back as itself.
    - Three decimals or more are right only beside a whole number that has a meaning of its own: "0.001 st" and
      "1.0001:1" are not 0 and 1, "20.011 Hz" is not Off.
    - Numbers with the same digits before the point take at most two different counts of decimals, a plain 0
      and two decimals beside such a number aside ("0 ms", "50.05 %" is not Straight).
*/
inline juce::String decimalsProblem (const juce::StringArray& shown)
{
    std::map<juce::String, std::map<int, juce::String>> counts;
    for (const auto& text : shown)
        for (int i = 0; i < text.length(); ++i)
        {
            if (! juce::CharacterFunctions::isDigit (text[i]))
                continue;
            auto end = i;
            while (juce::CharacterFunctions::isDigit (text[end]) || (text[end] == '.' && juce::CharacterFunctions::isDigit (text[end + 1])))
                ++end;
            const auto number = text.substring (i, end);
            const auto decimals = number.containsChar ('.') ? number.fromLastOccurrenceOf (".", false, false).length() : 0;
            const auto value = number.getDoubleValue();
            const auto toWhole = std::abs (value - std::round (value));
            if (decimals > 2 && toWhole >= 0.02)
                return "\"" + text + "\" has " + juce::String (decimals) + " decimals";

            // The unit, and the digits before the point: "Low 3.5" and "12.5 kHz" are other forms.
            const auto form = text.substring (0, i) + "#" + juce::String ((int) number.upToFirstOccurrenceOf (".", false, false).length())
                              + text.substring (end);
            i = end;
            if (number == "0" || (decimals > 1 && toWhole < 0.1))
                continue;
            auto& seen = counts[form];
            seen[decimals] = text;
            if (seen.size() > 2)
            {
                juce::StringArray forms;
                for (const auto& [count, example] : seen)
                    forms.add ("\"" + example + "\"");
                return forms.joinIntoString (", ") + " have different counts of decimals";
            }
        }
    return {};
}

/** CHECKs text, position, text for one control given as functions of its position 0 to 1. */
inline void checkTextRoundTrip (const juce::String& name, const std::function<juce::String (float)>& toText,
                                const std::function<float (const juce::String&)>& fromText, std::vector<float> marks = {})
{
    juce::StringArray differing;
    for (const auto x : textPositions (toText, std::move (marks)))
    {
        const auto text = toText (x);
        for (const auto& typed : { text, asClapWrapperReadsIt (text) })
            if (const auto again = toText (fromText (typed)); again != text)
                differing.addIfNotAlreadyThere ("\"" + text + "\" reads back as \"" + again + "\"");
    }

    const auto count = differing.size();
    if (count > 8)
        differing.removeRange (8, count - 8);
    INFO (name << ", " << count << " texts, the first: " << differing.joinIntoString ("; "));
    CHECK (count == 0);

    juce::StringArray shown;
    constexpr int steps = 997;      // a prime, so that a step of the range's own does not hide the decimals
    for (int i = 0; i <= steps; ++i)
        shown.add (toText ((float) i / (float) steps));
    INFO (decimalsProblem (shown));
    CHECK (decimalsProblem (shown).isEmpty());
}

/** CHECKs one parameter as a host reads it now (its text may follow other parameters). */
inline void checkTextRoundTrip (juce::AudioProcessorParameter& parameter, const juce::String& context = {})
{
    checkTextRoundTrip (parameter.getName (128) + context,
                        [&] (float x) { return parameter.getText (x, 1024); },
                        [&] (const juce::String& s) { return parameter.getValueForText (s); },
                        { parameter.getDefaultValue() });
}

/** CHECKs that text without a number or a word the parameter knows leaves it where it is, wherever that is; it stands there again after. */
inline void checkUnreadableText (juce::AudioProcessorParameter& parameter, const juce::String& context = {})
{
    const auto before = parameter.getValue();
    juce::StringArray moved;
    for (const auto position : { 0.0f, 0.3f, 0.7f, 1.0f })
    {
        // A switch keeps a position between its two as it is, but no host sets one.
        parameter.setValueNotifyingHost (parameter.isBoolean() ? std::round (position) : position);
        const auto stands = parameter.getValue();
        for (const auto* typed : { "", " ", "-", "+", ".", "?", "abc", "xyzzy" })
            if (const auto read = parameter.getValueForText (typed); std::abs (read - stands) > 1.0e-6f)
                moved.add ("\"" + juce::String (typed) + "\" at " + parameter.getCurrentValueAsText() + " reads as " + parameter.getText (read, 1024));
    }
    parameter.setValueNotifyingHost (before);

    const auto count = moved.size();
    if (count > 4)
        moved.removeRange (4, count - 4);
    INFO (parameter.getName (128) << context << ", " << count << " texts, the first: " << moved.joinIntoString ("; "));
    CHECK (count == 0);
}

/** CHECKs that a choice takes each of its names in lower and upper case, spaces around it. */
inline void checkChoiceNames (juce::AudioParameterChoice& choice, const juce::String& context = {})
{
    // JUCE's choice keeps its text functions private; the base class has them public.
    auto& parameter = static_cast<juce::AudioProcessorParameter&> (choice);
    juce::StringArray differing;
    for (int i = 0; i < choice.choices.size(); ++i)
        for (const auto& typed : { choice.choices[i].toLowerCase(), choice.choices[i].toUpperCase(), " " + choice.choices[i] + " " })
            if (const auto read = juce::roundToInt (choice.convertFrom0to1 (parameter.getValueForText (typed))); read != i)
                differing.add ("\"" + typed + "\" reads as " + choice.choices[read]);
    INFO (choice.getName (128) << context << ": " << differing.joinIntoString ("; "));
    CHECK (differing.isEmpty());
}

/** CHECKs that the text alone carries the unit: a VST3 host appends the label, and shows "0.0 dB dB" or "Off Hz". */
inline void checkNoLabel (juce::AudioProcessorParameter& parameter)
{
    INFO (parameter.getName (128) << " shows \"" << parameter.getCurrentValueAsText() << "\"");
    CHECK (parameter.getLabel() == juce::String());
}

/** CHECKs that the parameter's text half way along its range ends in the unit; a time may be in seconds. */
inline void checkUnit (const juce::AudioProcessorParameter& parameter, const juce::String& unit)
{
    const auto text = parameter.getText (0.5f, 0);
    INFO (parameter.getName (128) << " shows \"" << text << "\", unit " << unit);
    CHECK ((text.endsWith (unit) || (unit == "ms" && text.endsWith (" s"))));
}

/** CHECKs every parameter of the processor. */
inline void checkTextRoundTrips (juce::AudioProcessor& p, const juce::String& context = {})
{
    for (auto* parameter : p.getParameters())
    {
        checkNoLabel (*parameter);
        checkTextRoundTrip (*parameter, context);
        checkUnreadableText (*parameter, context);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter))
            checkChoiceNames (*choice, context);
    }
}

} // namespace myzel::testing
