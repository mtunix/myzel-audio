#include "dsp/analysis/Names.h"
#include "formats/BrowserCache.h"
#include "formats/BrowserFiles.h"
#include "formats/BrowserInfo.h"
#include "formats/BrowserListing.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstring>
#include <set>

// The browser's back end without the processor (src/formats/NOTES.md, Browser back end): tags,
// queries, places, the listing thread, the header reads and the on-disk analysis cache. The preview
// voice and Gate 13 run through the processor in tests/BrowserPreviewTests.cpp.

using namespace agate::formats::browser;

namespace
{
    struct Scratch
    {
        juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("agate-browser-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        Scratch() { dir.createDirectory(); }
        ~Scratch() { dir.deleteRecursively(); }
    };

    void put32 (juce::MemoryOutputStream& o, std::uint32_t v) { o.writeInt ((int) v); }
    void put16 (juce::MemoryOutputStream& o, std::uint16_t v) { o.writeShort ((short) v); }

    /** A 16-bit mono WAV of `frames` frames of a ramp, with optional smpl (unity note) and acid (tempo) chunks after the data. */
    juce::MemoryBlock wavBytes (int frames, std::optional<int> unity, std::optional<float> tempo, double rate = 48000.0)
    {
        juce::MemoryOutputStream body;
        body.write ("WAVE", 4);
        body.write ("fmt ", 4);
        put32 (body, 16);
        put16 (body, 1);
        put16 (body, 1);
        put32 (body, (std::uint32_t) rate);
        put32 (body, (std::uint32_t) rate * 2);
        put16 (body, 2);
        put16 (body, 16);
        body.write ("data", 4);
        put32 (body, (std::uint32_t) frames * 2);
        for (int i = 0; i < frames; ++i)
            put16 (body, (std::uint16_t) (std::int16_t) ((i % 200) * 100 - 10000));
        if (unity)
        {
            body.write ("smpl", 4);
            put32 (body, 36);
            for (int i = 0; i < 9; ++i)
                put32 (body, i == 3 ? (std::uint32_t) *unity : 0u);
        }
        if (tempo)
        {
            body.write ("acid", 4);
            put32 (body, 24);
            put32 (body, 0);
            put16 (body, 60);
            put16 (body, 0x8000);
            put32 (body, 0);
            put32 (body, 8);
            put16 (body, 4);
            put16 (body, 4);
            std::uint32_t bits;
            std::memcpy (&bits, &*tempo, 4);
            put32 (body, bits);
        }

        juce::MemoryOutputStream out;
        out.write ("RIFF", 4);
        put32 (out, (std::uint32_t) body.getDataSize());
        out.write (body.getData(), body.getDataSize());
        return out.getMemoryBlock();
    }

    /** A SoundFont with an INFO list, an sdta list of `sampleBytes` and a pdta list with two presets and five samples. */
    juce::MemoryBlock soundFontBytes (std::int64_t sampleBytes, int major, std::int64_t& sdtaFirst, std::int64_t& sdtaEnd)
    {
        const auto chunk = [] (juce::MemoryOutputStream& o, const char* id, const juce::MemoryBlock& b)
        {
            o.write (id, 4);
            put32 (o, (std::uint32_t) b.getSize());
            o.write (b.getData(), b.getSize());
            if (b.getSize() & 1)
                o.writeByte (0);
        };
        const auto list = [&] (juce::MemoryOutputStream& o, const char* type, const juce::MemoryOutputStream& body)
        {
            juce::MemoryOutputStream l;
            l.write (type, 4);
            l.write (body.getData(), body.getDataSize());
            chunk (o, "LIST", l.getMemoryBlock());
        };

        juce::MemoryOutputStream info;
        {
            juce::MemoryOutputStream v;
            put16 (v, (std::uint16_t) major);
            put16 (v, 4);
            chunk (info, "ifil", v.getMemoryBlock());
            const juce::String name ("Test Bank");
            chunk (info, "INAM", juce::MemoryBlock (name.toRawUTF8(), (size_t) name.getNumBytesAsUTF8() + 1));
        }

        juce::MemoryOutputStream sdta;
        {
            juce::MemoryBlock samples ((size_t) sampleBytes, true);
            chunk (sdta, "smpl", samples);
        }

        juce::MemoryOutputStream pdta;
        {
            juce::MemoryOutputStream phdr;
            const auto preset = [&] (const char* name, int program, int bank)
            {
                char n[20] {};
                std::strncpy (n, name, 19);
                phdr.write (n, 20);
                put16 (phdr, (std::uint16_t) program);
                put16 (phdr, (std::uint16_t) bank);
                put16 (phdr, 0);
                put32 (phdr, 0);
                put32 (phdr, 0);
                put32 (phdr, 0);
            };
            preset ("Strings", 48, 0);
            preset ("Piano", 0, 0);
            preset ("EOP", 0, 0);
            chunk (pdta, "phdr", phdr.getMemoryBlock());
            chunk (pdta, "shdr", juce::MemoryBlock (46 * 6, true));
        }

        juce::MemoryOutputStream body;
        body.write ("sfbk", 4);
        list (body, "INFO", info);
        // File offsets: the RIFF header's 8 bytes, then the body; the sdta list's payload follows its 12-byte header.
        sdtaFirst = 8 + (std::int64_t) body.getDataSize() + 12;
        list (body, "sdta", sdta);
        sdtaEnd = 8 + (std::int64_t) body.getDataSize();
        list (body, "pdta", pdta);

        juce::MemoryOutputStream out;
        out.write ("RIFF", 4);
        put32 (out, (std::uint32_t) body.getDataSize());
        out.write (body.getData(), body.getDataSize());
        return out.getMemoryBlock();
    }

    juce::File zipOf (const juce::File& file, const std::vector<std::pair<juce::String, juce::String>>& entries, int level = 0)
    {
        juce::ZipFile::Builder builder;
        for (const auto& [name, text] : entries)
            builder.addEntry (std::make_unique<juce::MemoryInputStream> (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), level, name, juce::Time());
        juce::FileOutputStream out (file);
        out.setPosition (0);
        out.truncate();
        builder.writeToStream (out, nullptr);
        return file;
    }

    std::vector<Entry> drain (Listing& l, int& batches, int& largest)
    {
        std::vector<Entry> all;
        const auto until = juce::Time::getMillisecondCounter() + 20000;
        while (juce::Time::getMillisecondCounter() < until)
        {
            auto b = l.takeBatch();
            if (! b.empty())
            {
                ++batches;
                largest = std::max (largest, (int) b.size());
                all.insert (all.end(), b.begin(), b.end());
                continue;
            }
            if (l.finished())
                break;
            juce::Thread::sleep (1);
        }
        return all;
    }

    agate::analysis::JobResult pitchResult (int root)
    {
        agate::analysis::JobResult r;
        r.status = agate::analysis::JobResult::Status::done;
        r.kinds = agate::analysis::JobKind::pitch;
        r.rate = 48000.0;
        r.channels = 2;
        r.frames = 96000;
        auto& p = r.pitch.emplace();
        p.voiced = p.confident = true;
        p.f0 = 440.0 * std::pow (2.0, (root - 69) / 12.0);
        p.trackerF0 = p.f0;
        p.rootKey = root;
        p.cents = 3.5f;
        p.fineTune = -3.5f;
        p.stableStart = 1000;
        p.stableEnd = 50000;
        p.stableSeconds = 1.02;
        p.meanDPrime = 0.04;
        return r;
    }

    agate::analysis::CacheKey keyOf (std::uint64_t hash, agate::analysis::JobKind kind = agate::analysis::JobKind::pitch)
    {
        agate::analysis::CacheKey k;
        k.fingerprint.size = 123456;
        k.fingerprint.xxh64 = hash;
        k.kind = kind;
        return k;
    }
}

TEST_CASE ("Every type Agate opens is tagged; others are not listed", "[browser]")
{
    CHECK (tagOf (kindOfName ("a.WAV")) == "WAV");
    CHECK (tagOf (kindOfName ("a.aif")) == "AIFF");
    CHECK (tagOf (kindOfName ("a.flac")) == "FLAC");
    CHECK (tagOf (kindOfName ("a.ogg")) == "OGG");
    CHECK (tagOf (kindOfName ("x.agate")) == "AGATE");
    CHECK (tagOf (kindOfName ("x.agatepack")) == "PACK");
    CHECK (tagOf (kindOfName ("x.sfz")) == "SFZ");
    CHECK (tagOf (kindOfName ("x.sf2")) == "SF2");
    CHECK (tagOf (kindOfName ("x.SF3")) == "SF3");
    CHECK (tagOf (kindOfName ("x.dspreset")) == "DS");
    CHECK (tagOf (kindOfName ("x.dslibrary")) == "DS");
    CHECK (tagOf (kindOfName ("x.multisample")) == "MULTI");
    CHECK (kindOfName ("notes.txt") == FileKind::other);
    CHECK (kindOfName ("wav") == FileKind::other);
    CHECK (isInstrument (FileKind::sf2));
    CHECK (isAudio (FileKind::flac));
    CHECK_FALSE (isInstrument (FileKind::folder));
}

TEST_CASE ("A query matches by name, type and root key", "[browser]")
{
    const auto q = parseQuery ("Piano sfz wav C3");
    CHECK (q.nameWords == juce::StringArray { "piano" });
    CHECK (q.kinds == std::vector<FileKind> { FileKind::sfz, FileKind::wav });
    REQUIRE (q.rootKey.has_value());
    CHECK (*q.rootKey == 60);

    CHECK (parseQuery ("C4", false).rootKey == 60);
    CHECK (parseQuery ("F#2").rootKey == 54);
    CHECK (parseQuery ("Bb-1").rootKey == 22);
    CHECK (parseQuery ("Bb-1", false).rootKey == 10);
    CHECK (parseQuery ("key:61").rootKey == 61);
    CHECK_FALSE (parseQuery ("60").rootKey.has_value());
    CHECK (parseQuery ("instrument").kinds.size() == 8);

    Entry e;
    e.name = "Grand Piano C3 mf.wav";
    e.kind = FileKind::wav;
    CHECK (matches (q, e));
    CHECK (matches (parseQuery ("grand mf"), e));
    CHECK_FALSE (matches (parseQuery ("upright"), e));
    CHECK_FALSE (matches (parseQuery ("D3"), e));
    CHECK (matches (parseQuery ("D3"), e, 62));
    CHECK_FALSE (matches (parseQuery ("flac"), e));
}

TEST_CASE ("A tempo is read from the file name", "[browser]")
{
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("loop_120bpm.wav").value_or (0.0), 120.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("Drums 92 BPM.wav").value_or (0.0), 92.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("bpm 140 break.wav").value_or (0.0), 140.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("bpm87.wav").value_or (0.0), 87.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("Loop_100_bpm.wav").value_or (0.0), 100.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("Loop_BPM-92.5_dry.wav").value_or (0.0), 92.5));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("loop.120.bpm.wav").value_or (0.0), 120.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("loop.bpm.120.wav").value_or (0.0), 120.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("drone_50bpm.wav").value_or (0.0), 50.0));
    CHECK (juce::exactlyEqual (agate::analysis::tempoOfName ("gabber 220 bpm.wav").value_or (0.0), 220.0));
    CHECK_FALSE (agate::analysis::tempoOfName ("piano 120.wav").has_value());
    CHECK_FALSE (agate::analysis::tempoOfName ("loop 999bpm.wav").has_value());
}

TEST_CASE ("Places round-trip their settings text and cap the recent lists", "[browser]")
{
    Places p;
    p.addFavourite (juce::File ("/home/user/Samples"));
    p.addFavourite (juce::File ("/home/user/Samples"));
    p.addFavourite (juce::File ("/media/Libraries"));
    p.factory = juce::File ("/opt/agate/factory");
    for (int i = 0; i < 30; ++i)
        p.noteUsed (juce::File ("/s/file" + juce::String (i) + ".wav"));
    p.noteUsed (juce::File ("/s/file3.wav"));
    p.noteUsed (juce::File ("/s/piano.sfz"));

    CHECK (p.favourites.size() == 2);
    CHECK ((int) p.recentFiles.size() == Places::maxRecent);
    CHECK (p.recentFiles.front() == juce::File ("/s/file3.wav"));
    CHECK (p.recentInstruments == std::vector<juce::File> { juce::File ("/s/piano.sfz") });
    CHECK (p.searchRoots().size() == 3);

    const auto back = Places::fromXmlString (p.toXmlString());
    CHECK (back == p);
    CHECK (Places::fromXmlString ("<garbage").favourites.empty());
    CHECK (Places::fromXmlString ("<BrowserPlaces><Favourite path=\"relative/path\"/></BrowserPlaces>").favourites.empty());
}

TEST_CASE ("A folder lists in batches of at most 256, without hidden files or other kinds", "[browser]")
{
    Scratch s;
    for (int i = 0; i < 700; ++i)
        s.dir.getChildFile ("tone " + juce::String (i) + ".wav").replaceWithText ("x");
    s.dir.getChildFile ("readme.txt").replaceWithText ("x");
    s.dir.getChildFile (".hidden.wav").replaceWithText ("x");
    s.dir.getChildFile ("Piano.sfz").replaceWithText ("<region>");
    s.dir.getChildFile ("Sub").createDirectory();
    s.dir.getChildFile ("Sub").getChildFile ("deep C3.wav").replaceWithText ("xx");

    Listing listing;
    listing.list (s.dir);
    int batches = 0, largest = 0;
    auto all = drain (listing, batches, largest);

    CHECK (listing.finished());
    CHECK (all.size() == 702);
    CHECK (largest <= Listing::maxBatch);
    CHECK (batches >= 3);

    std::sort (all.begin(), all.end(), Listing::listOrder);
    CHECK (all.front().kind == FileKind::folder);
    CHECK (all[1].name == "Piano.sfz");
    CHECK (all[2].name == "tone 0.wav");
    CHECK (all[3].name == "tone 1.wav");
    CHECK (all[4].name == "tone 2.wav");
    for (const auto& e : all)
    {
        CHECK_FALSE (e.name.startsWithChar ('.'));
        CHECK (e.kind != FileKind::other);
        if (e.kind == FileKind::wav)
            CHECK (e.size == 1);
    }

    SECTION ("A search walks the places recursively by name, type and key")
    {
        listing.search ({ s.dir }, parseQuery ("C3"));
        int b = 0, l = 0;
        const auto found = drain (listing, b, l);
        REQUIRE (found.size() == 1);
        CHECK (found[0].name == "deep C3.wav");

        listing.search ({ s.dir }, parseQuery ("sfz"));
        const auto sfz = drain (listing, b, l);
        REQUIRE (sfz.size() == 1);
        CHECK (sfz[0].name == "Piano.sfz");

        listing.search ({ s.dir }, parseQuery ("tone 699"));
        const auto named = drain (listing, b, l);
        CHECK (named.size() == 1);

        std::map<juce::String, int> known { { s.dir.getChildFile ("tone 5.wav").getFullPathName(), 62 } };
        listing.search ({ s.dir }, parseQuery ("D3"), true, known);
        const auto byHeader = drain (listing, b, l);
        REQUIRE (byHeader.size() == 1);
        CHECK (byHeader[0].name == "tone 5.wav");
    }

    SECTION ("A new listing replaces the old one: nothing of the old arrives")
    {
        const auto other = s.dir.getChildFile ("Sub");
        listing.list (s.dir);
        listing.list (other);
        int b = 0, l = 0;
        const auto sub = drain (listing, b, l);
        REQUIRE (sub.size() == 1);
        CHECK (sub[0].name == "deep C3.wav");

        listing.list (s.dir);
        listing.cancel();
        CHECK (listing.finished());
        CHECK (listing.takeBatch().empty());
    }
}

TEST_CASE ("The listing sorts on keys in natural order, as compareNatural does for plain names", "[browser]")
{
    const auto entry = [] (const juce::String& name, bool keyed)
    {
        Entry e;
        e.name = name;
        e.kind = kindOfName (name);
        if (keyed)
            e.order = orderKey (name);
        return e;
    };

    const juce::StringArray names { "tone 10.wav", "Tone 2.wav", "tone 1.wav", "felt_00123_C3.wav", "felt_00009_C3.wav", "Piano.sfz",
                                    "a-b.wav", "ab.wav", "a b.wav", "Kick 808.wav", "kick 9.wav", "x2y10.wav", "x2y9.wav" };
    std::vector<Entry> byKey, byName;
    for (const auto& name : names)
    {
        byKey.push_back (entry (name, true));
        byName.push_back (entry (name, false));
    }
    std::sort (byKey.begin(), byKey.end(), Listing::listOrder);
    std::sort (byName.begin(), byName.end(), Listing::listOrder);
    for (size_t i = 0; i < byKey.size(); ++i)
        CHECK (byKey[i].name == byName[i].name);

    CHECK (orderKey ("tone 2.wav") < orderKey ("tone 10.wav"));
    CHECK (orderKey ("TONE 2.wav") == orderKey ("tone 2.wav"));
    CHECK (orderKey ("take 7.wav") < orderKey ("take 007.wav"));     // the same value: fewer leading zeros first
    CHECK (orderKey ("  lead.wav") == orderKey ("lead.wav"));        // leading whitespace ignored
}

TEST_CASE ("An audio file's info comes from its header, then its name, then the cached analysis", "[browser]")
{
    Scratch s;
    const auto withHeader = s.dir.getChildFile ("Loop A2 90bpm.wav");
    withHeader.replaceWithData (wavBytes (4800, 64, 128.0f).getData(), wavBytes (4800, 64, 128.0f).getSize());
    const auto byName = s.dir.getChildFile ("Cello A2 90bpm.wav");
    byName.replaceWithData (wavBytes (4800, {}, {}).getData(), wavBytes (4800, {}, {}).getSize());
    const auto plain = s.dir.getChildFile ("take 7.wav");
    plain.replaceWithData (wavBytes (4800, {}, {}, 44100.0).getData(), wavBytes (4800, {}, {}, 44100.0).getSize());

    const auto a = readInfo (withHeader);
    REQUIRE (a.ok);
    CHECK (juce::exactlyEqual (a.rate, 48000.0));
    CHECK (a.bits == 16);
    CHECK (a.channels == 1);
    CHECK (a.frames == 4800);
    CHECK (a.rootKey == 64);
    CHECK (a.rootSource == Source::header);
    CHECK (juce::exactlyEqual (a.tempo.value_or (0.0), 128.0));
    CHECK (a.tempoSource == Source::header);
    CHECK (a.bytesRead < 200);

    const auto b = readInfo (byName);
    REQUIRE (b.ok);
    CHECK (b.rootKey == 57);
    CHECK (b.rootSource == Source::name);
    CHECK (juce::exactlyEqual (b.tempo.value_or (0.0), 90.0));
    CHECK (b.tempoSource == Source::name);
    CHECK (readInfo (byName, { false, nullptr }).rootKey == 45);

    auto cache = std::make_shared<agate::analysis::MemoryCache>();
    InfoOptions o;
    o.cache = cache.get();
    const auto before = readInfo (plain, o);
    REQUIRE (before.ok);
    CHECK (juce::exactlyEqual (before.rate, 44100.0));
    CHECK_FALSE (before.rootKey.has_value());
    REQUIRE (before.fingerprint.has_value());

    agate::analysis::CacheKey key;
    key.fingerprint = *before.fingerprint;
    cache->store (key, pitchResult (67));
    const auto after = readInfo (plain, o);
    CHECK (after.rootKey == 67);
    CHECK (after.rootSource == Source::analysis);
    CHECK (juce::exactlyEqual (after.fineTune, -3.5f));

    const auto missing = readInfo (s.dir.getChildFile ("gone.wav"));
    CHECK_FALSE (missing.ok);
    CHECK (missing.error.isNotEmpty());
}

TEST_CASE ("An SF2 is read no further than its first 1 MiB and never in its sample data", "[browser]")
{
    Scratch s;
    std::int64_t first = 0, end = 0;
    const auto bytes = soundFontBytes (3 << 20, 2, first, end);
    const auto file = s.dir.getChildFile ("bank.sf2");
    file.replaceWithData (bytes.getData(), bytes.getSize());

    const auto info = readInfo (file);
    REQUIRE (info.ok);
    CHECK (info.format == "SF2");
    CHECK (info.instrumentName == "Test Bank");
    REQUIRE (info.presets.size() == 2);
    CHECK (info.presets[0].name == "Piano");
    CHECK (info.presets[1].name == "Strings");
    CHECK (info.presets[1].program == 48);
    CHECK (info.zones == 5);
    CHECK (info.bytesRead <= instrumentReadLimit);
    CHECK (info.bytesRead < 1024);
    for (const auto& [a, b] : info.readRanges)
        CHECK ((b <= first || a >= end));

    std::int64_t f3 = 0, e3 = 0;
    const auto sf3 = soundFontBytes (1000, 3, f3, e3);
    const auto file3 = s.dir.getChildFile ("bank.sf3");
    file3.replaceWithData (sf3.getData(), sf3.getSize());
    CHECK (readInfo (file3).format == "SF3");
}

TEST_CASE ("Text, zip and Agate instruments are read within 1 MiB", "[browser]")
{
    Scratch s;

    juce::String sfz;
    for (int i = 0; i < 4; ++i)
        sfz << "<group> lokey=" << i << "\n<region> sample=a.wav\n<region> sample=b.wav\n";
    const auto small = s.dir.getChildFile ("small.sfz");
    small.replaceWithText (sfz);
    const auto a = readInfo (small);
    CHECK (a.ok);
    CHECK (a.zones == 8);
    CHECK (a.groups == 4);
    CHECK_FALSE (a.partial);

    juce::String big;
    while (big.length() < (3 << 20))
        big << "<region> sample=sample_with_a_long_name.wav lokey=0 hikey=127\n";
    const auto large = s.dir.getChildFile ("large.sfz");
    large.replaceWithText (big);
    const auto b = readInfo (large);
    CHECK (b.ok);
    CHECK (b.partial);
    CHECK (b.bytesRead <= instrumentReadLimit);

    const auto ds = s.dir.getChildFile ("kit.dspreset");
    ds.replaceWithText ("<DecentSampler><groups><group><sample path=\"a.wav\"/><sample path=\"b.wav\"/></group></groups></DecentSampler>");
    const auto c = readInfo (ds);
    CHECK (c.ok);
    CHECK (c.zones == 2);
    CHECK (c.groups == 1);

    const auto multi = zipOf (s.dir.getChildFile ("Toy.multisample"),
                              { { "multisample.xml", "<multisample name=\"Toy Xylophone\"><group name=\"g\"/><sample file=\"a.wav\"/><sample file=\"b.wav\"/>"
                                                     "<sample file=\"c.wav\"/></multisample>" },
                                { "a.wav", juce::String::repeatedString ("x", 200000) } });
    const auto d = readInfo (multi);
    REQUIRE (d.ok);
    CHECK (d.instrumentName == "Toy Xylophone");
    CHECK (d.zones == 3);
    CHECK (d.groups == 1);
    CHECK (d.bytesRead < 4096);

    const auto lib = zipOf (s.dir.getChildFile ("Lib.dslibrary"), { { "Lib/Soft.dspreset", "<DecentSampler/>" }, { "Lib/Hard.dspreset", "<DecentSampler/>" } }, 9);
    const auto e = readInfo (lib);
    CHECK (e.ok);
    CHECK (e.presets.size() == 2);

    const auto pack = zipOf (s.dir.getChildFile ("Factory.agatepack"),
                             { { "manifest.json", R"({"format": "agatepack", "version": 1, "instruments": ["Felt Upright.agate", "Pad.agate"]})" } });
    const auto f = readInfo (pack);
    REQUIRE (f.ok);
    REQUIRE (f.presets.size() == 2);
    CHECK (f.presets[0].name == "Felt Upright");

    const auto doc = s.dir.getChildFile ("Keys.agate");
    doc.replaceWithText (R"({"format": "agate", "version": 1, "meta": {"name": "Soft Keys"}, "groups": [{"zones": [{}, {}]}, {"zones": [{}]}]})");
    const auto g = readInfo (doc);
    CHECK (g.ok);
    CHECK (g.instrumentName == "Soft Keys");
    CHECK (g.groups == 2);
    CHECK (g.zones == 3);

    const auto notZip = s.dir.getChildFile ("broken.multisample");
    notZip.replaceWithText ("not a zip");
    CHECK_FALSE (readInfo (notZip).ok);
}

TEST_CASE ("Header reads survive damaged instrument files", "[browser][fuzz]")
{
    Scratch s;
    std::int64_t first = 0, end = 0;
    const auto sf2 = soundFontBytes (600, 2, first, end);
    const auto file = s.dir.getChildFile ("f.sf2");

    juce::Random random (17);
    int accepted = 0;
    for (int pos = 0; pos < (int) sf2.getSize(); ++pos)
    {
        juce::MemoryBlock copy (sf2);
        static_cast<char*> (copy.getData())[pos] ^= (char) (1 << random.nextInt (8));
        file.replaceWithData (copy.getData(), copy.getSize());
        accepted += readInfo (file).ok ? 1 : 0;

        file.replaceWithData (sf2.getData(), (size_t) pos);
        accepted += readInfo (file).ok ? 1 : 0;

        // A size lie: every 32-bit word set to near its maximum, one at a time.
        if (pos + 4 <= (int) sf2.getSize() && pos % 4 == 0)
        {
            juce::MemoryBlock lie (sf2);
            const std::uint32_t big = 0xfffffff0u;
            std::memcpy (static_cast<char*> (lie.getData()) + pos, &big, 4);
            file.replaceWithData (lie.getData(), lie.getSize());
            const auto info = readInfo (file);
            CHECK (info.bytesRead <= instrumentReadLimit);
        }
    }
    CHECK (accepted > 0);

    const auto pack = zipOf (s.dir.getChildFile ("p.agatepack"), { { "manifest.json", R"({"format": "agatepack", "instruments": ["A.agate"]})" } });
    juce::MemoryBlock zip;
    pack.loadFileAsData (zip);
    for (int pos = 0; pos < (int) zip.getSize(); ++pos)
    {
        juce::MemoryBlock copy (zip);
        static_cast<char*> (copy.getData())[pos] ^= 0x40;
        pack.replaceWithData (copy.getData(), copy.getSize());
        CHECK (readInfo (pack).bytesRead <= instrumentReadLimit);
        pack.replaceWithData (zip.getData(), (size_t) pos);
        CHECK (readInfo (pack).bytesRead <= instrumentReadLimit);
    }
}

TEST_CASE ("The info reader reads the visible rows first, each file once", "[browser]")
{
    Scratch s;
    std::vector<juce::File> files;
    for (int i = 0; i < 40; ++i)
    {
        files.push_back (s.dir.getChildFile ("f" + juce::String (i) + ".wav"));
        const auto b = wavBytes (100, {}, {});
        files.back().replaceWithData (b.getData(), b.getSize());
    }

    InfoReader reader;
    reader.enqueue (files);
    reader.prioritise ({ files[39], files[38] });

    std::vector<Info> got;
    const auto until = juce::Time::getMillisecondCounter() + 20000;
    while (juce::Time::getMillisecondCounter() < until && (got.size() < files.size() || ! reader.idle()))
    {
        for (auto& r : reader.takeResults())
            got.push_back (std::move (r));
        juce::Thread::sleep (1);
    }

    REQUIRE (got.size() == files.size());
    // The worker may have begun one file before the call; the visible rows come right after it.
    std::set<juce::File> firstThree { got[0].file, got[1].file, got[2].file };
    CHECK (firstThree.count (files[39]) == 1);
    CHECK (firstThree.count (files[38]) == 1);

    reader.enqueue (files);
    juce::Thread::sleep (50);
    while (! reader.idle())
        juce::Thread::sleep (1);
    CHECK (reader.reads() == (int) files.size());
    CHECK (reader.known (files[3]).has_value());
}

TEST_CASE ("Cache entries round-trip and anything damaged reads as a miss", "[browser][cache]")
{
    using namespace agate::analysis;

    const auto key = keyOf (0x1234abcd5678ef00ull);
    const auto entry = pitchResult (62);
    const auto bytes = encodeCacheEntry (key, entry);
    const auto back = decodeCacheEntry (key, bytes.getData(), bytes.getSize());
    REQUIRE (back.has_value());
    REQUIRE (back->pitch.has_value());
    CHECK (back->pitch->rootKey == 62);
    CHECK (juce::exactlyEqual (back->pitch->f0, entry.pitch->f0));
    CHECK (back->pitch->stableEnd == 50000);
    CHECK (back->frames == 96000);

    JobResult loud;
    loud.loudness.emplace();
    loud.loudness->integrated = -18.25;
    loud.loudness->blockPowers = { 0.1f, 0.2f, 0.3f };
    const auto lk = keyOf (7, JobKind::loudness);
    const auto lb = encodeCacheEntry (lk, loud);
    const auto lback = decodeCacheEntry (lk, lb.getData(), lb.getSize());
    REQUIRE (lback.has_value());
    CHECK (juce::exactlyEqual (lback->loudness->integrated, -18.25));
    CHECK (std::memcmp (lback->loudness->blockPowers.data(), loud.loudness->blockPowers.data(), 3 * sizeof (float)) == 0);

    JobResult rest;
    rest.onsets.emplace().peaks = { { 10, 0.5f }, { 900, 1.5f } };
    rest.loop.emplace().candidates = { { 100, 2000, 0.99f, 0.8f, 64 } };
    rest.crop.emplace() = { 5, 900, 48, 96, false };
    for (auto kind : { JobKind::onsets, JobKind::loop, JobKind::crop })
    {
        const auto k = keyOf (9, kind);
        const auto b = encodeCacheEntry (k, rest);
        const auto r = decodeCacheEntry (k, b.getData(), b.getSize());
        REQUIRE (r.has_value());
        if (kind == JobKind::onsets)
            CHECK (r->onsets->peaks.size() == 2);
        if (kind == JobKind::loop)
            CHECK (r->loop->candidates[0].crossfade == 64);
        if (kind == JobKind::crop)
            CHECK (r->crop->fadeOut == 96);
    }

    // Another key, another analysis version: a miss.
    CHECK_FALSE (decodeCacheEntry (keyOf (1), bytes.getData(), bytes.getSize()).has_value());
    auto newer = key;
    newer.version = (std::uint16_t) (analysisVersion + 1);
    CHECK_FALSE (decodeCacheEntry (newer, bytes.getData(), bytes.getSize()).has_value());

    // Every truncation and every flipped bit: never a crash, never a read past the entry.
    int accepted = 0;
    for (size_t n = 0; n < bytes.getSize(); ++n)
    {
        juce::HeapBlock<unsigned char> exact (n == 0 ? 1 : n);
        std::memcpy (exact.get(), bytes.getData(), n);
        CHECK_FALSE (decodeCacheEntry (key, exact.get(), n).has_value());
        for (int bit = 0; bit < 8; ++bit)
        {
            juce::MemoryBlock copy (bytes);
            static_cast<unsigned char*> (copy.getData())[n] ^= (unsigned char) (1 << bit);
            accepted += decodeCacheEntry (key, copy.getData(), copy.getSize()).has_value() ? 1 : 0;
        }
    }
    // Flips inside a float or a double's low bits decode as other values; the header's flips never do.
    CHECK (accepted < (int) bytes.getSize() * 8);
}

TEST_CASE ("The disk cache stores, finds, deletes what is damaged and stays within its size", "[browser][cache]")
{
    Scratch s;
    DiskCache disk (s.dir, 4000);

    const auto key = keyOf (0xfeedull);
    CHECK_FALSE (disk.find (key).has_value());
    disk.store (key, pitchResult (50));
    const auto file = disk.fileFor (key);
    CHECK (file.existsAsFile());
    CHECK (file.getParentDirectory().getFileName() == "00");
    CHECK (disk.find (key)->pitch->rootKey == 50);

    file.replaceWithText ("AGAC garbage");
    CHECK_FALSE (disk.find (key).has_value());
    CHECK_FALSE (file.existsAsFile());

    for (std::uint64_t i = 0; i < 60; ++i)
        disk.store (keyOf (0x1000 + i * 0x0100000000000000ull), pitchResult (60));
    disk.fileFor (keyOf (0x1000 + 59 * 0x0100000000000000ull)).setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::seconds (10));
    const auto left = disk.trim();
    CHECK (left <= 4000);
    CHECK (left > 0);

    // The most recently used stays.
    CHECK (disk.find (keyOf (0x1000 + 59 * 0x0100000000000000ull)).has_value());

    TieredCache tiered (std::make_shared<DiskCache> (s.dir.getChildFile ("t")));
    tiered.store (key, pitchResult (70));
    TieredCache fresh (std::make_shared<DiskCache> (s.dir.getChildFile ("t")));
    CHECK (fresh.find (key)->pitch->rootKey == 70);

    // Another analysis version, as another build would ask: its own entry, the first left alone.
    auto other = key;
    other.version = (std::uint16_t) (key.version + 1);
    CHECK (disk.fileFor (other) != disk.fileFor (key));
    disk.store (key, pitchResult (50));
    CHECK_FALSE (disk.find (other).has_value());
    CHECK (disk.find (key).has_value());
}
