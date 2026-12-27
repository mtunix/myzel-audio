// The browser's preview voice through the processor (src/formats/NOTES.md, Browser back end; PLAN.md,
// Browser): a file plays through Main at its own level, a new click or a host stop ends it with the
// 2 ms fade, an instrument previews its middle-C zone, nothing allocates on the audio thread, and
// Gate 13's rows (tests/support/GateBrowser.cpp, wall clock, so [paced]).

#include "support/GateBrowser.h"
#include "support/InstrumentRig.h"

#include "common/plugin/SettingsFile.h"
#include "common/testing/Allocations.h"
#include "formats/AgateDocument.h"
#include "plugin/Browser.h"
#include "plugin/BrowserPreview.h"

#include <catch2/catch_test_macros.hpp>

#include <limits>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr double hostRate = 48000.0;
    constexpr int block = 512;
    const float level = juce::Decibels::decibelsToGain (BrowserPreview::defaultLevelDb);

    class TransportHead final : public juce::AudioPlayHead
    {
    public:
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (playing);
            return info;
        }

        bool playing = false;
        double bpm = 120.0;
    };

    /** Renders blocks, servicing the preview between them as the message thread would, until `blocks` are done. */
    juce::AudioBuffer<float> run (AgateProcessor& p, int blocks, const std::function<void (int)>& before = {}, long* allocations = nullptr,
                                  const juce::MidiBuffer& firstMidi = {})
    {
        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> out (2, blocks * block), buffer (channels, block);
        for (int b = 0; b < blocks; ++b)
        {
            if (before)
                before (b);
            p.getPreview().service();

            buffer.clear();
            juce::MidiBuffer midi;
            if (b == 0)
                midi = firstMidi;
            {
                myzel::testing::CountAllocations count;
                p.processBlock (buffer, midi);
                count.stop();
                if (allocations != nullptr)
                    *allocations += count.count();
            }
            out.copyFrom (0, b * block, buffer, 0, 0, block);
            out.copyFrom (1, b * block, buffer, 1, 0, block);
        }
        return out;
    }

    /** Services until the preview sounds (its load is on the loader's threads), without rendering. */
    bool waitForStart (AgateProcessor& p, std::uint64_t serial)
    {
        auto& preview = p.getPreview();
        const auto until = juce::Time::getMillisecondCounter() + 10000;
        while (juce::Time::getMillisecondCounter() < until)
        {
            preview.service();
            if (preview.waiting() != serial)
                return true;
            juce::Thread::sleep (1);
        }
        return false;
    }

    int firstNonZero (const juce::AudioBuffer<float>& b, int from = 0)
    {
        for (int i = from; i < b.getNumSamples(); ++i)
            if (! juce::exactlyEqual (b.getSample (0, i), 0.0f) || ! juce::exactlyEqual (b.getSample (1, i), 0.0f))
                return i;
        return -1;
    }

    engine::SampleInfo infoOf (const juce::AudioBuffer<float>& audio)
    {
        return { audio.getNumSamples(), hostRate, audio.getNumChannels(), 24, "WAV" };
    }
}

TEST_CASE ("A preview plays the file through Main at its own level, to the bit, streaming past its head", "[browser][preview]")
{
    TempFolder folder;
    const auto file = folder.dir.getChildFile ("loop.wav");
    auto audio = noise (2, 96000, 5u);
    audio.applyGain (0.5f);
    REQUIRE (writeWav (file, audio, hostRate, 24));
    const auto decoded = readAudio (file);

    AgateProcessor p;
    p.prepareToPlay (hostRate, block);
    auto& preview = p.getPreview();

    for (const auto headerKnown : { true, false })
    {
        INFO ((headerKnown ? "header read" : "header unread"));
        PreviewOptions options;
        if (headerKnown)
            options.info = infoOf (decoded);
        const auto serial = preview.previewFile (file, options);
        REQUIRE (waitForStart (p, serial));
        CHECK (preview.lastError().isEmpty());

        // Rendered faster than real time: after the first block starts the stream, the loader gets time to fill the ring.
        long allocations = 0;
        const auto blocks = 96000 / block + 4;
        juce::AudioBuffer<float> out (2, blocks * block);
        const auto head = run (p, 1, {}, &allocations);
        out.copyFrom (0, 0, head, 0, 0, block);
        out.copyFrom (1, 0, head, 1, 0, block);
        juce::Thread::sleep (400);
        const auto rest = run (p, blocks - 1, {}, &allocations);
        out.copyFrom (0, block, rest, 0, 0, rest.getNumSamples());
        out.copyFrom (1, block, rest, 1, 0, rest.getNumSamples());
        CHECK (allocations == 0);

        const auto first = firstNonZero (out);
        REQUIRE (first == 0);
        int wrong = 0;
        for (int i = 0; i < decoded.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
                wrong += juce::exactlyEqual (out.getSample (c, i), decoded.getSample (c, i) * level) ? 0 : 1;
        CHECK (wrong == 0);
        CHECK (firstNonZero (out, decoded.getNumSamples()) == -1);
        CHECK (preview.sounding() == 0);
        preview.service();
        CHECK (preview.held() == 0);
    }
}

TEST_CASE ("A new click, a stop or a host stop ends the preview with the 2 ms fade", "[browser][preview]")
{
    TempFolder folder;
    const auto a = folder.dir.getChildFile ("a.wav");
    const auto b = folder.dir.getChildFile ("b.wav");
    juce::AudioBuffer<float> dc (2, 48000);
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::fill (dc.getWritePointer (c), 0.5f, dc.getNumSamples());
    REQUIRE (writeWav (a, dc, hostRate, 32));
    auto other = dc;
    other.applyGain (-1.0f);
    REQUIRE (writeWav (b, other, hostRate, 32));

    AgateProcessor p;
    TransportHead head;
    p.setPlayHead (&head);
    p.prepareToPlay (hostRate, block);
    auto& preview = p.getPreview();
    PreviewOptions options;
    options.info = infoOf (dc);

    const auto fade = (int) std::lround (engine::PreviewVoice::stopFadeSeconds * hostRate);

    SECTION ("A new click")
    {
        REQUIRE (waitForStart (p, preview.previewFile (a, options)));
        auto out = run (p, 4);
        CHECK (juce::exactlyEqual (out.getSample (0, 100), 0.5f * level));

        REQUIRE (waitForStart (p, preview.previewFile (b, options)));
        out = run (p, 2);
        // The old one fades over 2 ms, monotonically, then the new one starts at once.
        for (int i = 1; i < fade; ++i)
            CHECK (out.getSample (0, i) <= out.getSample (0, i - 1));
        CHECK (out.getSample (0, fade - 1) >= 0.0f);
        CHECK (out.getSample (0, fade - 1) < 0.001f);
        CHECK (juce::exactlyEqual (out.getSample (0, fade), -0.5f * level));
    }

    SECTION ("A stop")
    {
        REQUIRE (waitForStart (p, preview.previewFile (a, options)));
        run (p, 2);
        preview.stop();
        const auto out = run (p, 2);
        CHECK (out.getSample (0, 0) > 0.49f * level);
        CHECK (firstNonZero (out, fade) == -1);
        CHECK (preview.sounding() == 0);
    }

    SECTION ("A host stop, and never a host that was not playing")
    {
        REQUIRE (waitForStart (p, preview.previewFile (a, options)));
        auto out = run (p, 4);
        CHECK (firstNonZero (out, 3 * block) == 3 * block);

        head.playing = true;
        out = run (p, 2);
        CHECK (firstNonZero (out, block) == block);
        head.playing = false;
        out = run (p, 2);
        CHECK (firstNonZero (out, fade) == -1);
    }

    SECTION ("Offline, no preview plays")
    {
        p.setNonRealtime (true);
        REQUIRE (waitForStart (p, preview.previewFile (a, options)));
        const auto out = run (p, 4);
        CHECK (firstNonZero (out) == -1);
        p.setNonRealtime (false);
    }

    SECTION ("The level follows the setting")
    {
        preview.setLevelDb (0.0f);
        REQUIRE (waitForStart (p, preview.previewFile (a, options)));
        const auto out = run (p, 3);
        CHECK (juce::exactlyEqual (out.getSample (0, 2 * block), 0.5f));
    }

    preview.stop();
    run (p, 2);
    preview.service();
    CHECK (preview.held() == 0);
}

TEST_CASE ("A stop during a looping zone's 100 ms release still ends within 2 ms", "[browser][preview]")
{
    TempFolder folder;
    const auto mid = folder.dir.getChildFile ("mid.wav");
    REQUIRE (writeWav (mid, noise (1, 24000, 12u), hostRate, 24));

    juce::Random rng (5);
    auto instrument = engine::newInstrument (rng);
    instrument.samples.push_back (sampleRef ("s00000002", mid));
    auto zone = zoneOf ("z00000002", "s00000002", 60);
    zone.loop.mode = engine::LoopMode::forward;
    instrument.groups[0].zones = { zone };
    const auto doc = folder.dir.getChildFile ("Loop.agate");
    REQUIRE (formats::writeDocumentFile (instrument, doc).wasOk());

    AgateProcessor p;
    p.prepareToPlay (hostRate, block);
    auto& preview = p.getPreview();
    REQUIRE (waitForStart (p, preview.previewInstrument (doc)));

    // Paced as the host would, so the loop streams; 4 s on the release starts its 100 ms fade, 380 blocks is 53 ms into it.
    const auto paced = [] (int) { juce::Thread::sleep (8); };
    const auto before = run (p, 380, paced);
    CHECK (std::abs (before.getSample (0, before.getNumSamples() - 1)) > 0.0f);

    preview.stop();
    const auto after = run (p, 2);
    const auto fade = (int) std::lround (engine::PreviewVoice::stopFadeSeconds * hostRate);
    CHECK (firstNonZero (after, fade) == -1);
}

TEST_CASE ("A preview at the key last played, and an instrument's middle-C zone", "[browser][preview]")
{
    TempFolder folder;
    const auto low = folder.dir.getChildFile ("low.wav");
    const auto mid = folder.dir.getChildFile ("mid.wav");
    auto lowAudio = noise (1, 24000, 11u);
    auto midAudio = noise (1, 24000, 12u);
    REQUIRE (writeWav (low, lowAudio, hostRate, 24));
    REQUIRE (writeWav (mid, midAudio, hostRate, 24));
    const auto midDecoded = readAudio (mid);

    AgateProcessor p;
    p.prepareToPlay (hostRate, block);
    auto& preview = p.getPreview();

    SECTION ("The key last played: an octave up plays twice as fast")
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 0);
        run (p, 1, {}, nullptr, midi);
        CHECK (preview.lastKeyPlayed() == 72);

        PreviewOptions options;
        options.pitch = PreviewOptions::Pitch::lastKey;
        options.rootKey = 60;
        options.info = infoOf (midDecoded);
        REQUIRE (waitForStart (p, preview.previewFile (mid, options)));
        const auto out = run (p, 60);
        const auto first = firstNonZero (out);
        int last = first;
        for (int i = first; i < out.getNumSamples(); ++i)
            if (! juce::exactlyEqual (out.getSample (0, i), 0.0f))
                last = i;
        CHECK (first == 0);
        CHECK (std::abs ((last + 1) - 12000) <= 32);
    }

    SECTION ("An .agate previews the zone middle C plays at velocity 100")
    {
        juce::Random rng (3);
        auto instrument = engine::newInstrument (rng);
        instrument.samples.push_back (sampleRef ("s00000001", low));
        instrument.samples.push_back (sampleRef ("s00000002", mid));
        auto zl = zoneOf ("z00000001", "s00000001", 48);
        zl.keyLo = 0;
        zl.keyHi = 59;
        auto zm = zoneOf ("z00000002", "s00000002", 60);
        zm.keyLo = 60;
        zm.keyHi = 127;
        zm.levelDb = -6.0f;
        instrument.groups[0].zones = { zl, zm };
        const auto doc = folder.dir.getChildFile ("Keys.agate");
        REQUIRE (formats::writeDocumentFile (instrument, doc).wasOk());

        const auto serial = preview.previewInstrument (doc);
        REQUIRE (waitForStart (p, serial));
        CHECK (preview.lastError().isEmpty());
        const auto out = run (p, 50);
        const auto gain = level * juce::Decibels::decibelsToGain (-6.0f);
        CHECK (firstNonZero (out) == 0);
        int wrong = 0;
        for (int i = 0; i < midDecoded.getNumSamples(); ++i)
            wrong += juce::exactlyEqual (out.getSample (0, i), midDecoded.getSample (0, i) * gain) ? 0 : 1;
        CHECK (wrong == 0);
    }

    SECTION ("A missing file or an instrument with nothing to play says why and plays nothing")
    {
        const auto serial = preview.previewFile (folder.dir.getChildFile ("gone.wav"));
        REQUIRE (waitForStart (p, serial));
        CHECK (preview.lastError().isNotEmpty());

        const auto empty = folder.dir.getChildFile ("empty.sfz");
        empty.replaceWithText ("// no region\n<control> default_path=nowhere/");
        REQUIRE (waitForStart (p, preview.previewInstrument (empty)));
        CHECK (preview.lastError().isNotEmpty());
        CHECK (firstNonZero (run (p, 4)) == -1);

        const auto gone = folder.dir.getChildFile ("gone.sfz");
        gone.replaceWithText ("<region> sample=gone.wav");
        REQUIRE (waitForStart (p, preview.previewInstrument (gone)));
        CHECK (preview.lastError().isNotEmpty());
        CHECK (firstNonZero (run (p, 4)) == -1);
    }

    SECTION ("Every instrument format previews through the shared importer")
    {
        const auto sfz = folder.dir.getChildFile ("x.sfz");
        sfz.replaceWithText ("<region> sample=mid.wav pitch_keycenter=60");
        REQUIRE (waitForStart (p, preview.previewInstrument (sfz)));
        CHECK (preview.lastError().isEmpty());
        CHECK (firstNonZero (run (p, 4)) == 0);

        // A test's reader stands in for the importer.
        preview.setInstrumentReader ([&] (const juce::File&, const juce::String&, juce::String&)
                                     {
                                         juce::Random r (4);
                                         auto i = engine::newInstrument (r);
                                         i.samples.push_back (sampleRef ("s00000002", mid));
                                         i.groups[0].zones.push_back (zoneOf ("z00000002", "s00000002", 60));
                                         return std::optional<engine::Instrument> (i);
                                     });
        REQUIRE (waitForStart (p, preview.previewInstrument (folder.dir.getChildFile ("any.dspreset"))));
        CHECK (preview.lastError().isEmpty());
        CHECK (firstNonZero (run (p, 4)) == 0);
    }
}

TEST_CASE ("The browser keeps its places, lists, reads the rows on screen, marks the instrument's files and loads", "[browser][facade]")
{
    TempFolder folder;
    const auto settings = folder.dir.getChildFile ("Agate.settings");
    myzel::plugin::settingsFile::setOverride (settings);

    const auto library = folder.dir.getChildFile ("Library");
    library.getChildFile ("Sub").createDirectory();
    const auto piano = library.getChildFile ("Piano C3.wav");
    const auto pad = library.getChildFile ("Pad.wav");
    REQUIRE (writeWav (piano, noise (1, 4800, 1u), hostRate, 16));
    REQUIRE (writeWav (pad, noise (1, 4800, 2u), hostRate, 16));
    library.getChildFile ("notes.txt").replaceWithText ("not listed");

    AgateProcessor p;
    p.prepareToPlay (hostRate, block);

    const auto pump = [] (Browser& b, const std::function<bool()>& done)
    {
        const auto until = juce::Time::getMillisecondCounter() + 10000;
        while (! done() && juce::Time::getMillisecondCounter() < until)
        {
            b.service();
            juce::Thread::sleep (2);
        }
        return done();
    };

    {
        Browser b (p);
        b.addFavourite (library);
        auto s = b.settings();
        s.autoPreview = true;
        s.levelDb = -18.0f;
        s.middleCIsC3 = false;
        b.setSettings (s);
    }

    Browser b (p);
    REQUIRE (b.places().favourites.size() == 1);
    CHECK (b.places().favourites.front() == library);
    CHECK (b.settings().autoPreview);
    CHECK (juce::exactlyEqual (b.settings().levelDb, -18.0f));
    CHECK_FALSE (b.settings().middleCIsC3);
    auto s = b.settings();
    s.middleCIsC3 = true;
    b.setSettings (s);

    b.open (library);
    REQUIRE (pump (b, [&] { return b.finished(); }));
    REQUIRE (b.entries().size() == 3);
    CHECK (b.entries()[0].kind == formats::browser::FileKind::folder);
    CHECK (b.entries()[1].file == pad);
    CHECK (b.entries()[2].file == piano);

    b.setVisibleRows (0, 10);
    REQUIRE (pump (b, [&] { return b.info (piano).has_value() && b.info (pad).has_value(); }));
    CHECK (b.info (piano)->rootKey == 60);
    CHECK (b.info (piano)->rootSource == formats::browser::Source::name);
    CHECK_FALSE (b.info (pad)->rootKey.has_value());

    b.search ("C3");
    REQUIRE (pump (b, [&] { return b.finished(); }));
    REQUIRE (b.entries().size() == 1);
    CHECK (b.entries()[0].file == piano);

    juce::Random rng (9);
    auto instrument = engine::newInstrument (rng);
    instrument.samples.push_back (sampleRef ("s00000001", piano));
    instrument.groups[0].zones.push_back (zoneOf ("z00000001", "s00000001", 60));
    engine::assignHandles (instrument);
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));
    CHECK (b.usedByInstrument (piano));
    CHECK_FALSE (b.usedByInstrument (pad));

    CHECK (b.load (pad).failed());
    const auto doc = folder.dir.getChildFile ("Saved.agate");
    REQUIRE (formats::writeDocumentFile (instrument, doc).wasOk());
    CHECK (b.load (doc).wasOk());
    CHECK (b.places().recentInstruments.front() == doc);

    // Auto-preview plays the selection.
    b.select (pad);
    REQUIRE (pump (b, [&] { p.getPreview().service(); return p.getPreview().waiting() == 0; }));
    CHECK (b.places().recentFiles.front() == pad);
    b.stopPreview();

    myzel::plugin::settingsFile::setOverride (juce::File());
}

TEST_CASE ("Two browsers open at once keep each other's places; recent files are written at most once a second", "[browser][facade]")
{
    TempFolder folder;
    const auto settings = folder.dir.getChildFile ("Agate.settings");
    myzel::plugin::settingsFile::setOverride (settings);
    const auto library = folder.dir.getChildFile ("Library");
    library.createDirectory();
    const auto wav = library.getChildFile ("Pad.wav");
    REQUIRE (writeWav (wav, noise (1, 4800, 3u), hostRate, 16));

    AgateProcessor pa, pb;
    pa.prepareToPlay (hostRate, block);
    pb.prepareToPlay (hostRate, block);
    {
        Browser a (pa), b (pb);
        a.addFavourite (library);

        const auto written = settings.loadFileAsString();
        b.preview (wav);
        b.preview (wav);
        CHECK (settings.loadFileAsString() == written);    // pending, not written per click
        CHECK (b.places().recentFiles.front() == wav);

        b.flushPlaces();
        Browser c (pa);
        CHECK (c.places().favourites.size() == 1);
        REQUIRE_FALSE (c.places().recentFiles.empty());
        CHECK (c.places().recentFiles.front() == wav);

        // b's next change keeps a's favourite, and a's removal keeps b's recent file.
        b.addFavourite (folder.dir);
        a.removeFavourite (library);
        c.reloadSettings();
        CHECK (c.places().favourites == std::vector<juce::File> { folder.dir });
        CHECK (c.places().recentFiles.front() == wav);
        b.stopPreview();
    }

    myzel::plugin::settingsFile::setOverride (juce::File());
}

TEST_CASE ("Listening: previews cut by a new click, a stop, and at the key last played", "[.listening][browser]")
{
    const auto out = juce::SystemStats::getEnvironmentVariable ("AGATE_LISTENING_DIR", {});
    if (out.isEmpty())
        SKIP ("AGATE_LISTENING_DIR names the folder");
    const juce::File dir (out);
    dir.createDirectory();

    TempFolder folder;
    const auto tone = [&] (const juce::String& name, double hz)
    {
        juce::AudioBuffer<float> a (2, (int) (2 * hostRate));
        for (int i = 0; i < a.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
                a.setSample (c, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / hostRate));
        const auto f = folder.dir.getChildFile (name);
        REQUIRE (writeWav (f, a, hostRate, 24));
        return std::pair { f, infoOf (a) };
    };
    const auto [a, ai] = tone ("a.wav", 440.0);
    const auto [b, bi] = tone ("b.wav", 330.0);

    AgateProcessor p;
    p.prepareToPlay (hostRate, block);
    auto& preview = p.getPreview();
    preview.setLevelDb (0.0f);
    PreviewOptions oa, ob;
    oa.info = ai;
    ob.info = bi;

    const auto save = [&] (const juce::String& name, const juce::AudioBuffer<float>& audio)
    {
        REQUIRE (writeWav (dir.getChildFile (name), audio, hostRate, 24));
    };

    // Clicks every 0.25 s alternating two tones: each change fades the old one over 2 ms.
    save ("new-click-fades.wav", run (p, (int) (2 * hostRate) / block, [&] (int i)
                                      {
                                          if (i % 24 == 0)
                                              waitForStart (p, preview.previewFile ((i / 24) % 2 == 0 ? a : b, (i / 24) % 2 == 0 ? oa : ob));
                                      }));
    preview.stop();
    run (p, 2);

    // A stop half a second in.
    save ("stop-fades.wav", run (p, (int) hostRate / block, [&] (int i)
                                 {
                                     if (i == 0)
                                         waitForStart (p, preview.previewFile (a, oa));
                                     if (i == 47)
                                         preview.stop();
                                 }));

    // The key last played: A4 at root 60 played at 67, a fifth up.
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100), 0);
    run (p, 1, {}, nullptr, midi);
    auto ol = oa;
    ol.pitch = PreviewOptions::Pitch::lastKey;
    ol.rootKey = 60;
    REQUIRE (waitForStart (p, preview.previewFile (a, ol)));
    // Paced, so the loader keeps ahead of a voice reading 1.5 times faster than real time.
    save ("last-key-a-fifth-up.wav", run (p, (int) hostRate / block, [] (int) { juce::Thread::sleep (8); }));
}

TEST_CASE ("Gate 13: a late preview is read again unless the machine is known to be quiet", "[browser][gates]")
{
    using Rule = agate::measure::LatencyRule;
    const auto unknown = std::numeric_limits<double>::quiet_NaN();

    CHECK_FALSE (Rule::readAgain (49.0, unknown, 1));       // within the limit counts at any load
    CHECK_FALSE (Rule::readAgain (49.0, 9.0, 1));
    CHECK_FALSE (Rule::readAgain (60.0, 1.0, 1));           // late on a quiet machine fails at once
    CHECK_FALSE (Rule::isVoid (60.0, 1.0));
    CHECK (Rule::readAgain (60.0, 3.0, 1));
    CHECK (Rule::isVoid (60.0, 3.0));

    // Windows tells no load: read again, then it fails, never void.
    CHECK (Rule::readAgain (60.0, unknown, 1));
    CHECK (Rule::readAgain (60.0, unknown, 3));
    CHECK_FALSE (Rule::readAgain (60.0, unknown, 4));
    CHECK_FALSE (Rule::isVoid (60.0, unknown));
}

TEST_CASE ("Gate 13: the browser's back end", "[browser][gates][paced]")
{
    measure::Options o;
    o.quick = true;
    const auto rows = measure::browser (o);
    for (const auto& r : rows)
    {
        if (r.verdict == measure::Verdict::notGated)
            WARN (measure::describe (r));
        INFO (measure::describe (r));
        CHECK (r.verdict != measure::Verdict::fail);
    }
}
