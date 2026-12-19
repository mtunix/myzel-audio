// Gate 11, the session state (src/formats/NOTES.md, Host session state; Gates): with *Embed samples in
// the session* on, a fresh instance on a machine without the originals plays every sample from the
// state, each file's full XXH64 equal to the original's, the blob within 1 % + 4 kB of the samples;
// with it off the blob holds no audio. A truncated or corrupted blob leaves the current instrument
// untouched and reports; a document from a newer schema follows *Compatibility*.

#include "support/InstrumentRig.h"

#include "formats/Fingerprint.h"
#include "formats/Multisample.h"
#include "formats/PackZip.h"
#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>

#include <iostream>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr double hostRate = 48000.0;

    std::uint64_t fullXxh64 (const juce::File& file)
    {
        juce::MemoryBlock bytes;
        REQUIRE (file.loadFileAsData (bytes));
        return formats::xxh64 (bytes.getData(), bytes.getSize());
    }

    juce::AudioBuffer<float> toneOf (int channels, int frames, unsigned seed)
    {
        auto audio = noise (channels, frames, seed);
        audio.applyGain (0.25f);
        return audio;
    }

    /** Three samples of different sizes, each on its own key, fingerprints in the document; embedding as asked. */
    engine::Instrument threeSamples (const juce::Array<juce::File>& files, bool embed)
    {
        juce::Random rng (3);
        auto instrument = engine::newInstrument (rng);
        instrument.embedSamplesInSession = embed;
        for (int i = 0; i < files.size(); ++i)
        {
            const auto id = "s0000000" + juce::String (i + 1);
            auto ref = sampleRef (id, files[i]);
            ref.fingerprint = *formats::fingerprintOf (files[i]);
            instrument.samples.push_back (ref);
            auto z = zoneOf ("z0000000" + juce::String (i + 1), id, 60 + i);
            z.keyLo = z.keyHi = 60 + i;
            instrument.groups[0].zones.push_back (z);
        }
        engine::assignHandles (instrument);
        return instrument;
    }

    /** A fresh instance from `state`, so no earlier note still sounds. */
    bool playsKey (const juce::MemoryBlock& state, int key, const juce::AudioBuffer<float>& expected)
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        restore (p, state);
        if (! waitUntilSettled (p))
            return false;

        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 127), 0);
        const auto out = render (p, midi, 2000, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 2000; ++i)
                if (! juce::exactlyEqual (out.getSample (c, i), expected.getSample (std::min (c, expected.getNumChannels() - 1), i)))
                    return false;
        return true;
    }

    struct Session
    {
        TempFolder temp;
        juce::Array<juce::File> files;
        std::vector<juce::AudioBuffer<float>> audio;
        std::vector<std::uint64_t> hashes;
        std::int64_t sampleBytes = 0;

        Session()
        {
            formats::zip::setCacheRoot (temp.dir.getChildFile ("cache"));
            const int frames[] { 90000, 150000, 60000 };
            const int bits[] { 24, 16, 24 };
            for (int i = 0; i < 3; ++i)
            {
                const auto f = temp.dir.getChildFile ("library").getChildFile ("take " + juce::String (i + 1) + ".wav");
                f.getParentDirectory().createDirectory();
                audio.push_back (toneOf (2, frames[i], 40u + (unsigned) i));
                REQUIRE (writeWav (f, audio.back(), hostRate, bits[i]));
                files.add (f);
                hashes.push_back (fullXxh64 (f));
                sampleBytes += f.getSize();
                audio.back() = readAudio (f);
            }
        }

        ~Session() { formats::zip::setCacheRoot ({}); }
    };
} // namespace

TEST_CASE ("Gate 11 embedding: a fresh instance without the originals plays every sample from the state", "[gate11][state][embedding]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    juce::MemoryBlock saved;
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (threeSamples (session.files, true), {});
        REQUIRE (waitUntilSettled (p));
        saved = stateOf (p);
        CHECK (p.embeddedSampleBytes() == session.sampleBytes);

        // A second save reuses the held bytes and writes the same blob.
        CHECK (bool (stateOf (p) == saved));
    }

    REQUIRE (formats::session::isEmbeddedState (saved.getData(), saved.getSize()));
    const auto blob = (double) saved.getSize();
    std::cout << "embedded state: " << saved.getSize() << " bytes, samples " << session.sampleBytes << " bytes\n";
    CHECK (blob >= (double) session.sampleBytes);
    CHECK (blob <= (double) session.sampleBytes * 1.01 + 4096.0);

    // The originals go away: the samples can only come from the state.
    const auto moved = session.temp.dir.getChildFile ("moved away");
    REQUIRE (session.temp.dir.getChildFile ("library").moveFileTo (moved));

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    restore (q, saved);
    CHECK (q.lastStateReport().result.wasOk());
    CHECK (q.lastStateReport().items.empty());
    REQUIRE (waitUntilSettled (q));

    const auto locations = q.getInstrumentHost().sampleLocations();
    REQUIRE (locations.size() == 3);
    for (size_t i = 0; i < 3; ++i)
    {
        INFO ("sample " << i);
        CHECK (locations[i].status == formats::SampleStatus::found);
        CHECK (locations[i].file.isAChildOf (formats::session::embeddedFolder()));
        CHECK (fullXxh64 (locations[i].file) == session.hashes[i]);
        CHECK (playsKey (saved, 60 + (int) i, session.audio[i]));
    }

    // The document's references are those of the originals, so turning embedding off later still finds them.
    const auto data = q.getInstrumentData();
    for (int i = 0; i < 3; ++i)
        CHECK (data.samples[(size_t) i].absolutePath == session.files[i].getFullPathName());

    // Loaded again, the cache is reused, and the state saves the same bytes.
    const auto again = stateOf (q);
    CHECK (bool (again == saved));
}

TEST_CASE ("Gate 11 embedding: with it off the blob holds no audio", "[gate11][state][embedding]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    p.setInstrumentData (threeSamples (session.files, false), {});
    REQUIRE (waitUntilSettled (p));
    const auto saved = stateOf (p);
    const auto document = p.getInstrument()[formats::session::documentProperty].toString();

    CHECK (! formats::session::isEmbeddedState (saved.getData(), saved.getSize()));
    std::cout << "state without embedding: " << saved.getSize() << " bytes, document " << document.getNumBytesAsUTF8() << " bytes\n";
    CHECK ((std::int64_t) saved.getSize() <= (std::int64_t) document.getNumBytesAsUTF8() + 8192);
    CHECK (p.embeddedSampleBytes() == 0);
}

TEST_CASE ("Gate 11 robustness: a truncated or corrupted state leaves the current instrument untouched and reports", "[gate11][state][robustness]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    juce::MemoryBlock embedded, plain;
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (threeSamples (session.files, true), {});
        REQUIRE (waitUntilSettled (p));
        embedded = stateOf (p);
        p.setInstrumentData (threeSamples (session.files, false), {});
        REQUIRE (waitUntilSettled (p));
        plain = stateOf (p);
    }

    // The instance under test plays another instrument: one sample on key 72.
    const auto other = session.temp.dir.getChildFile ("other.wav");
    REQUIRE (writeWav (other, toneOf (2, 20000, 99u), hostRate, 24));
    juce::Random rng (11);
    auto current = engine::newInstrument (rng);
    current.samples.push_back (sampleRef ("s000000aa", other));
    current.groups[0].zones.push_back (zoneOf ("z000000aa", "s000000aa", 72));
    engine::assignHandles (current);

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    q.setInstrumentData (current, {});
    REQUIRE (waitUntilSettled (q));
    const auto before = stateOf (q);
    const auto data = q.getInstrumentData();

    auto untouched = [&] (const juce::MemoryBlock& damaged)
    {
        restore (q, damaged);
        const auto report = q.lastStateReport();
        REQUIRE (waitUntilSettled (q));
        const auto stateSame = stateOf (q) == before;
        const auto dataSame = q.getInstrumentData() == data;
        UNSCOPED_INFO ("result " << (report.result.failed() ? report.result.getErrorMessage() : juce::String ("ok")) << ", state same " << (int) stateSame
                                 << ", data same " << (int) dataSame);
        return report.result.failed() && stateSame && dataSame;
    };

    // Truncations: inside the session's XML, inside a sample, just before the end record, one byte short.
    const auto size = embedded.getSize();
    int truncations = 0;
    for (const auto cut : { (size_t) 0, (size_t) 3, (size_t) 40, size / 8, size / 2, size - 23, size - 1 })
    {
        INFO ("cut at " << cut << " of " << size);
        CHECK (untouched (juce::MemoryBlock (embedded.getData(), cut)));
        ++truncations;
    }

    // Corruptions of the structure: the end record, the central directory, session.xml's bytes and the manifest's.
    auto flipped = [&] (size_t at)
    {
        auto copy = embedded;
        static_cast<char*> (copy.getData())[at] ^= 0x10;
        return copy;
    };

    formats::zip::Directory directory;
    {
        juce::MemoryInputStream in (embedded, false);
        directory = formats::zip::readDirectory (in);
        REQUIRE (directory.result.wasOk());
    }
    const auto* xml = directory.find (formats::session::stateXmlEntry);
    const auto* manifest = directory.find (formats::session::stateManifestEntry);
    REQUIRE (xml != nullptr);
    REQUIRE (manifest != nullptr);
    CHECK (directory.entries[0].name == formats::session::stateXmlEntry);

    for (const auto at : { size - 22 + 10, size - 30, (size_t) xml->dataOffset + 10, (size_t) xml->dataOffset + (size_t) xml->size - 1,
                           (size_t) manifest->dataOffset + 2 })
    {
        INFO ("flip at " << at);
        CHECK (untouched (flipped (at)));
    }

    // The plain form, truncated.
    for (const auto cut : { (size_t) 5, plain.getSize() / 2, plain.getSize() - 200, plain.getSize() - 10 })
    {
        INFO ("plain cut at " << cut);
        CHECK (untouched (juce::MemoryBlock (plain.getData(), cut)));
    }

    // A damaged sample entry: the instrument loads, that sample is not restored and is reported, the others play.
    const auto moved = session.temp.dir.getChildFile ("moved away");
    REQUIRE (session.temp.dir.getChildFile ("library").moveFileTo (moved));
    formats::session::embeddedFolder().deleteRecursively();

    const formats::zip::Entry* sample = nullptr;
    for (const auto& e : directory.entries)
        if (e.name.startsWith ("samples/") && e.name.contains ("take 2"))
            sample = &e;
    REQUIRE (sample != nullptr);

    restore (q, flipped ((size_t) sample->dataOffset + 5000));
    const auto report = q.lastStateReport();
    CHECK (report.result.wasOk());
    REQUIRE (report.items.size() == 1);
    CHECK (report.items[0].code == "notRestored");
    REQUIRE (waitUntilSettled (q));
    const auto locations = q.getInstrumentHost().sampleLocations();
    REQUIRE (locations.size() == 3);
    CHECK (locations[0].status == formats::SampleStatus::found);
    CHECK (locations[1].status != formats::SampleStatus::found);
    CHECK (locations[2].status == formats::SampleStatus::found);
    CHECK (q.getInstrumentData().groups[0].zones.size() == 3);
}

TEST_CASE ("Gate 11 robustness: a session from a newer schema follows Compatibility", "[gate11][state][robustness]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    juce::MemoryBlock saved;
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (threeSamples (session.files, true), {});
        REQUIRE (waitUntilSettled (p));
        saved = stateOf (p);
    }

    auto withDocument = [&] (const juce::String& from, const juce::String& to)
    {
        // Rewrite session.xml's document and wrap it again, as a newer Agate would have written it.
        juce::MemoryInputStream in (saved, false);
        const auto directory = formats::zip::readDirectory (in);
        juce::MemoryBlock xml;
        REQUIRE (formats::zip::readEntry (in, *directory.find (formats::session::stateXmlEntry), xml, 1 << 26).wasOk());
        auto tree = treeOf (xml);
        auto child = tree.getChildWithName (stateKeys::instrument);
        const auto text = child[formats::session::documentProperty].toString();
        REQUIRE (text.contains (from));
        child.setProperty (formats::session::documentProperty, text.replace (from, to), nullptr);
        juce::MemoryBlock rewritten;
        juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), rewritten);

        std::vector<juce::MemoryBlock> keep;
        std::vector<formats::zip::Source> sources;
        sources.push_back (formats::zip::Source::ofData (formats::session::stateXmlEntry, rewritten.getData(), (std::int64_t) rewritten.getSize()));
        for (const auto& e : directory.entries)
            if (e.name != formats::session::stateXmlEntry)
            {
                keep.emplace_back();
                REQUIRE (formats::zip::readEntry (in, e, keep.back(), 1 << 26).wasOk());
            }
        size_t k = 0;
        for (const auto& e : directory.entries)
            if (e.name != formats::session::stateXmlEntry)
            {
                sources.push_back (formats::zip::Source::ofData (e.name, keep[k].getData(), (std::int64_t) keep[k].getSize()));
                ++k;
            }
        juce::MemoryBlock out;
        juce::MemoryOutputStream stream (out, false);
        REQUIRE (formats::zip::write (stream, sources).wasOk());
        stream.flush();
        return out;
    };

    // Newer, but an older reader plays it correctly: it loads, noted, and keeps its version when saved.
    {
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        restore (q, withDocument ("\"version\": 1,", "\"version\": 2,"));
        REQUIRE (waitUntilSettled (q));
        CHECK (q.getInstrumentData().samples.size() == 3);
        CHECK (q.getInstrumentHost().loadReport().find ("newerVersion") != nullptr);
        CHECK (q.getInstrument()[formats::session::documentProperty].toString().contains ("\"version\": 2,"));
    }

    // Needs a newer reader: refused, the current instrument stays, the document's text is kept for a newer Agate.
    {
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        restore (q, withDocument ("\"minReaderVersion\": 1,", "\"minReaderVersion\": 2,"));
        REQUIRE (waitUntilSettled (q));
        CHECK (q.getInstrumentData().samples.empty());
        CHECK (q.getInstrument()[formats::session::documentProperty].toString().contains ("\"minReaderVersion\": 2,"));
    }
}

TEST_CASE ("Multisample: Toy Xylophone plays through the processor from inside its archive", "[multisample][integration]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto archive = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/multisample/Toy Xylophone.multisample");
    const auto read = formats::multisample::importFile (archive);
    REQUIRE (read.result.wasOk());

    AgateProcessor p;
    p.prepareToPlay (44100.0, 256);
    p.setInstrumentData (read.instrument, {});
    REQUIRE (waitUntilSettled (p));
    for (const auto& l : p.getInstrumentHost().sampleLocations())
        CHECK (l.status == formats::SampleStatus::found);

    // Key 72 is C3's root: the entry's own samples come out, scaled alike on both sides by the centre pan.
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 127), 0);
    const auto out = render (p, midi, 4096, 256);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (formats::zip::openArchiveEntry (archive, "Toy Xylo C3.wav")));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> source ((int) reader->numChannels, 4096);
    REQUIRE (reader->read (&source, 0, 4096, 0, true, true));

    double energy = 0.0, error = 0.0;
    int peak = 0;
    for (int i = 0; i < 4096; ++i)
        if (std::abs (source.getSample (0, i)) > std::abs (source.getSample (0, peak)))
            peak = i;
    REQUIRE (std::abs (source.getSample (0, peak)) > 0.01f);
    const auto gain = out.getSample (0, peak) / source.getSample (0, peak);
    for (int i = 0; i < 4096; ++i)
    {
        energy += (double) source.getSample (0, i) * source.getSample (0, i);
        const auto d = (double) out.getSample (0, i) - gain * source.getSample (0, i);
        error += d * d;
        CHECK (juce::exactlyEqual (out.getSample (0, i), out.getSample (1, i)));
    }
    std::cout << "Toy Xylophone C3 through the processor: gain " << gain << ", residual " << juce::Decibels::gainToDecibels (std::sqrt (error / energy), -200.0) << " dB\n";
    CHECK (gain > 0.5f);
    CHECK (error <= energy * 1.0e-10);
}

TEST_CASE ("Gate 11 embedding: the flag is read however the document is spaced", "[gate11][state][embedding]")
{
    using formats::session::wantsEmbedding;
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    p.setInstrumentData (threeSamples (session.files, true), {});
    REQUIRE (waitUntilSettled (p));
    const auto pretty = p.getInstrument()[formats::session::documentProperty].toString();
    REQUIRE (wantsEmbedding (pretty));

    // The same document with every space outside strings removed, as a minifier or another writer leaves it.
    juce::String compact;
    bool inString = false, escaped = false;
    for (auto c : pretty)
    {
        if (inString)
        {
            inString = escaped || c != '"';
            escaped = ! escaped && c == '\\';
        }
        else if (c == '"')
            inString = true;
        else if (juce::CharacterFunctions::isWhitespace (c))
            continue;
        compact << juce::String::charToString (c);
    }
    REQUIRE (compact.contains ("\"embedSamplesInSession\":true"));
    CHECK (wantsEmbedding (compact));
    CHECK (wantsEmbedding (compact.replace ("\"embedSamplesInSession\":true", "\"embedSamplesInSession\" :\n\ttrue")));
    CHECK_FALSE (wantsEmbedding (compact.replace ("\"embedSamplesInSession\":true", "\"embedSamplesInSession\":false")));
    CHECK_FALSE (wantsEmbedding (compact.replace ("\"embedSamplesInSession\":true", "\"embedSamplesInSession\":false")
                                     .replace ("\"name\":\"", "\"name\":\"embedSamplesInSession\\\":true ")));
}

TEST_CASE ("Gate 11 embedding: a save that leaves a sample out says which", "[gate11][state][embedding]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Session session;

    auto instrument = threeSamples (session.files, true);
    const auto gone = session.temp.dir.getChildFile ("library/gone.wav");
    auto ref = sampleRef ("s00000009", gone);
    ref.fingerprint = instrument.samples[0].fingerprint;
    instrument.samples.push_back (ref);
    auto z = zoneOf ("z00000009", "s00000009", 70);
    z.keyLo = z.keyHi = 70;
    instrument.groups[0].zones.push_back (z);
    engine::assignHandles (instrument);

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));
    CHECK (p.lastSaveReport().items.empty());

    const auto saved = stateOf (p);
    CHECK (formats::session::isEmbeddedState (saved.getData(), saved.getSize()));
    const auto report = p.lastSaveReport();
    CHECK (report.result.wasOk());
    REQUIRE (report.items.size() == 1);
    CHECK (report.items[0].code == "notEmbedded");
    CHECK (report.items[0].where.contains ("s00000009"));
    CHECK (p.embeddedSampleBytes() == session.sampleBytes);
}
