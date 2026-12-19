// Bitwig .multisample import and export (src/formats/NOTES.md, Import and Export: Bitwig `.multisample`;
// Gate 10's round trips, oracle and reports for this format). The oracle is the committed material
// itself: Bitwig's own Toy Xylophone with its mapping read from its XML by hand (ConvertWithMoss could
// not be run here, NOTES.md), and the generated feature file with hand-written expectations.

#include "formats/Fingerprint.h"
#include "formats/Multisample.h"
#include "formats/PackTestKit.h"
#include "formats/PackZip.h"

#include "common/testing/Allocations.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <iostream>
#include <map>

using namespace agate;
using namespace agate::formats;
using namespace agate::testing::pack;
using Catch::Matchers::WithinAbs;

namespace
{
    const engine::Zone* zoneNamed (const engine::Instrument& instrument, const juce::String& group, const juce::String& name, int nth = 0)
    {
        for (const auto& g : instrument.groups)
            if (g.name == group)
                for (const auto& z : g.zones)
                    if (z.name == name && nth-- == 0)
                        return &z;
        return nullptr;
    }

    const engine::Group* groupNamed (const engine::Instrument& instrument, const juce::String& name)
    {
        for (const auto& g : instrument.groups)
            if (g.name == name)
                return &g;
        return nullptr;
    }

    int countOf (const LoadReport& report, const juce::String& code, const juce::String& what)
    {
        const auto* item = report.find (code, what);
        return item != nullptr ? item->count : 0;
    }

    juce::String entryOf (const engine::Instrument& instrument, const engine::Zone& z)
    {
        const auto* s = instrument.findSample (z.sampleId);
        return s == nullptr ? juce::String() : s->container.entry.isNotEmpty() ? s->container.entry : s->name;
    }

    /** The .multisample carried field set of one zone (NOTES.md, Round trips), with the zone's effective gain. */
    struct Carried
    {
        juce::String group, sample;
        int keyLo, keyHi, velLo, velHi, root, keyFadeIn, keyFadeOut, velFadeIn, velFadeOut, rrPosition, rrLength;
        float fineTune, gain, track;
        bool reverse;
        std::int64_t start, end, loopStart, loopEnd, crossfade;
        engine::LoopMode loopMode;
        juce::String extensions;
    };

    std::vector<Carried> carried (const engine::Instrument& instrument, const std::map<juce::String, std::int64_t>& frames = {})
    {
        std::vector<Carried> out;
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
            {
                const auto* ext = z.unknown.find ("", "extensions");
                const auto sample = entryOf (instrument, z);
                auto resolve = [&] (std::int64_t v)
                {
                    const auto it = frames.find (sample);
                    return v < 0 && it != frames.end() ? it->second : v;
                };
                const auto looping = z.loop.mode != engine::LoopMode::off;
                out.push_back ({ g.name, sample, z.keyLo, z.keyHi, z.velLo, z.velHi, z.rootKey, z.keyFadeIn, z.keyFadeOut,
                                 z.velFadeIn, z.velFadeOut, z.rrPosition, z.rrLength, z.fineTune, z.levelDb + g.levelDb, z.pitchTracking,
                                 z.reverse, z.start, resolve (z.end), looping ? z.loop.start : 0, looping ? resolve (z.loop.end) : 0,
                                 looping ? z.loop.crossfade : 0, z.loop.mode == engine::LoopMode::reverse ? engine::LoopMode::forward : z.loop.mode,
                                 ext != nullptr ? ext->json : juce::String() });
            }
        return out;
    }

    void requireSameCarried (const std::vector<Carried>& a, const std::vector<Carried>& b)
    {
        REQUIRE (a.size() == b.size());
        for (size_t i = 0; i < a.size(); ++i)
        {
            INFO ("zone " << i << " " << a[i].sample);
            CHECK (a[i].group == b[i].group);
            CHECK (a[i].sample.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false)
                   == b[i].sample.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));
            CHECK (a[i].keyLo == b[i].keyLo);
            CHECK (a[i].keyHi == b[i].keyHi);
            CHECK (a[i].velLo == b[i].velLo);
            CHECK (a[i].velHi == b[i].velHi);
            CHECK (a[i].root == b[i].root);
            CHECK (a[i].keyFadeIn == b[i].keyFadeIn);
            CHECK (a[i].keyFadeOut == b[i].keyFadeOut);
            CHECK (a[i].velFadeIn == b[i].velFadeIn);
            CHECK (a[i].velFadeOut == b[i].velFadeOut);
            CHECK (a[i].rrPosition == b[i].rrPosition);
            CHECK (a[i].rrLength == b[i].rrLength);
            CHECK_THAT (a[i].fineTune, WithinAbs (b[i].fineTune, 0.01));
            CHECK_THAT (a[i].gain, WithinAbs (b[i].gain, 0.001));
            CHECK_THAT (a[i].track, WithinAbs (b[i].track, 1e-6));
            CHECK (a[i].reverse == b[i].reverse);
            CHECK (a[i].start == b[i].start);
            CHECK (a[i].end == b[i].end);
            CHECK (a[i].loopMode == b[i].loopMode);
            CHECK (a[i].loopStart == b[i].loopStart);
            CHECK (a[i].loopEnd == b[i].loopEnd);
            CHECK (a[i].crossfade == b[i].crossfade);
            CHECK (a[i].extensions == b[i].extensions);
        }
    }

    std::map<juce::String, std::int64_t> entryFrames (const juce::File& archive)
    {
        std::map<juce::String, std::int64_t> frames;
        const auto directory = zip::cachedDirectory (archive);
        REQUIRE (directory != nullptr);
        for (const auto& e : directory->entries)
            if (e.name.endsWithIgnoreCase (".wav"))
                if (const auto audio = decode (zip::openArchiveEntry (archive, e.name)))
                    frames[e.name] = audio->getNumSamples();
        return frames;
    }

    const juce::File toyXylophone() { return formatsData ("multisample/Toy Xylophone.multisample"); }
    const juce::File features() { return formatsData ("multisample/features.multisample"); }
} // namespace

//==============================================================================
TEST_CASE ("Multisample: Toy Xylophone maps as its XML says, read in place", "[formats][multisample][gate10]")
{
    const auto read = multisample::importFile (toyXylophone());
    REQUIRE (read.result.wasOk());
    const auto& i = read.instrument;

    CHECK (i.meta.name == "Toy Xylophone");
    CHECK (i.meta.category == "Percussion");
    CHECK (i.meta.author == "Claes");
    CHECK (i.meta.keywords == std::vector<juce::String> { "acoustic" });
    REQUIRE (i.meta.importedFrom.has_value());
    CHECK (i.meta.importedFrom->format == "multisample");

    // Hand-written from the file's multisample.xml: no group attributes, so one "Ungrouped" group.
    struct Row { const char* file; int lo, hi, root; float track; std::int64_t stop; };
    const Row rows[] { { "Toy Xylo Click", 36, 40, 36, 0.0f, 22088 }, { "Toy Xylo C2", 41, 60, 60, 1.0f, 22032 },
                       { "Toy Xylo D2", 61, 62, 62, 1.0f, 21820 },    { "Toy Xylo E2", 63, 64, 64, 1.0f, 25959 },
                       { "Toy Xylo F2", 65, 65, 65, 1.0f, 26334 },    { "Toy Xylo G2", 66, 67, 67, 1.0f, 30654 },
                       { "Toy Xylo A2", 68, 70, 69, 1.0f, 22152 },    { "Toy Xylo B2", 71, 71, 71, 1.0f, 26492 },
                       { "Toy Xylo C3", 72, 96, 72, 1.0f, 25290 } };

    REQUIRE (i.groups.size() == 1);
    CHECK (i.groups[0].name == "Ungrouped");
    REQUIRE (i.groups[0].zones.size() == std::size (rows));
    REQUIRE (i.samples.size() == std::size (rows));

    const auto frames = entryFrames (toyXylophone());
    for (const auto& row : rows)
    {
        INFO (row.file);
        const auto* z = zoneNamed (i, "Ungrouped", row.file);
        REQUIRE (z != nullptr);
        CHECK (z->keyLo == row.lo);
        CHECK (z->keyHi == row.hi);
        CHECK (z->rootKey == row.root);
        CHECK (z->pitchTracking == row.track);
        CHECK (z->velLo == 1);
        CHECK (z->velHi == 127);
        CHECK (z->start == 0);
        CHECK (z->end == row.stop);
        CHECK (z->levelDb == 0.0f);
        CHECK (z->fineTune == 0.0f);
        CHECK (z->loop.mode == engine::LoopMode::off);
        CHECK (z->rrLength == 0);

        const auto* s = i.findSample (z->sampleId);
        REQUIRE (s != nullptr);
        CHECK (s->container.type == engine::SampleContainer::Type::zip);
        CHECK (s->container.entry == juce::String (row.file) + ".wav");
        CHECK (s->absolutePath == toyXylophone().getFullPathName());
        CHECK (s->fingerprint == *fingerprintOf (toyXylophone()));

        // Measured in M0 and checked again here through the in-place reader: sample-stop is exclusive.
        CHECK (frames.at (s->container.entry) == row.stop);
    }

    // The file named C2 sits at root 60: the format's explicit root wins over any name parsing.
    CHECK (zoneNamed (i, "Ungrouped", "Toy Xylo C2")->rootKey == 60);

    // Nothing unknown in Bitwig's own file.
    for (const auto& item : read.report.items)
        CHECK (item.severity != ReportItem::Severity::unsupported);
}

TEST_CASE ("Multisample: an entry streamed in place decodes like the same bytes extracted", "[formats][multisample][zip]")
{
    const Scratch scratch ("inplace");
    auto in = toyXylophone().createInputStream();
    REQUIRE (in != nullptr);
    const auto directory = zip::readDirectory (*in);
    REQUIRE (directory.result.wasOk());
    CHECK (directory.entries.size() == 10);

    for (const auto& e : directory.entries)
    {
        CHECK (e.isStored());
        if (! e.name.endsWith (".wav"))
            continue;

        const auto extracted = scratch.dir.getChildFile (e.name);
        REQUIRE (zip::extractEntry (*in, e, extracted).wasOk());
        const auto a = decode (zip::openArchiveEntry (toyXylophone(), e.name));
        const auto b = decode (extracted.createInputStream());
        REQUIRE (a.has_value());
        REQUIRE (b.has_value());
        CHECK (sameAudio (*a, *b));
        CHECK (a->getNumChannels() == 1);
    }
}

TEST_CASE ("Multisample: the feature file maps every attribute as written by hand", "[formats][multisample][gate10]")
{
    const auto read = multisample::importFile (features());
    REQUIRE (read.result.wasOk());
    const auto& i = read.instrument;

    CHECK (i.meta.name == "Agate Features");
    CHECK (i.meta.category == "Test");
    CHECK (i.meta.author == "Myzel Audio");
    CHECK (i.meta.description == "Every attribute of the format, once.");
    CHECK (i.meta.keywords == std::vector<juce::String> { "generated", "test" });
    REQUIRE (i.extensions.find ("", "multisample") != nullptr);
    CHECK (i.extensions.find ("", "multisample")->json == "{\"generator\":\"Agate test generator\"}");

    REQUIRE (i.groups.size() == 3);
    CHECK (i.groups[0].name == "Sustain");
    CHECK (i.groups[1].name == "Robin");
    CHECK (i.groups[2].name == "Ungrouped");
    REQUIRE (i.groups[0].unknown.find ("", "extensions") != nullptr);
    CHECK (i.groups[0].unknown.find ("", "extensions")->json == "{\"multisample\":{\"color\":\"d92e24\"}}");
    CHECK (i.groups[0].tint == 4);     // d92e24, a red, is nearest the rose of the categorical set
    CHECK (i.samples.size() == 4);

    const auto* a3 = zoneNamed (i, "Sustain", "A3");
    REQUIRE (a3 != nullptr);
    CHECK (a3->start == 100);
    CHECK (a3->end == 11000);
    CHECK (a3->levelDb == -3.5f);
    CHECK (a3->rootKey == 57);
    CHECK (a3->pitchTracking == 0.5f);
    CHECK_THAT (a3->fineTune, WithinAbs (37.0, 1e-4));
    CHECK (a3->keyLo == 48);
    CHECK (a3->keyHi == 59);
    CHECK (a3->keyFadeIn == 3);
    CHECK (a3->keyFadeOut == 2);
    CHECK (a3->velLo == 1);
    CHECK (a3->velHi == 100);
    CHECK (a3->velFadeIn == 10);
    CHECK (a3->velFadeOut == 5);
    CHECK (! a3->reverse);
    CHECK (a3->loop.mode == engine::LoopMode::forward);
    CHECK (a3->loop.start == 4001);
    CHECK (a3->loop.end == 9000);
    CHECK (a3->loop.crossfade == 1250);     // 0.25 · (9000 − 4001), rounded

    // Agate's crossfade reads before the loop start, so it is at most the run-up from the zone's start (clamped, reported).
    const auto* shortRunUp = zoneNamed (i, "Sustain", "A3", 1);
    REQUIRE (shortRunUp != nullptr);
    CHECK (shortRunUp->loop.crossfade == 500);
    REQUIRE (a3->unknown.find ("", "extensions") != nullptr);
    CHECK (a3->unknown.find ("", "extensions")->json == "{\"multisample\":{\"parameter1\":0.25,\"parameter2\":-0.5,\"parameter3\":1}}");

    const auto* c4 = zoneNamed (i, "Sustain", "C4");
    REQUIRE (c4 != nullptr);
    CHECK (c4->levelDb == 1.25f);
    CHECK (c4->reverse);
    CHECK (c4->rootKey == 57);      // tune 2.5 at a key track of 1: the root moves by 3, −50 cents stay
    CHECK_THAT (c4->fineTune, WithinAbs (-50.0, 1e-4));
    CHECK (c4->end == engine::endOfSample);
    CHECK (c4->loop.mode == engine::LoopMode::alternate);
    CHECK (c4->loop.start == 2000);
    CHECK (c4->loop.end == 10000);
    CHECK (c4->loop.crossfade == 800);
    REQUIRE (c4->unknown.find ("", "extensions") != nullptr);
    CHECK (c4->unknown.find ("", "extensions")->json == "{\"multisample\":{\"select\":{\"low\":1,\"high\":64,\"lowFade\":0,\"highFade\":4}}}");

    const auto* missing = zoneNamed (i, "Sustain", "Missing");
    REQUIRE (missing != nullptr);
    CHECK (missing->keyLo == 96);

    for (int n = 0; n < 3; ++n)
    {
        const auto& z = i.groups[1].zones[(size_t) n];
        CHECK (z.rrPosition == n + 1);
        CHECK (z.rrLength == 3);
        CHECK (z.keyLo == 72);
        CHECK (z.loop.mode == engine::LoopMode::off);
    }

    // A loop without a stop runs to the end; its fade needs the length, read from the entry's header.
    const auto* ungrouped = zoneNamed (i, "Ungrouped", "Stereo");
    REQUIRE (ungrouped != nullptr);
    CHECK (ungrouped->loop.mode == engine::LoopMode::forward);
    CHECK (ungrouped->loop.end == engine::endOfSample);
    CHECK (ungrouped->loop.start == 6000);
    CHECK (ungrouped->loop.crossfade == 2513);      // 0.5 · (11025 − 6000) frames, rounded half away from zero

    const auto& r = read.report;
    CHECK (countOf (r, "rounded", "sample@sample-start") == 1);
    CHECK (countOf (r, "rounded", "loop@start") == 1);
    CHECK (countOf (r, "transposed", "key@tune") == 1);
    CHECK (countOf (r, "ignored", "sample@round-robin") == 1);
    CHECK (countOf (r, "kept", "sample@parameter-1") == 1);
    CHECK (countOf (r, "missingFile", "sample@file") == 1);
    CHECK (countOf (r, "clamped", "groups.zones.loop.crossfade") == 1);
    CHECK (r.groups == 3);
    CHECK (r.zones == 8);
}

TEST_CASE ("Gate 10 .multisample reports: every unsupported item of the feature file is listed once per kind with its count", "[formats][multisample][gate10][reports]")
{
    const auto read = multisample::importFile (features());
    REQUIRE (read.result.wasOk());

    // NOTES.md, Import, Bitwig `.multisample`: select unless full range; and anything outside the format.
    std::map<std::pair<juce::String, juce::String>, int> expected { { { "unsupported", "select" }, 1 },
                                                                    { { "unknownAttribute", "sample@foo" }, 1 },
                                                                    { { "unknownElement", "multisample/sample/bar" }, 1 } };
    std::map<std::pair<juce::String, juce::String>, int> listed;
    for (const auto& item : read.report.items)
        if (item.severity == ReportItem::Severity::unsupported)
        {
            CHECK (listed.count ({ item.code, item.what }) == 0);
            listed[{ item.code, item.what }] = item.count;
        }

    CHECK (listed == expected);
}

TEST_CASE ("Gate 10: .multisample import, export, import keeps the carried field set", "[formats][multisample][gate10][roundtrip]")
{
    const Scratch scratch ("roundtrip");

    for (const auto& source : { toyXylophone(), features() })
    {
        INFO (source.getFileName());
        const auto first = multisample::importFile (source);
        REQUIRE (first.result.wasOk());

        const auto exported = scratch.dir.getChildFile ("again-" + source.getFileName());
        const auto written = multisample::exportFile (first.instrument, locateSamples (first.instrument, {}, {}), exported);
        REQUIRE (written.result.wasOk());

        const auto second = multisample::importFile (exported);
        REQUIRE (second.result.wasOk());

        auto expected = carried (first.instrument, entryFrames (source));
        // The feature file's zone on a missing sample is left out of the export, and reported.
        if (source == features())
        {
            expected.erase (std::remove_if (expected.begin(), expected.end(), [] (const Carried& c) { return c.sample == "Missing.wav"; }), expected.end());
            CHECK (written.items.size() > 0);
            bool reported = false;
            for (const auto& item : written.items)
                reported = reported || ((item.code == "missingSample" || item.code == "unreadableSample") && item.what == "sample");
            CHECK (reported);
        }

        requireSameCarried (carried (second.instrument, entryFrames (exported)), expected);

        CHECK (second.instrument.meta.name == first.instrument.meta.name);
        CHECK (second.instrument.meta.category == first.instrument.meta.category);
        CHECK (second.instrument.meta.author == first.instrument.meta.author);
        CHECK (second.instrument.meta.description == first.instrument.meta.description);
        CHECK (second.instrument.meta.keywords == first.instrument.meta.keywords);
        REQUIRE (second.instrument.groups.size() == first.instrument.groups.size());
        for (size_t g = 0; g < first.instrument.groups.size(); ++g)
        {
            CHECK (second.instrument.groups[g].name == first.instrument.groups[g].name);
            CHECK (second.instrument.groups[g].tint == first.instrument.groups[g].tint);
        }

        // WAV entries are copied byte for byte.
        const auto a = zip::cachedDirectory (source);
        const auto b = zip::cachedDirectory (exported);
        for (const auto& e : b->entries)
            if (e.name.endsWith (".wav"))
            {
                const auto* original = a->find (e.name);
                REQUIRE (original != nullptr);
                CHECK (original->crc == e.crc);
                CHECK (original->size == e.size);
            }
    }
}

TEST_CASE ("Gate 10: Agate to .multisample to Agate keeps the carried field set over generated instruments", "[formats][multisample][gate10][roundtrip]")
{
    const Scratch scratch ("agate-roundtrip");
    const double rate = 48000.0;

    // One source of each kind the exporter meets: a WAV kept as it is, a 24-bit AIFF and a FLAC converted.
    const auto wav = scratch.dir.getChildFile ("sources/Wav Tone.wav");
    const auto aiff = scratch.dir.getChildFile ("sources/Aiff Tone.aif");
    const auto flac = scratch.dir.getChildFile ("sources/Flac Tone.flac");
    const auto floatWav = scratch.dir.getChildFile ("sources/Float Tone.wav");
    writeAudio (wav, toneOf (2, 6000, 1), rate, 16);
    writeAudio (aiff, toneOf (1, 7000, 2), rate, 24);
    writeAudio (flac, toneOf (2, 5000, 3), rate, 16);
    writeAudio (floatWav, toneOf (1, 4000, 4), rate, 32, true);
    const juce::File files[] { wav, aiff, flac, floatWav };
    const std::map<juce::String, std::int64_t> lengths { { "Wav Tone.wav", 6000 }, { "Aiff Tone.wav", 7000 }, { "Flac Tone.wav", 5000 },
                                                         { "Float Tone.wav", 4000 } };

    int checked = 0;
    for (int seed = 1; seed <= 60; ++seed)
    {
        INFO ("seed " << seed);
        juce::Random rng (seed);
        auto instrument = engine::newInstrument (rng);
        instrument.meta.name = "Generated " + juce::String (seed);
        instrument.meta.category = "Keys";
        instrument.meta.author = "Agate";
        instrument.meta.keywords = { "one", "two" };
        instrument.groups.clear();

        for (size_t f = 0; f < std::size (files); ++f)
        {
            engine::SampleRef s;
            s.id = "s0000000" + juce::String ((int) f + 1);
            s.name = files[f].getFileName();
            s.path = files[f].getFileName();
            s.absolutePath = files[f].getFullPathName();
            s.fingerprint = *fingerprintOf (files[f]);
            instrument.samples.push_back (s);
        }

        const auto numGroups = 1 + rng.nextInt (3);
        for (int g = 0; g < numGroups; ++g)
        {
            engine::Group group;
            group.id = "g0000000" + juce::String (g + 1);
            group.name = "Group " + juce::String (g + 1);
            group.tint = rng.nextInt (6);
            group.levelDb = (float) rng.nextInt (13) - 6.0f;

            const auto numZones = 1 + rng.nextInt (5);
            for (int k = 0; k < numZones; ++k)
            {
                engine::Zone z;
                z.id = "z" + juce::String::toHexString (g * 16 + k + 1).paddedLeft ('0', 8);
                z.name = "Zone";
                const auto sampleIndex = rng.nextInt ((int) std::size (files));
                z.sampleId = instrument.samples[(size_t) sampleIndex].id;
                const std::int64_t length = sampleIndex == 0 ? 6000 : sampleIndex == 1 ? 7000 : sampleIndex == 2 ? 5000 : 4000;
                z.keyLo = rng.nextInt (100);
                z.keyHi = z.keyLo + rng.nextInt (28);
                z.rootKey = rng.nextInt (128);
                z.velLo = 1 + rng.nextInt (60);
                z.velHi = z.velLo + rng.nextInt (127 - z.velLo + 1);
                z.keyFadeIn = rng.nextInt (std::max (1, (z.keyHi - z.keyLo) / 2 + 1));
                z.velFadeOut = rng.nextInt (std::max (1, (z.velHi - z.velLo) / 2 + 1));
                z.fineTune = (float) (rng.nextDouble() * 200.0 - 100.0);
                z.levelDb = (float) (rng.nextDouble() * 24.0 - 18.0);
                z.pitchTracking = (float) (rng.nextDouble() * 2.0);
                z.reverse = rng.nextBool();
                z.start = rng.nextInt (500);
                z.end = rng.nextBool() ? engine::endOfSample : length - rng.nextInt (500);
                z.anchor = z.start;
                const auto mode = rng.nextInt (3);
                if (mode > 0)
                {
                    z.loop.mode = mode == 1 ? engine::LoopMode::forward : engine::LoopMode::alternate;
                    z.loop.start = z.start + 100 + rng.nextInt (1000);
                    z.loop.end = rng.nextBool() ? z.end : z.loop.start + 500 + rng.nextInt (1000);
                    const auto loopLength = (z.loop.end < 0 ? length : z.loop.end) - z.loop.start;
                    z.loop.crossfade = rng.nextBool() ? 0 : rng.nextInt ((int) std::min<std::int64_t> (loopLength, z.loop.start - z.start) / 2 + 1);
                }
                group.zones.push_back (z);
            }

            // Round robin as the format carries it: positions follow the zones' order among the same ranges.
            if (rng.nextBool() && group.zones.size() >= 2)
                for (size_t k = 0; k < group.zones.size(); ++k)
                {
                    auto& z = group.zones[k];
                    z.keyLo = group.zones[0].keyLo;
                    z.keyHi = group.zones[0].keyHi;
                    z.velLo = group.zones[0].velLo;
                    z.velHi = group.zones[0].velHi;
                    z.keyFadeIn = group.zones[0].keyFadeIn;
                    z.velFadeOut = group.zones[0].velFadeOut;
                    z.rrPosition = (int) k + 1;
                    z.rrLength = (int) group.zones.size();
                }

            instrument.groups.push_back (group);
        }

        int issues = 0;
        engine::validate (instrument, [&] (const engine::ValidationIssue&) { ++issues; }, rng);
        engine::assignHandles (instrument);

        const auto exported = scratch.dir.getChildFile ("generated-" + juce::String (seed) + ".multisample");
        const auto written = multisample::exportFile (instrument, locateSamples (instrument, {}, {}), exported);
        REQUIRE (written.result.wasOk());
        for (const auto& item : written.items)
            CHECK ((item.code == "converted" || item.code == "lost"));

        const auto back = multisample::importFile (exported);
        REQUIRE (back.result.wasOk());

        // The sample names change only by the conversion to WAV; compare by stem.
        std::map<juce::String, std::int64_t> originalLengths;
        for (const auto& s : instrument.samples)
            originalLengths[s.name] = lengths.at (s.name.upToLastOccurrenceOf (".", false, false) + ".wav");
        requireSameCarried (carried (back.instrument, entryFrames (exported)), carried (instrument, originalLengths));
        ++checked;
    }
    CHECK (checked == 60);
}

TEST_CASE ("Multisample export: converted samples decode to the source's values, WAVs keep their bytes", "[formats][multisample]")
{
    const Scratch scratch ("convert");
    const auto aiff = scratch.dir.getChildFile ("Deep.aif");
    const auto flac = scratch.dir.getChildFile ("Lossless.flac");
    const auto wav = scratch.dir.getChildFile ("Plain.wav");
    writeAudio (aiff, toneOf (2, 3000, 11), 44100.0, 24);
    writeAudio (flac, toneOf (1, 2000, 12), 96000.0, 24);
    writeAudio (wav, toneOf (1, 1000, 13), 48000.0, 16);

    juce::Random rng (5);
    auto instrument = engine::newInstrument (rng);
    int n = 0;
    for (const auto& f : { aiff, flac, wav })
    {
        engine::SampleRef s;
        s.id = "s0000000" + juce::String (++n);
        s.name = f.getFileName();
        s.absolutePath = f.getFullPathName();
        s.fingerprint = *fingerprintOf (f);
        instrument.samples.push_back (s);
        engine::Zone z;
        z.id = "z0000000" + juce::String (n);
        z.sampleId = s.id;
        instrument.groups[0].zones.push_back (z);
    }

    const auto out = scratch.dir.getChildFile ("Converted.multisample");
    const auto written = multisample::exportFile (instrument, {}, out);
    REQUIRE (written.result.wasOk());
    const auto* converted = [&]() -> const ReportItem* { for (const auto& i : written.items) if (i.code == "converted") return &i; return nullptr; }();
    REQUIRE (converted != nullptr);
    CHECK (converted->count == 2);

    for (const auto& [entry, source] : { std::pair { "Deep.wav", aiff }, { "Lossless.wav", flac }, { "Plain.wav", wav } })
    {
        INFO (entry);
        const auto a = decode (zip::openArchiveEntry (out, entry));
        const auto b = decode (source.createInputStream());
        REQUIRE (a.has_value());
        REQUIRE (b.has_value());
        CHECK (sameAudio (*a, *b));
    }

    const auto directory = zip::cachedDirectory (out);
    CHECK (directory->find ("Plain.wav")->size == wav.getSize());
    CHECK (directory->entries.front().name == "multisample.xml");
    for (const auto& e : directory->entries)
        CHECK (e.isStored());
}

TEST_CASE ("Multisample export: what the format cannot hold is listed before writing", "[formats][multisample]")
{
    juce::Random rng (9);
    auto instrument = engine::newInstrument (rng);
    CHECK (multisample::exportLosses (instrument).empty());

    instrument.voice.filters[0].mode = engine::FilterMode::lowpass;
    instrument.matrix[0].amount = 0.5f;
    instrument.groups[0].choke.chokeClass = 2;
    instrument.groups[0].pan = 0.5f;
    engine::Zone z;
    z.id = "z00000001";
    z.pan = -0.25f;
    z.fadeIn = 10;
    z.oneShot = true;
    z.loop.mode = engine::LoopMode::reverse;
    instrument.groups[0].zones.push_back (z);
    instrument.groups[0].zones.push_back (z);

    const auto items = multisample::exportLosses (instrument);
    std::map<juce::String, int> lost;
    for (const auto& i : items)
        lost[i.what] = i.count;

    CHECK (lost["filters"] == 1);
    CHECK (lost["matrix"] == 1);
    CHECK (lost["choke"] == 1);
    CHECK (lost["pan"] == 3);
    CHECK (lost["fades"] == 2);
    CHECK (lost["oneShot"] == 2);
    CHECK (lost["loopReverse"] == 2);
}

TEST_CASE ("Multisample: a folder with multisample.xml imports like the zip", "[formats][multisample]")
{
    const Scratch scratch ("folder");
    const auto folder = scratch.dir.getChildFile ("Toy Xylophone");
    REQUIRE (folder.createDirectory());
    auto in = toyXylophone().createInputStream();
    const auto directory = zip::readDirectory (*in);
    for (const auto& e : directory.entries)
        REQUIRE (zip::extractEntry (*in, e, folder.getChildFile (e.name)).wasOk());

    const auto zipRead = multisample::importFile (toyXylophone());
    const auto folderRead = multisample::importFile (folder);
    REQUIRE (folderRead.result.wasOk());

    auto a = carried (zipRead.instrument);
    auto b = carried (folderRead.instrument);
    for (auto& c : b)
        c.sample = c.sample.fromLastOccurrenceOf ("/", false, false);
    requireSameCarried (b, a);

    for (const auto& s : folderRead.instrument.samples)
    {
        CHECK (s.container.type == engine::SampleContainer::Type::none);
        CHECK (juce::File (s.absolutePath).existsAsFile());
        CHECK (s.fingerprint == *fingerprintOf (juce::File (s.absolutePath)));
    }
}

TEST_CASE ("Multisample: a deflated archive imports, its entries extracted once to play", "[formats][multisample][zip]")
{
    const Scratch scratch ("deflated");
    zip::setCacheRoot (scratch.dir.getChildFile ("cache"));

    // JUCE's builder compresses (method 8), as a re-zipping tool would.
    const auto deflated = scratch.dir.getChildFile ("Deflated.multisample");
    {
        auto in = toyXylophone().createInputStream();
        const auto directory = zip::readDirectory (*in);
        juce::ZipFile::Builder builder;
        for (const auto& e : directory.entries)
        {
            juce::MemoryBlock bytes;
            REQUIRE (zip::readEntry (*in, e, bytes, 1 << 24).wasOk());
            builder.addEntry (new juce::MemoryInputStream (bytes, true), 9, e.name, juce::Time());
        }
        juce::FileOutputStream out (deflated);
        REQUIRE (builder.writeToStream (out, nullptr));
    }

    const auto read = multisample::importFile (deflated);
    REQUIRE (read.result.wasOk());
    CHECK (countOf (read.report, "compressedEntry", "sample@file") == 9);

    const auto a = decode (zip::openArchiveEntry (deflated, "Toy Xylo C2.wav"));
    const auto b = decode (zip::openArchiveEntry (toyXylophone(), "Toy Xylo C2.wav"));
    REQUIRE (a.has_value());
    REQUIRE (b.has_value());
    CHECK (sameAudio (*a, *b));
    CHECK (zip::extractedFolder().getChildFile (toHex (fingerprintOf (deflated)->xxh64)).getChildFile ("Toy Xylo C2.wav").existsAsFile());
    zip::setCacheRoot ({});
}

TEST_CASE ("Multisample: refused inputs say why and keep nothing", "[formats][multisample]")
{
    const Scratch scratch ("refused");

    auto importBytes = [] (const std::string& bytes)
    {
        juce::MemoryInputStream in (bytes.data(), bytes.size(), false);
        return multisample::importArchive (in, juce::File ("/nowhere/x.multisample"));
    };

    auto zipOf = [] (const std::vector<std::pair<juce::String, std::string>>& files)
    {
        std::vector<zip::Source> sources;
        for (const auto& [name, data] : files)
            sources.push_back (zip::Source::ofData (name, data.data(), (std::int64_t) data.size()));
        juce::MemoryOutputStream out;
        REQUIRE (zip::write (out, sources).wasOk());
        return std::string (static_cast<const char*> (out.getData()), out.getDataSize());
    };

    CHECK (importBytes ("not a zip at all").result.failed());
    CHECK (importBytes (zipOf ({ { "other.xml", "<multisample/>" } })).result.failed());
    CHECK (importBytes (zipOf ({ { "multisample.xml", "<notmultisample/>" } })).result.failed());
    CHECK (importBytes (zipOf ({ { "multisample.xml", "<multisample><unclosed>" } })).result.failed());
    CHECK (importBytes (zipOf ({ { "multisample.xml", "<!DOCTYPE x [<!ENTITY a \"aaaa\">]><multisample/>" } })).result.failed());

    std::string deep;
    for (int i = 0; i < 100000; ++i)
        deep += "<a>";
    CHECK (importBytes (zipOf ({ { "multisample.xml", "<multisample>" + deep } })).result.failed());

    // A path out of the archive is refused for the sample, the rest loads.
    const auto escaping = importBytes (zipOf ({ { "multisample.xml", "<multisample name=\"x\"><sample file=\"../../etc/passwd\"><key/></sample>"
                                                                     "<sample file=\"/abs.wav\"><key/></sample><sample file=\"ok.wav\"><key/></sample></multisample>" },
                                                { "ok.wav", "RIFF" } }));
    REQUIRE (escaping.result.wasOk());
    CHECK (countOf (escaping.report, "unsafePath", "sample@file") == 2);
    CHECK (escaping.instrument.samples.size() == 1);
}

//==============================================================================
namespace
{
    struct FuzzStats
    {
        int runs = 0, refused = 0;
        double worstRatio = 0.0;            // allocated bytes over input bytes, inputs of 4 kB and more
        size_t worstInput = 0;
        long long worstExcess = 0;          // allocated bytes above 4 × the input, any input (the fixed cost of an import)
    };

    /** One import of `bytes`, placed against a guard page; counts what it allocates. */
    void importMutated (const std::string& bytes, GuardedBytes& guard, FuzzStats& stats)
    {
        const auto* data = guard.place (bytes);
        myzel::testing::CountAllocations allocations;
        {
            juce::MemoryInputStream in (data, bytes.size(), false);
            const auto read = multisample::importArchive (in, juce::File ("/nowhere/fuzz.multisample"));
            stats.refused += read.result.failed() ? 1 : 0;
        }
        allocations.stop();
        ++stats.runs;
        stats.worstExcess = std::max (stats.worstExcess, allocations.bytes() - 4 * (long long) bytes.size());
        const auto ratio = (double) allocations.bytes() / (double) std::max<size_t> (bytes.size(), 1);
        if (bytes.size() >= 4096 && ratio > stats.worstRatio)
        {
            stats.worstRatio = ratio;
            stats.worstInput = bytes.size();
        }
    }

    std::string withXml (const std::string& archive, const std::string& xml)
    {
        juce::MemoryInputStream in (archive.data(), archive.size(), false);
        const auto directory = zip::readDirectory (in);
        REQUIRE (directory.result.wasOk());
        std::vector<juce::MemoryBlock> held;
        std::vector<zip::Source> sources;
        for (const auto& e : directory.entries)
        {
            held.emplace_back();
            if (e.name == "multisample.xml")
                held.back().append (xml.data(), xml.size());
            else
                REQUIRE (zip::readEntry (in, e, held.back(), 1 << 26).wasOk());
        }
        for (size_t i = 0; i < held.size(); ++i)
            sources.push_back (zip::Source::ofData (directory.entries[i].name, held[i].getData(), (std::int64_t) held[i].getSize()));
        juce::MemoryOutputStream out;
        REQUIRE (zip::write (out, sources).wasOk());
        return std::string (static_cast<const char*> (out.getData()), out.getDataSize());
    }

    std::string xmlOf (const std::string& archive)
    {
        juce::MemoryInputStream in (archive.data(), archive.size(), false);
        const auto directory = zip::readDirectory (in);
        juce::MemoryBlock xml;
        REQUIRE (zip::readEntry (in, *directory.find ("multisample.xml"), xml, 1 << 20).wasOk());
        return xml.toString().toStdString();
    }

    void put32 (std::string& s, size_t at, std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            s[at + (size_t) i] = (char) ((v >> (8 * i)) & 0xff);
    }
} // namespace

TEST_CASE ("Gate 10 .multisample robustness: truncated, bit-flipped and size-lied copies", "[formats][multisample][gate10][fuzz]")
{
    const Scratch scratch ("fuzz");
    zip::setCacheRoot (scratch.dir.getChildFile ("cache"));

    // The deflated form too: its XML goes through the inflater.
    std::string deflated;
    {
        const auto source = bytesOf (features());
        juce::MemoryInputStream in (source.data(), source.size(), false);
        const auto directory = zip::readDirectory (in);
        juce::ZipFile::Builder builder;
        for (const auto& e : directory.entries)
        {
            juce::MemoryBlock bytes;
            REQUIRE (zip::readEntry (in, e, bytes, 1 << 24).wasOk());
            builder.addEntry (new juce::MemoryInputStream (bytes, true), 9, e.name, juce::Time());
        }
        juce::MemoryOutputStream out;
        REQUIRE (builder.writeToStream (out, nullptr));
        deflated.assign (static_cast<const char*> (out.getData()), out.getDataSize());
    }

    const std::pair<const char*, std::string> files[] { { "Toy Xylophone", bytesOf (toyXylophone()) },
                                                        { "features", bytesOf (features()) },
                                                        { "features, deflated", deflated } };
    juce::Random rng (20261219);
    FuzzStats stats;

    for (const auto& [name, original] : files)
    {
        INFO (name);
        GuardedBytes guard (original.size() + 64);

        // Truncations: every length within 4 kB of the end (the central directory and the end record), 1,000 others.
        for (size_t cut = original.size() > 4096 ? original.size() - 4096 : 0; cut < original.size(); ++cut)
            importMutated (original.substr (0, cut), guard, stats);
        for (int i = 0; i < 1000; ++i)
            importMutated (original.substr (0, (size_t) rng.nextInt ((int) original.size())), guard, stats);

        // Bit flips: 10,000 random positions, and every byte of the last 4 kB.
        auto flipAt = [&] (size_t at)
        {
            auto copy = original;
            copy[at] = (char) (copy[at] ^ (1 << rng.nextInt (8)));
            importMutated (copy, guard, stats);
        };
        for (int i = 0; i < 10000; ++i)
            flipAt ((size_t) rng.nextInt ((int) original.size()));
        for (size_t at = original.size() > 4096 ? original.size() - 4096 : 0; at < original.size(); ++at)
            flipAt (at);

        // Size lies: every size and offset field of the directory, local headers and end record, set to edge values.
        juce::MemoryInputStream in (original.data(), original.size(), false);
        const auto directory = zip::readDirectory (in);
        REQUIRE (directory.result.wasOk());
        std::vector<size_t> fields { original.size() - 22 + 12, original.size() - 22 + 16 };
        size_t at = original.size() - 22 - (size_t) [&] { std::uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= (std::uint32_t) (unsigned char) original[original.size() - 22 + 12 + (size_t) i] << (8 * i); return v; }();
        for (const auto& e : directory.entries)
        {
            fields.insert (fields.end(), { at + 20, at + 24, at + 42, (size_t) e.headerOffset + 18, (size_t) e.headerOffset + 22 });
            at += 46 + (size_t) e.name.getNumBytesAsUTF8();
        }
        const std::uint32_t lies[] { 0, 1, 0x7fffffff, 0xfffffffe, 0xffffffff, (std::uint32_t) original.size(), (std::uint32_t) original.size() + 1 };
        for (const auto field : fields)
            for (const auto lie : lies)
            {
                auto copy = original;
                put32 (copy, field, lie);
                importMutated (copy, guard, stats);
            }

        // The XML itself: one mutation at every byte position, wrapped again in a sound zip.
        const auto xml = xmlOf (original);
        GuardedBytes xmlGuard ((size_t) 1 << 21);       // the stored rewrap of a deflated file is larger than the file
        for (size_t p = 0; p < xml.size(); ++p)
        {
            auto copy = xml;
            const auto kind = rng.nextInt (3);
            if (kind == 0)
                copy[p] = (char) (copy[p] ^ (1 << rng.nextInt (8)));
            else if (kind == 1)
                copy.erase (p, 1);
            else
                copy.insert (p, 1, "<>\"&=/-9e"[rng.nextInt (9)]);
            importMutated (withXml (original, copy), xmlGuard, stats);
        }
    }

    UNSCOPED_INFO ("runs " << stats.runs << ", refused " << stats.refused << ", worst allocation " << stats.worstRatio << " x input (input "
                           << stats.worstInput << " bytes), worst excess over 4 x input " << stats.worstExcess << " bytes");
    std::cout << "multisample fuzz: " << stats.runs << " imports, " << stats.refused << " refused, worst allocation " << stats.worstRatio
              << " x the input (" << stats.worstInput << " bytes) over inputs >= 4 kB; worst excess over 4 x input " << stats.worstExcess << " bytes\n";
    CHECK (stats.worstRatio <= 4.0);

    // Below 4 kB a fixed cost dominates (the refusal's message, the empty instrument): 4 KiB allowed (NOTES.md, Gates, as built).
    CHECK (stats.worstExcess <= 4 * 1024);
    zip::setCacheRoot ({});
}

TEST_CASE ("Gate 10 .multisample robustness: zip entry names with .. or absolute paths are refused", "[formats][multisample][gate10][zip]")
{
    // Written with a safe name of the same length, then patched in both headers, as a hostile tool would.
    for (const auto* hostile : { "../evil.xml", "/etc/passwd", "a/../../b.x", "C:/Win/x.wav", "a\\..\\b.wav", "./../x.wav" })
    {
        INFO (hostile);
        const std::string name (hostile);
        const std::string safe (name.size(), 'a');
        const std::string data = "<multisample/>";
        juce::MemoryOutputStream out;
        REQUIRE (zip::write (out, { zip::Source::ofData ("multisample.xml", data.data(), (std::int64_t) data.size()),
                                    zip::Source::ofData (safe, data.data(), (std::int64_t) data.size()) }).wasOk());
        std::string bytes (static_cast<const char*> (out.getData()), out.getDataSize());
        for (size_t at = 0; (at = bytes.find (safe, at)) != std::string::npos; at += safe.size())
            bytes.replace (at, safe.size(), name);

        juce::MemoryInputStream in (bytes.data(), bytes.size(), false);
        const auto directory = zip::readDirectory (in);
        CHECK (directory.result.failed());
        CHECK (directory.result.getErrorMessage().contains ("unsafe"));
        CHECK (! zip::isSafeName (name));

        juce::MemoryInputStream again (bytes.data(), bytes.size(), false);
        CHECK (multisample::importArchive (again, juce::File ("/nowhere/x.multisample")).result.failed());
    }

    for (const auto* fine : { "multisample.xml", "Samples/a b.wav", "x..y.wav", "dir/sub/z.flac" })
        CHECK (zip::isSafeName (fine));
}

TEST_CASE ("Multisample: a start offset without a loop reports nothing the file never said", "[formats][multisample]")
{
    const Scratch scratch ("offsets");
    const auto folder = scratch.dir.getChildFile ("Offsets");
    writeAudio (folder.getChildFile ("a.wav"), toneOf (1, 4000, 7), 48000.0, 24);
    REQUIRE (folder.getChildFile ("multisample.xml").replaceWithText (R"(<?xml version="1.0" encoding="UTF-8"?>
<multisample name="Offsets">
   <sample file="a.wav" sample-start="100" sample-stop="3000">
      <key root="60" low="0" high="127"/>
      <loop mode="off"/>
   </sample>
</multisample>
)"));
    const auto read = multisample::importFile (folder);
    REQUIRE (read.result.wasOk());
    for (const auto& item : read.report.items)
    {
        INFO (item.code << " " << item.what << " " << item.message);
        CHECK (item.code != "clamped");
    }
    const auto& z = read.instrument.groups.front().zones.front();
    CHECK (z.anchor == 100);
    CHECK (z.loop.start == 100);
}
