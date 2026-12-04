// The `.agate` reader and writer (src/formats/NOTES.md, `.agate`, Compatibility): defaults, unknown
// keys and values kept verbatim, wrong types standing in for their field, out-of-range numbers clamped
// and reported, newer documents loaded or refused by minReaderVersion, never a refusal for damage
// that leaves the document readable.

#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
using namespace agate::formats;

namespace
{
    DocumentRead read (const std::string& text)
    {
        return readDocument (text.data(), text.size());
    }

    std::string document (const std::string& members)
    {
        return "{ \"format\": \"agate\", \"version\": 1, \"minReaderVersion\": 1" + (members.empty() ? std::string() : ", " + members) + " }";
    }

    /** One zone in one group, with the zone's members given. */
    std::string zoneDocument (const std::string& zoneMembers)
    {
        return document ("\"samples\": [ { \"id\": \"s00000001\", \"path\": \"a.wav\" } ], \"groups\": [ { \"id\": \"g00000001\", "
                         "\"zones\": [ { \"id\": \"z00000001\", \"sample\": \"s00000001\""
                         + (zoneMembers.empty() ? std::string() : ", " + zoneMembers) + " } ] } ]");
    }

    const engine::Zone& onlyZone (const DocumentRead& r)
    {
        return r.instrument.groups.at (0).zones.at (0);
    }

    bool resaveIsStable (const DocumentRead& r)
    {
        const auto first = writeDocumentUtf8 (r.instrument);
        const auto again = readDocument (first.data(), first.size());
        return again.result.wasOk() && writeDocumentUtf8 (again.instrument) == first;
    }
} // namespace

TEST_CASE ("Document: the smallest document loads with every default", "[formats][document]")
{
    const auto r = read (document ({}));
    REQUIRE (r.result.wasOk());
    CHECK (r.report.items.empty());

    engine::Instrument expected;
    auto got = r.instrument;
    engine::clearRunTimeFields (got);
    CHECK (got == expected);
    CHECK (r.report.format == "agate");
    CHECK (r.report.groups == 0);
}

TEST_CASE ("Document: a zone's defaults, and the ones that follow other fields", "[formats][document]")
{
    const auto r = read (zoneDocument ("\"start\": 1000, \"end\": 5000"));
    REQUIRE (r.result.wasOk());
    CHECK (r.report.items.empty());

    const auto& z = onlyZone (r);
    CHECK (z.rootKey == 60);
    CHECK (z.keyLo == 0);
    CHECK (z.keyHi == 127);
    CHECK (z.velLo == 1);
    CHECK (z.velHi == 127);
    CHECK (juce::exactlyEqual (z.pitchTracking, 1.0f));
    CHECK (z.output == -1);
    CHECK (z.anchor == 1000);         // the zone's start
    CHECK (z.loop.start == 1000);     // likewise
    CHECK (z.loop.end == engine::endOfSample);
    CHECK (z.loop.mode == engine::LoopMode::off);
    CHECK (z.handle != engine::noHandle);
    CHECK (r.report.zones == 1);
    CHECK (r.report.groups == 1);
}

TEST_CASE ("Document: a refused text is not JSON, not Agate's, too new or too large", "[formats][document]")
{
    CHECK (read ("").result.failed());
    CHECK (read ("[]").result.failed());
    CHECK (read ("{ \"format\": \"agate\"").result.failed());
    CHECK (read (document ({}) + " {}").result.failed());
    CHECK (read ("{ \"version\": 1 }").result.failed());
    CHECK (read ("{ \"format\": \"sfz\", \"version\": 1 }").result.failed());
    CHECK (read ("{ \"format\": 5 }").result.failed());

    const auto newer = read ("{ \"format\": \"agate\", \"version\": 3, \"minReaderVersion\": 2 }");
    REQUIRE (newer.result.failed());
    CHECK (newer.result.getErrorMessage().contains ("reader version 2"));

    // Without minReaderVersion the document's own version is what it needs.
    CHECK (read ("{ \"format\": \"agate\", \"version\": 2 }").result.failed());

    std::string huge (maxDocumentBytes + 1, ' ');
    CHECK (readDocument (huge.data(), huge.size()).result.failed());
}

TEST_CASE ("Document: a newer document that an older reader plays correctly loads, noted, and keeps its version", "[formats][document]")
{
    const auto text = "{ \"format\": \"agate\", \"version\": 4, \"minReaderVersion\": 1, \"newThing\": { \"a\": 1 } }";
    const auto r = read (text);
    REQUIRE (r.result.wasOk());
    REQUIRE (r.report.find ("newerVersion") != nullptr);
    CHECK (r.report.find ("unknownKey", "newThing") != nullptr);

    const auto saved = writeDocument (r.instrument);
    CHECK (saved.contains ("\"version\": 4,"));
    CHECK (saved.contains ("\"minReaderVersion\": 1,"));
    CHECK (saved.contains ("\"newThing\": { \"a\": 1 }"));
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: a missing version reads as 1, a UTF-8 BOM is skipped", "[formats][document]")
{
    const auto r = read ("\xef\xbb\xbf{ \"format\": \"agate\" }");
    REQUIRE (r.result.wasOk());
    CHECK (r.report.find ("missingVersion") != nullptr);
}

TEST_CASE ("Document: unknown keys at every level are kept verbatim and reported once per name", "[formats][document]")
{
    const auto text = document (
        "\"x\": [1, [2, \"z\"]], "
        "\"meta\": { \"name\": \"N\", \"x\": 1, \"generator\": { \"x\": 2 } }, "
        "\"settings\": { \"x\": 3 }, \"globals\": { \"volume\": -6, \"x\": 4 }, "
        "\"voice\": { \"x\": 5, \"mpe\": { \"x\": 6 }, \"filters\": { \"filter2\": { \"x\": 7 } }, "
        "             \"envelopes\": { \"env1\": { \"attack\": 0.5, \"x\": 8 } }, \"lfos\": { \"lfo3\": { \"x\": 9 } } }, "
        "\"samples\": [ { \"id\": \"s1\", \"x\": 10, \"fingerprint\": { \"size\": 4, \"xxh64\": \"0000000000000001\", \"x\": 11 } } ], "
        "\"groups\": [ { \"id\": \"g1\", \"x\": 12, \"rules\": { \"x\": 13, \"cc\": [ { \"cc\": 1, \"x\": 14 } ] }, "
        "                \"choke\": { \"x\": 15 }, \"zones\": [ { \"id\": \"z1\", \"x\": 16, \"loop\": { \"x\": 17 }, "
        "                \"flex\": { \"x\": 18 }, \"offsets\": { \"env2\": { \"x\": 19 } } } ] } ], "
        "\"matrix\": [ { \"id\": \"m1\", \"x\": 20, \"source\": { \"id\": \"velocity\", \"x\": 21, \"curve\": { \"x\": 22 } } } ], "
        "\"macros\": [ { \"name\": \"A\", \"x\": 23 } ], "
        "\"quick\": { \"x\": 24, \"classic\": { \"x\": 25 } }, "
        "\"ui\": { \"x\": 26, \"map\": { \"x\": 27 } }, "
        "\"extensions\": { \"vendor.thing\": { \"deep\": [true] } }");

    const auto r = read (text);
    REQUIRE (r.result.wasOk());

    const auto* item = r.report.find ("unknownKey", "x");
    REQUIRE (item != nullptr);
    CHECK (item->count == 28);
    CHECK (item->where == "x");
    CHECK (r.report.find ("unknownKey", "attack") != nullptr);     // ENV 1's attack is a host parameter: unknown in `voice`

    const auto saved = writeDocument (r.instrument);
    for (int n = 1; n <= 27; ++n)
        CHECK (saved.contains ("\"x\": " + juce::String (n)));
    CHECK (saved.contains ("\"x\": [1, [2, \"z\"]]"));
    CHECK (saved.contains ("\"vendor.thing\": {\n      \"deep\": [true]\n    }"));
    CHECK (saved.contains ("\"attack\": 0.5"));
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: an unknown name takes the default and is kept; a slot with an unknown source stays", "[formats][document]")
{
    const auto r = read (document ("\"voice\": { \"glideMode\": \"warp\", \"filters\": { \"filter1\": { \"type\": \"comb\", \"slope\": 36 } } }, "
                                   "\"matrix\": [ { \"id\": \"m1\", \"source\": { \"id\": \"gravity\" }, \"target\": { \"id\": \"pitch\" }, \"amount\": 2 } ]"));
    REQUIRE (r.result.wasOk());

    CHECK (r.instrument.voice.glideMode == engine::GlideMode::time);
    CHECK (r.instrument.voice.filters[0].mode == engine::FilterMode::off);
    CHECK_FALSE (r.instrument.voice.filters[0].slope24);
    REQUIRE (r.instrument.matrix.size() == 1);
    CHECK (r.instrument.matrix[0].source.source == engine::ModSource::none);   // inactive, as a bypassed slot
    CHECK_FALSE (r.instrument.matrix[0].bypass);                               // a newer reader still sees the slot as saved
    CHECK (r.instrument.matrix[0].target == engine::ModTarget::pitch);

    CHECK (r.report.find ("unknownValue", "glideMode") != nullptr);
    CHECK (r.report.find ("unknownValue", "type") != nullptr);
    CHECK (r.report.find ("unknownValue", "slope") != nullptr);
    CHECK (r.report.find ("unknownValue", "id") != nullptr);

    const auto saved = writeDocument (r.instrument);
    CHECK (saved.contains ("\"glideMode\": \"warp\""));
    CHECK (saved.contains ("\"type\": \"comb\""));
    CHECK (saved.contains ("\"slope\": 36"));
    CHECK (saved.contains ("\"id\": \"gravity\""));
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: a value of the wrong type stands in for its field; a later valid duplicate wins", "[formats][document]")
{
    const auto r = read (zoneDocument ("\"level\": \"loud\", \"key\": 5, \"pan\": true, \"pan\": 0.25, \"loop\": { \"start\": [1] }"));
    REQUIRE (r.result.wasOk());

    const auto& z = onlyZone (r);
    CHECK (juce::exactlyEqual (z.levelDb, 0.0f));
    CHECK (juce::exactlyEqual (z.pan, 0.25f));
    CHECK (z.keyLo == 0);
    CHECK (r.report.find ("wrongType", "level") != nullptr);
    CHECK (r.report.find ("wrongType", "key") != nullptr);
    CHECK (r.report.find ("wrongType", "start") != nullptr);

    const auto saved = writeDocument (r.instrument);
    CHECK (saved.contains ("\"level\": \"loud\""));
    CHECK (saved.contains ("\"key\": 5"));
    CHECK (saved.contains ("\"pan\": 0.25"));
    CHECK_FALSE (saved.contains ("\"pan\": true"));
    CHECK (saved.contains ("\"start\": [1]"));
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: out-of-range numbers are clamped and reported, relations repaired", "[formats][document]")
{
    const auto r = read (document (
        "\"globals\": { \"volume\": 40, \"ampSustain\": -5 }, "
        "\"voice\": { \"polyphony\": 100000, \"seed\": 0, \"keySwitch\": { \"lo\": 40, \"hi\": 30 } }, "
        "\"samples\": [ { \"id\": \"s1\" } ], "
        "\"groups\": [ { \"id\": \"g1\", \"level\": 50, \"zones\": [ "
        "  { \"id\": \"z1\", \"sample\": \"s1\", \"key\": { \"lo\": 90, \"hi\": 10, \"root\": 300 }, \"velocity\": { \"lo\": 0, \"hi\": 1000 }, "
        "    \"fineTune\": 1e30, \"start\": -5, \"end\": 100, \"fadeIn\": 500, \"anchor\": 400, "
        "    \"loop\": { \"start\": 50, \"end\": 70, \"crossfade\": 500 } } ] } ], "
        "\"matrix\": [ { \"id\": \"m1\", \"source\": { \"id\": \"cc\", \"cc\": 500 }, \"target\": { \"id\": \"pan\" }, \"amount\": 9 } ]"));
    REQUIRE (r.result.wasOk());

    const auto& i = r.instrument;
    CHECK (juce::exactlyEqual (i.globals.volume, 12.0f));
    CHECK (juce::exactlyEqual (i.globals.ampSustain, 0.0f));
    CHECK (i.voice.polyphony == engine::maxPolyphony);
    CHECK (i.voice.seed != 0);
    REQUIRE (i.voice.keySwitch.has_value());
    CHECK (i.voice.keySwitch->lo == 30);
    CHECK (i.voice.keySwitch->hi == 40);
    CHECK (juce::exactlyEqual (i.groups[0].levelDb, 12.0f));

    const auto& z = onlyZone (r);
    CHECK (z.keyLo == 10);
    CHECK (z.keyHi == 90);
    CHECK (z.rootKey == 127);
    CHECK (z.velLo == 1);
    CHECK (z.velHi == 127);
    CHECK (juce::exactlyEqual (z.fineTune, 100.0f));
    CHECK (z.start == 0);
    CHECK (z.end == 100);
    CHECK (z.fadeIn == 100);
    CHECK (z.anchor == 99);
    CHECK (z.loop.crossfade == 20);
    CHECK (i.matrix[0].source.number == 127);
    CHECK (juce::exactlyEqual (i.matrix[0].amount, 2.0f));

    const auto* clamped = r.report.find ("clamped");
    REQUIRE (clamped != nullptr);
    CHECK (clamped->severity == ReportItem::Severity::approximated);
    CHECK (r.report.find ("reordered") != nullptr);
    CHECK (r.report.find ("clamped", "groups.zones.loop.crossfade") != nullptr);
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: duplicate and empty IDs are re-drawn, dangling references kept and reported", "[formats][document]")
{
    const auto text = document (
        "\"samples\": [ { \"id\": \"s1\" }, { \"id\": \"s1\" } ], "
        "\"groups\": [ { \"id\": \"g1\", \"zones\": [ { \"id\": \"z1\", \"sample\": \"nowhere\" }, { \"id\": \"z1\" }, { \"id\": \"\" } ] } ], "
        "\"matrix\": [ { \"id\": \"m1\", \"scope\": { \"group\": \"gone\" } } ]");
    const auto r = read (text);
    REQUIRE (r.result.wasOk());

    const auto& zones = r.instrument.groups[0].zones;
    CHECK (zones[0].id == "z1");
    CHECK (zones[1].id != "z1");
    CHECK (engine::isCanonicalId (engine::IdKind::zone, zones[1].id));
    CHECK (engine::isCanonicalId (engine::IdKind::zone, zones[2].id));
    CHECK (r.instrument.samples[1].id != "s1");
    CHECK (zones[0].sampleId == "nowhere");
    CHECK (r.instrument.matrix[0].scopeGroupId == "gone");

    // Items group by schema path: one per table.
    const auto* redrawnZones = r.report.find ("idRedrawn", "groups.zones.id");
    REQUIRE (redrawnZones != nullptr);
    CHECK (redrawnZones->count == 2);
    CHECK (redrawnZones->severity == ReportItem::Severity::info);
    REQUIRE (r.report.find ("idRedrawn", "samples.id") != nullptr);
    CHECK (r.report.find ("danglingReference", "groups.zones.sample") != nullptr);
    CHECK (r.report.find ("danglingReference", "matrix.scope") != nullptr);

    // The same text draws the same IDs: loading is deterministic.
    CHECK (readDocument (text.data(), text.size()).instrument.groups[0].zones[1].id == zones[1].id);
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: an array item that is not an object is dropped and reported", "[formats][document]")
{
    const auto r = read (document ("\"groups\": [ 1, { \"id\": \"g1\", \"zones\": [ \"z\", {} ] }, null ], "
                                   "\"macros\": [ {}, {}, {}, {}, {}, {}, {}, {}, { \"name\": \"ninth\" } ]"));
    REQUIRE (r.result.wasOk());
    CHECK (r.instrument.groups.size() == 1);
    CHECK (r.instrument.groups[0].zones.size() == 1);
    const auto* dropped = r.report.find ("droppedItem", "groups");
    REQUIRE (dropped != nullptr);
    CHECK (dropped->count == 2);
    CHECK (r.report.find ("droppedItem", "zones") != nullptr);
    CHECK (r.report.find ("droppedItem", "macros") != nullptr);
}

TEST_CASE ("Document: the source of a slot and of a group's crossfade carry their numbers", "[formats][document]")
{
    const auto r = read (document (
        "\"groups\": [ { \"id\": \"g1\", \"xfadeSource\": { \"index\": 3, \"id\": \"macro\" } } ], "
        "\"matrix\": [ { \"id\": \"m1\", \"source\": { \"id\": \"cc\", \"cc\": 74, \"index\": 2 }, "
        "                \"via\": { \"id\": \"macro\", \"index\": 8 }, \"target\": { \"id\": \"filter1.cutoff\" }, \"amount\": 24 } ]"));
    REQUIRE (r.result.wasOk());

    CHECK (r.instrument.groups[0].crossfadeSource == engine::CrossfadeSource::macro);
    CHECK (r.instrument.groups[0].crossfadeNumber == 3);
    const auto& m = r.instrument.matrix[0];
    CHECK (m.source.source == engine::ModSource::cc);
    CHECK (m.source.number == 74);
    CHECK (m.via.source == engine::ModSource::macro);
    CHECK (m.via.number == 8);
    CHECK (m.target == engine::ModTarget::filter1Cutoff);
    CHECK (r.report.find ("unknownKey", "index") != nullptr);     // a cc source has no index: kept

    const auto saved = writeDocument (r.instrument);
    CHECK (saved.contains ("\"xfadeSource\": { \"id\": \"macro\", \"index\": 3 }"));
    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: the spellings of nullable and special values", "[formats][document]")
{
    const auto r = read (document (
        "\"voice\": { \"articulationCc\": null, \"lfos\": { \"lfo1\": { \"syncRate\": \"1/16D\", \"mode\": \"mono\" } }, "
        "             \"velocityCurve\": { \"points\": [[1, 0.1], [127, 1]] }, \"keySwitch\": { \"lo\": 24, \"hi\": 35 } }, "
        "\"samples\": [ { \"id\": \"s1\", \"fingerprint\": null, \"container\": { \"type\": \"sf2\", \"index\": 12, \"pair\": null } } ], "
        "\"groups\": [ { \"id\": \"g1\", \"choke\": { \"class\": 4, \"chokedBy\": [4, 9, 99], \"fade\": \"release\" }, "
        "                \"zones\": [ { \"id\": \"z1\", \"sample\": null, \"end\": null, \"output\": null, \"flex\": null, \"slice\": { \"index\": 3 } } ] } ]"));
    REQUIRE (r.result.wasOk());

    const auto& v = r.instrument.voice;
    CHECK (v.articulationCc == -1);
    CHECK (v.lfo[0].syncRate == engine::NoteValue { engine::SyncDivision::sixteenth, engine::SyncFeel::dotted });
    CHECK_FALSE (v.lfo[0].poly);
    CHECK (v.velocityCurve.points.size() == 2);
    REQUIRE (v.keySwitch.has_value());
    CHECK (v.keySwitch->defaultKey == 24);     // the range's low key when absent

    const auto& s = r.instrument.samples[0];
    CHECK_FALSE (s.fingerprint.known());
    CHECK (s.container.type == engine::SampleContainer::Type::sf2);
    CHECK (s.container.pair == -1);

    const auto& g = r.instrument.groups[0];
    CHECK (g.choke.chokeClass == 4);
    CHECK (g.choke.isChokedBy (4));
    CHECK (g.choke.isChokedBy (9));
    CHECK (g.choke.fadeIsRelease);
    CHECK (r.report.find ("clamped", "chokedBy") != nullptr);
    CHECK (g.zones[0].sampleId.isEmpty());
    CHECK (g.zones[0].slice == 3);

    CHECK (resaveIsStable (r));
}

TEST_CASE ("Document: the latched key switch is written when set; an older document loads with the default in force", "[formats][document]")
{
    // A document from before the field: the default is in force after loading, and nothing is added on a save.
    const auto older = read (document ("\"voice\": { \"keySwitch\": { \"lo\": 24, \"hi\": 35, \"default\": 26 } }"));
    REQUIRE (older.result.wasOk());
    CHECK (older.report.items.empty());
    REQUIRE (older.instrument.voice.keySwitch.has_value());
    CHECK_FALSE (older.instrument.voice.keySwitch->latched.has_value());
    CHECK (older.instrument.voice.keySwitch->loadedKey() == 26);
    CHECK (writeDocumentUtf8 (older.instrument).find ("latched") == std::string::npos);

    const auto latched = read (document ("\"voice\": { \"keySwitch\": { \"lo\": 24, \"hi\": 35, \"default\": 26, \"latched\": 30 } }"));
    REQUIRE (latched.result.wasOk());
    CHECK (latched.report.items.empty());
    REQUIRE (latched.instrument.voice.keySwitch.has_value());
    CHECK (latched.instrument.voice.keySwitch->latched == 30);
    CHECK (latched.instrument.voice.keySwitch->loadedKey() == 30);
    CHECK (writeDocumentUtf8 (latched.instrument).find ("\"latched\": 30") != std::string::npos);
    CHECK (resaveIsStable (latched));

    const auto outside = read (document ("\"voice\": { \"keySwitch\": { \"lo\": 24, \"hi\": 35, \"latched\": 60 } }"));
    REQUIRE (outside.result.wasOk());
    CHECK (outside.instrument.voice.keySwitch->latched == 35);
    CHECK (outside.report.find ("clamped", "voice.keySwitch.latched") != nullptr);
    CHECK (resaveIsStable (outside));

    const auto wrongType = read (document ("\"voice\": { \"keySwitch\": { \"lo\": 24, \"hi\": 35, \"latched\": \"C1\" } }"));
    REQUIRE (wrongType.result.wasOk());
    CHECK_FALSE (wrongType.instrument.voice.keySwitch->latched.has_value());
    CHECK (writeDocumentUtf8 (wrongType.instrument).find ("\"latched\": \"C1\"") != std::string::npos);
}

TEST_CASE ("Document: files are written whole or not at all, and read back", "[formats][document]")
{
    auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("agate-formats-tests")
                      .getChildFile ("document-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    REQUIRE (folder.createDirectory());

    juce::Random random (1);
    auto instrument = engine::newInstrument (random);
    stampGenerator (instrument);
    instrument.meta.name = "Felt Upright";

    const auto file = folder.getChildFile ("Felt Upright.agate");
    REQUIRE (writeDocumentFile (instrument, file).wasOk());
    REQUIRE (writeDocumentFile (instrument, file).wasOk());

    const auto r = readDocumentFile (file);
    REQUIRE (r.result.wasOk());
    CHECK (r.report.file == file.getFullPathName());
    CHECK (r.instrument.meta.name == "Felt Upright");
    CHECK (r.instrument.meta.generatorName == "Agate");
    CHECK (r.instrument.meta.generatorVersion == AGATE_VERSION_STRING);
    CHECK (r.instrument.matrix.size() == 3);
    CHECK (file.loadFileAsString() == writeDocument (instrument));
    CHECK (folder.getNumberOfChildFiles (juce::File::findFiles) == 1);

    CHECK (readDocumentFile (folder.getChildFile ("none.agate")).result.failed());
    folder.deleteRecursively();
}
