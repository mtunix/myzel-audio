// The JSON layer under `.agate` (src/formats/Json.h): RFC 8259 grammar, UTF-8 checks, the nesting
// limit, numbers that read back to the bit in any C locale, and the printer's fixed layout.

#include "formats/Json.h"

#include <catch2/catch_test_macros.hpp>

#include <clocale>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>

using namespace agate::formats;

namespace
{
    bool parses (std::string_view text)
    {
        return json::parse (text).has_value();
    }

    std::string compact (std::string_view text)
    {
        json::Reader reader (text.data(), text.size());
        std::string out;
        if (! reader.capture (out) || ! reader.atEnd())
            return "<error>";
        return out;
    }

    template <typename T>
    bool sameBits (T a, T b)
    {
        return std::memcmp (&a, &b, sizeof (T)) == 0;
    }
} // namespace

TEST_CASE ("JSON: valid texts parse and invalid ones are refused", "[formats][json]")
{
    for (const auto* good : { "{}", "[]", "0", "-0", "1e5", "1E+5", "-1.5e-3", "\"\"", "true", "false", "null", " \t\r\n{ \"a\" : [ 1 , 2 ] } ",
                              "{\"a\":{\"b\":[{}]}}", "\"\\u00e9\\ud83d\\ude00\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "[\"\xc3\xa9\xf0\x9f\x98\x80\"]" })
    {
        INFO (good);
        CHECK (parses (good));
    }

    for (const auto* bad : { "", "{", "}", "[1,]", "{\"a\":1,}", "{\"a\"}", "{\"a\" 1}", "{a:1}", "[01]", "[1.]", "[.5]", "[+1]", "[1e]",
                             "[-]", "[tru]", "[nul]", "[\"\\x\"]", "[\"\\u12\"]", "[\"a]", "[\"\n\"]", "[1] [2]", "[NaN]", "[Infinity]",
                             "{\"a\":1 \"b\":2}", "[\"\xc3\"]", "[\"\xc0\xaf\"]", "[\"\xed\xa0\x80\"]", "[\"\xf4\x90\x80\x80\"]", "\xef\xbb\xbf{}" })
    {
        INFO (bad);
        CHECK_FALSE (parses (bad));
    }
}

TEST_CASE ("JSON: nesting deeper than 64 is refused without recursion trouble", "[formats][json]")
{
    const auto nested = [] (int depth) { return std::string ((size_t) depth, '[') + std::string ((size_t) depth, ']'); };

    CHECK (parses (nested (64)));
    CHECK_FALSE (parses (nested (65)));
    CHECK_FALSE (parses (nested (1000000)));

    json::Reader reader ("[[[[", 4);
    std::string out;
    CHECK_FALSE (reader.capture (out));
    CHECK (reader.error().startsWith ("unterminated array"));
}

TEST_CASE ("JSON: strings are re-escaped canonically, unpaired surrogates and NUL become U+FFFD", "[formats][json]")
{
    CHECK (compact ("\"\\u0041\\/\"") == "\"A/\"");
    CHECK (compact ("\"\\ud83d\\ude00\"") == "\"\xf0\x9f\x98\x80\"");
    CHECK (compact ("\"\\ud83d\"") == "\"\xef\xbf\xbd\"");
    CHECK (compact ("\"\\ude00x\"") == "\"\xef\xbf\xbdx\"");
    CHECK (compact ("\"\\u0000\"") == "\"\xef\xbf\xbd\"");
    CHECK (compact ("\"\\u001f\\t\"") == "\"\\u001f\\t\"");
    CHECK (compact ("{ \"a\" : [ 1.50 , -0 , 1E3 ] }") == "{\"a\":[1.50,-0,1E3]}");
    CHECK (json::quote ("a\"b\\c\x01\x7f") == "\"a\\\"b\\\\c\\u0001\x7f\"");
}

TEST_CASE ("JSON: errors name the line and column", "[formats][json]")
{
    const std::string text = "{\n  \"a\": [1,\n  2,,\n]}";
    json::Reader reader (text.data(), text.size());
    std::string out;
    CHECK_FALSE (reader.capture (out));
    CHECK (reader.error() == "expected a value (line 3, column 5)");
}

TEST_CASE ("JSON: floats and doubles write the shortest text that reads back to the same bits", "[formats][json]")
{
    std::mt19937 rng (11);

    for (int i = 0; i < 20000; ++i)
    {
        std::uint32_t fb = rng();
        float f;
        std::memcpy (&f, &fb, 4);
        if (! std::isfinite (f))
            continue;

        float back = 0.0f;
        const auto text = json::formatFloat (f);
        json::parseFloat (text, back);
        INFO (text);
        CHECK ((sameBits (back, f) || (juce::exactlyEqual (f, 0.0f) && juce::exactlyEqual (back, 0.0f))));
        CHECK (parses (text));

        const auto d = std::ldexp ((double) rng() / 4294967296.0, (int) (rng() % 200) - 100);
        double dback = 0.0;
        json::parseDouble (json::formatDouble (d), dback);
        CHECK (sameBits (dback, d));
    }

    CHECK (json::formatFloat (0.1f) == "0.1");
    CHECK (json::formatFloat (60.0f) == "60");
    CHECK (json::formatFloat (-0.0f) == "0");
    CHECK (json::formatFloat (std::numeric_limits<float>::infinity()) == "0");
    CHECK (json::formatDouble (44100.0) == "44100");
    CHECK (json::formatDouble (0.1) == "0.1");
    CHECK (json::formatFloat (1.0e20f) == "1e+20");
}

TEST_CASE ("JSON: numbers ignore a decimal-comma C locale", "[formats][json]")
{
    const std::string before = std::setlocale (LC_NUMERIC, nullptr);
    const char* set = nullptr;
    for (const auto* name : { "de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "de_DE" })
        if ((set = std::setlocale (LC_NUMERIC, name)) != nullptr)
            break;

    float f = 0.0f;
    double d = 0.0;
    json::parseFloat ("1.5", f);
    json::parseDouble ("-2.25e1", d);
    const auto text = json::formatFloat (0.75f);
    std::setlocale (LC_NUMERIC, before.c_str());

    if (set == nullptr)
        WARN ("no decimal-comma locale installed: checked in the C locale only");

    CHECK (juce::exactlyEqual (f, 1.5f));
    CHECK (juce::exactlyEqual (d, -22.5));
    CHECK (text == "0.75");
}

TEST_CASE ("JSON: a decimal text parses whole or not at all", "[formats][json]")
{
    const std::pair<const char*, double> good[] { { "0", 0.0 }, { "60", 60.0 }, { "+1.5", 1.5 }, { "-2.25", -2.25 }, { ".5", 0.5 }, { "5.", 5.0 },
                                                  { "007", 7.0 }, { "1e3", 1000.0 }, { "-2.5E-1", -0.25 }, { "1e+2", 100.0 } };
    for (const auto& [text, expected] : good)
    {
        INFO (text);
        const auto value = json::parseDecimal (text);
        REQUIRE (value.has_value());
        CHECK (juce::exactlyEqual (*value, expected));
    }

    for (const auto* bad : { "", ".", "+", "-", "+-1", "1e", "1e+", "e5", "1,5", "1.5dB", " 1", "1 ", "1.2.3", "0x10", "inf", "nan", "1e999" })
    {
        INFO (bad);
        CHECK_FALSE (json::parseDecimal (bad).has_value());
    }
    CHECK_FALSE (json::parseDecimal (std::string_view ("1\0", 2)).has_value());
}

TEST_CASE ("JSON: integers parse exactly, round fractions and saturate", "[formats][json]")
{
    std::int64_t v = 0;
    CHECK (json::parseInt ("9223372036854775807", v) == json::NumberRead::exact);
    CHECK (v == std::numeric_limits<std::int64_t>::max());
    CHECK (json::parseInt ("-9223372036854775808", v) == json::NumberRead::exact);
    CHECK (v == std::numeric_limits<std::int64_t>::min());
    CHECK (json::parseInt ("9223372036854775808", v) == json::NumberRead::overflow);
    CHECK (v == std::numeric_limits<std::int64_t>::max());
    CHECK (json::parseInt ("-1e300", v) == json::NumberRead::overflow);
    CHECK (v == std::numeric_limits<std::int64_t>::min());
    CHECK (json::parseInt ("60.0", v) == json::NumberRead::exact);
    CHECK (v == 60);
    CHECK (json::parseInt ("2.5", v) == json::NumberRead::rounded);
    CHECK (v == 3);
    CHECK (json::parseInt ("1e3", v) == json::NumberRead::exact);
    CHECK (v == 1000);

    float f = 0.0f;
    CHECK (json::parseFloat ("1e39", f) == json::NumberRead::overflow);
    CHECK (juce::exactlyEqual (f, std::numeric_limits<float>::max()));
}

TEST_CASE ("JSON: the printer's layout is fixed", "[formats][json]")
{
    auto root = json::Node::object();
    auto inlineObject = json::Node::object();
    inlineObject.add ("lo", json::Node::integer (0));
    inlineObject.add ("hi", json::Node::integer (127));
    root.add ("key", std::move (inlineObject));

    auto points = json::Node::array();
    auto pair = json::Node::array();
    pair.push (json::Node::integer (1));
    pair.push (json::Node::number (0.5f));
    points.push (std::move (pair));
    root.add ("points", std::move (points));

    auto list = json::Node::array();
    list.push (json::Node::object());
    root.add ("list", std::move (list));
    root.add ("empty", json::Node::array());
    root.add ("name", json::Node::string ("\xc3\xa9\n"));

    CHECK (json::print (root) == "{\n"
                                 "  \"key\": { \"lo\": 0, \"hi\": 127 },\n"
                                 "  \"points\": [[1, 0.5]],\n"
                                 "  \"list\": [\n"
                                 "    {}\n"
                                 "  ],\n"
                                 "  \"empty\": [],\n"
                                 "  \"name\": \"\xc3\xa9\\n\"\n"
                                 "}\n");

    // What the printer writes, the reader reads, and capture → parse → print is a fixed point.
    const auto text = json::print (root);
    const auto again = json::parse (compact (text));
    REQUIRE (again.has_value());
    CHECK (json::print (*again) == text);
}
