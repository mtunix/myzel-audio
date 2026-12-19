// `.agatepack` (src/formats/NOTES.md, `.agatepack`): several instruments over one sample set, read in
// place, unpacked to a folder that keeps working, the v1 limits refused before anything is written.

#include "formats/AgateDocument.h"
#include "formats/Fingerprint.h"
#include "formats/Multisample.h"
#include "formats/Pack.h"
#include "formats/PackTestKit.h"
#include "formats/PackZip.h"
#include "formats/SampleFiles.h"
#include "formats/SessionDocument.h"

#include "common/testing/Allocations.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <iostream>
#include <limits>

using namespace agate;
using namespace agate::formats;
using namespace agate::testing::pack;

namespace
{
    engine::SampleRef refOf (const juce::String& id, const juce::File& file)
    {
        engine::SampleRef s;
        s.id = id;
        s.name = file.getFileNameWithoutExtension();
        s.absolutePath = file.getFullPathName();
        s.fingerprint = *fingerprintOf (file);
        return s;
    }

    engine::Instrument instrumentOver (const juce::String& name, const std::vector<engine::SampleRef>& samples, int seed)
    {
        juce::Random rng (seed);
        auto instrument = engine::newInstrument (rng);
        instrument.meta.name = name;
        int key = 36;
        for (const auto& s : samples)
        {
            instrument.samples.push_back (s);
            engine::Zone z;
            z.id = "z" + juce::String::toHexString (seed * 256 + key).paddedLeft ('0', 8);
            z.sampleId = s.id;
            z.keyLo = z.keyHi = z.rootKey = key++;
            instrument.groups[0].zones.push_back (z);
        }
        engine::assignHandles (instrument);
        return instrument;
    }

    pack::Member memberOf (const engine::Instrument& i) { return { i, locateSamples (i, {}, {}) }; }

    /** Every zone's sample decoded through its location, in zone order. */
    std::vector<juce::AudioBuffer<float>> audioOf (const engine::Instrument& instrument, const std::vector<SampleLocation>& locations)
    {
        std::vector<juce::AudioBuffer<float>> out;
        for (const auto& z : instrument.groups[0].zones)
        {
            const auto* s = instrument.findSample (z.sampleId);
            REQUIRE (s != nullptr);
            const SampleLocation* l = nullptr;
            for (const auto& c : locations)
                if (c.sampleId == s->id)
                    l = &c;
            REQUIRE (l != nullptr);
            REQUIRE (l->status == SampleStatus::found);
            auto stream = s->container.type == engine::SampleContainer::Type::zip ? zip::openArchiveEntry (l->file, s->container.entry)
                                                                                   : std::unique_ptr<juce::InputStream> (l->file.createInputStream());
            auto audio = decode (std::move (stream));
            REQUIRE (audio.has_value());
            out.push_back (*audio);
        }
        return out;
    }

    struct Library
    {
        Scratch scratch { "pack" };
        juce::File wav, flac, clash, licence;
        engine::Instrument first, second;

        Library()
        {
            zip::setCacheRoot (scratch.dir.getChildFile ("cache"));
            wav = scratch.dir.getChildFile ("lib/Keys/Tone.wav");
            clash = scratch.dir.getChildFile ("lib/Pads/Tone.wav");
            flac = scratch.dir.getChildFile ("lib/Keys/Soft.flac");
            licence = scratch.dir.getChildFile ("LICENCE.txt");
            writeAudio (wav, toneOf (2, 3000, 1), 48000.0, 24);
            writeAudio (clash, toneOf (1, 2000, 2), 48000.0, 16);
            writeAudio (flac, toneOf (2, 4000, 3), 44100.0, 16);
            REQUIRE (licence.replaceWithText ("CC0"));

            // Toy Xylophone's C2 played from inside its .multisample: an entry of another archive.
            const auto xylophone = multisample::importFile (formatsData ("multisample/Toy Xylophone.multisample"));
            REQUIRE (xylophone.result.wasOk());
            auto entry = xylophone.instrument.samples[1];
            entry.id = "s000000x1";

            first = instrumentOver ("Felt Upright", { refOf ("s00000001", wav), refOf ("s00000002", flac), entry }, 1);
            second = instrumentOver ("Felt/Pads", { refOf ("s00000001", wav), refOf ("s00000003", clash) }, 2);
        }

        ~Library() { zip::setCacheRoot ({}); }
    };
} // namespace

TEST_CASE ("Pack: two instruments share one sample set and play from the pack in place", "[formats][pack]")
{
    Library lib;
    const auto destination = lib.scratch.dir.getChildFile ("out/Felt.agatepack");
    const auto written = pack::write ({ memberOf (lib.first), memberOf (lib.second) }, destination, { lib.licence });
    REQUIRE (written.result.wasOk());

    // The clash of the two "Tone.wav" is renamed and reported; nothing else.
    REQUIRE (written.items.size() == 1);
    CHECK (written.items[0].code == "renamed");

    const auto contents = pack::readContents (destination);
    REQUIRE (contents.result.wasOk());
    CHECK (contents.version == 1);
    CHECK (contents.instruments == juce::StringArray { "Felt Upright.agate", "Felt_Pads.agate" });

    const auto directory = zip::cachedDirectory (destination);
    REQUIRE (directory != nullptr);
    juce::StringArray names;
    for (const auto& e : directory->entries)
    {
        names.add (e.name);
        CHECK (e.isStored());
    }
    CHECK (names == juce::StringArray { "manifest.json", "Felt Upright.agate", "Felt_Pads.agate", "Samples/Tone.wav", "Samples/Soft.flac",
                                        "Samples/Toy Xylo C2.wav", "Samples/Tone (2).wav", "Licences/LICENCE.txt" });

    // Samples keep their bytes.
    for (const auto& [entry, file] : { std::pair { "Samples/Tone.wav", lib.wav }, { "Samples/Soft.flac", lib.flac }, { "Samples/Tone (2).wav", lib.clash } })
    {
        const auto bytes = bytesOf (file);
        CHECK (directory->find (entry)->crc == zip::crc32 (0, bytes.data(), bytes.size()));
    }

    const std::pair<const engine::Instrument*, juce::String> members[] { { &lib.first, "Felt Upright.agate" }, { &lib.second, "Felt_Pads.agate" } };
    for (const auto& [original, entry] : members)
    {
        INFO (entry);
        const auto read = pack::readInstrument (destination, entry);
        REQUIRE (read.result.wasOk());
        CHECK (read.instrument.meta.name == original->meta.name);
        for (const auto& s : read.instrument.samples)
        {
            CHECK (s.container.type == engine::SampleContainer::Type::zip);
            CHECK (s.container.entry.startsWith ("Samples/"));
            CHECK (s.absolutePath == destination.getFullPathName());
            CHECK (s.fingerprint == *fingerprintOf (destination));
        }

        const auto locations = locateSamples (read.instrument, {}, {});
        const auto packed = audioOf (read.instrument, locations);
        const auto originals = audioOf (*original, locateSamples (*original, {}, {}));
        REQUIRE (packed.size() == originals.size());
        for (size_t i = 0; i < packed.size(); ++i)
            CHECK (sameAudio (packed[i], originals[i]));
    }

    CHECK (! zip::extractedFolder().exists());      // stored entries are never extracted
}

TEST_CASE ("Pack: unpacked to a folder the documents keep working; packed again the fingerprints stay", "[formats][pack]")
{
    Library lib;
    const auto destination = lib.scratch.dir.getChildFile ("Felt.agatepack");
    REQUIRE (pack::write ({ memberOf (lib.first), memberOf (lib.second) }, destination).result.wasOk());

    const auto folder = lib.scratch.dir.getChildFile ("unpacked");
    REQUIRE (pack::unpack (destination, folder).wasOk());

    std::vector<pack::Member> again;
    for (const auto* name : { "Felt Upright.agate", "Felt_Pads.agate" })
    {
        INFO (name);
        const auto document = folder.getChildFile (name);
        const auto read = readDocumentFile (document);
        REQUIRE (read.result.wasOk());

        // The document's fingerprints are those of the files as packed; the relative paths resolve them all.
        const auto locations = locateSamples (read.instrument, document, {});
        for (size_t i = 0; i < locations.size(); ++i)
        {
            CHECK (locations[i].status == SampleStatus::found);
            CHECK (locations[i].file.isAChildOf (folder.getChildFile ("Samples")));
            CHECK (locations[i].fingerprint == read.instrument.samples[i].fingerprint);
        }
        again.push_back ({ read.instrument, locations });
    }

    const auto repacked = lib.scratch.dir.getChildFile ("Again.agatepack");
    REQUIRE (pack::write (again, repacked).result.wasOk());
    const auto a = pack::readInstrument (destination, "Felt Upright.agate");
    const auto b = pack::readInstrument (repacked, "Felt Upright.agate");
    REQUIRE (a.instrument.samples.size() == b.instrument.samples.size());

    // Inside a pack the fingerprint is the pack's; unpacked, each file's equals the one the first pack stored.
    const auto first = zip::cachedDirectory (destination);
    const auto second = zip::cachedDirectory (repacked);
    for (const auto& e : first->entries)
        if (e.name.startsWith ("Samples/"))
        {
            const auto* other = second->find (e.name);
            REQUIRE (other != nullptr);
            CHECK (other->crc == e.crc);
        }
}

TEST_CASE ("Pack: a missing sample is left out and reported, its reference kept", "[formats][pack]")
{
    Library lib;
    auto instrument = lib.first;
    instrument.samples[1].absolutePath = lib.scratch.dir.getChildFile ("gone.flac").getFullPathName();

    const auto destination = lib.scratch.dir.getChildFile ("Partial.agatepack");
    const auto written = pack::write ({ memberOf (instrument) }, destination);
    REQUIRE (written.result.wasOk());
    REQUIRE (written.items.size() == 1);
    CHECK (written.items[0].code == "missingSample");

    const auto read = pack::readInstrument (destination, "Felt Upright.agate");
    REQUIRE (read.result.wasOk());
    CHECK (read.instrument.samples.size() == 3);
    CHECK (read.instrument.samples[1].absolutePath == instrument.samples[1].absolutePath);
    const auto locations = locateSamples (read.instrument, {}, {});
    CHECK (locations[0].status == SampleStatus::found);
    CHECK (locations[1].status == SampleStatus::missing);
}

TEST_CASE ("Pack: the v1 limits are refused before anything is written", "[formats][pack][zip]")
{
    const Scratch scratch ("limits");
    zip::setCacheRoot (scratch.dir.getChildFile ("cache"));

    // Above 4 GiB − 2: a sparse file takes no disk.
    const auto huge = scratch.dir.getChildFile ("Huge.wav");
    {
        juce::FileOutputStream out (huge);
        REQUIRE (out.openedOk());
    }
    std::filesystem::resize_file (huge.getFullPathName().toStdString(), (std::uintmax_t) zip::maxArchiveBytes + 1);
    juce::Random rng (1);
    auto instrument = engine::newInstrument (rng);
    instrument.samples.push_back (refOf ("s00000001", huge));

    const auto destination = scratch.dir.getChildFile ("Huge.agatepack");
    const auto written = pack::write ({ memberOf (instrument) }, destination);
    CHECK (written.result.failed());
    CHECK (written.result.getErrorMessage().contains ("folder"));
    CHECK (! destination.exists());

    // 65,535 entries: the 16-bit count's Zip64 marker.
    const char byte = 0;
    std::vector<zip::Source> many;
    for (int i = 0; i <= zip::maxEntries; ++i)
        many.push_back (zip::Source::ofData ("e" + juce::String (i), &byte, 1));
    juce::MemoryOutputStream out;
    CHECK (zip::write (out, many).failed());
    CHECK (out.getDataSize() == 0);
    many.pop_back();
    CHECK (zip::write (out, many).wasOk());

    juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
    CHECK (zip::readDirectory (in).entries.size() == (size_t) zip::maxEntries);
    zip::setCacheRoot ({});
}

TEST_CASE ("Pack: manifest errors refuse, a newer manifest is read and noted", "[formats][pack]")
{
    auto packOf = [] (const std::string& manifest, const std::vector<juce::String>& documents)
    {
        std::vector<zip::Source> sources;
        static const std::string document = "{\"format\": \"agate\", \"version\": 1, \"minReaderVersion\": 1}";
        sources.push_back (zip::Source::ofData ("manifest.json", manifest.data(), (std::int64_t) manifest.size()));
        for (const auto& d : documents)
            sources.push_back (zip::Source::ofData (d, document.data(), (std::int64_t) document.size()));
        auto out = std::make_unique<juce::MemoryOutputStream>();
        REQUIRE (zip::write (*out, sources).wasOk());
        return std::make_unique<juce::MemoryInputStream> (out->getMemoryBlock(), true);
    };

    CHECK (pack::readContents (*packOf ("{\"format\": \"agatepack\", \"version\": 1, \"instruments\": [\"A.agate\"]}", { "A.agate" })).result.wasOk());
    CHECK (pack::readContents (*packOf ("[]", { "A.agate" })).result.failed());
    CHECK (pack::readContents (*packOf ("{\"format\": \"zip\", \"instruments\": [\"A.agate\"]}", { "A.agate" })).result.failed());
    CHECK (pack::readContents (*packOf ("{\"format\": \"agatepack\", \"instruments\": [\"B.agate\"]}", { "A.agate" })).result.failed());
    CHECK (pack::readContents (*packOf ("{\"format\": \"agatepack\", \"instruments\": [\"A.agate\"", { "A.agate" })).result.failed());

    const auto newer = pack::readContents (*packOf ("{\"format\": \"agatepack\", \"version\": 7, \"instruments\": [\"A.agate\", \"B.agate\"], \"x\": 1}", { "A.agate" }));
    REQUIRE (newer.result.wasOk());
    CHECK (newer.instruments == juce::StringArray { "A.agate" });
    CHECK (newer.report.find ("newerVersion", "version") != nullptr);
    CHECK (newer.report.find ("missingDocument", "instruments") != nullptr);
    CHECK (newer.report.find ("unknownKey", "x") != nullptr);

    juce::MemoryInputStream notZip ("{\"format\": \"agatepack\"}", 23, false);
    CHECK (pack::readContents (notZip).result.failed());
}

TEST_CASE ("Pack: a sample replaced on disk is left out and reported, never packed as the original (Gate 11 d)", "[formats][pack][gate11]")
{
    Library lib;
    const auto instrument = lib.first;
    const auto before = locateSamples (instrument, {}, {});

    // Another recording now sits where the first sample was found.
    writeAudio (lib.wav, toneOf (2, 3100, 99), 48000.0, 24);
    const auto after = locateSamples (instrument, {}, {});

    int n = 0;
    for (const auto& locations : { before, after, std::vector<SampleLocation> {} })
    {
        INFO ((n == 0 ? "located before the change" : n == 1 ? "located after it" : "no locations: the absolute path"));
        const auto destination = lib.scratch.dir.getChildFile ("out/" + juce::String (n++) + ".agatepack");
        const auto written = pack::write ({ { instrument, locations } }, destination);
        REQUIRE (written.result.wasOk());
        CHECK (std::count_if (written.items.begin(), written.items.end(), [] (const ReportItem& i) { return i.code == "changedSample"; }) == 1);

        const auto contents = pack::readContents (destination);
        REQUIRE (contents.result.wasOk());
        const auto read = pack::readInstrument (destination, contents.instruments[0]);
        REQUIRE (read.result.wasOk());
        for (const auto& s : read.instrument.samples)
            if (s.id == "s00000001")
                CHECK (s.fingerprint != *fingerprintOf (lib.wav));

        // The .multisample exporter keeps the same rule.
        const auto exported = multisample::exportFile (instrument, locations, destination.withFileExtension ("multisample"));
        CHECK (std::count_if (exported.items.begin(), exported.items.end(), [] (const ReportItem& i) { return i.code == "changedSample"; }) == 1);
    }
}

TEST_CASE ("Zip: names that collide on a case-insensitive disk, Windows device names and control characters are refused", "[formats][zip]")
{
    const std::string data = "x";
    juce::MemoryOutputStream out;
    CHECK (zip::write (out, { zip::Source::ofData ("Samples/Kick.wav", data.data(), 1), zip::Source::ofData ("Samples/kick.wav", data.data(), 1) }).failed());

    for (const auto* name : { "CON.wav", "aux", "Samples/nul.txt", "com1.wav", "LPT9", "a/b. /c.wav", "Samples/x.wav ", "a.", "x\x7f.wav", "tab\there.wav" })
    {
        INFO (name);
        CHECK_FALSE (zip::isSafeName (name));
        CHECK (zip::isSafeName (zip::safeComponent (juce::String::fromUTF8 (name).replaceCharacter ('/', '_'), "sample")));
    }
    for (const auto* name : { "Samples/Kick.wav", "console.wav", "com.wav", "COM10.wav", "Auxiliary/a.wav", ".hidden" })
    {
        INFO (name);
        CHECK (zip::isSafeName (name));
    }

    // A directory naming two entries that differ only in case is refused as a whole.
    juce::MemoryOutputStream archive;
    REQUIRE (zip::write (archive, { zip::Source::ofData ("Samples/Kick.wav", data.data(), 1), zip::Source::ofData ("Samples/Kicj.wav", data.data(), 1) }).wasOk());
    auto bytes = std::string (static_cast<const char*> (archive.getData()), archive.getDataSize());
    for (size_t at = 0; (at = bytes.find ("Kicj", at)) != std::string::npos; at += 4)
        bytes.replace (at, 4, "kick");
    juce::MemoryInputStream in (bytes.data(), bytes.size(), false);
    CHECK (zip::readDirectory (in).result.failed());
}

TEST_CASE ("Zip: a deflated entry claiming far more than its compressed bytes is refused before it is inflated", "[formats][zip][gate10]")
{
    const Scratch scratch ("bomb");
    zip::setCacheRoot (scratch.dir.getChildFile ("cache"));

    // 32 MiB of zeros deflate to about 32 kB: a ratio of about 1000:1, past maxInflateRatio.
    const auto bomb = scratch.dir.getChildFile ("bomb.multisample");
    {
        juce::MemoryBlock zeros (32 * 1024 * 1024, true);
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (zeros, true), 9, "big.wav", juce::Time());
        const std::string xml = "<multisample name=\"b\"><sample file=\"big.wav\" key=\"60\"/></multisample>";
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (xml.data(), xml.size(), true), 9, "multisample.xml", juce::Time());
        juce::FileOutputStream out (bomb);
        REQUIRE (builder.writeToStream (out, nullptr));
    }

    auto in = bomb.createInputStream();
    const auto directory = zip::readDirectory (*in);
    REQUIRE (directory.result.wasOk());
    const auto* big = directory.find ("big.wav");
    REQUIRE (big != nullptr);
    CHECK_FALSE (big->plausibleSize());
    juce::MemoryBlock block;
    CHECK (zip::readEntry (*in, *big, block, 1ll << 30).failed());
    CHECK (zip::openArchiveEntry (bomb, "big.wav") == nullptr);
    CHECK (zip::extractedFolder().findChildFiles (juce::File::findFiles, true).isEmpty());

    // The document still reads (its own ratio is small); the sample plays silent and marked.
    const auto read = multisample::importFile (bomb);
    CHECK (read.result.wasOk());

    // A deflated document of whitespace is refused the same way.
    const auto xmlBomb = scratch.dir.getChildFile ("xmlbomb.multisample");
    {
        std::string xml = "<multisample name=\"b\">";
        xml += std::string (16 * 1024 * 1024 - 64, ' ');
        xml += "</multisample>";
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (xml.data(), xml.size(), true), 9, "multisample.xml", juce::Time());
        juce::FileOutputStream out (xmlBomb);
        REQUIRE (builder.writeToStream (out, nullptr));
    }
    myzel::testing::CountAllocations allocations;
    const auto refused = multisample::importFile (xmlBomb);
    allocations.stop();
    CHECK (refused.result.failed());
    CHECK (allocations.bytes() < 4 * xmlBomb.getSize() + 64 * 1024);
    zip::setCacheRoot ({});
}

TEST_CASE ("Zip: the extracted cache is trimmed by least recent use, never the archive in use", "[formats][zip]")
{
    const Scratch scratch ("trim");
    zip::setCacheRoot (scratch.dir.getChildFile ("cache"));
    const auto root = zip::extractedFolder();
    for (int i = 0; i < 4; ++i)
    {
        const auto folder = root.getChildFile ("a" + juce::String (i));
        REQUIRE (folder.createDirectory());
        REQUIRE (folder.getChildFile ("x.wav").replaceWithData (juce::MemoryBlock (1000, true).getData(), 1000));
        folder.setLastModificationTime (juce::Time (2026, 0, 1 + i, 0, 0));
    }

    zip::trimExtracted (root.getChildFile ("a0"), 2500);
    CHECK (root.getChildFile ("a0").exists());          // the oldest, but in use
    CHECK_FALSE (root.getChildFile ("a1").exists());
    CHECK_FALSE (root.getChildFile ("a2").exists());
    CHECK (root.getChildFile ("a3").exists());
    zip::setCacheRoot ({});
}

namespace
{
    struct ContainerFuzz
    {
        long runs = 0, refused = 0;
        double worstRatio = 0.0;
        long long worstExcess = std::numeric_limits<long long>::min();

        void note (long long allocated, size_t input)
        {
            ++runs;
            worstExcess = std::max (worstExcess, allocated - 4 * (long long) input);
            if (input >= 4096)
                worstRatio = std::max (worstRatio, (double) allocated / (double) input);
        }
    };

    void put32 (std::string& s, size_t at, std::uint32_t v)
    {
        if (at + 4 <= s.size())
            for (int i = 0; i < 4; ++i)
                s[at + (size_t) i] = (char) ((v >> (8 * i)) & 0xff);
    }

    /** Truncations near the end and at random, bit flips, and edge values in every size and offset field of the directory and the local headers. */
    template <typename Visit>
    void mutations (const std::string& original, juce::Random& rng, Visit&& visit)
    {
        for (size_t cut = original.size() > 2048 ? original.size() - 2048 : 0; cut < original.size(); cut += 3)
            visit (original.substr (0, cut));
        for (int i = 0; i < 300; ++i)
            visit (original.substr (0, (size_t) rng.nextInt ((int) original.size())));
        for (int i = 0; i < 2000; ++i)
        {
            auto copy = original;
            const auto at = (size_t) rng.nextInt ((int) original.size());
            copy[at] = (char) (copy[at] ^ (1 << rng.nextInt (8)));
            visit (copy);
        }

        juce::MemoryInputStream in (original.data(), original.size(), false);
        const auto directory = zip::readDirectory (in);
        REQUIRE (directory.result.wasOk());
        std::vector<size_t> fields { original.size() - 22 + 12, original.size() - 22 + 16 };
        for (const auto& e : directory.entries)
            fields.insert (fields.end(), { (size_t) e.headerOffset + 18, (size_t) e.headerOffset + 22 });
        for (size_t at = 0; (at = original.find ("PK\x01\x02", at)) != std::string::npos; ++at)
            fields.insert (fields.end(), { at + 20, at + 24, at + 42 });
        for (const auto field : fields)
            for (const std::uint32_t lie : { 0u, 1u, 0x7fffffffu, 0xfffffffeu, 0xffffffffu, (std::uint32_t) original.size() })
            {
                auto copy = original;
                put32 (copy, field, lie);
                visit (copy);
            }
    }
} // namespace

TEST_CASE ("Gate 10 .agatepack and embedded state robustness: truncated, bit-flipped and size-lied copies", "[formats][pack][gate10][fuzz]")
{
    Library lib;
    const auto packFile = lib.scratch.dir.getChildFile ("out/Felt.agatepack");
    REQUIRE (pack::write ({ memberOf (lib.first), memberOf (lib.second) }, packFile).result.wasOk());
    const auto packBytes = bytesOf (packFile);

    juce::MemoryBlock embeddedState;
    {
        session::Embedder embedder;
        std::vector<ReportItem> items;
        const std::string xml = "<AgateState><Instrument/></AgateState>";
        std::vector<session::EmbeddedSample> samples;
        for (const auto& l : locateSamples (lib.second, {}, {}))
            samples.push_back ({ l.sampleId, l.file, l.fingerprint });
        REQUIRE (embedder.write (juce::MemoryBlock (xml.data(), xml.size()), samples, embeddedState, items).wasOk());
    }
    const std::string stateBytes (static_cast<const char*> (embeddedState.getData()), embeddedState.getSize());

    juce::Random rng (20261219);
    ContainerFuzz packStats, stateStats;
    GuardedBytes guard (std::max (packBytes.size(), stateBytes.size()) + 64);

    mutations (packBytes, rng, [&] (const std::string& copy)
    {
        const auto* data = guard.place (copy);
        myzel::testing::CountAllocations allocations;
        {
            juce::MemoryInputStream in (data, copy.size(), false);
            const auto contents = pack::readContents (in);
            packStats.refused += contents.result.failed() ? 1 : 0;
            juce::MemoryInputStream again (data, copy.size(), false);
            juce::ignoreUnused (pack::readInstrument (again, juce::File ("/nowhere/fuzz.agatepack"), "Felt Upright.agate"));
        }
        allocations.stop();
        packStats.note (allocations.bytes(), copy.size());
    });

    mutations (stateBytes, rng, [&] (const std::string& copy)
    {
        const auto* data = guard.place (copy);
        myzel::testing::CountAllocations allocations;
        {
            const auto read = session::readEmbedded (data, copy.size());
            stateStats.refused += read.result.failed() ? 1 : 0;
        }
        allocations.stop();
        stateStats.note (allocations.bytes(), copy.size());
    });

    const auto print = [] (const char* name, const ContainerFuzz& st)
    {
        std::cout << name << " fuzz: " << st.runs << " reads, " << st.refused << " refused, worst allocation " << st.worstRatio
                  << " x the input over inputs >= 4 kB; worst excess over 4 x input " << st.worstExcess << " bytes\n";
    };
    print ("agatepack", packStats);
    print ("embedded state", stateStats);
    CHECK (packStats.worstRatio <= 4.0);
    CHECK (stateStats.worstRatio <= 4.0);
    CHECK (packStats.worstExcess <= 4 * 1024);
    CHECK (stateStats.worstExcess <= 4 * 1024);
}
