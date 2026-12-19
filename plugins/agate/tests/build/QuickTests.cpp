#include "BuildKit.h"

#include "dsp/build/Mapping.h"
#include "dsp/build/Quick.h"
#include "dsp/build/Samples.h"
#include "formats/AgateDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
using namespace agate::build;

namespace
{
    /** A Quick instrument: one group, one plain zone over a corpus file. */
    engine::Instrument quickOn (const juce::String& corpusName, juce::Random& random)
    {
        auto i = engine::newInstrument (random);
        const auto probe = probeFile (testing::corpusFile (corpusName));
        REQUIRE (probe.ok);
        const auto id = addSample (i, probe, {}, random);

        engine::Zone z;
        z.id = engine::drawId (engine::IdKind::zone, random, [] (const juce::String&) { return false; });
        z.sampleId = id;
        z.rootKey = 48;
        z.loop.mode = engine::LoopMode::forward;
        z.loop.start = 1000;
        z.loop.end = 20000;
        i.groups.front().zones.push_back (z);
        engine::assignHandles (i);
        return i;
    }

    std::vector<std::int64_t> fourMarkers (const engine::Instrument& i)
    {
        const auto view = quickView (i);
        const auto frames = i.findSample (view->sampleId)->info->frames;
        return { 0, frames / 4, frames / 2, 3 * frames / 4 };
    }

    engine::Instrument roundTrip (const engine::Instrument& i)
    {
        auto read = formats::readDocument (formats::writeDocument (i));
        REQUIRE (read.result.wasOk());
        // The stashes are known keys: kept, and not reported as unknown.
        CHECK (read.report.find ("unknownKey", "zones") == nullptr);
        return read.instrument;
    }
} // namespace

TEST_CASE ("Slice keys follow the key mode and stop at 127", "[build][quick]")
{
    CHECK (keySequence (36, 4, engine::SliceKeyMode::chromatic) == std::vector<int> { 36, 37, 38, 39 });
    CHECK (keySequence (36, 4, engine::SliceKeyMode::white) == std::vector<int> { 36, 38, 40, 41 });
    CHECK (keySequence (36, 4, engine::SliceKeyMode::black) == std::vector<int> { 37, 39, 42, 44 });
    CHECK (keySequence (126, 4, engine::SliceKeyMode::chromatic).size() == 2);
    CHECK (naturalLess ("Kick 2", "Kick 10"));
}

TEST_CASE ("Quick reads one group on one sound, in the mode its zones say", "[build][quick]")
{
    juce::Random random (3);
    auto i = quickOn ("vsco-UR1_C3_f_RR2", random);

    auto view = quickView (i);
    REQUIRE (view.has_value());
    CHECK (view->mode == engine::QuickMode::classic);
    CHECK (view->zone == std::optional<size_t> (0));

    i.groups.front().zones.front().oneShot = true;
    CHECK (quickView (i)->mode == engine::QuickMode::oneShot);

    // A second plain zone on the same sound is a mapped instrument, not Quick.
    auto two = i;
    two.groups.front().zones.push_back (two.groups.front().zones.front());
    two.groups.front().zones.back().id = "z00000099";
    CHECK_FALSE (quickView (two).has_value());

    auto groups = i;
    engine::pasteGroup (groups, groups.groups.front(), random);
    CHECK_FALSE (quickView (groups).has_value());
}

TEST_CASE ("Switching Quick's modes never loses a mode's zones, through a save", "[build][quick]")
{
    juce::Random random (5);
    const auto classic = quickOn ("egmd-11_rock_100_beat_4-4_56-dea9cc", random);
    const auto zone = classic.groups.front().zones.front();
    const auto rate = sampleRateOf (classic, zone.sampleId);
    const auto frames = classic.findSample (zone.sampleId)->info->frames;

    engine::QuickSettings::Slice settings;
    settings.startKey = 48;
    auto sliced = applySlices (classic, fourMarkers (classic), frames, rate, settings, std::nullopt, random);
    {
        const auto view = quickView (sliced);
        REQUIRE (view.has_value());
        CHECK (view->mode == engine::QuickMode::slice);
        REQUIRE (view->slices.size() == 4);
        const auto& zones = sliced.groups.front().zones;
        CHECK (zones[view->slices[0]].keyLo == 48);
        CHECK (zones[view->slices[3]].keyLo == 51);
        CHECK (zones[view->slices[1]].start == frames / 4);
        CHECK (zones[view->slices[0]].end == frames / 4);
        CHECK (sliceMarkers (sliced) == std::vector<std::int64_t> { 0, frames / 4, frames / 2, 3 * frames / 4, frames });
    }

    // Classic again: the stashed zone comes back with its root and loop; the slices are stashed.
    auto back = switchMode (roundTrip (sliced), engine::QuickMode::classic, random);
    REQUIRE (back.refused.isEmpty());
    {
        const auto view = quickView (back.instrument);
        REQUIRE (view.has_value());
        CHECK (view->mode == engine::QuickMode::classic);
        const auto& z = back.instrument.groups.front().zones[*view->zone];
        CHECK (z.id == zone.id);
        CHECK (z.rootKey == 48);
        CHECK (z.loop.mode == engine::LoopMode::forward);
        CHECK (z.loop.start == 1000);
        CHECK (z.loop.end == 20000);
    }

    // One Shot shares the zone; Slice restores the four slices without slicing again.
    auto oneShot = switchMode (back.instrument, engine::QuickMode::oneShot, random);
    CHECK (quickView (oneShot.instrument)->mode == engine::QuickMode::oneShot);

    auto slicedAgain = switchMode (roundTrip (oneShot.instrument), engine::QuickMode::slice, random);
    REQUIRE_FALSE (slicedAgain.needsSlicing);
    CHECK (quickView (slicedAgain.instrument)->slices.size() == 4);
    CHECK (sliceMarkers (slicedAgain.instrument) == sliceMarkers (sliced));

    // Slice from a sound never sliced asks for the slicing.
    CHECK (switchMode (classic, engine::QuickMode::slice, random).needsSlicing);

    // Record changes no zone.
    auto record = switchMode (classic, engine::QuickMode::record, random);
    CHECK (quickView (record.instrument)->mode == engine::QuickMode::record);
    CHECK (record.instrument.groups == classic.groups);
}

TEST_CASE ("More is the identity on the data", "[build][quick]")
{
    juce::Random random (9);
    const auto i = quickOn ("vsco-UR1_C3_f_RR2", random);
    auto more = openAsInstrument (i);
    CHECK (more.groups == i.groups);
    CHECK (more.samples == i.samples);
    CHECK (more.quick == i.quick);
    CHECK (more.ui.view == engine::UiView::map);
}

TEST_CASE ("Slice settings re-key and gate the slices, and refuse what does not fit", "[build][quick]")
{
    juce::Random random (13);
    const auto classic = quickOn ("egmd-11_rock_100_beat_4-4_56-dea9cc", random);
    const auto& zone = classic.groups.front().zones.front();
    const auto frames = classic.findSample (zone.sampleId)->info->frames;
    auto sliced = applySlices (classic, fourMarkers (classic), frames, sampleRateOf (classic, zone.sampleId), {}, std::nullopt, random);
    sliced.groups.front().zones[1].levelDb = -6.0f;

    engine::QuickSettings::Slice s;
    s.startKey = 60;
    s.keyMode = engine::SliceKeyMode::white;
    s.playMode = engine::SlicePlayMode::toEnd;
    s.fadeIn = 0.0f;
    int unmapped = 0;
    const auto rekeyed = applySliceSettings (sliced, s, random, &unmapped);
    CHECK (unmapped == 0);
    const auto view = quickView (rekeyed);
    REQUIRE (view->slices.size() == 4);
    const auto& zones = rekeyed.groups.front().zones;
    CHECK (zones[view->slices[1]].keyLo == 62);
    CHECK (zones[view->slices[1]].oneShot);
    CHECK (zones[view->slices[1]].fadeIn == 0);
    CHECK (juce::exactlyEqual (zones[view->slices[1]].levelDb, -6.0f));
    CHECK (sliceMarkers (rekeyed) == sliceMarkers (sliced));

    s.startKey = 126;
    const auto refused = applySliceSettings (sliced, s, random, &unmapped);
    CHECK (unmapped > 0);
    CHECK (refused.groups == sliced.groups);
}

TEST_CASE ("Classic and One Shot settings write the sound's zone", "[build][quick]")
{
    juce::Random random (17);
    const auto i = quickOn ("vsco-UR1_C3_f_RR2", random);

    engine::LoopSettings loop;
    loop.mode = engine::LoopMode::alternate;
    loop.start = 4000;
    loop.end = 40000;
    loop.crossfade = 1000;
    const auto classic = setClassic (i, 50, 12.0f, loop, random);
    const auto& c = classic.groups.front().zones.front();
    CHECK (c.rootKey == 50);
    CHECK (juce::exactlyEqual (c.fineTune, 12.0f));
    CHECK (c.loop.mode == engine::LoopMode::alternate);
    CHECK_FALSE (c.oneShot);

    const auto oneShot = setOneShot (classic, 100, 2000, true, random);
    const auto& o = oneShot.groups.front().zones.front();
    CHECK (o.oneShot);
    CHECK (o.reverse);
    CHECK (o.fadeOut == 2000);
    CHECK (quickView (oneShot)->mode == engine::QuickMode::oneShot);
}

TEST_CASE ("Stashed zones keep their spelling", "[build][quick]")
{
    juce::Random random (19);
    const auto i = quickOn ("vsco-UR1_C3_f_RR2", random);
    const auto zones = unstashZones (stashZones (i.groups.front().zones));
    REQUIRE (zones.size() == 1);
    CHECK (zones.front().id == i.groups.front().zones.front().id);
    CHECK (zones.front().loop == i.groups.front().zones.front().loop);
    CHECK (zones.front().rootKey == 48);
}

TEST_CASE ("A sample is added once per file and fingerprint, and dropped when unused", "[build][quick]")
{
    juce::Random random (23);
    auto i = engine::newInstrument (random);
    const auto probe = probeFile (testing::corpusFile ("vsco-UR1_C3_f_RR2"));
    REQUIRE (probe.ok);
    CHECK (juce::exactlyEqual (probe.info.rate, 44100.0));
    CHECK (probe.info.format == "flac");

    const auto a = addSample (i, probe, {}, random);
    const auto b = addSample (i, probe, {}, random);
    CHECK (a == b);
    CHECK (i.samples.size() == 1);

    dropUnusedSamples (i);
    CHECK (i.samples.empty());

    CHECK_FALSE (probeFile (juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus/excerpts.tsv")).ok);
}

TEST_CASE ("Operations finish once, with one edit or none", "[build][operation]")
{
    testing::ValueTarget target;
    testing::FakeAnalysis analysis;
    testing::Rig rig (analysis, target);

    int finished = 0;
    auto done = finishedOperation (rig.context, "Edit", [] (engine::Instrument i) { i.groups.front().name = "Renamed"; return i; });
    CHECK (done->status() == Operation::Status::done);
    CHECK (juce::exactlyEqual (done->progress(), 1.0f));
    REQUIRE (target.edits.size() == 1);
    CHECK (target.edits.front().name == "Edit");
    CHECK (target.edits.front().after.groups.front().name == "Renamed");
    CHECK (target.edits.front().before.groups.front().name != "Renamed");

    auto refused = finishedOperation (rig.context, "Edit", nullptr, "No");
    refused->onFinished = [&] (const Operation&) { ++finished; };
    CHECK (refused->status() == Operation::Status::failed);
    CHECK (refused->error() == "No");
    CHECK (target.edits.size() == 1);

    // An edit that changes nothing finishes done without an undo step.
    auto same = finishedOperation (rig.context, "Nothing", [] (engine::Instrument i) { return i; });
    CHECK (same->status() == Operation::Status::done);
    CHECK (target.edits.size() == 1);

    // Posts reach the message thread only through deliver(), in order.
    std::vector<int> order;
    rig.mailbox.post ([&] { order.push_back (1); });
    std::thread ([&] { rig.mailbox.post ([&] { order.push_back (2); }); }).join();
    CHECK (order.empty());
    CHECK (rig.mailbox.deliver() == 2);
    CHECK (order == std::vector<int> { 1, 2 });
}

TEST_CASE ("An operation never commits over a document that is loading or that replaced the instrument", "[build][operation]")
{
    testing::ValueTarget target;
    testing::FakeAnalysis analysis;
    testing::Rig rig (analysis, target);
    const auto rename = [] (engine::Instrument i) { i.groups.front().name = "Renamed"; return i; };

    target.loadingNow = true;
    const auto whileLoading = finishedOperation (rig.context, "Edit", rename);
    CHECK (whileLoading->status() == Operation::Status::failed);
    CHECK (target.edits.empty());
    target.loadingNow = false;

    // Started before a load applied, finished after it: nothing committed.
    struct Later final : Operation
    {
        explicit Later (Context& c) : Operation (c, "Later") {}
        void end() { commit ([] (engine::Instrument i) { i.groups.front().name = "Later"; return i; }); }
        float workProgress() const override { return 0.0f; }
    };
    auto later = std::make_shared<Later> (rig.context);
    target.generation = 1;
    later->end();
    CHECK (later->status() == Operation::Status::failed);
    CHECK (target.edits.empty());

    auto fresh = std::make_shared<Later> (rig.context);
    fresh->end();
    CHECK (fresh->status() == Operation::Status::done);
    CHECK (target.edits.size() == 1);
}

TEST_CASE ("Slicing from Classic re-slices the stashed slices, keeping their edits", "[build][quick]")
{
    juce::Random random (21);
    const auto classic = quickOn ("egmd-11_rock_100_beat_4-4_56-dea9cc", random);
    const auto& zone = classic.groups.front().zones.front();
    const auto frames = classic.findSample (zone.sampleId)->info->frames;
    const auto rate = sampleRateOf (classic, zone.sampleId);
    const auto markers = fourMarkers (classic);

    auto sliced = applySlices (classic, markers, frames, rate, {}, std::nullopt, random);
    const auto second = quickView (sliced)->slices[1];
    sliced.groups.front().zones[second].levelDb = -9.0f;
    const auto secondId = sliced.groups.front().zones[second].id;

    auto back = switchMode (sliced, engine::QuickMode::classic, random);
    REQUIRE (back.refused.isEmpty());
    const auto again = applySlices (roundTrip (back.instrument), markers, frames, rate, {}, std::nullopt, random);
    const auto view = quickView (again);
    REQUIRE (view->slices.size() == 4);
    const auto& z = again.groups.front().zones[view->slices[1]];
    CHECK (juce::exactlyEqual (z.levelDb, -9.0f));
    CHECK (z.id == secondId);

    // The Classic zone is stashed in turn, so Classic comes back too.
    CHECK (quickView (switchMode (again, engine::QuickMode::classic, random).instrument)->zone.has_value());
}
