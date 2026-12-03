// The session's Instrument child (src/formats/NOTES.md, Host session state) and the sample references
// (Sample references, Relink steps 1a and 1b): relative path first, then the absolute one, each only
// on a fingerprint match; a sample that does not resolve leaves its zones silent and marked and its
// references untouched.

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/SampleFiles.h"
#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
using namespace agate::formats;

namespace
{
    juce::File scratchFolder (const char* name)
    {
        auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("agate-formats-tests")
                          .getChildFile (juce::String (name) + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        folder.createDirectory();
        return folder;
    }

    void writeBytes (const juce::File& file, int size, int salt)
    {
        juce::MemoryBlock block ((size_t) size);
        for (int i = 0; i < size; ++i)
            static_cast<char*> (block.getData())[i] = (char) ((i * 31 + salt) & 0xff);
        file.getParentDirectory().createDirectory();
        REQUIRE (file.replaceWithData (block.getData(), block.getSize()));
    }

    engine::Instrument withSamples (std::initializer_list<engine::SampleRef> samples)
    {
        engine::Instrument i;
        i.samples = samples;
        i.groups.push_back ({});
        i.groups[0].id = "g1";
        for (const auto& s : i.samples)
        {
            engine::Zone z;
            z.id = "z" + s.id;
            z.sampleId = s.id;
            i.groups[0].zones.push_back (z);
        }
        engine::Zone dangling;
        dangling.id = "zdangling";
        dangling.sampleId = "nowhere";
        i.groups[0].zones.push_back (dangling);
        engine::Zone empty;
        empty.id = "zempty";
        i.groups[0].zones.push_back (empty);
        return i;
    }

    engine::SampleRef sampleRef (const char* id, const juce::String& path, const juce::String& absolutePath, std::optional<engine::Fingerprint> f)
    {
        engine::SampleRef s;
        s.id = id;
        s.path = path;
        s.absolutePath = absolutePath;
        if (f.has_value())
            s.fingerprint = *f;
        return s;
    }
} // namespace

TEST_CASE ("Session: the child round-trips the document and its path", "[formats][session]")
{
    juce::Random random (4);
    auto instrument = engine::newInstrument (random);
    instrument.meta.name = "Session";

    const auto folder = scratchFolder ("session");
    const auto file = folder.getChildFile ("Session.agate");
    const auto stored = session::store (instrument, file);
    CHECK (stored.document == writeDocument (instrument));
    CHECK (stored.documentPath == file.getFullPathName());
    CHECK (session::store (instrument, {}).documentPath.isEmpty());

    const auto restored = session::restore (stored.document, stored.documentPath);
    CHECK_FALSE (restored.empty);
    REQUIRE (restored.read.result.wasOk());
    CHECK (restored.documentFile == file);
    CHECK (restored.read.report.file == file.getFullPathName());
    CHECK (writeDocument (restored.read.instrument) == stored.document);

    const auto none = session::restore ({}, {});
    CHECK (none.empty);

    const auto damaged = session::restore (stored.document.substring (0, 40), stored.documentPath);
    CHECK_FALSE (damaged.empty);
    CHECK (damaged.read.result.failed());

    // A relative or empty path gives no base for samples.
    CHECK (session::restore (stored.document, "Session.agate").documentFile == juce::File());
    folder.deleteRecursively();
}

TEST_CASE ("Samples: relative path first, then absolute, each only on a fingerprint match", "[formats][samples]")
{
    const auto folder = scratchFolder ("samples");
    const auto doc = folder.getChildFile ("Kit/Kit.agate");
    const auto kick = folder.getChildFile ("Kit/Samples/kick.wav");
    const auto snareMoved = folder.getChildFile ("Elsewhere/snare.wav");
    const auto hat = folder.getChildFile ("Kit/Samples/hat.wav");
    writeBytes (kick, 70000, 1);
    writeBytes (snareMoved, 200000, 2);
    writeBytes (hat, 1000, 3);

    const auto kickPrint = fingerprintOf (kick);
    const auto snarePrint = fingerprintOf (snareMoved);
    auto hatPrint = fingerprintOf (hat);
    REQUIRE (hatPrint.has_value());
    hatPrint->xxh64 ^= 1;     // the document remembers another take

    auto instrument = withSamples ({
        sampleRef ("s1", "Samples/kick.wav", "/nowhere/kick.wav", kickPrint),
        sampleRef ("s2", "Samples/snare.wav", snareMoved.getFullPathName(), snarePrint),
        sampleRef ("s3", "Samples/hat.wav", {}, hatPrint),
        sampleRef ("s4", "Samples/tom.wav", "/nowhere/tom.wav", std::nullopt),
        sampleRef ("s5", "Samples/kick.wav", {}, std::nullopt),
    });

    const auto locations = locateSamples (instrument, doc);
    REQUIRE (locations.size() == 5);
    CHECK (locations[0].status == SampleStatus::found);
    CHECK (locations[0].file == kick);
    CHECK (locations[1].status == SampleStatus::found);
    CHECK (locations[1].file == snareMoved);
    CHECK (locations[2].status == SampleStatus::changed);
    CHECK (locations[2].file == hat);
    CHECK (locations[3].status == SampleStatus::missing);
    CHECK (locations[4].status == SampleStatus::found);     // no fingerprint saved: the file is taken
    CHECK (locations[4].fingerprint == *kickPrint);

    markMissingZones (instrument, locations);
    const auto& zones = instrument.groups[0].zones;
    CHECK_FALSE (zones[0].missing);
    CHECK_FALSE (zones[1].missing);
    CHECK (zones[2].missing);
    CHECK (zones[3].missing);
    CHECK_FALSE (zones[4].missing);
    CHECK (zones[5].missing);         // dangling sample ID
    CHECK_FALSE (zones[6].missing);   // no sample: nothing to miss

    // A missing sample keeps its references, so a save loses nothing.
    const auto before = instrument.samples;
    rebaseSamplePaths (instrument, locations, doc);
    CHECK (instrument.samples[0].path == "Samples/kick.wav");
    CHECK (instrument.samples[0].absolutePath == kick.getFullPathName());
    CHECK (instrument.samples[1].path == "../Elsewhere/snare.wav");
    CHECK (instrument.samples[2] == before[2]);
    CHECK (instrument.samples[3] == before[3]);
    CHECK (instrument.samples[4].fingerprint == *kickPrint);

    // Saved elsewhere, the relative paths follow the new folder and still resolve.
    const auto movedDoc = folder.getChildFile ("Kit.agate");
    rebaseSamplePaths (instrument, locateSamples (instrument, doc), movedDoc);
    CHECK (instrument.samples[0].path == "Kit/Samples/kick.wav");
    const auto again = locateSamples (instrument, movedDoc);
    CHECK (again[0].status == SampleStatus::found);
    CHECK (again[0].file == kick);

    // Without a document only absolute paths resolve.
    const auto unsaved = locateSamples (instrument, {});
    CHECK (unsaved[0].status == SampleStatus::found);
    CHECK (unsaved[3].status == SampleStatus::missing);
    folder.deleteRecursively();
}

TEST_CASE ("Samples: a document with missing samples loads, plays silent and re-saves unchanged", "[formats][samples]")
{
    const auto folder = scratchFolder ("missing");
    const auto doc = folder.getChildFile ("Lost.agate");

    auto instrument = withSamples ({ sampleRef ("s1", "gone.wav", "/gone/gone.wav", engine::Fingerprint { 10, 0x1234 }) });
    REQUIRE (writeDocumentFile (instrument, doc).wasOk());

    auto read = readDocumentFile (doc);
    REQUIRE (read.result.wasOk());
    const auto locations = locateSamples (read.instrument, doc);
    markMissingZones (read.instrument, locations);
    rebaseSamplePaths (read.instrument, locations, doc);

    CHECK (read.instrument.groups[0].zones[0].missing);
    CHECK (writeDocument (read.instrument) == doc.loadFileAsString());
    folder.deleteRecursively();
}
