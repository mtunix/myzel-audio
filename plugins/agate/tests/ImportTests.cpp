// The one way in (src/formats/NOTES.md, Import, The entry point): every format through the processor's
// load, the presets, the browser and drops; packs and relink in the load path, missing samples silent
// and marked; SFZ's starting CCs applied at the load.

#include "support/InstrumentRig.h"

#include "common/plugin/SettingsFile.h"
#include "formats/BrowserInfo.h"
#include "formats/Fingerprint.h"
#include "formats/Import.h"
#include "formats/Pack.h"
#include "formats/PackZip.h"
#include "formats/Relink.h"
#include "formats/SoundFont.h"
#include "plugin/Browser.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/Presets.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
using namespace agate::testing;
using formats::InstrumentFormat;
using myzel::plugin::PresetManager;

namespace
{
    constexpr double hostRate = 48000.0;

    juce::File data (const juce::String& relative)
    {
        return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats").getChildFile (relative);
    }

    /** The user, factory, relink and cache places redirected to a scratch folder for the test's life. */
    struct Scratch
    {
        TempFolder temp;

        Scratch()
        {
            PresetManager::setUserPresetDirectoryOverride (temp.dir.getChildFile ("Instruments"));
            presets::setFactoryDirectoryOverride (temp.dir.getChildFile ("Factory"));
            formats::relink::setMemoryFile (temp.dir.getChildFile ("Relink.json"));
            formats::zip::setCacheRoot (temp.dir.getChildFile ("Cache"));
            myzel::plugin::settingsFile::setOverride (temp.dir.getChildFile ("Agate.settings"));
        }

        ~Scratch()
        {
            PresetManager::setUserPresetDirectoryOverride ({});
            presets::setFactoryDirectoryOverride ({});
            formats::relink::setMemoryFile ({});
            formats::zip::setCacheRoot ({});
            myzel::plugin::settingsFile::setOverride ({});
        }
    };

    juce::File toneFile (const juce::File& file, unsigned seed = 5u)
    {
        file.getParentDirectory().createDirectory();
        auto audio = noise (1, 24000, seed);
        audio.applyGain (0.3f);
        REQUIRE (writeWav (file, audio, hostRate, 24));
        return file;
    }

    /** The RMS of Main over keys 36…96, every fourth, one after another (a mono instrument plays each), 50 ms apiece. */
    double keysLevel (AgateProcessor& p)
    {
        constexpr int step = 2400;
        juce::MidiBuffer midi;
        int t = 0;
        for (int key = 36; key <= 96; key += 4, t += step)
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 100), t);
            midi.addEvent (juce::MidiMessage::noteOff (1, key), t + step - 1);
        }
        const auto out = render (p, midi, t + 4800, 256);
        REQUIRE (allFinite (out));
        double sum = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < out.getNumSamples(); ++i)
                sum += (double) out.getSample (c, i) * out.getSample (c, i);
        return std::sqrt (sum / (2.0 * out.getNumSamples()));
    }

    int missingZones (const engine::Instrument& instrument)
    {
        int n = 0;
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                n += z.missing ? 1 : 0;
        return n;
    }

    int zonesOf (const engine::Instrument& instrument)
    {
        int n = 0;
        for (const auto& g : instrument.groups)
            n += (int) g.zones.size();
        return n;
    }

    /** A host load to its end: the document read, the samples found and loaded, the snapshot published. */
    bool loadAndSettle (AgateProcessor& p, const juce::File& file, const juce::String& item = {})
    {
        p.loadInstrumentFile (file, item);
        return waitUntilSettled (p, 60000);
    }

    /** A one-region SFZ over `sample`, with extra opcodes on the region and in <control>. */
    juce::File sfzFile (const juce::File& file, const juce::String& sample, const juce::String& region = {}, const juce::String& control = {})
    {
        file.getParentDirectory().createDirectory();
        REQUIRE (file.replaceWithText ("<control> " + control + "\n<region> sample=" + sample + " pitch_keycenter=60 " + region + "\n"));
        return file;
    }
} // namespace

TEST_CASE ("Import: the format is told by content, else by name", "[import]")
{
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;

    CHECK (formats::sniffInstrumentFormat (data ("sfz/feature/feature.sfz")) == InstrumentFormat::sfz);
    CHECK (formats::sniffInstrumentFormat (data ("soundfont/features.sf2")) == InstrumentFormat::soundFont);
    CHECK (formats::sniffInstrumentFormat (data ("fluidr3/FluidR3_GS.sf3")) == InstrumentFormat::soundFont);
    CHECK (formats::sniffInstrumentFormat (data ("decentsampler/features/Features.dspreset")) == InstrumentFormat::decentPreset);
    CHECK (formats::sniffInstrumentFormat (data ("decentsampler/features.dslibrary")) == InstrumentFormat::decentLibrary);
    CHECK (formats::sniffInstrumentFormat (data ("multisample/Toy Xylophone.multisample")) == InstrumentFormat::multisample);
    CHECK (formats::sniffInstrumentFormat (data ("multisample/features.multisample")) == InstrumentFormat::multisample);
    CHECK_FALSE (formats::sniffInstrumentFormat (data ("sfz/feature/samples/tone_plain.wav")).has_value());

    // Content over name: a SoundFont called .sfz opens as one; a WAV called .sf2 is audio, no instrument.
    const auto renamed = dir.getChildFile ("bank.sfz");
    REQUIRE (data ("soundfont/features.sf2").copyFileTo (renamed));
    CHECK (formats::sniffInstrumentFormat (renamed) == InstrumentFormat::soundFont);
    const auto wav = dir.getChildFile ("tone.sf2");
    REQUIRE (data ("sfz/feature/samples/tone_plain.wav").copyFileTo (wav));
    CHECK_FALSE (formats::sniffInstrumentFormat (wav).has_value());
    CHECK (formats::importInstrument (wav).result.failed());

    // A text without a header the content can tell keeps its name's format; the importer then reports what it holds.
    const auto bare = dir.getChildFile ("plain.sfz");
    REQUIRE (bare.replaceWithText ("// nothing yet\n"));
    CHECK (formats::sniffInstrumentFormat (bare) == InstrumentFormat::sfz);
    const auto none = dir.getChildFile ("notes.txt");
    REQUIRE (none.replaceWithText ("<region> sample=x.wav"));
    CHECK (formats::sniffInstrumentFormat (none) == InstrumentFormat::sfz);
    // A file that cannot be read keeps its name's format, so the importer's error names the file.
    CHECK (formats::sniffInstrumentFormat (dir.getChildFile ("gone.sfz")) == InstrumentFormat::sfz);
    CHECK_FALSE (formats::instrumentFormatOfName ("x.wav").has_value());
    CHECK (formats::instrumentFormatOfName ("X.AGATEPACK") == InstrumentFormat::agatepack);

    // A folder holding multisample.xml is a .multisample.
    const auto folder = dir.getChildFile ("Unpacked");
    folder.createDirectory();
    CHECK_FALSE (formats::sniffInstrumentFormat (folder).has_value());
    REQUIRE (folder.getChildFile ("multisample.xml").replaceWithText ("<multisample name=\"x\"/>"));
    CHECK (formats::sniffInstrumentFormat (folder) == InstrumentFormat::multisample);
}

TEST_CASE ("Import: the instruments of a file are listed as the importers take them, and the browser agrees", "[import][browser]")
{
    const Scratch scratch;

    for (const auto* name : { "soundfont/features.sf2", "fluidr3/FluidR3_GS.sf2", "fluidr3/FluidR3_GS.sf3" })
    {
        INFO (name);
        const auto file = data (name);
        const auto list = formats::listInstruments (file);
        REQUIRE (list.result.wasOk());
        const auto bank = formats::readSoundFontBank (file);
        REQUIRE (list.instruments.size() == bank.presets.size());
        for (size_t i = 0; i < bank.presets.size(); ++i)
            CHECK (list.instruments[i].item == juce::String (bank.presets[i].index));

        // The browser's own header walk lists the same presets in the same order, each with the importer's item.
        const auto info = formats::browser::readInfo (file);
        REQUIRE (info.ok);
        REQUIRE (info.presets.size() == list.instruments.size());
        for (size_t i = 0; i < info.presets.size(); ++i)
        {
            CHECK (info.presets[i].item == list.instruments[i].item);
            CHECK (list.instruments[i].name.endsWith (info.presets[i].name));
        }

        // The last preset imports by its item.
        const auto read = formats::importInstrument (file, list.instruments.back().item);
        CHECK (read.result.wasOk());
        CHECK (formats::importInstrument (file, "99999").result.failed());
        CHECK (formats::importInstrument (file, "x").result.failed());
    }

    const auto library = data ("decentsampler/features.dslibrary");
    const auto list = formats::listInstruments (library);
    REQUIRE (list.result.wasOk());
    REQUIRE_FALSE (list.instruments.empty());
    const auto info = formats::browser::readInfo (library);
    REQUIRE (info.presets.size() == list.instruments.size());
    for (size_t i = 0; i < info.presets.size(); ++i)
        CHECK (info.presets[i].item == list.instruments[i].item);

    for (const auto* single : { "sfz/feature/feature.sfz", "decentsampler/features/Features.dspreset", "multisample/features.multisample" })
    {
        const auto one = formats::listInstruments (data (single));
        REQUIRE (one.result.wasOk());
        CHECK (one.instruments.size() == 1);
        CHECK (one.instruments.front().item.isEmpty());
    }

    // The hostile libraries refuse; they never list.
    CHECK (formats::listInstruments (data ("decentsampler/hostile-dotdot.dslibrary")).result.failed());
    CHECK (formats::importInstrument (data ("decentsampler/hostile-absolute.dslibrary")).result.failed());
}

TEST_CASE ("Import: every format loads through the processor and plays, its samples where they are", "[import][integration]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;

    struct Case
    {
        const char* file;
        const char* format;
        juce::String item;
        int missing = 0;            // the feature files name one sample that is not there on purpose
    };
    const Case cases[] {
        { "sfz/feature/feature.sfz", "sfz", {}, 1 },
        { "sfz/ganjo/ganjo.sfz", "sfz", {} },
        { "soundfont/features.sf2", "sf2", {} },
        { "fluidr3/FluidR3_GS.sf2", "sf2", "0" },
        { "fluidr3/FluidR3_GS.sf3", "sf3", "0" },
        { "decentsampler/features/Features.dspreset", "dspreset", {}, 1 },
        { "decentsampler/features.dslibrary", "dslibrary", {} },
        { "multisample/Toy Xylophone.multisample", "multisample", {} },
        { "multisample/features.multisample", "multisample", {}, 1 },
    };

    for (const auto& c : cases)
    {
        DYNAMIC_SECTION (c.file)
        {
            const auto file = data (c.file);
            AgateProcessor p;
            p.prepareToPlay (hostRate, 256);
            REQUIRE (loadAndSettle (p, file, c.item));

            const auto report = p.getInstrumentHost().loadReport();
            const auto instrument = p.getInstrumentHost().instrument();
            INFO (report.format << ": " << report.zones << " zones, " << missingZones (instrument) << " missing");
            CHECK (report.format.startsWith (c.format));
            REQUIRE (zonesOf (instrument) > 0);
            CHECK (instrument.meta.importedFrom.has_value());

            // ganjo's samples are not committed (texts only): its zones load silent and marked, never a refused load.
            if (juce::String (c.file).contains ("ganjo"))
            {
                CHECK (missingZones (instrument) == zonesOf (instrument));
                CHECK (juce::exactlyEqual (keysLevel (p), 0.0));
                continue;
            }

            CHECK (missingZones (instrument) == c.missing);
            CHECK (keysLevel (p) > 1.0e-4);

            // The session holds the import as a document with the file as its path, and a fresh instance plays it the same.
            CHECK (p.getInstrument()[formats::session::documentPathProperty].toString() == file.getFullPathName());
            juce::MemoryBlock state;
            p.getStateInformation (state);
            AgateProcessor q;
            q.prepareToPlay (hostRate, 256);
            q.setStateInformation (state.getData(), (int) state.getSize());
            REQUIRE (waitUntilSettled (q, 60000));
            CHECK (missingZones (q.getInstrumentHost().instrument()) == c.missing);
            CHECK (zonesOf (q.getInstrumentHost().instrument()) == zonesOf (instrument));
        }
    }
}

TEST_CASE ("Import: a pack loads read in place, and its instruments by entry", "[import][pack]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;

    std::vector<formats::pack::Member> members;
    for (int i = 0; i < 2; ++i)
    {
        const auto wav = toneFile (dir.getChildFile ("src/tone" + juce::String (i) + ".wav"), 10u + (unsigned) i);
        juce::Random rng (i + 1);
        auto instrument = engine::newInstrument (rng);
        instrument.meta.name = "Member " + juce::String (i);
        auto ref = sampleRef ("s0000000" + juce::String (i + 1), wav);
        ref.fingerprint = *formats::fingerprintOf (wav);
        instrument.samples.push_back (ref);
        instrument.groups[0].zones.push_back (zoneOf ("z00000001", ref.id, 60));
        engine::assignHandles (instrument);
        members.push_back ({ instrument, formats::locateSamples (instrument, {}) });
    }

    const auto packFile = dir.getChildFile ("Two.agatepack");
    REQUIRE (formats::pack::write (members, packFile).result.wasOk());
    dir.getChildFile ("src").deleteRecursively();      // the pack alone

    const auto list = formats::listInstruments (packFile);
    REQUIRE (list.result.wasOk());
    REQUIRE (list.instruments.size() == 2);

    for (const auto& choice : list.instruments)
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        REQUIRE (loadAndSettle (p, packFile, choice.item));
        const auto instrument = p.getInstrumentHost().instrument();
        REQUIRE (instrument.samples.size() == 1);
        CHECK (instrument.samples[0].container.type == engine::SampleContainer::Type::zip);
        CHECK (missingZones (instrument) == 0);
        CHECK (keysLevel (p) > 1.0e-4);
    }
}

TEST_CASE ("Import: a missing sample loads silent and marked; relink finds it in one undo step", "[import][relink]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;

    const auto sfz = sfzFile (dir.getChildFile ("Kit/kit.sfz"), "Samples/tone.wav");
    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    REQUIRE (loadAndSettle (p, sfz));
    REQUIRE (zonesOf (p.getInstrumentHost().instrument()) == 1);
    CHECK (missingZones (p.getInstrumentHost().instrument()) == 1);
    CHECK (juce::exactlyEqual (keysLevel (p), 0.0));

    // The file turns up elsewhere: relink searches the folder, fixes the sample and remembers the folder.
    toneFile (dir.getChildFile ("Moved/Samples/tone.wav"));
    auto& builder = p.getBuilder();
    std::optional<formats::relink::Outcome> outcome;
    auto op = builder.relink ({ dir.getChildFile ("Moved") }, [&] (const formats::relink::Outcome& o) { outcome = o; });
    const auto until = juce::Time::getMillisecondCounter() + 30000;
    while (! op->finished() && juce::Time::getMillisecondCounter() < until)
    {
        builder.deliverPending();
        juce::Thread::sleep (2);
    }
    REQUIRE (op->status() == build::Operation::Status::done);
    REQUIRE (outcome.has_value());
    CHECK (outcome->found == 1);
    REQUIRE (waitUntilSettled (p));
    CHECK (missingZones (p.getInstrumentHost().instrument()) == 0);
    CHECK (keysLevel (p) > 1.0e-4);
    CHECK (builder.undoManager().canUndo());
    CHECK (formats::relink::loadMemory().folders.contains (dir.getChildFile ("Moved").getFullPathName()));

    // Undo puts the old reference back; the move relink learnt still finds it, as it would on any load.
    const auto fixedPath = p.getInstrumentData().samples[0].path;
    REQUIRE (builder.undoManager().undo());
    REQUIRE (waitUntilSettled (p));
    CHECK (p.getInstrumentData().samples[0].path == "Samples/tone.wav");
    CHECK (fixedPath != "Samples/tone.wav");
    CHECK (missingZones (p.getInstrumentHost().instrument()) == 0);

    // A search that finds nothing commits nothing.
    auto none = builder.relink ({ dir.getChildFile ("Kit") });
    while (! none->finished() && juce::Time::getMillisecondCounter() < until)
    {
        builder.deliverPending();
        juce::Thread::sleep (2);
    }
    CHECK (none->status() == build::Operation::Status::done);
    CHECK_FALSE (builder.undoManager().canUndo());
}

TEST_CASE ("Import: SFZ set_cc values are the CCs a load starts from, and an edit never sends them again", "[import][sfz]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;
    toneFile (dir.getChildFile ("tone.wav"));

    // The region plays only with CC 20 at 100 or more.
    const auto withSet = sfzFile (dir.getChildFile ("set.sfz"), "tone.wav", "locc20=100 hicc20=127", "set_cc20=127");
    const auto without = sfzFile (dir.getChildFile ("plain.sfz"), "tone.wav", "locc20=100 hicc20=127");

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    REQUIRE (loadAndSettle (p, without));
    CHECK (juce::exactlyEqual (keysLevel (p), 0.0));

    REQUIRE (loadAndSettle (p, withSet));
    CHECK (keysLevel (p) > 1.0e-4);

    // The player moves CC 20 down; an edit of the instrument keeps the player's value.
    juce::MidiBuffer cc;
    cc.addEvent (juce::MidiMessage::controllerEvent (1, 20, 0), 0);
    render (p, cc, 256, 256);
    CHECK (juce::exactlyEqual (keysLevel (p), 0.0));
    auto edited = p.getInstrumentData();
    edited.meta.name = "Edited";
    p.setInstrumentData (edited, p.getInstrumentHost().documentFile());
    REQUIRE (waitUntilSettled (p));
    CHECK (juce::exactlyEqual (keysLevel (p), 0.0));
}

TEST_CASE ("Import: presets, the browser and drops open any format; an import is never overwritten", "[import][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;
    toneFile (dir.getChildFile ("Lib/tone.wav"));
    const auto sfz = sfzFile (dir.getChildFile ("Lib/Tone.sfz"), "tone.wav");
    const auto sfzText = sfz.loadFileAsString();

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    auto& pm = p.getPresets().manager();

    // Through the presets: the import becomes the session's document, its file the current preset.
    pm.loadFile (sfz);
    REQUIRE (pm.deliverPendingLoads());
    REQUIRE (waitUntilSettled (p));
    CHECK (pm.getCurrentFile() == sfz);
    CHECK (pm.getCurrentName() == "Tone");
    CHECK (missingZones (p.getInstrumentHost().instrument()) == 0);
    CHECK (keysLevel (p) > 1.0e-4);

    // Save refuses to write a document over the .sfz; Save as gives the instrument a file of its own.
    CHECK (pm.saveCurrent().failed());
    CHECK (sfz.loadFileAsString() == sfzText);
    const auto saved = dir.getChildFile ("Mine/Tone.agate");
    REQUIRE (pm.saveAs (saved).wasOk());
    const auto read = formats::readDocumentFile (saved);
    REQUIRE (read.result.wasOk());
    CHECK (read.instrument.samples[0].path == "../Lib/tone.wav");

    // A drop of one instrument file opens it, with no undo step.
    const auto bank = data ("soundfont/features.sf2");
    auto op = p.getBuilder().drop ({ bank }, {});
    CHECK (op->status() == build::Operation::Status::done);
    REQUIRE (pm.deliverPendingLoads());
    REQUIRE (waitUntilSettled (p, 60000));
    CHECK (p.getInstrumentData().meta.importedFrom.has_value());
    CHECK (pm.getCurrentFile() == bank);
    CHECK_FALSE (p.getBuilder().undoManager().canUndo());

    // The browser opens one preset of a bank by its item, named as its row.
    Browser browser (p);
    const auto list = formats::listInstruments (bank);
    REQUIRE (list.instruments.size() > 1);
    REQUIRE (browser.load (bank, list.instruments[1].item, list.instruments[1].name).wasOk());
    REQUIRE (waitUntilSettled (p, 60000));
    CHECK (pm.getCurrentName() == list.instruments[1].name);
    CHECK (pm.getCurrentFile() == juce::File());
    CHECK (pm.saveCurrent().failed());
    CHECK_FALSE (pm.isModified());

    // The name and the clean state go with the session and with A/B.
    {
        juce::MemoryBlock state;
        p.getStateInformation (state);
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        q.setStateInformation (state.getData(), (int) state.getSize());
        REQUIRE (waitUntilSettled (q, 60000));
        CHECK (q.getPresets().manager().getCurrentName() == list.instruments[1].name);
        CHECK_FALSE (q.getPresets().manager().isModified());
    }
    auto& ab = p.getPresets().ab();
    ab.selectSlot (1);
    pm.loadFile (saved);
    REQUIRE (pm.deliverPendingLoads());
    REQUIRE (waitUntilSettled (p, 60000));
    ab.selectSlot (0);
    REQUIRE (waitUntilSettled (p, 60000));
    CHECK (pm.getCurrentName() == list.instruments[1].name);
    CHECK_FALSE (pm.isModified());

    // An item that does not open leaves the instrument and its name.
    p.openInstrument (dir.getChildFile ("none.sf2"), list.instruments[0].item, "Gone");
    REQUIRE (waitUntilSettled (p, 60000));
    CHECK (pm.getCurrentName() == list.instruments[1].name);

    auto edited = p.getInstrumentData();
    edited.groups[0].name = "Mine";
    p.setInstrumentData (edited, p.getInstrumentHost().documentFile());
    REQUIRE (waitUntilSettled (p, 60000));
    CHECK (pm.isModified());
    CHECK (pm.getCurrentName() == list.instruments[1].name);
    CHECK (browser.load (dir.getChildFile ("Lib/tone.wav")).failed());
}

TEST_CASE ("Import: an importer's extensions on groups and zones reload as known, kept verbatim", "[import][multisample]")
{
    const auto read = formats::importInstrument (data ("multisample/features.multisample"));
    REQUIRE (read.result.wasOk());
    const auto text = formats::writeDocument (read.instrument);
    REQUIRE (text.contains ("\"extensions\""));

    const auto again = formats::readDocument (text);
    REQUIRE (again.result.wasOk());
    CHECK (again.report.find ("unknownKey", "extensions") == nullptr);
    CHECK (formats::writeDocument (again.instrument) == text);
}

TEST_CASE ("Import: relink offers a changed file, and taking it is one undo step", "[import][relink]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Scratch scratch;
    const auto& dir = scratch.temp.dir;

    const auto original = toneFile (dir.getChildFile ("Orig/a.wav"), 21u);
    juce::Random rng (9);
    auto instrument = engine::newInstrument (rng);
    auto ref = sampleRef ("s00000001", original);
    ref.fingerprint = *formats::fingerprintOf (original);
    instrument.samples.push_back (ref);
    instrument.groups[0].zones.push_back (zoneOf ("z00000001", ref.id, 60));
    engine::assignHandles (instrument);

    // The file is gone; one of the same name and size, other content, sits elsewhere: offered, never taken alone.
    REQUIRE (original.deleteFile());
    toneFile (dir.getChildFile ("New/a.wav"), 22u);

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    p.setInstrumentData (instrument, dir.getChildFile ("Kit.agate"));
    REQUIRE (waitUntilSettled (p));
    REQUIRE (missingZones (p.getInstrumentHost().instrument()) == 1);
    auto& builder = p.getBuilder();
    std::optional<formats::relink::Outcome> outcome;
    auto op = builder.relink ({ dir.getChildFile ("New") }, [&] (const formats::relink::Outcome& o) { outcome = o; });
    const auto until = juce::Time::getMillisecondCounter() + 30000;
    while (! op->finished() && juce::Time::getMillisecondCounter() < until)
    {
        builder.deliverPending();
        juce::Thread::sleep (2);
    }
    REQUIRE (outcome.has_value());
    CHECK (outcome->found == 0);
    REQUIRE (outcome->changed.size() == 1);
    CHECK_FALSE (builder.undoManager().canUndo());

    auto take = builder.acceptRelinkOffer (outcome->changed.front());
    CHECK (take->status() == build::Operation::Status::done);
    REQUIRE (waitUntilSettled (p));
    CHECK (missingZones (p.getInstrumentHost().instrument()) == 0);
    CHECK (keysLevel (p) > 1.0e-4);
    CHECK (builder.undoManager().canUndo());
}
