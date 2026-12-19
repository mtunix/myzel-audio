// Gate 10 for Decent Sampler (src/formats/NOTES.md, Decent Sampler): the generated feature preset
// against expectations written by hand from the developer guide (the replacement oracle while
// ConvertWithMoss cannot run here), the vendor's example presets, the `.dslibrary` listing and its
// read-in-place samples, the load report, and the hostile inputs.

#include "formats/DecentSampler.h"
#include "formats/PackZip.h"

#include "common/testing/Allocations.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <iostream>

using namespace agate;
using namespace agate::formats;
using Catch::Approx;

namespace
{
    juce::File dataFile (const char* relative)
    {
        return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/decentsampler").getChildFile (relative);
    }

    DocumentRead features()
    {
        auto read = decentsampler::importPreset (dataFile ("features/Features.dspreset"));
        INFO (read.result.getErrorMessage());
        REQUIRE (read.result.wasOk());
        return read;
    }

    const engine::Group& groupNamed (const engine::Instrument& ins, const char* name)
    {
        for (const auto& g : ins.groups)
            if (g.name == name)
                return g;
        FAIL ("no group " << name);
        return ins.groups.front();
    }

    const engine::Zone& zoneOn (const engine::Group& g, int key)
    {
        for (const auto& z : g.zones)
            if (key >= z.keyLo && key <= z.keyHi)
                return z;
        FAIL ("no zone on key " << key << " in " << g.name);
        return g.zones.front();
    }

    const engine::SampleRef& sampleOf (const engine::Instrument& ins, const engine::Zone& z)
    {
        const auto* s = ins.findSample (z.sampleId);
        REQUIRE (s != nullptr);
        return *s;
    }

    bool reports (const LoadReport& r, const juce::String& code, const juce::String& what = {})
    {
        return r.find (code, what) != nullptr;
    }
} // namespace

TEST_CASE ("Decent Sampler globals, inheritance and units", "[dspreset]")
{
    const auto read = features();
    const auto& ins = read.instrument;

    CHECK (ins.meta.name == "Features");
    REQUIRE (ins.meta.importedFrom.has_value());
    CHECK (ins.meta.importedFrom->format == "dspreset");

    CHECK (ins.globals.ampAttack == Approx (10.0f));
    CHECK (ins.globals.ampDecay == Approx (500.0f));
    CHECK (ins.globals.ampSustain == Approx (80.0f));
    CHECK (ins.globals.ampRelease == Approx (300.0f));
    CHECK (ins.globals.glide == Approx (50.0f));
    CHECK (ins.globals.polyMode == engine::VoiceMode::legato);
    CHECK (ins.voice.env[0].attackCurve == Approx (1.0f));     // the guide's default −100
    CHECK (ins.voice.env[0].decayCurve == Approx (1.0f));
    CHECK (ins.voice.env[0].releaseCurve == Approx (1.0f));
    CHECK (ins.voice.velocityCurve.preset == engine::VelocityPreset::linear);
    CHECK (ins.voice.velocityCurve.points.empty());

    const auto& basics = groupNamed (ins, "Basics");
    CHECK (basics.levelDb == Approx (-6.0 + 20.0 * std::log10 (0.5)).margin (1e-4));
    CHECK (basics.pan == Approx (-0.1f));

    const auto& a = zoneOn (basics, 55);
    CHECK (a.rootKey == 57);
    CHECK (a.keyLo == 50);
    CHECK (a.keyHi == 60);
    CHECK (a.velLo == 1);           // loVel 0
    CHECK (a.velHi == 100);
    CHECK (a.levelDb == Approx (-3.0f));
    CHECK (a.pan == Approx (-0.5f));
    CHECK (a.start == 10);
    CHECK (a.end == 5000);          // inclusive 4999
    CHECK (a.fineTune == Approx (25.0f));   // groupTuning 0.25
    CHECK (a.offsets.isZero());

    const auto& b = zoneOn (basics, 62);
    CHECK (b.rootKey == 54);        // 2.5 + 0.25 semitones: the root moves by 3
    CHECK (b.fineTune == Approx (-25.0f));
    CHECK (b.levelDb == Approx (20.0 * std::log10 (0.25)).margin (1e-4));
    CHECK (b.offsets.envTime[0][1] == Approx (0.19f));
    CHECK (b.offsets.envSustain[0] == Approx (-0.3f));

    const auto& c = zoneOn (basics, 66);
    CHECK (c.pitchTracking == Approx (0.0f));
    CHECK (c.fineTune == Approx (0.0f));   // tuning scales with a key track of 0
    CHECK (c.offsets.envTime[0][1] == Approx (0.39f));   // ampEnvAttack wins over attack

    const auto& d = zoneOn (basics, 71);
    CHECK (d.fineTune == Approx (75.0f));  // tuningIgnoresKeyTrack
}

TEST_CASE ("Decent Sampler loops and one-shots", "[dspreset]")
{
    const auto read = features();
    const auto& loops = groupNamed (read.instrument, "Loops");

    const auto& a = zoneOn (loops, 40);
    CHECK (a.loop.mode == engine::LoopMode::forward);
    CHECK (a.loop.start == 1000);
    CHECK (a.loop.end == 4000);
    CHECK (a.loop.crossfade == 100);
    CHECK (a.loop.crossfadeShape == engine::LoopCrossfadeShape::equalGain);
    CHECK_FALSE (a.loop.playToEndOnRelease);
    CHECK_FALSE (a.oneShot);

    const auto& b = zoneOn (loops, 42);
    CHECK (b.loop.crossfade == 50);
    CHECK (b.loop.crossfadeShape == engine::LoopCrossfadeShape::equalPower);
    CHECK (b.loop.playToEndOnRelease);

    const auto& c = zoneOn (loops, 43);   // the file's smpl loop, end inclusive in the file
    CHECK (c.loop.mode == engine::LoopMode::forward);
    CHECK (c.loop.start == 2205);
    CHECK (c.loop.end == 4410);

    CHECK (zoneOn (loops, 44).loop.mode == engine::LoopMode::off);
    CHECK (zoneOn (loops, 45).oneShot);
}

TEST_CASE ("Decent Sampler rules, round robin and silencing", "[dspreset]")
{
    const auto read = features();
    const auto& ins = read.instrument;

    const auto& rules = groupNamed (ins, "Rules");
    CHECK (rules.rules.trigger == engine::Trigger::release);
    CHECK (rules.rules.releaseDecay == Approx (3.0f));
    REQUIRE (rules.rules.cc.size() == 1);
    CHECK (rules.rules.cc[0] == engine::CcRule { 64, 64, 127 });
    CHECK (zoneOn (rules, 30).output == 2);

    const auto& rules2 = groupNamed (ins, "Rules · 2");
    CHECK (rules2.rules.trigger == engine::Trigger::first);
    CHECK (rules2.rules.releaseDecay == Approx (-20.0 * std::log10 (0.5)).margin (1e-4));
    CHECK (reports (read.report, "partitioned"));

    const auto& rr1 = groupNamed (ins, "RR 1");
    const auto& rr2 = groupNamed (ins, "RR 2");
    REQUIRE (rr1.rules.roundRobin.has_value());
    REQUIRE (rr2.rules.roundRobin.has_value());
    CHECK (rr1.rules.roundRobin->chain == rr2.rules.roundRobin->chain);
    CHECK (rr1.rules.roundRobin->position == 1);
    CHECK (rr2.rules.roundRobin->position == 2);
    CHECK (rr1.rules.roundRobin->length == 2);
    CHECK (rr1.rules.roundRobin->mode == engine::RoundRobinMode::cycle);

    // "hat" silences: RR 1 carries it (class 1, silenced by itself, into its release); RR 2 is silenced by it over 50 ms.
    CHECK (rr1.choke.chokeClass == 1);
    CHECK (rr1.choke.isChokedBy (1));
    CHECK (rr1.choke.fadeIsRelease);
    CHECK (rr2.choke.chokeClass == 0);
    CHECK (rr2.choke.isChokedBy (1));
    CHECK_FALSE (rr2.choke.fadeIsRelease);
    CHECK (rr2.choke.fade == Approx (0.05f));

    const auto& zoneRr = groupNamed (ins, "Zone RR");
    CHECK_FALSE (zoneRr.rules.roundRobin.has_value());
    REQUIRE (zoneRr.zones.size() == 3);
    for (int i = 0; i < 3; ++i)
    {
        CHECK (zoneRr.zones[(size_t) i].rrPosition == i + 1);
        CHECK (zoneRr.zones[(size_t) i].rrLength == 3);
    }
    CHECK (reports (read.report, "ampVelTrack"));   // 0.5 here, 1 elsewhere: the instrument keeps 1

    const auto& random = groupNamed (ins, "True random");
    REQUIRE (random.zones.size() == 2);
    CHECK (random.zones[0].randomLo == Approx (0.0f));
    CHECK (random.zones[0].randomHi == Approx (0.25f));
    CHECK (random.zones[1].randomLo == Approx (0.5f));
    CHECK (random.zones[1].randomHi == Approx (0.75f));

    CHECK (groupNamed (ins, "Muted").mute);
    CHECK (groupNamed (ins, "Background").mute);

    const auto& stretch = groupNamed (ins, "Stretch");
    const auto& s = zoneOn (stretch, 90);
    REQUIRE (s.flex.has_value());
    CHECK (s.flex->enabled);
    CHECK (s.flex->mode == engine::FlexMode::followTempo);
    CHECK (s.flex->tempoSource == engine::TempoSource::loopLength);
    CHECK (s.flex->beats == Approx (8.0));
}

TEST_CASE ("Decent Sampler load report", "[dspreset][report]")
{
    const auto read = features();
    const auto& r = read.report;

    CHECK (r.format == "dspreset");
    CHECK (r.groups == (int) read.instrument.groups.size());

    CHECK (reports (r, "unknownAttribute", "DecentSampler@madeUpRoot"));
    for (const auto* element : { "ui", "effects", "modulators", "midi", "oscillator" })
    {
        INFO (element);
        CHECK (reports (r, "unsupportedElement", element));
    }
    CHECK (reports (r, "unknownElement", "DecentSampler/unknownThing"));
    CHECK (reports (r, "unsupported", "trigger=continuous"));
    CHECK (reports (r, "unsupported", "previousNotes"));
    CHECK (reports (r, "unsupported", "delay"));
    CHECK (reports (r, "sliceStretch", "sampleMode"));
    CHECK (reports (r, "ignored", "playbackMode"));
    CHECK (reports (r, "envelopeCurve"));
    CHECK (reports (r, "missingFile", "sample@path"));
    CHECK (reports (r, "missingAttribute", "sample@path"));

    // Nothing at minVersion, nor at the attributes the importer maps.
    for (const auto& item : r.items)
    {
        INFO (item.code << " " << item.what);
        CHECK_FALSE (item.what.contains ("minVersion"));
        CHECK (item.count >= 1);
    }
}

TEST_CASE ("Decent Sampler example presets import with their report", "[dspreset][examples]")
{
    const auto folder = dataFile ("examples");
    const auto files = folder.findChildFiles (juce::File::findFiles, true, "*.dspreset");
    REQUIRE (files.size() == 17);

    for (const auto& f : files)
    {
        INFO (f.getFileName());
        const auto read = decentsampler::importPreset (f);
        REQUIRE (read.result.wasOk());
        CHECK_FALSE (read.instrument.groups.empty());
        CHECK (reports (read.report, "missingFile"));   // the texts only are committed
        if (f.loadFileAsString().contains ("<ui"))
            CHECK (reports (read.report, "unsupportedElement", "ui"));
    }

    const auto boiler = decentsampler::importPreset (folder.getChildFile ("example-001-boilerplate/Simple Preset Library.dspreset"));
    const auto& ins = boiler.instrument;
    REQUIRE (ins.groups.size() == 1);
    CHECK (ins.groups[0].name == "Triangle");
    CHECK (ins.groups[0].zones.size() == 15);
    CHECK (ins.globals.ampSustain == Approx (0.0f));
    CHECK (ins.globals.ampRelease == Approx (1750.873f));
    CHECK (ins.voice.velocityCurve.points.size() == 2);
    CHECK (ins.voice.velocityCurve.points[0].second == Approx (1.0 - 0.3 + 0.3 / 127.0));
    const auto& z = ins.groups[0].zones[0];
    CHECK (z.rootKey == 54);
    CHECK (z.velLo == 1);
    CHECK (z.levelDb == Approx (-8.3273f));
    CHECK (z.end == 156614);
    CHECK (z.loop.start == 23520);
    CHECK (z.loop.end == 87451);
    CHECK (z.loop.crossfade == 10);
    CHECK (sampleOf (ins, z).path == "Samples/PolyBrute Triangle Wave-F#2-V127-QC3R.wav");
}

TEST_CASE ("Decent Sampler libraries list and read their samples in place", "[dslibrary]")
{
    const auto file = dataFile ("features.dslibrary");
    const auto library = decentsampler::readLibrary (file);
    REQUIRE (library.result.wasOk());
    CHECK (library.name == "Agate Feature Library");
    REQUIRE (library.presets.size() == 2);
    CHECK (library.presets[0].entry == "Agate Feature Library/Presets/Tones.dspreset");
    CHECK (library.presets[0].name == "Tones");
    CHECK (library.presets[1].name == "Root");

    const auto read = decentsampler::importLibraryPreset (file, library.presets[0].entry);
    REQUIRE (read.result.wasOk());
    CHECK (read.report.format == "dslibrary");
    const auto& g = read.instrument.groups.at (0);
    REQUIRE (g.zones.size() == 2);   // the path out of the archive is left out
    CHECK (reports (read.report, "unsafePath"));

    const auto& deflated = sampleOf (read.instrument, g.zones[0]);
    CHECK (deflated.container.type == engine::SampleContainer::Type::zip);
    CHECK (deflated.container.entry == "Agate Feature Library/Samples/tone220.wav");
    CHECK (deflated.path == "features.dslibrary");
    const auto& stored = sampleOf (read.instrument, g.zones[1]);
    CHECK (stored.container.entry == "Agate Feature Library/Samples/stored440.wav");

    // Both play through the zip layer: the stored one in place, the deflated one extracted once.
    const auto scratch = juce::File::createTempFile ("agate-ds-cache");
    scratch.createDirectory();
    zip::setCacheRoot (scratch);
    for (const auto* entry : { "Agate Feature Library/Samples/tone220.wav", "Agate Feature Library/Samples/stored440.wav" })
    {
        INFO (entry);
        auto stream = zip::openArchiveEntry (file, entry);
        REQUIRE (stream != nullptr);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));
        REQUIRE (reader != nullptr);
        CHECK (reader->lengthInSamples == 5513);
    }
    zip::setCacheRoot ({});
    scratch.deleteRecursively();

    for (const auto* hostile : { "hostile-dotdot.dslibrary", "hostile-absolute.dslibrary" })
    {
        INFO (hostile);
        CHECK (decentsampler::readLibrary (dataFile (hostile)).result.failed());
        CHECK (decentsampler::importLibraryPreset (dataFile (hostile), "Lib/Good.dspreset").result.failed());
    }
}

TEST_CASE ("Decent Sampler hostile inputs: truncated, bit-flipped and size-lied copies", "[dspreset][dslibrary][fuzz]")
{
    juce::Random random (0x44535052);
    long long worstPresetBytes = 0, worstLibraryBytes = 0;

    juce::MemoryBlock preset;
    REQUIRE (dataFile ("features/Features.dspreset").loadFileAsData (preset));
    const auto presetFile = dataFile ("features/Features.dspreset");

    auto tryPreset = [&] (const juce::MemoryBlock& bytes)
    {
        const auto text = juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()), (int) bytes.getSize());
        myzel::testing::CountAllocations count;
        const auto read = decentsampler::importPresetText (text, presetFile);
        count.stop();
        worstPresetBytes = std::max (worstPresetBytes, count.bytes());
        if (read.result.wasOk())
            for (const auto& g : read.instrument.groups)
                for (const auto& z : g.zones)
                {
                    CHECK (z.keyLo <= z.keyHi);
                    CHECK (z.velLo >= 1);
                }
    };

    tryPreset (preset);
    const auto cleanPresetBytes = worstPresetBytes;
    {
        // The same text where its samples are absent: the parse and mapping without the samples' fingerprints.
        const auto text = juce::String::fromUTF8 (static_cast<const char*> (preset.getData()), (int) preset.getSize());
        myzel::testing::CountAllocations count;
        const auto read = decentsampler::importPresetText (text, juce::File ("/nonexistent/Features.dspreset"));
        count.stop();
        myzel::testing::CountAllocations empty;
        const auto none = decentsampler::importPresetText ("<DecentSampler><groups/></DecentSampler>", juce::File ("/nonexistent/Empty.dspreset"));
        empty.stop();
        std::cout << "Decent Sampler preset without its samples: " << count.bytes() << " bytes ("
                  << (double) count.bytes() / (double) preset.getSize() << "x); an empty preset: " << empty.bytes() << " bytes\n";
        juce::ignoreUnused (read, none);
    }
    for (size_t cut = 0; cut < preset.getSize(); ++cut)
        tryPreset (juce::MemoryBlock (preset.getData(), cut));
    for (int i = 0; i < 10000; ++i)
    {
        auto copy = preset;
        const auto at = (size_t) random.nextInt ((int) copy.getSize());
        static_cast<char*> (copy.getData())[at] ^= (char) (1 << random.nextInt (8));
        tryPreset (copy);
    }

    juce::MemoryBlock library;
    REQUIRE (dataFile ("features.dslibrary").loadFileAsData (library));
    const auto libraryFile = dataFile ("features.dslibrary");

    auto tryLibrary = [&] (const juce::MemoryBlock& bytes)
    {
        juce::MemoryInputStream stream (bytes, false);
        myzel::testing::CountAllocations count;
        const auto listing = decentsampler::readLibrary (stream, libraryFile);
        juce::MemoryInputStream again (bytes, false);
        const auto read = decentsampler::importLibraryPreset (again, libraryFile, "Agate Feature Library/Presets/Tones.dspreset");
        count.stop();
        worstLibraryBytes = std::max (worstLibraryBytes, count.bytes());
        juce::ignoreUnused (listing, read);
    };

    tryLibrary (library);
    const auto cleanLibraryBytes = worstLibraryBytes;
    for (size_t cut = 0; cut < library.getSize(); cut += 3)
        tryLibrary (juce::MemoryBlock (library.getData(), cut));
    for (int i = 0; i < 10000; ++i)
    {
        auto copy = library;
        const auto at = (size_t) random.nextInt ((int) copy.getSize());
        static_cast<char*> (copy.getData())[at] ^= (char) (1 << random.nextInt (8));
        tryLibrary (copy);
    }
    // Size lies: every 32-bit field near a zip record signature set to 0xFFFFFFF0.
    for (size_t at = 0; at + 4 <= library.getSize(); ++at)
    {
        const auto* p = static_cast<const unsigned char*> (library.getData()) + at;
        if (! (p[0] == 'P' && p[1] == 'K'))
            continue;
        for (size_t field = 4; field < 46 && at + field + 4 <= library.getSize(); field += 2)
        {
            auto copy = library;
            auto* q = static_cast<unsigned char*> (copy.getData()) + at + field;
            q[0] = 0xf0;
            q[1] = q[2] = q[3] = 0xff;
            tryLibrary (copy);
        }
    }

    // Gate 10's bound read as: no damaged copy allocates more than 4 × what the intact file does
    // (NOTES.md, Decent Sampler, Robustness); the totals against the input size are reported.
    CHECK (worstPresetBytes <= 4 * cleanPresetBytes);
    CHECK (worstLibraryBytes <= 4 * cleanLibraryBytes);
    std::cout << "Decent Sampler fuzz: intact " << cleanPresetBytes << " and " << cleanLibraryBytes << " bytes; worst allocation " << worstPresetBytes << " bytes for a " << preset.getSize() << "-byte preset ("
              << (double) worstPresetBytes / (double) preset.getSize() << "x), " << worstLibraryBytes << " bytes for a " << library.getSize()
              << "-byte library (" << (double) worstLibraryBytes / (double) library.getSize() << "x)\n";
}

TEST_CASE ("Decent Sampler: a start offset without a loop reports nothing the file never said", "[dspreset][report]")
{
    const auto text = R"(<DecentSampler><groups><group>
        <sample path="Samples/tone220.wav" rootNote="57" loNote="50" hiNote="60" start="500" end="4000"/>
        <sample path="Samples/tone440.wav" rootNote="69" loNote="61" hiNote="80" start="700"/>
    </group></groups></DecentSampler>)";
    const auto read = decentsampler::importPresetText (text, dataFile ("features/Offsets.dspreset"));
    REQUIRE (read.result.wasOk());
    for (const auto& item : read.report.items)
    {
        INFO (item.code << " " << item.what << " " << item.message);
        CHECK (item.code != "clamped");
    }
    for (const auto& z : read.instrument.groups.front().zones)
    {
        CHECK (z.anchor == z.start);
        CHECK (z.loop.start == z.start);
    }
}
