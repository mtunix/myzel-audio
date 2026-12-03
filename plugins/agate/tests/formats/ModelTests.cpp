// The instrument area's message-thread helpers (src/dsp/engine/InstrumentModel.h; engine NOTES.md,
// Identifiers, Data model): stable IDs re-drawn only on a collision, handles never reused, merge and
// paste, a new instrument's defaults, validation that is idempotent, and the globals' parameter map.
// The engine NOTES' M1 test plan names these `[model]`; they build with the formats area, which owns
// Instrument*.cpp (tests/CMakeLists.txt).

#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"
#include "formats/DocumentGenerator.h"

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <random>
#include <set>

using namespace agate;
using namespace agate::engine;

TEST_CASE ("Model: IDs are a prefix and 8 lowercase hex digits, re-drawn while taken", "[formats][model]")
{
    juce::Random random (42);
    std::set<juce::String> seen;

    for (const auto kind : { IdKind::group, IdKind::zone, IdKind::sample, IdKind::slot })
        for (int i = 0; i < 200; ++i)
        {
            const auto id = drawId (kind, random, {});
            CHECK (isCanonicalId (kind, id));
            CHECK (id[0] == (juce::juce_wchar) idPrefix (kind));
            seen.insert (id);
        }

    CHECK (seen.size() == 800);
    CHECK_FALSE (isCanonicalId (IdKind::zone, "g0000abcd"));
    CHECK_FALSE (isCanonicalId (IdKind::zone, "z0000ABCD"));
    CHECK_FALSE (isCanonicalId (IdKind::zone, "z0000abc"));

    // A draw that collides is re-drawn: the first five candidates are refused.
    int refusals = 0;
    const auto id = drawId (IdKind::zone, random, [&] (const juce::String&) { return refusals++ < 5; });
    CHECK (refusals == 6);
    CHECK (isCanonicalId (IdKind::zone, id));
}

TEST_CASE ("Model: a new instrument has one group and the three default slots", "[formats][model]")
{
    juce::Random random (7);
    const auto i = newInstrument (random);

    REQUIRE (i.groups.size() == 1);
    CHECK (isCanonicalId (IdKind::group, i.groups[0].id));
    CHECK (i.groups[0].handle != noHandle);
    REQUIRE (i.matrix.size() == 3);
    CHECK (i.matrix[0].source.source == ModSource::env2);
    CHECK (i.matrix[0].target == ModTarget::filter1Cutoff);
    CHECK (i.matrix[1].source.source == ModSource::lfo1);
    CHECK (i.matrix[1].via.source == ModSource::modWheel);
    CHECK (i.matrix[1].target == ModTarget::pitch);
    CHECK (i.matrix[2].source.source == ModSource::velocity);
    CHECK (i.matrix[2].target == ModTarget::filter1Cutoff);
    for (const auto& m : i.matrix)
    {
        CHECK (juce::exactlyEqual (m.amount, 0.0f));
        CHECK (isCanonicalId (IdKind::slot, m.id));
    }
    CHECK (i.matrix[0].id != i.matrix[1].id);
}

TEST_CASE ("Model: run-time handles are never reused and never saved", "[formats][model]")
{
    std::set<Handle> handles;
    for (int i = 0; i < 10000; ++i)
        CHECK (handles.insert (newHandle()).second);
    CHECK (handles.count (noHandle) == 0);

    juce::Random random (3);
    auto instrument = newInstrument (random);
    const auto text = formats::writeDocument (instrument);
    CHECK_FALSE (text.contains ("handle"));

    clearRunTimeFields (instrument);
    CHECK (instrument.groups[0].handle == noHandle);
    assignHandles (instrument);
    CHECK (instrument.groups[0].handle != noHandle);
}

TEST_CASE ("Model: merging re-draws colliding IDs and every reference follows", "[formats][model]")
{
    juce::Random random (11);

    Instrument into;
    into.samples.push_back ({});
    into.samples[0].id = "s1";
    into.samples[0].path = "a.wav";
    into.groups.push_back ({});
    into.groups[0].id = "g1";
    into.groups[0].zones.push_back ({});
    into.groups[0].zones[0].id = "z1";
    into.groups[0].zones[0].sampleId = "s1";
    assignHandles (into);

    Instrument from = into;
    from.samples.push_back ({});
    from.samples[1].id = "s2";
    from.samples[1].path = "b.wav";
    from.samples[0].path = "other.wav";              // same ID, another file: a collision
    from.groups[0].zones.push_back ({});
    from.groups[0].zones[1].id = "z2";
    from.groups[0].zones[1].sampleId = "s2";
    from.matrix.push_back ({});
    from.matrix[0].id = "m1";
    from.matrix[0].scopeGroupId = "g1";

    const auto result = mergeInstrument (into, from, random);

    CHECK (result.idsRedrawn == 3);                  // s1, g1, z1
    CHECK (result.samplesShared == 0);
    REQUIRE (into.samples.size() == 3);
    REQUIRE (into.groups.size() == 2);
    const auto& added = into.groups[1];
    CHECK (added.id != "g1");
    CHECK (added.zones[0].id != "z1");
    CHECK (added.zones[1].id == "z2");
    CHECK (added.zones[0].sampleId == into.samples[1].id);    // the re-drawn s1
    CHECK (into.samples[1].path == "other.wav");
    CHECK (added.zones[1].sampleId == "s2");
    CHECK (into.matrix[0].scopeGroupId == added.id);
    CHECK (added.handle != into.groups[0].handle);

    // The same file under the same ID is shared, not copied.
    Instrument same = into;
    Instrument target = into;
    const auto shared = mergeInstrument (target, same, random);
    CHECK (shared.samplesShared == 3);
    CHECK (target.samples.size() == 3);
}

TEST_CASE ("Model: pasting zones and groups re-draws only colliding IDs", "[formats][model]")
{
    juce::Random random (5);
    auto i = newInstrument (random);
    Zone a, b;
    a.id = "z1";
    b.id = "zfresh";
    pasteZones (i, 0, { a, a, b }, random);

    REQUIRE (i.groups[0].zones.size() == 3);
    CHECK (i.groups[0].zones[0].id == "z1");
    CHECK (i.groups[0].zones[1].id != "z1");
    CHECK (i.groups[0].zones[2].id == "zfresh");

    auto copy = i.groups[0];
    pasteGroup (i, copy, random);
    REQUIRE (i.groups.size() == 2);
    CHECK (i.groups[1].id != i.groups[0].id);
    for (size_t z = 0; z < 3; ++z)
        CHECK (i.groups[1].zones[z].id != i.groups[0].zones[z].id);
}

TEST_CASE ("Model: validation is idempotent over damaged instruments", "[formats][model]")
{
    juce::Random random (99);
    std::mt19937 rng (99);

    for (std::uint64_t seed = 1; seed <= 200; ++seed)
    {
        auto i = formats::testing::DocumentGenerator (seed).instrument();

        // Damage: push some fields far out of range and break some relations.
        for (auto& g : i.groups)
            for (auto& z : g.zones)
            {
                z.keyLo = (int) (rng() % 400) - 100;
                z.start = (std::int64_t) (rng() % 1000) - 10;
                z.end = rng() % 2 ? endOfSample : (std::int64_t) (rng() % 1000);
                z.loop.start = (std::int64_t) (rng() % 2000) - 500;
                z.loop.end = (std::int64_t) (rng() % 2000);
                z.loop.crossfade = (std::int64_t) (rng() % 5000);
                z.fadeIn = (std::int64_t) rng();
                z.anchor = -(std::int64_t) rng();
                z.randomLo = 0.9f;
                z.randomHi = 0.1f;
                z.rrLength = 3;
                z.rrPosition = 9;
                z.levelDb = std::numeric_limits<float>::infinity();
            }
        if (! i.matrix.empty())
            i.matrix[0].amount = 1.0e9f;
        i.voice.seed = 0;

        validate (i, {}, random);
        const auto once = i;
        int issues = 0;
        validate (i, [&] (const ValidationIssue&) { ++issues; }, random);

        INFO ("seed " << seed);
        CHECK (issues == 0);
        CHECK (i == once);
    }
}

TEST_CASE ("Model: globals map to the host parameters by ID", "[formats][model]")
{
    const auto& ids = formats::globalIds();
    REQUIRE (ids.size() == 21);
    CHECK (ids[0] == "volume");
    CHECK (ids[4] == "polyMode");
    CHECK (ids[20] == "ampRelease");
    CHECK_FALSE (ids.contains ("quality"));

    Globals g;
    for (int n = 0; n < ids.size(); ++n)
        REQUIRE (formats::setGlobalValue (g, ids[n], (float) n + 0.25f));

    CHECK (juce::exactlyEqual (g.volume, 0.25f));
    CHECK (g.polyMode == VoiceMode::legato);         // 4.25 rounds to 4, limited to the last choice
    CHECK (juce::exactlyEqual (g.macros[7], 12.25f));
    CHECK (juce::exactlyEqual (g.filterResonance[1], 16.25f));
    CHECK (juce::exactlyEqual (g.ampRelease, 20.25f));
    CHECK (formats::globalValue (g, "macro3") == 7.25f);
    CHECK (formats::globalValue (g, "polyMode") == 2.0f);
    CHECK_FALSE (formats::globalValue (g, "quality").has_value());
    CHECK_FALSE (formats::setGlobalValue (g, "quality", 1.0f));

    const Globals defaults;
    CHECK (formats::globalValue (defaults, "ampDecay") == 500.0f);
    CHECK (formats::globalValue (defaults, "filter2Cutoff") == 20000.0f);
}
