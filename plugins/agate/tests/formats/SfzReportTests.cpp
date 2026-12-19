// Gate 10, reports (src/formats/NOTES.md, Gates): the SFZ feature file's load report equals the list
// its generator wrote by hand from the mapping table: every unsupported opcode once per kind, with its
// count, and no item the list does not name.

#include "formats/SfzImport.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <tuple>

using namespace agate;
using namespace agate::formats;

namespace
{
    const juce::File featureDir = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/sfz/feature");

    const char* severityName (ReportItem::Severity s)
    {
        switch (s)
        {
            case ReportItem::Severity::info:         return "info";
            case ReportItem::Severity::approximated: return "approximated";
            case ReportItem::Severity::unsupported:  return "unsupported";
            case ReportItem::Severity::error:        return "error";
        }
        return "?";
    }

    using Line = std::tuple<std::string, std::string, std::string, int>;

    std::set<Line> expectedReport()
    {
        std::set<Line> lines;
        juce::StringArray text;
        featureDir.getChildFile ("expected-report.txt").readLines (text);
        for (const auto& l : text)
        {
            if (l.startsWith ("#") || l.trim().isEmpty())
                continue;
            juce::StringArray parts;
            parts.addTokens (l, "|", {});
            parts.trim();
            REQUIRE (parts.size() == 4);
            lines.emplace (parts[0].toStdString(), parts[1].toStdString(), parts[2].toStdString(), parts[3].getIntValue());
        }
        return lines;
    }
}

TEST_CASE ("SFZ feature file: the load report names every reported opcode once, with its count", "[sfz][report][gates]")
{
    SfzImportOptions options;
    options.fingerprints = false;
    const auto read = importSfz (featureDir.getChildFile ("feature.sfz"), options);
    REQUIRE (read.result.wasOk());

    std::set<Line> actual;
    std::set<std::pair<std::string, std::string>> kinds;
    for (const auto& item : read.report.items)
    {
        actual.emplace (severityName (item.severity), item.code.toStdString(), item.what.toStdString(), item.count);
        INFO (item.code << " " << item.what << " appears twice");
        CHECK (kinds.emplace (item.code.toStdString(), item.what.toStdString()).second);
    }

    const auto expected = expectedReport();
    for (const auto& e : expected)
    {
        INFO ("expected: " << std::get<0> (e) << " | " << std::get<1> (e) << " | " << std::get<2> (e) << " | " << std::get<3> (e));
        CHECK (actual.count (e) == 1);
    }
    for (const auto& a : actual)
    {
        INFO ("not expected: " << std::get<0> (a) << " | " << std::get<1> (a) << " | " << std::get<2> (a) << " | " << std::get<3> (a));
        CHECK (expected.count (a) == 1);
    }
}
