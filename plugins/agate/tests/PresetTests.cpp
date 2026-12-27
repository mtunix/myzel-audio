// Agate's instruments as the shared kit's document presets (src/plugin/NOTES.md, (i) Presets that
// are files): the folders, a save and its load through the processor, A/B with two instruments, the
// session, and the header read that lists a folder without parsing its documents.

#include "support/AllocationBound.h"
#include "support/InstrumentRig.h"

#include "plugin/Presets.h"

#include "common/plugin/UiState.h"
#include "common/testing/Allocations.h"
#include "formats/AgateDocument.h"
#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstdlib>

#if JUCE_LINUX
 #include <fcntl.h>
 #include <unistd.h>
#endif
#include <limits>

using namespace agate;
using namespace agate::testing;
using myzel::plugin::PresetManager;

namespace
{
    constexpr double hostRate = 48000.0;

    /** The user and factory folders redirected to a scratch folder for the test's life. */
    struct Folders
    {
        TempFolder temp;
        juce::File user = temp.dir.getChildFile ("Instruments"), factory = temp.dir.getChildFile ("Factory");

        Folders()
        {
            PresetManager::setUserPresetDirectoryOverride (user);
            presets::setFactoryDirectoryOverride (factory);
        }

        ~Folders()
        {
            PresetManager::setUserPresetDirectoryOverride ({});
            presets::setFactoryDirectoryOverride ({});
        }
    };

    engine::Instrument oneZone (const juce::File& file, int rootKey)
    {
        juce::Random rng (7);
        auto instrument = engine::newInstrument (rng);
        instrument.samples.push_back (sampleRef ("s00000001", file));
        instrument.groups[0].zones.push_back (zoneOf ("z00000001", "s00000001", rootKey));
        engine::assignHandles (instrument);
        return instrument;
    }

    juce::File wavFile (const juce::File& dir, const juce::String& name, unsigned seed)
    {
        const auto file = dir.getChildFile ("Samples/" + name + ".wav");
        file.getParentDirectory().createDirectory();
        auto audio = noise (2, 12000, seed);
        audio.applyGain (0.5f);
        REQUIRE (writeWav (file, audio, hostRate, 24));
        return file;
    }

    /** Applies the presets' pending read, then waits for the instrument host. */
    bool loadAndSettle (AgateProcessor& p)
    {
        return p.getPresets().manager().deliverPendingLoads() && waitUntilSettled (p);
    }

    int indexOf (const PresetManager& pm, const juce::String& name)
    {
        for (size_t i = 0; i < pm.getEntries().size(); ++i)
            if (pm.getEntries()[i].name == name)
                return (int) i;
        return -1;
    }

    juce::String document (AgateProcessor& p)
    {
        return p.getInstrument()[formats::session::documentProperty].toString();
    }
}

TEST_CASE ("Presets: instruments live in <app data>/Myzel Audio/Agate/Instruments; factory ones in a read-only folder", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    PresetManager::setUserPresetDirectoryOverride ({});
    presets::setFactoryDirectoryOverride ({});

    AgateProcessor p;
    auto& pm = p.getPresets().manager();
    const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Myzel Audio/Agate");
    CHECK (pm.getUserPresetDirectory() == data.getChildFile ("Instruments"));
    CHECK (pm.getFactoryDirectory() == data.getChildFile ("Factory"));
    CHECK (pm.hasDocument());
    CHECK_FALSE (pm.canLockMix());                 // Agate has no mix (NOTES.md (i), 8)
    CHECK (pm.parameterIds() == formats::globalIds());
    CHECK_FALSE (pm.parameterIds().contains (params::quality));
    CHECK (pm.getCurrentName() == "Untitled");
}

TEST_CASE ("Presets: an instrument saved as a preset loads back, parameters, document and samples", "[presets][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Folders folders;
    const auto wav = wavFile (folders.temp.dir, "felt", 3u);

    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (oneZone (wav, 60), {});
        REQUIRE (waitUntilSettled (p));
        setParam (p, params::ampRelease, 420.0f);
        setParam (p, params::quality, 2.0f);

        auto& pm = p.getPresets().manager();
        REQUIRE (pm.saveUserPreset ("Felt").wasOk());
        const auto file = folders.user.getChildFile ("Felt.agate");
        REQUIRE (file.existsAsFile());
        CHECK (pm.getCurrentFile() == file);
        CHECK (pm.isCurrentUserPreset());
        CHECK (pm.getCurrentIndex() == indexOf (pm, "Felt"));
        CHECK (p.getInstrument()[formats::session::documentPathProperty].toString() == file.getFullPathName());
        CHECK_FALSE (pm.isModified());

        // The file is an ordinary .agate: its globals hold the parameters, its sample a path relative to it.
        const auto read = formats::readDocumentFile (file);
        REQUIRE (read.result.wasOk());
        CHECK_THAT (*formats::globalValue (read.instrument.globals, params::ampRelease), Catch::Matchers::WithinRel (420.0f, 1.0e-4f));
        CHECK (read.instrument.samples[0].path == "../Samples/felt.wav");
    }

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    auto& pm = q.getPresets().manager();
    const auto index = indexOf (pm, "Felt");
    REQUIRE (index >= 0);
    CHECK (pm.getEntries()[(size_t) index].category == "User");
    CHECK_FALSE (pm.getEntries()[(size_t) index].values.isValid());     // listed from the header only
    CHECK (q.getInstrumentData().groups.empty());

    pm.load (index);
    CHECK (q.getInstrumentData().groups.empty());                       // read on the presets' thread, applied later
    REQUIRE (loadAndSettle (q));
    CHECK (pm.getCurrentName() == "Felt");
    CHECK_FALSE (pm.isModified());
    CHECK_THAT (plainValue (q, params::ampRelease), Catch::Matchers::WithinRel (420.0f, 1.0e-4f));
    CHECK (juce::exactlyEqual (plainValue (q, params::quality), 1.0f));  // the machine's choice, never a preset's
    REQUIRE (q.getInstrumentHost().sampleLocations().size() == 1);
    CHECK (q.getInstrumentHost().sampleLocations()[0].status == formats::SampleStatus::found);
    CHECK (document (q) == folders.user.getChildFile ("Felt.agate").loadFileAsString());      // verbatim

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
    CHECK (render (q, midi, 4000, 256).getMagnitude (0, 0, 4000) > 0.1f);

    // The session keeps the preset, its file and baseline; a reload is the same preset, unmodified, and saves the same bytes.
    const auto saved = stateOf (q);
    {
        AgateProcessor r;
        r.prepareToPlay (hostRate, 256);
        restore (r, saved);
        REQUIRE (waitUntilSettled (r));
        CHECK (r.getPresets().manager().getCurrentName() == "Felt");
        CHECK_FALSE (r.getPresets().manager().isModified());
        CHECK (stateOf (r) == saved);
    }

    SECTION ("an edit to the instrument or a parameter marks it modified")
    {
        auto edited = q.getInstrumentData();
        edited.groups[0].zones[0].rootKey = 62;
        q.setInstrumentData (edited, q.getInstrumentHost().documentFile());
        REQUIRE (waitUntilSettled (q));
        CHECK (pm.isModified());
        CHECK (pm.saveCurrent().wasOk());
        REQUIRE (waitUntilSettled (q));
        CHECK_FALSE (pm.isModified());
        setParam (q, params::ampAttack, 30.0f);
        CHECK (pm.isModified());
    }

    SECTION ("a document that does not read leaves the instrument as it is")
    {
        const auto broken = folders.user.getChildFile ("Broken.agate");
        broken.replaceWithText ("{ \"format\": \"agate\", \"version\": 1, \"meta\": { \"category\": \"Keys\" }, ");
        pm.loadFile (broken);
        CHECK_FALSE (pm.deliverPendingLoads());
        CHECK (pm.getLastLoadResult().failed());
        CHECK (pm.getCurrentName() == "Felt");
        CHECK (q.getInstrumentData().groups.size() == 1);
    }
}

TEST_CASE ("Presets: a new instrument nobody touched has nothing unsaved; any edit has", "[presets][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Folders folders;

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    auto& pm = p.getPresets().manager();
    CHECK (pm.getCurrentName() == "Untitled");
    CHECK_FALSE (pm.isModified());

    // Quality is the machine's choice, no part of the instrument.
    setParam (p, params::quality, 2.0f);
    CHECK_FALSE (pm.isModified());

    // A session saved and opened again, and A/B, change nothing.
    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    restore (q, stateOf (p));
    REQUIRE (waitUntilSettled (q));
    CHECK_FALSE (q.getPresets().manager().isModified());
    q.getPresets().ab().selectSlot (1);
    CHECK_FALSE (q.getPresets().manager().isModified());

    SECTION ("a parameter")
    {
        setParam (q, params::ampAttack, 30.0f);
        CHECK (q.getPresets().manager().isModified());
    }

    SECTION ("an edit, and one that leaves it empty")
    {
        q.setInstrumentData (oneZone (wavFile (folders.temp.dir, "tone", 9u), 60), {});
        REQUIRE (waitUntilSettled (q));
        CHECK (q.getPresets().manager().isModified());
        auto emptied = q.getInstrumentData();
        emptied.groups.clear();
        q.setInstrumentData (emptied, {});
        REQUIRE (waitUntilSettled (q));
        CHECK (q.getPresets().manager().isModified());
    }
}

TEST_CASE ("Presets: A/B holds two instruments, never audio, and a recall rebuilds off the message thread", "[presets][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Folders folders;
    const auto low = wavFile (folders.temp.dir, "low", 5u), high = wavFile (folders.temp.dir, "high", 6u);

    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (oneZone (low, 48), {});
        REQUIRE (waitUntilSettled (p));
        REQUIRE (p.getPresets().manager().saveUserPreset ("Low").wasOk());
        p.setInstrumentData (oneZone (high, 72), p.getInstrumentHost().documentFile());
        REQUIRE (waitUntilSettled (p));
        REQUIRE (p.getPresets().manager().saveUserPreset ("High").wasOk());
    }

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    auto& pm = p.getPresets().manager();
    auto& ab = p.getPresets().ab();

    pm.load (indexOf (pm, "Low"));
    REQUIRE (loadAndSettle (p));
    ab.selectSlot (1);
    pm.load (indexOf (pm, "High"));
    REQUIRE (loadAndSettle (p));
    CHECK (p.getInstrumentData().groups[0].zones[0].rootKey == 72);

    ab.selectSlot (0);
    REQUIRE (waitUntilSettled (p));
    CHECK (p.getInstrumentData().groups[0].zones[0].rootKey == 48);
    CHECK (pm.getCurrentName() == "Low");
    CHECK_FALSE (pm.isModified());

    ab.selectSlot (1);
    REQUIRE (waitUntilSettled (p));
    CHECK (p.getInstrumentData().groups[0].zones[0].rootKey == 72);
    CHECK (pm.getCurrentName() == "High");
    CHECK_FALSE (pm.isModified());

    // Three documents at most (the live one, A, B) and no audio: the session is their text and a few kB.
    const auto ui = p.getPresets().getUiState();
    const auto slotDocument = [&ui] (const juce::Identifier& slot)
    { return ui.getChildWithName (slot).getChildWithName (stateKeys::instrument)[formats::session::documentProperty].toString(); };
    CHECK (slotDocument (myzel::plugin::uistate::abSlot0).contains ("low.wav"));
    CHECK (slotDocument (myzel::plugin::uistate::abSlot1).contains ("high.wav"));

    // Each document as the session's XML holds it (quotes and line ends escaped); the samples alone are 72 kB each.
    const auto inXml = [] (const juce::String& text)
    {
        juce::XmlElement e ("d");
        e.setAttribute ("d", text);
        return (size_t) e.toString (juce::XmlElement::TextFormat().withoutHeader().singleLine()).getNumBytesAsUTF8();
    };
    const auto saved = stateOf (p);
    const auto documents = inXml (document (p)) + inXml (slotDocument (myzel::plugin::uistate::abSlot0))
                           + inXml (slotDocument (myzel::plugin::uistate::abSlot1));
    CHECK (saved.getSize() <= documents + 8192);

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    restore (q, saved);
    REQUIRE (waitUntilSettled (q));
    q.getPresets().ab().selectSlot (0);
    REQUIRE (waitUntilSettled (q));
    CHECK (q.getInstrumentData().groups[0].zones[0].rootKey == 48);
    CHECK_FALSE (q.getPresets().manager().isModified());
}

TEST_CASE ("Presets: the list reads each document's head only", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Folders folders;

    // A large instrument: twenty thousand zones after a meta of a few hundred bytes.
    juce::Random rng (11);
    auto big = engine::newInstrument (rng);
    big.meta.category = "Drums";
    big.meta.author = "Myzel";
    big.meta.description = "A kit\nwith a second line";
    big.samples.push_back (sampleRef ("s00000001", folders.temp.dir.getChildFile ("none.wav")));
    for (int i = 0; i < 20000; ++i)
        big.groups[0].zones.push_back (zoneOf ("z" + juce::String::toHexString (0x10000000 + i), "s00000001", 60));
    const auto bigFile = folders.factory.getChildFile ("Kits/Big.agate");
    bigFile.getParentDirectory().createDirectory();
    REQUIRE (formats::writeDocumentFile (big, bigFile).wasOk());
    REQUIRE (bigFile.getSize() > 1000000);

    std::size_t bytesRead = 0;
    const auto header = presets::readHeader (bigFile, &bytesRead);
    REQUIRE (header.has_value());
    CHECK (header->category == "Drums");
    CHECK (header->info == juce::String::fromUTF8 ("Myzel · A kit"));
    CHECK (bytesRead == presets::headerFirstRead);

    const auto write = [] (const juce::File& f, const char* text) { f.getParentDirectory().createDirectory(); f.replaceWithText (text); };

    // Meta before format still lists; another format, or no JSON, does not; no meta lists with no category.
    write (folders.user.getChildFile ("Order.agate"), R"({ "meta": { "category": "Pads" }, "format": "agate" })");
    write (folders.user.getChildFile ("Sfz.agate"), R"({ "format": "sfz", "meta": { "category": "Pads" } })");
    write (folders.user.getChildFile ("Text.agate"), "<region> sample=a.wav");
    write (folders.user.getChildFile ("Bare.agate"), R"({ "format": "agate" })");
    CHECK (presets::readHeader (folders.user.getChildFile ("Order.agate"))->category == "Pads");
    CHECK_FALSE (presets::readHeader (folders.user.getChildFile ("Sfz.agate")).has_value());
    CHECK_FALSE (presets::readHeader (folders.user.getChildFile ("Text.agate")).has_value());
    CHECK (presets::readHeader (folders.user.getChildFile ("Bare.agate"))->category.isEmpty());

    // A meta beyond the longest prefix is no header: the read stops there.
    juce::String padded = R"({ "format": "agate", "extensions": { "pad": ")";
    padded << juce::String::repeatedString ("x", 70000) << R"(" }, "meta": { "category": "Late" } })";
    folders.user.getChildFile ("Late.agate").replaceWithText (padded);
    CHECK_FALSE (presets::readHeader (folders.user.getChildFile ("Late.agate"), &bytesRead).has_value());
    CHECK (bytesRead == presets::headerMaxRead);

    AgateProcessor p;
    const auto& entries = p.getPresets().manager().getEntries();
    REQUIRE (entries.size() == 3);
    CHECK (entries[0].name == "Big");
    CHECK (entries[0].isFactory);
    CHECK (entries[0].category == "Drums");
    CHECK (entries[1].name == "Bare");
    CHECK (entries[1].category == "User");
    CHECK (entries[2].name == "Order");
}

TEST_CASE ("Presets: the header read survives damaged heads and allocates within its bound", "[presets][fuzz]")
{
    juce::Random rng (21);
    auto instrument = engine::newInstrument (rng);
    instrument.meta.category = "Strings";
    instrument.meta.description = "Bowed \"ensemble\" \\ with escapes, é, and a long line";
    const auto text = formats::writeDocumentUtf8 (instrument);
    const auto head = text.substr (0, std::min<std::size_t> (text.size(), 2048));

    int listed = 0, refused = 0, needMore = 0;
    long long worstBytes = std::numeric_limits<long long>::min();
    std::size_t worstAt = 0;

    const auto check = [&] (const std::string& bytes)
    {
        bool more = false;
        myzel::testing::CountAllocations count;
        const auto header = presets::readHeader (bytes.data(), bytes.size(), more);
        count.stop();
        (header.has_value() ? listed : refused)++;
        needMore += more ? 1 : 0;
        if (const auto over = count.bytes() - (long long) (libraryGrowth * 4.0 * (double) bytes.size()); over > worstBytes)
        {
            worstBytes = over;
            worstAt = bytes.size();
        }
    };

    for (std::size_t n = 0; n <= head.size(); ++n)
        check (head.substr (0, n));

    for (std::size_t i = 0; i < head.size(); ++i)
        for (int bit = 0; bit < 8; ++bit)
        {
            auto copy = head;
            copy[i] = (char) (copy[i] ^ (1 << bit));
            check (copy);
        }

    for (int i = 0; i < 2000; ++i)
    {
        auto copy = head;
        copy[(std::size_t) rng.nextInt ((int) copy.size())] = "{}[]\":,\\"[rng.nextInt (8)];
        copy.resize ((std::size_t) rng.nextInt ((int) copy.size() + 1));
        check (copy);
    }

    INFO ("listed " << listed << ", refused " << refused << ", ran out " << needMore << "; worst excess " << worstBytes << " bytes at " << worstAt);
    CHECK (listed > 0);
    CHECK (refused > 0);
    CHECK (worstBytes <= 0);
}

TEST_CASE ("Presets: a folder of a thousand instruments lists from their heads", "[presets][.perf]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Folders folders;
    juce::Random rng (31);
    auto instrument = engine::newInstrument (rng);
    instrument.meta.category = "Keys";
    for (int i = 0; i < 200; ++i)
        instrument.groups[0].zones.push_back (zoneOf ("z" + juce::String::toHexString (0x10000000 + i), "s00000001", 60));
    const auto text = formats::writeDocument (instrument);
    folders.user.createDirectory();
    for (int i = 0; i < 1000; ++i)
        folders.user.getChildFile ("Piano " + juce::String (i) + ".agate").replaceWithText (text);

    AgateProcessor p;
    auto& pm = p.getPresets().manager();

    for (const auto cold : { false, true })
    {
       #if JUCE_LINUX
        // Out of the page cache, as a folder not read since boot.
        if (cold)
            for (const auto& entry : juce::RangedDirectoryIterator (folders.user, false, "*.agate"))
                if (const auto fd = ::open (entry.getFile().getFullPathName().toRawUTF8(), O_RDONLY); fd >= 0)
                {
                    ::fsync (fd);
                    ::posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED);
                    ::close (fd);
                }
       #endif

        const auto start = juce::Time::getMillisecondCounterHiRes();
        pm.scanUserPresets();
        const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
        double load[3] {};
   #if defined (__unix__) || defined (__APPLE__)
        getloadavg (load, 3);
   #endif
        WARN ("1,000 instruments of " << text.getNumBytesAsUTF8() << " bytes listed in " << ms << " ms, "
              << (cold ? "out of the page cache" : "cached") << " (load average " << load[0] << ")");
        CHECK (pm.getEntries().size() == 1000);
    }
}
