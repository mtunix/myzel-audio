// Gate 10, `.agate` round trip (src/formats/NOTES.md, Gates): save → load → save is byte-identical for
// 1,000 generated documents that set every schema field and carry unknown keys at every level, and
// the instrument read back equals the one written.

#include "formats/AgateDocument.h"
#include "formats/DocumentGenerator.h"

#include <catch2/catch_test_macros.hpp>

#include <iostream>

using namespace agate;
using namespace agate::formats;

namespace
{
    engine::Instrument comparable (engine::Instrument i)
    {
        engine::clearRunTimeFields (i);
        testing::sortBags (i);
        return i;
    }

    /** Report items a generated document may cause: its own unknown keys, nothing else. */
    bool onlyInjectedUnknowns (const LoadReport& report)
    {
        for (const auto& item : report.items)
            if (item.code != "unknownKey" || ! item.what.startsWith ("x-"))
                return false;
        return true;
    }
} // namespace

TEST_CASE ("Gate 10: save then load then save is byte-identical over 1000 generated documents", "[formats][gate10][roundtrip]")
{
    int documents = 0, withUnknowns = 0, groups = 0, zones = 0, slots = 0;
    size_t bytes = 0;

    for (std::uint64_t seed = 1; seed <= 1000; ++seed)
    {
        INFO ("seed " << seed);
        const auto original = testing::DocumentGenerator (seed).instrument();

        const auto first = writeDocumentUtf8 (original);
        const auto read = readDocument (first.data(), first.size());
        REQUIRE (read.result.wasOk());
        const auto firstItem = read.report.items.empty() ? juce::String() : read.report.items.front().code + " " + read.report.items.front().where;
        INFO (firstItem);
        REQUIRE (onlyInjectedUnknowns (read.report));

        const auto second = writeDocumentUtf8 (read.instrument);
        REQUIRE (second == first);

        // Equal instruments, not only equal text: a reader that took a known key for an unknown one
        // would still write it back verbatim.
        REQUIRE (comparable (read.instrument) == comparable (original));

        ++documents;
        withUnknowns += read.report.items.empty() ? 0 : 1;
        groups += (int) original.groups.size();
        slots += (int) original.matrix.size();
        for (const auto& g : original.groups)
            zones += (int) g.zones.size();
        bytes += first.size();
    }

    CHECK (documents == 1000);
    // The generator must actually exercise the unknown-key path and the nested arrays.
    CHECK (withUnknowns > 500);
    CHECK (zones > 5000);
    CHECK (slots > 5000);
    UNSCOPED_INFO ("documents " << documents << ", with unknown keys " << withUnknowns << ", groups " << groups << ", zones "
                                << zones << ", slots " << slots << ", bytes " << bytes);
    SUCCEED();
}

TEST_CASE ("Gate 10: a document read twice gives the same handles-free instrument and the same text", "[formats][gate10]")
{
    const auto original = testing::DocumentGenerator (77).instrument();
    const auto text = writeDocument (original);

    const auto a = readDocument (text);
    const auto b = readDocument (text);
    REQUIRE (a.result.wasOk());
    REQUIRE (b.result.wasOk());
    CHECK (comparable (a.instrument) == comparable (b.instrument));
    CHECK (writeDocument (a.instrument) == text);
}

TEST_CASE ("Gate 10: every run-time handle of a read document is fresh", "[formats][gate10][model]")
{
    const auto text = writeDocumentUtf8 (testing::DocumentGenerator (5).instrument());
    const auto a = readDocument (text.data(), text.size());
    const auto b = readDocument (text.data(), text.size());

    std::vector<engine::Handle> handles;
    for (const auto* read : { &a, &b })
    {
        for (const auto& s : read->instrument.samples)
            handles.push_back (s.handle);
        for (const auto& g : read->instrument.groups)
        {
            handles.push_back (g.handle);
            for (const auto& z : g.zones)
                handles.push_back (z.handle);
        }
        for (const auto& m : read->instrument.matrix)
            handles.push_back (m.handle);
    }

    std::sort (handles.begin(), handles.end());
    CHECK (std::adjacent_find (handles.begin(), handles.end()) == handles.end());
    CHECK (std::find (handles.begin(), handles.end(), engine::noHandle) == handles.end());
}

TEST_CASE ("Gate 10: print the generated document of AGATE_SEED", "[.print]")
{
    const auto seed = juce::SystemStats::getEnvironmentVariable ("AGATE_SEED", "1").getLargeIntValue();
    std::cout << writeDocumentUtf8 (testing::DocumentGenerator ((std::uint64_t) seed).instrument());
}
