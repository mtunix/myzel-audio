// The factory folder seam (src/plugin/NOTES.md (i) 4; tools/content/README.md, Install): the content pack
// where the user or an installer puts it, <app data>/Myzel Audio/Agate/Factory. A pack there is listed by the
// Browser's Factory place and opens by entry, read in place; a pack unzipped there lists its instruments as
// read-only factory presets, playing from beside them.

#include "support/InstrumentRig.h"
#include "support/ScratchFolder.h"

#include "common/plugin/SettingsFile.h"
#include "formats/BrowserInfo.h"
#include "formats/Fingerprint.h"
#include "formats/Import.h"
#include "formats/Pack.h"
#include "formats/PackZip.h"
#include "formats/Relink.h"
#include "plugin/Browser.h"
#include "plugin/Presets.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

using namespace agate;
using namespace agate::testing;
using myzel::plugin::PresetManager;

namespace
{
    constexpr double hostRate = 48000.0;

    /** Every user place in a scratch folder: user instruments, the factory folder, relink memory, caches, settings. */
    struct Places
    {
        ScratchFolder scratch { "agate-factory" };
        juce::File factory = scratch.getChildFile ("Factory");

        Places()
        {
            PresetManager::setUserPresetDirectoryOverride (scratch.getChildFile ("Instruments"));
            presets::setFactoryDirectoryOverride (factory);
            formats::relink::setMemoryFile (scratch.getChildFile ("Relink.json"));
            formats::zip::setCacheRoot (scratch.getChildFile ("Cache"));
            myzel::plugin::settingsFile::setOverride (scratch.getChildFile ("Agate.settings"));
        }

        ~Places()
        {
            PresetManager::setUserPresetDirectoryOverride ({});
            presets::setFactoryDirectoryOverride ({});
            formats::relink::setMemoryFile ({});
            formats::zip::setCacheRoot ({});
            myzel::plugin::settingsFile::setOverride ({});
        }
    };

    /** A pack of two one-zone instruments, as the content pack is made (one sample set, Licences/), its sources deleted. */
    juce::File writePack (const juce::File& destination, const juce::File& work)
    {
        std::vector<formats::pack::Member> members;
        for (int i = 0; i < 2; ++i)
        {
            const auto wav = work.getChildFile ("src/tone" + juce::String (i) + ".wav");
            wav.getParentDirectory().createDirectory();
            auto audio = noise (1, 24000, 20u + (unsigned) i);
            audio.applyGain (0.3f);
            REQUIRE (writeWav (wav, audio, hostRate, 24));

            juce::Random rng (i + 1);
            auto instrument = engine::newInstrument (rng);
            instrument.meta.name = i == 0 ? "Factory Keys" : "Factory Pad";
            instrument.meta.category = i == 0 ? "Keys" : "Pad";
            instrument.meta.licence = engine::Licence { "CC0-1.0", "test material", "https://example.org" };
            auto ref = sampleRef ("s0000000" + juce::String (i + 1), wav);
            ref.fingerprint = *formats::fingerprintOf (wav);
            instrument.samples.push_back (ref);
            instrument.groups[0].zones.push_back (zoneOf ("z00000001", ref.id, 60));
            engine::assignHandles (instrument);
            members.push_back ({ instrument, formats::locateSamples (instrument, {}) });
        }
        const auto readme = work.getChildFile ("README.md");
        REQUIRE (readme.replaceWithText ("# Test pack\n"));
        REQUIRE (formats::pack::write (members, destination, { readme }).result.wasOk());
        work.getChildFile ("src").deleteRecursively();
        return destination;
    }

    int missingZones (const engine::Instrument& instrument)
    {
        int n = 0;
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                n += z.missing ? 1 : 0;
        return n;
    }

    double level (AgateProcessor& p)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        midi.addEvent (juce::MidiMessage::noteOff (1, 60), 9000);
        const auto out = render (p, midi, 12000, 256);
        REQUIRE (allFinite (out));
        return out.getRMSLevel (0, 0, out.getNumSamples());
    }

    void listFolder (Browser& browser, const juce::File& folder)
    {
        browser.open (folder);
        const auto until = juce::Time::getMillisecondCounter() + 10000;
        while (! browser.finished() && juce::Time::getMillisecondCounter() < until)
        {
            browser.service();
            juce::Thread::sleep (2);
        }
        browser.service();
    }
}

TEST_CASE ("Factory: the folder is <app data>/Myzel Audio/Agate/Factory, the Browser's Factory place and a search root", "[factory]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Places places;
    presets::setFactoryDirectoryOverride ({});

    // Linux $XDG_CONFIG_HOME or ~/.config, macOS ~/Library, Windows %APPDATA% (JUCE's userApplicationDataDirectory).
    const auto expected = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Myzel Audio/Agate/Factory");
    CHECK (presets::factoryDirectory() == expected);
   #if JUCE_LINUX
    if (std::getenv ("XDG_CONFIG_HOME") == nullptr)
        CHECK (expected.getFullPathName().endsWith ("/.config/Myzel Audio/Agate/Factory"));
   #elif JUCE_MAC
    CHECK (expected.getFullPathName().endsWith ("/Library/Myzel Audio/Agate/Factory"));
   #endif

    presets::setFactoryDirectoryOverride (places.factory);
    AgateProcessor p;
    Browser browser (p);
    CHECK (browser.places().factory == places.factory);
    const auto roots = browser.places().searchRoots();
    CHECK (std::find (roots.begin(), roots.end(), places.factory) != roots.end());
}

TEST_CASE ("Factory: a pack in the folder is listed by the Browser and opens by entry, read in place, nothing missing", "[factory][pack]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Places places;
    REQUIRE (places.factory.createDirectory());
    const auto pack = writePack (places.factory.getChildFile ("Agate Factory.agatepack"), places.scratch.getChildFile ("work"));

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    Browser browser (p);
    listFolder (browser, browser.places().factory);
    const auto& entries = browser.entries();
    REQUIRE (entries.size() == 1);
    CHECK (entries[0].file == pack);
    CHECK (entries[0].kind == formats::browser::FileKind::agatepack);

    // The pack's instruments, as the Browser's info line names them, each opened from the pack itself.
    const auto info = formats::browser::readInfo (pack);
    REQUIRE (info.ok);
    REQUIRE (info.presets.size() == 2);
    for (const auto& preset : info.presets)
    {
        REQUIRE (browser.load (pack, preset.item, preset.name).wasOk());
        REQUIRE (waitUntilSettled (p, 60000));
        const auto instrument = p.getInstrumentHost().instrument();
        CHECK (instrument.meta.name == preset.name);
        REQUIRE (instrument.samples.size() == 1);
        CHECK (instrument.samples[0].container.type == engine::SampleContainer::Type::zip);
        CHECK (juce::File (instrument.samples[0].absolutePath) == pack);
        CHECK (missingZones (instrument) == 0);
        CHECK (level (p) > 1.0e-4);
        CHECK (p.getPresets().manager().getCurrentName() == preset.name);
        CHECK (p.getPresets().manager().saveCurrent().failed());     // a pack's entry is saved with Save as only
    }

    // Nothing was unpacked: the folder holds the pack alone, and no deflated entry was extracted.
    CHECK (places.factory.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);
    CHECK_FALSE (formats::zip::extractedFolder().exists());
}

TEST_CASE ("Factory: a pack unzipped in the folder lists its instruments as read-only factory presets that play", "[factory][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const Places places;
    const auto pack = writePack (places.scratch.getChildFile ("Agate Factory.agatepack"), places.scratch.getChildFile ("work"));
    REQUIRE (formats::pack::unpack (pack, places.factory.getChildFile ("Agate Factory")).wasOk());

    AgateProcessor p;
    p.prepareToPlay (hostRate, 256);
    auto& pm = p.getPresets().manager();
    pm.scanUserPresets();
    juce::StringArray factoryNames;
    for (const auto& e : pm.getEntries())
        if (e.isFactory)
            factoryNames.add (e.name);
    CHECK (factoryNames == juce::StringArray ({ "Factory Keys", "Factory Pad" }));

    for (int i = 0; i < (int) pm.getEntries().size(); ++i)
    {
        const auto entry = pm.getEntries()[(size_t) i];
        if (! entry.isFactory)
            continue;
        pm.load (i);
        REQUIRE (pm.deliverPendingLoads());
        REQUIRE (waitUntilSettled (p, 60000));
        const auto instrument = p.getInstrumentHost().instrument();
        CHECK (instrument.meta.name == entry.name);
        CHECK (missingZones (instrument) == 0);
        CHECK (instrument.samples[0].container.type == engine::SampleContainer::Type::none);
        CHECK (level (p) > 1.0e-4);
        CHECK (pm.saveCurrent().failed());                          // factory files are never saved over
    }
}
