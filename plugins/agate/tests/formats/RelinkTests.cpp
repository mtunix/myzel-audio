// Relink (src/formats/NOTES.md, Relink) and Gate 11's relocation rows (a)–(e) at the document level:
// the processor's session state carries the same document, so these cases are the session's too
// (StateEmbeddingTests.cpp holds the processor half).

#include "formats/AgateDocument.h"
#include "formats/Fingerprint.h"
#include "formats/PackTestKit.h"
#include "formats/PackZip.h"
#include "formats/Relink.h"
#include "formats/SampleFiles.h"
#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <iostream>
#include <thread>

using namespace agate;
using namespace agate::formats;
using namespace agate::testing::pack;

namespace
{
    constexpr int numSamples = 24;

    /** An instrument over 24 samples in nested folders, its document saved beside them with relative paths. */
    struct Saved
    {
        Scratch scratch;
        juce::File root, document;
        engine::Instrument instrument;
        std::vector<std::uint64_t> hashes;

        explicit Saved (const char* name) : scratch (name)
        {
            zip::setCacheRoot (scratch.dir.getChildFile ("cache"));
            relink::setMemoryFile (scratch.dir.getChildFile ("Relink.json"));
            root = scratch.dir.getChildFile ("session");
            document = root.getChildFile ("Strings.agate");

            juce::Random rng (7);
            instrument = engine::newInstrument (rng);
            instrument.meta.name = "Strings";
            for (int i = 0; i < numSamples; ++i)
            {
                // Two samples share each length, so a size alone never identifies one.
                const auto file = root.getChildFile ("Samples").getChildFile (i % 2 == 0 ? "Long" : "Short")
                                      .getChildFile ("Note " + juce::String (i) + ".wav");
                writeAudio (file, toneOf (1, 1000 + (i / 2) * 10, 100 + i), 48000.0, 16);
                hashes.push_back (fullXxh64 (file));

                engine::SampleRef s;
                s.id = "s" + juce::String::toHexString (i + 1).paddedLeft ('0', 8);
                s.name = file.getFileNameWithoutExtension();
                s.absolutePath = file.getFullPathName();
                instrument.samples.push_back (s);

                engine::Zone z;
                z.id = "z" + juce::String::toHexString (i + 1).paddedLeft ('0', 8);
                z.sampleId = s.id;
                z.keyLo = z.keyHi = z.rootKey = 36 + i;
                instrument.groups[0].zones.push_back (z);
            }
            engine::assignHandles (instrument);

            // As a save does it: locate, rebase to the document's folder (relative paths, fingerprints), write.
            const auto locations = locateSamples (instrument, {}, {});
            rebaseSamplePaths (instrument, locations, document);
            REQUIRE (writeDocumentFile (instrument, document).wasOk());
            for (const auto& s : instrument.samples)
            {
                REQUIRE (s.fingerprint.known());
                REQUIRE (s.path.startsWith ("Samples/"));
            }
        }

        ~Saved()
        {
            zip::setCacheRoot ({});
            relink::setMemoryFile ({});
        }

        engine::Instrument reload (const juce::File& at) const
        {
            const auto read = readDocumentFile (at);
            REQUIRE (read.result.wasOk());
            return read.instrument;
        }
    };

    int countFound (const std::vector<SampleLocation>& locations)
    {
        return (int) std::count_if (locations.begin(), locations.end(), [] (const SampleLocation& l) { return l.status == SampleStatus::found; });
    }

    void checkSameFiles (const std::vector<SampleLocation>& locations, const std::vector<std::uint64_t>& hashes)
    {
        REQUIRE (locations.size() == hashes.size());
        for (size_t i = 0; i < hashes.size(); ++i)
            CHECK (fullXxh64 (locations[i].file) == hashes[i]);
    }
} // namespace

TEST_CASE ("Gate 11 (a): the session's folder moved with its samples resolves by relative path", "[formats][relink][gate11]")
{
    Saved saved ("a");
    const auto moved = saved.scratch.dir.getChildFile ("elsewhere/renamed session");
    REQUIRE (moved.getParentDirectory().createDirectory());
    REQUIRE (saved.root.moveFileTo (moved));

    const auto document = moved.getChildFile ("Strings.agate");
    const auto instrument = saved.reload (document);
    const auto locations = locateSamples (instrument, document, {});
    CHECK (countFound (locations) == numSamples);
    for (const auto& l : locations)
        CHECK (l.file.isAChildOf (moved));
    checkSameFiles (locations, saved.hashes);
}

TEST_CASE ("Gate 11 (b): samples moved elsewhere resolve by fingerprint in the searched folder, and the move is learnt", "[formats][relink][gate11]")
{
    Saved saved ("b");
    const auto library = saved.scratch.dir.getChildFile ("disk/library");
    REQUIRE (library.createDirectory());
    REQUIRE (saved.root.getChildFile ("Samples").moveFileTo (library.getChildFile ("Samples")));

    const auto instrument = saved.reload (saved.document);
    const auto current = locateSamples (instrument, saved.document, {});
    CHECK (countFound (current) == 0);

    const auto outcome = relink::search (instrument, current, { saved.scratch.dir.getChildFile ("disk") }, {});
    CHECK (outcome.found == numSamples);
    CHECK (outcome.stillMissing == 0);
    CHECK (countFound (outcome.locations) == numSamples);
    CHECK (outcome.changed.empty());
    CHECK (outcome.report.find ("renamed") == nullptr);
    checkSameFiles (outcome.locations, saved.hashes);

    // One move taught: <session>/ → <disk>/library/, every sample under it.
    REQUIRE (outcome.learnt.size() == 1);
    CHECK (outcome.learnt[0].from == saved.root.getFullPathName() + juce::File::getSeparatorString());
    CHECK (outcome.learnt[0].to == library.getFullPathName() + juce::File::getSeparatorString());

    // Remembered, the next load resolves without a search (step 1c), through the default places.
    REQUIRE (relink::remember (outcome.learnt, { saved.scratch.dir.getChildFile ("disk") }).wasOk());
    const auto again = locateSamples (instrument, saved.document);
    CHECK (countFound (again) == numSamples);
}

TEST_CASE ("Gate 11 (c): renamed sample files resolve by size and hash, reported as renamed", "[formats][relink][gate11]")
{
    Saved saved ("c");
    juce::Array<juce::File> files;
    saved.root.getChildFile ("Samples").findChildFiles (files, juce::File::findFiles, true, "*.wav");
    REQUIRE (files.size() == numSamples);
    for (const auto& f : files)
        REQUIRE (f.moveFileTo (f.getSiblingFile ("renamed " + juce::String::toHexString (f.getFileName().hashCode()) + ".wav")));

    const auto instrument = saved.reload (saved.document);
    const auto current = locateSamples (instrument, saved.document, {});
    CHECK (countFound (current) == 0);

    const auto outcome = relink::search (instrument, current, { saved.root }, {});
    CHECK (outcome.found == numSamples);
    CHECK (countFound (outcome.locations) == numSamples);
    checkSameFiles (outcome.locations, saved.hashes);
    REQUIRE (outcome.report.find ("renamed") != nullptr);
    CHECK (outcome.report.find ("renamed")->count == numSamples);
    CHECK (outcome.learnt.empty());     // the folders did not move
}

TEST_CASE ("Gate 11 (d): a different recording under the same name is marked changed, never used silently", "[formats][relink][gate11]")
{
    Saved saved ("d");
    const auto replaced = saved.root.getChildFile ("Samples/Long/Note 4.wav");
    writeAudio (replaced, toneOf (1, 1020, 999), 48000.0, 16);      // same size, other content

    auto instrument = saved.reload (saved.document);
    const auto current = locateSamples (instrument, saved.document, {});
    CHECK (countFound (current) == numSamples - 1);
    CHECK (current[4].status == SampleStatus::changed);
    CHECK (current[4].file == replaced);

    markMissingZones (instrument, current);
    for (size_t i = 0; i < instrument.groups[0].zones.size(); ++i)
        CHECK (instrument.groups[0].zones[i].missing == (i == 4));

    // The search does not take it either: it is offered.
    const auto outcome = relink::search (instrument, current, { saved.scratch.dir }, {});
    CHECK (outcome.locations[4].status != SampleStatus::found);
    REQUIRE (outcome.changed.size() == 1);
    CHECK (outcome.changed[0].file == replaced);
    CHECK (outcome.report.find ("changedFile") != nullptr);

    // Accepted by the user, it plays and its fingerprint is saved with the next save.
    auto locations = outcome.locations;
    relink::acceptChanged (locations, outcome.changed[0]);
    CHECK (locations[4].status == SampleStatus::found);
    rebaseSamplePaths (instrument, locations, saved.document);
    CHECK (instrument.samples[4].fingerprint == *fingerprintOf (replaced));
}

TEST_CASE ("Gate 11 (e): a deleted sample loads silent and marked; a re-save keeps its reference", "[formats][relink][gate11]")
{
    Saved saved ("e");
    const auto before = saved.reload (saved.document);
    REQUIRE (saved.root.getChildFile ("Samples/Short/Note 7.wav").deleteFile());

    auto instrument = saved.reload (saved.document);
    const auto locations = locateSamples (instrument, saved.document, {});
    CHECK (countFound (locations) == numSamples - 1);
    CHECK (locations[7].status == SampleStatus::missing);
    markMissingZones (instrument, locations);
    CHECK (instrument.groups[0].zones[7].missing);
    CHECK (instrument.groups[0].zones.size() == (size_t) numSamples);

    const auto outcome = relink::search (instrument, locations, { saved.scratch.dir }, {});
    CHECK (outcome.stillMissing == 1);
    CHECK (outcome.report.find ("notFound") != nullptr);

    // Saved again (elsewhere, so every other path is rebased): the missing one's reference is as it was.
    const auto other = saved.scratch.dir.getChildFile ("copy/Strings.agate");
    REQUIRE (other.getParentDirectory().createDirectory());
    rebaseSamplePaths (instrument, locations, other);
    REQUIRE (writeDocumentFile (instrument, other).wasOk());
    const auto reread = saved.reload (other);
    CHECK (reread.samples[7].path == before.samples[7].path);
    CHECK (reread.samples[7].absolutePath == before.samples[7].absolutePath);
    CHECK (reread.samples[7].fingerprint == before.samples[7].fingerprint);
    CHECK (reread.samples[6].path == "../session/Samples/Long/Note 6.wav");
}

TEST_CASE ("Relink: remaps are learnt from the trailing folders both paths share", "[formats][relink]")
{
    const auto sep = juce::File::getSeparatorString();
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto oldPath = root.getChildFile ("old/lib/Strings/a.wav").getFullPathName();

    const auto moved = relink::learnRemap (oldPath, root.getChildFile ("media/disk/lib/Strings/a.wav"));
    REQUIRE (moved.has_value());
    CHECK (moved->from == root.getChildFile ("old").getFullPathName() + sep);
    CHECK (moved->to == root.getChildFile ("media/disk").getFullPathName() + sep);
    CHECK (relink::applyRemap (root.getChildFile ("old/lib/Brass/b.wav").getFullPathName(), *moved)
           == root.getChildFile ("media/disk/lib/Brass/b.wav").getFullPathName());
    CHECK (relink::applyRemap (root.getChildFile ("older/x.wav").getFullPathName(), *moved).isEmpty());

    const auto renamed = relink::learnRemap (oldPath, root.getChildFile ("old/lib/Violins/a.wav"));
    REQUIRE (renamed.has_value());
    CHECK (renamed->from == root.getChildFile ("old/lib/Strings").getFullPathName() + sep);
    CHECK (renamed->to == root.getChildFile ("old/lib/Violins").getFullPathName() + sep);

    CHECK (! relink::learnRemap (oldPath, root.getChildFile ("old/lib/Strings/other name.wav")).has_value());
    CHECK (! relink::learnRemap ("relative/a.wav", root.getChildFile ("a.wav")).has_value());
}

TEST_CASE ("Relink: the memory persists, newest first, capped, outside the session", "[formats][relink]")
{
    const Scratch scratch ("memory");
    relink::setMemoryFile (scratch.dir.getChildFile ("settings/Relink.json"));

    relink::Memory m;
    for (int i = 0; i < 70; ++i)
    {
        m.learn ({ "/from/" + juce::String (i) + "/", "/to/" + juce::String (i) + "/" });
        m.addFolder (scratch.dir.getChildFile ("f" + juce::String (i)));
    }
    m.learn ({ "/from/69/", "/to/69/" });
    CHECK (m.remaps.size() == (size_t) relink::Memory::maxRemaps);
    CHECK (m.remaps.front().from == "/from/69/");
    CHECK (m.folders.size() == relink::Memory::maxFolders);

    CHECK (relink::Memory::fromJson (m.toJson()) == m);
    CHECK (relink::Memory::fromJson ("not json") == relink::Memory {});

    REQUIRE (relink::saveMemory (m).wasOk());
    CHECK (relink::loadMemory() == m);
    CHECK (relink::memoryFile().existsAsFile());

    const auto places = relink::userPlaces();
    CHECK (places.remaps.size() == m.remaps.size());
    CHECK (places.folders.size() == m.folders.size());
    CHECK (places.embedded == session::embeddedFolder());
    relink::setMemoryFile ({});
}

TEST_CASE ("Relink: a sample found in the embedded cache by its fingerprint", "[formats][relink]")
{
    Saved saved ("embedded");
    auto instrument = saved.reload (saved.document);
    const auto& s = instrument.samples[3];
    const auto cached = session::embeddedFolder().getChildFile (toHex (s.fingerprint.xxh64) + "-Note 3.wav");
    REQUIRE (cached.getParentDirectory().createDirectory());
    REQUIRE (saved.root.getChildFile ("Samples/Short/Note 3.wav").copyFileTo (cached));
    REQUIRE (saved.root.deleteRecursively());

    SearchPlaces places;
    places.embedded = session::embeddedFolder();
    const auto locations = locateSamples (instrument, saved.document, places);
    CHECK (countFound (locations) == 1);
    CHECK (locations[3].file == cached);
}

TEST_CASE ("Relink: a job runs off the calling thread and stops when cancelled", "[formats][relink]")
{
    Saved saved ("job");
    const auto instrument = saved.reload (saved.document);
    auto current = locateSamples (instrument, saved.document, {});
    for (auto& l : current)
        l.status = SampleStatus::missing;

    juce::WaitableEvent finished;
    relink::Outcome result;
    std::thread::id ranOn;
    {
        relink::Job job;
        job.start (instrument, current, { saved.root }, {}, [&] (relink::Outcome o)
        {
            ranOn = std::this_thread::get_id();
            result = std::move (o);
            finished.signal();
        });
        REQUIRE (finished.wait (30000));
        job.stop();
    }
    CHECK (ranOn != std::this_thread::get_id());
    CHECK (result.found == numSamples);

    finished.reset();
    relink::Job job;
    job.start (instrument, current, { juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory) }, {}, [&] (relink::Outcome o)
    {
        result = std::move (o);
        finished.signal();
    });
    job.cancel();
    REQUIRE (finished.wait (30000));
    job.stop();
    CHECK (! job.isRunning());
    CHECK (result.cancelled);
}

TEST_CASE ("Gate 11 relink cost: listing 10,000 files", "[formats][relink][gate11][cost]")
{
    const Scratch scratch ("listing");
    const auto root = scratch.dir.getChildFile ("tree");
    for (int i = 0; i < 10000; ++i)
    {
        const auto f = root.getChildFile ("d" + juce::String (i / 500)).getChildFile ("e" + juce::String ((i / 50) % 10)).getChildFile ("file " + juce::String (i) + ".wav");
        if (i % 50 == 0)
            REQUIRE (f.getParentDirectory().createDirectory());
        REQUIRE (f.create());
    }

    const auto listing = relink::list ({ root });
    CHECK (listing.items.size() == 10000);
    CHECK (! listing.cancelled);

    double load[3] {};
   #if defined (__unix__) || defined (__APPLE__)
    juce::ignoreUnused (getloadavg (load, 3));
   #endif
    UNSCOPED_INFO ("listing 10,000 files: " << listing.seconds << " s, load average " << load[0]);
    std::cout << "relink listing 10000 files: " << listing.seconds << " s (load average " << load[0] << ")\n";
    CHECK (listing.seconds <= 2.0);
}

TEST_CASE ("Relink: a remap's prefix matches as the platform's file system compares names", "[formats][relink]")
{
    const relink::PrefixRemap remap { "/Lib/Strings", "/Moved/Strings" };
   #if JUCE_WINDOWS || JUCE_MAC
    CHECK (relink::applyRemap ("/lib/strings/a.wav", remap) == "/Moved/Strings/a.wav");
    CHECK (relink::pathStartsWith ("/LIB/x", "/lib"));
   #else
    CHECK (relink::applyRemap ("/lib/strings/a.wav", remap).isEmpty());
    CHECK_FALSE (relink::pathStartsWith ("/LIB/x", "/lib"));
   #endif
    CHECK (relink::applyRemap ("/Lib/Strings/a.wav", remap) == "/Moved/Strings/a.wav");
}
