// The shared manual code's own tests (common/manual; common/DESIGN.md, Manual), hosted here like the gate
// kit's: the kit has no suite of its own.

#include "common/manual/Manual.h"

#include <catch2/catch_test_macros.hpp>

using namespace myzel::manual;

namespace
{

std::vector<std::string> anchorsOf (const Document& doc)
{
    std::vector<std::string> anchors;
    for (const auto& h : doc.headings())
        anchors.push_back (h.anchor);
    return anchors;
}

} // namespace

TEST_CASE ("Manual kit: slugs follow GitHub", "[manualkit]")
{
    CHECK (slug ("Time (centre)") == "time-centre");
    CHECK (slug ("Measured, not claimed") == "measured-not-claimed");
    CHECK (slug ("The \xe2\x9a\x99 menu") == "the--menu");
    CHECK (slug ("Glitch: the medium fails") == "glitch-the-medium-fails");
    CHECK (slug ("`Mix` and *Width*") == "mix-and-width");
    CHECK (slug ("**Bold** and [a link](MANUAL.md#x)") == "bold-and-a-link");
    CHECK (slug ("snake_case and __strong__") == "snake_case-and-strong");
    CHECK (slug ("A \xe2\x80\x94 B") == "a--b");
    CHECK (slug ("Live 4\xc3\x97") == "live-4");
    CHECK (slug ("C++ & co.") == "c--co");
    CHECK (slug ("\xc3\x9c" "ber \xc3\x84rger") == "\xc3\xbc" "ber-\xc3\xa4rger");
    CHECK (slug ("1/4 dotted") == "14-dotted");
    CHECK (slug ("Escaped \\* star") == "escaped--star");
}

TEST_CASE ("Manual kit: slugs beyond ASCII follow GitHub", "[manualkit]")
{
    CHECK (slug ("Tone\xe2\x84\xa2") == "tone");
    CHECK (slug ("\xc2\xbf" "Qu\xc3\xa9?") == "qu\xc3\xa9");
    CHECK (slug ("dB\xc2\xb2 x") == "db-x");
    CHECK (slug ("\xc2\xbd step") == "-step");
    CHECK (slug ("\xe2\x91\xa0 One") == "-one");
    CHECK (slug ("\xe2\x84\xa6") == "\xcf\x89");
    CHECK (slug ("\xe1\xba\x9e") == "\xc3\x9f");
    CHECK (slug ("\xc4\xb0") == "i\xcc\x87");
    CHECK (slug ("\xce\x9f\xce\x94\xce\x9f\xce\xa3") == "\xce\xbf\xce\xb4\xce\xbf\xcf\x82");
    CHECK (slug ("\xce\xa3") == "\xcf\x83");
    CHECK (slug ("Ma\xc2\xaa \xc2\xb5s") == "ma\xc2\xaa-\xc2\xb5s");
}

TEST_CASE ("Manual kit: malformed UTF-8 is dropped, never read as Latin-1", "[manualkit]")
{
    CHECK (slug ("\xc3" "A") == "a");
    CHECK (slug ("x \xf0") == "x-");
    CHECK (slug ("\xe2\x82") == "");
    CHECK (slug ("\x80" "b\xff") == "b");
}

TEST_CASE ("Manual kit: plain text drops inline markdown", "[manualkit]")
{
    CHECK (plainText ("**Threshold** (Voice)") == "Threshold (Voice)");
    CHECK (plainText ("`a*b` *c*") == "a*b c");
    CHECK (plainText ("[*Loudness match*](#loudness-match)") == "Loudness match");
    CHECK (plainText ("2 * 3") == "2 * 3");
    CHECK (plainText ("a \\| b") == "a | b");
}

TEST_CASE ("Manual kit: repeated headings are numbered as GitHub numbers them", "[manualkit]")
{
    const Document doc ("# A\n## A\n## A-1\n## A\n### Header ###\n");
    CHECK (anchorsOf (doc) == std::vector<std::string> { "a", "a-1", "a-1-1", "a-2", "header" });
    CHECK (doc.headings()[4].text == "Header");
    CHECK (doc.headings()[4].level == 3);
}

TEST_CASE ("Manual kit: an empty anchor links nothing", "[manualkit]")
{
    const Document doc ("#\n\nText.\n\n## \xe2\x9a\x99\n| **X** | y |\n|---|---|\n");
    REQUIRE (doc.headings().size() == 2);
    CHECK (doc.headings()[0].anchor.empty());
    CHECK (doc.headings()[1].anchor == "-1");
    CHECK_FALSE (doc.section ("").has_value());
    CHECK_FALSE (doc.row ("", "X").has_value());
}

TEST_CASE ("Manual kit: fenced code holds no headings and no tables", "[manualkit]")
{
    const Document doc ("## One\n```\n# not a heading\n| **X** | y |\n|---|---|\n```\n~~~~\n## nor this\n~~~~\n#hashtag\n## Two\n");
    CHECK (anchorsOf (doc) == std::vector<std::string> { "one", "two" });
    CHECK_FALSE (doc.row ("one", "X").has_value());
}

TEST_CASE ("Manual kit: a section runs to the next heading of its level or higher", "[manualkit]")
{
    const Document doc ("# Manual\n\nIntro\n\n## Controls\n\nText.\n\n### Sub\n\nMore.\n\n\n## Next\nLast.\n");

    const auto controls = doc.section ("controls");
    REQUIRE (controls.has_value());
    CHECK (controls->heading == "Controls");
    CHECK (controls->level == 2);
    CHECK (controls->anchor == "controls");
    CHECK (controls->markdown == "Text.\n\n### Sub\n\nMore.");

    CHECK (doc.section ("sub")->markdown == "More.");
    CHECK (doc.section ("next")->markdown == "Last.");
    CHECK (doc.section ("manual")->markdown.find ("## Next") != std::string::npos);
    CHECK_FALSE (doc.section ("missing").has_value());
    CHECK_FALSE (Document().section ("controls").has_value());
}

TEST_CASE ("Manual kit: a table row by its bold name", "[manualkit]")
{
    const Document doc (
        "## Controls\n\n"
        "| Type | What |\n|---|---|\n| **Rate** | not this table's first cell |\n\n"
        "| Control | Range | Note |\n| :-- | :-: | --: |\n"
        "| **Threshold** (Voice) | -36 dB | a |\n"
        "| **Threshold** (Allround) | -60 dB | b |\n"
        "| **Detect Low**, **High** | 1.5 kHz | c \\| d |\n"
        "| **Short** | 1 |\n\n"
        "### Sub\n\n| Control | What |\n|---|---|\n| **Deep** | below |\n\n"
        "## Other\n\n| Control | What |\n|---|---|\n| **Outside** | x |\n");

    const auto voice = doc.row ("controls", "Threshold");
    REQUIRE (voice.has_value());
    CHECK (voice->heading == "Controls");
    CHECK (voice->anchor == "controls");
    REQUIRE (voice->cells.size() == 3);
    CHECK (voice->cells[0] == std::pair<std::string, std::string> { "Control", "**Threshold** (Voice)" });
    CHECK (voice->cells[1] == std::pair<std::string, std::string> { "Range", "-36 dB" });

    CHECK (doc.row ("controls", "Threshold (Allround)")->cells[2].second == "b");
    CHECK (doc.row ("controls", "High")->cells[2].second == "c | d");
    CHECK (doc.row ("controls", "Rate")->cells[0].first == "Type");
    CHECK (doc.row ("controls", "Short")->cells[2].second.empty());

    const auto deep = doc.row ("controls", "Deep");
    REQUIRE (deep.has_value());
    CHECK (deep->heading == "Sub");
    CHECK (deep->anchor == "sub");

    CHECK_FALSE (doc.row ("controls", "Outside").has_value());
    CHECK_FALSE (doc.row ("controls", "Control").has_value());
    CHECK_FALSE (doc.row ("missing", "Threshold").has_value());
}

TEST_CASE ("Manual kit: the row-name rule and the delimiter row", "[manualkit]")
{
    CHECK (rowNamed ("**Threshold** (Voice)", "Threshold"));
    CHECK (rowNamed ("**Threshold** (Voice)", "Threshold (Voice)"));
    CHECK (rowNamed ("**Detect Low**, **High**", "High"));
    CHECK (rowNamed ("Plain", "Plain"));
    CHECK_FALSE (rowNamed ("**Threshold** (Voice)", "Voice"));
    CHECK_FALSE (rowNamed ("", ""));

    CHECK (isDelimiterRow ("|---|:--:|"));
    CHECK (isDelimiterRow (" --- | :-- "));
    CHECK_FALSE (isDelimiterRow ("| a | b |"));
    CHECK_FALSE (isDelimiterRow ("|   |   |"));
    CHECK_FALSE (isDelimiterRow ("| - x | - |"));
}

TEST_CASE ("Manual kit: the map file", "[manualkit]")
{
    const auto map = parseMap ("# Control ID\tanchor\trow\tsee also\n"
                               "\n"
                               "threshold\tcontrols\tThreshold\tshapes speed\n"
                               "mode\tthe-four-modes\n"
                               "learn\tinput-and-learn\t\tcontrols\r\n"
                               "broken\n"
                               "\tno-id\n");
    REQUIRE (map.size() == 3);
    CHECK (map.at ("threshold").anchor == "controls");
    CHECK (map.at ("threshold").row == "Threshold");
    CHECK (map.at ("threshold").isRow());
    CHECK (map.at ("threshold").seeAlso == std::vector<std::string> { "shapes", "speed" });
    CHECK_FALSE (map.at ("mode").isRow());
    CHECK (map.at ("mode").seeAlso.empty());
    CHECK_FALSE (map.at ("learn").isRow());
    CHECK (map.at ("learn").seeAlso == std::vector<std::string> { "controls" });
}

TEST_CASE ("Manual kit: the accessor and the online link", "[manualkit]")
{
    const PluginManual manual (Embedded { "galena", "# Galena\n## Quick start\nPlay.\n", "ceiling\tquick-start\n", "release-0.4.0", "https://github.com/mtunix/myzel-audio" });
    CHECK (manual.available());
    CHECK (manual.url ("quick-start") == "https://github.com/mtunix/myzel-audio/blob/release-0.4.0/plugins/galena/docs/MANUAL.md#quick-start");
    CHECK (manual.url() == "https://github.com/mtunix/myzel-audio/blob/release-0.4.0/plugins/galena/docs/MANUAL.md");
    CHECK (manual.link ("ceiling")->anchor == "quick-start");
    CHECK (manual.section ("quick-start")->markdown == "Play.");

    const PluginManual none (Embedded { "basalt", {}, {}, "dev", "https://github.com/mtunix/myzel-audio" });
    CHECK_FALSE (none.available());
    CHECK (none.url ("quick-start").empty());
    CHECK_FALSE (none.section ("quick-start").has_value());
}
