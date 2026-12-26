#include <catch2/catch_test_macros.hpp>

#include "common/plugin/TypedNumber.h"

using namespace myzel::plugin;

// common/plugin/TypedNumber.h, which has no suite of its own.
TEST_CASE ("Typed numbers: decimals, thousands and minus signs", "[parameters][text]")
{
    const auto reads = [] (const char* typed, float expected)
    {
        INFO (typed << " -> " << plainNumber (juce::CharPointer_UTF8 (typed)));
        const auto number = numberIn (juce::CharPointer_UTF8 (typed));
        REQUIRE (number.has_value());
        CHECK (std::abs (*number - expected) <= 1.0e-6f * std::abs (expected));
    };

    // A comma after a lone 0, or after nothing, is a decimal whatever follows.
    reads ("0,125 s", 0.125f);
    reads ("-0,125", -0.125f);
    reads (",125", 0.125f);
    reads ("-,125", -0.125f);
    reads ("0,5", 0.5f);
    reads ("0,000", 0.0f);

    reads ("1,000 Hz", 1000.0f);
    reads ("-1,000", -1000.0f);
    reads ("26,000", 26000.0f);
    reads ("1,234,567", 1234567.0f);
    reads ("1,5 s", 1.5f);
    reads ("19,98 kHz", 19.98f);
    reads ("1,0005", 1.0005f);
    reads ("1000,125", 1000.125f);

    // With both, the last is the decimal.
    reads ("1.000,5", 1000.5f);
    reads ("1,000.5", 1000.5f);
    reads ("1.234.567,5", 1234567.5f);
    reads ("1,234,567.5", 1234567.5f);

    reads ("1.000", 1.0f);
    reads ("1,000.", 1000.0f);
    reads ("1,", 1.0f);
    reads ("\xe2\x88\x92" "6,5 dB", -6.5f);
    reads ("\xe2\x80\x93" "6.5", -6.5f);
    reads ("\xe2\x80\x92" "6.5", -6.5f);
    for (const auto* nothing : { "off", "", "-", "+", ".", " dB", "inf", "nan", "dark 3" })
        CHECK_FALSE (numberIn (nothing).has_value());

    CHECK (plainNumber ("Highs 3,5") == "Highs 3.5");
    CHECK (plainNumber ("1, 3") == "1, 3");
    CHECK (plainNumber ("no, number") == "no, number");
}

TEST_CASE ("Typed numbers: one number and its unit", "[parameters][text]")
{
    const auto near = [] (std::optional<float> read, float expected) { return read && std::abs (*read - expected) <= 1.0e-6f * std::abs (expected); };

    CHECK (near (onlyNumberIn ("5"), 5.0f));
    CHECK (near (onlyNumberIn (" +5.5 dB "), 5.5f));
    CHECK (near (onlyNumberIn ("5."), 5.0f));
    CHECK (near (onlyNumberIn ("5,"), 5.0f));
    CHECK (near (onlyNumberIn (",5"), 0.5f));
    CHECK (near (onlyNumberIn (juce::CharPointer_UTF8 ("\xe2\x88\x92" "6,5 dB")), -6.5f));
    for (const auto* misread : { "", "dB", "-", "+ dB", "4.5.1k", "5-3", "6 - 2", "1e4", "--3", "5 5" })
    {
        INFO (misread);
        CHECK_FALSE (onlyNumberIn (misread).has_value());
        CHECK_FALSE (hertzIn (misread).has_value());
        CHECK_FALSE (millisecondsIn (misread).has_value());
    }

    for (const auto* typed : { "4500", "4500 Hz", "4,500 Hz", "4.5k", "4,5 KHZ" })
        CHECK (near (hertzIn (typed), 4500.0f));

    for (const auto* typed : { "200", "200 ms", "200MS", "0.2 s", "0,2 S", "0,200 s", "0.2 seconds", "200000 us" })
        CHECK (near (millisecondsIn (typed), 200.0f));
    for (const auto* micro : { "\xc2\xb5", "\xce\xbc" })
        CHECK (near (millisecondsIn (juce::CharPointer_UTF8 ((std::string ("200000 ") + micro + "s").c_str())), 200.0f));

    for (const auto* dark : { "dark 3,5", "DARK 3.5", "-3.5", "dark -3.5" })
        CHECK (near (sidedNumberIn (dark, "dark"), -3.5f));
    CHECK (near (sidedNumberIn ("bright 3.5", "dark"), 3.5f));
    CHECK_FALSE (sidedNumberIn ("dark", "dark").has_value());
}

TEST_CASE ("Typed numbers: text as a CLAP host hands it over", "[parameters][text]")
{
    // The UTF-8 bytes, one per character.
    CHECK (onlyNumberIn (juce::String ("\xe2\x88\x92" "6.5 dB")) == -6.5f);
    CHECK (decodedText (juce::String ("\xe2\x88\x9e")) == juce::String::charToString ((juce::juce_wchar) 0x221e));
    CHECK (decodedText ("plain") == "plain");
    CHECK (decodedText (juce::String::charToString ((juce::juce_wchar) 0x00b5)) == juce::String::charToString ((juce::juce_wchar) 0x00b5));
}

TEST_CASE ("Typed parameters: text that says nothing changes nothing, names take any case", "[parameters][text]")
{
    // JUCE's own parameter types keep their text functions private; the base class has them public.
    const auto read = [] (const juce::AudioProcessorParameter& p, const char* typed) { return p.getValueForText (typed); };

    const auto number = floatParameter ({ "number", 1 }, "Number", { 0.0f, 10.0f }, 5.0f, juce::AudioParameterFloatAttributes(),
                                        [] (const juce::String& s) { return s == "off" ? 0.0f : onlyNumberIn (s); });
    const auto plain = [&] (const char* typed) { return number->convertFrom0to1 (read (*number, typed)); };
    CHECK (std::abs (plain ("2,5") - 2.5f) < 1.0e-5f);
    CHECK (juce::exactlyEqual (plain (" OFF "), 0.0f));
    for (const auto* nothing : { "", "-", "abc" })
        CHECK (juce::exactlyEqual (plain (nothing), 5.0f));

    const auto choice = choiceParameter ({ "choice", 1 }, "Choice", { "Split", "Spectral", "Wide" }, 2);
    const auto index = [&] (const char* typed) { return juce::roundToInt (choice->convertFrom0to1 (read (*choice, typed))); };
    CHECK (index ("spectral") == 1);
    CHECK (index (" SPLIT ") == 0);
    CHECK (index ("abc") == 2);
    CHECK (index ("") == 2);

    const auto toggle = switchParameter ({ "switch", 1 }, "Switch", true, "Manual", "Auto");
    CHECK (static_cast<juce::AudioProcessorParameter&> (*toggle).getText (0.0f, 32) == "Manual");
    for (const auto on : { false, true })
    {
        toggle->setValueNotifyingHost (on ? 1.0f : 0.0f);
        for (const auto* typed : { "auto", "AUTO", "On", "yes", "true", "1" })
            CHECK (juce::exactlyEqual (read (*toggle, typed), 1.0f));
        for (const auto* typed : { "manual", "Off", "no", "false", "0" })
            CHECK (juce::exactlyEqual (read (*toggle, typed), 0.0f));
        for (const auto* nothing : { "", "-", "abc" })
            CHECK (juce::exactlyEqual (read (*toggle, nothing), on ? 1.0f : 0.0f));
    }
}
