// The areas together through the processor: the real player, voice DSP, stream and engine under an
// instrument built in code from files on disk (src/dsp/engine/INTERFACES.md; src/plugin/NOTES.md,
// Instrument). The gates' full grids are AgateMeasure's; these are the end-to-end checks.

#include "support/InstrumentRig.h"

#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <clap/events.h>

#include <cstdlib>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr double hostRate = 48000.0;

    /** A stereo file of noise at −6 dBFS, with a stretch of exact zeros in the middle. */
    juce::AudioBuffer<float> testSignal (int frames, unsigned seed)
    {
        auto audio = noise (2, frames, seed);
        audio.applyGain (0.5f);
        audio.clear (frames / 2, std::min (64, frames / 2));
        return audio;
    }

    engine::Instrument oneZone (const juce::File& file, int rootKey)
    {
        juce::Random rng (7);
        auto instrument = engine::newInstrument (rng);
        instrument.samples.push_back (sampleRef ("s00000001", file));
        instrument.groups[0].zones.push_back (zoneOf ("z00000001", "s00000001", rootKey));
        engine::assignHandles (instrument);
        return instrument;
    }

    /** Key switches 24 and 25 (mode last, default 24): group A on 24 plays fileA, group B on 25 fileB, both at root 60. */
    engine::Instrument keySwitched (const juce::File& fileA, const juce::File& fileB)
    {
        auto instrument = oneZone (fileA, 60);
        instrument.voice.keySwitch = engine::KeySwitchRange { 24, 25, 24, {} };
        instrument.groups[0].rules.keySwitch = engine::KeySwitchRule { 24, 24, engine::KeySwitchMode::last };

        engine::Group b;
        b.id = "g00000002";
        b.name = "B";
        b.rules.keySwitch = engine::KeySwitchRule { 25, 25, engine::KeySwitchMode::last };
        b.zones.push_back (zoneOf ("z00000002", "s00000002", 60));
        instrument.groups.push_back (b);
        instrument.samples.push_back (sampleRef ("s00000002", fileB));

        engine::assignHandles (instrument);
        return instrument;
    }

    /** Whether note 60 at full velocity plays `expected` to the bit from its first sample. */
    bool playsFile (AgateProcessor& p, const juce::AudioBuffer<float>& expected)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
        const auto out = render (p, midi, 4000, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4000; ++i)
                if (! juce::exactlyEqual (out.getSample (c, i), expected.getSample (c, i)))
                    return false;
        return true;
    }

    juce::String documentIn (const juce::MemoryBlock& state)
    {
        return treeOf (state).getChildWithName (stateKeys::instrument)[formats::session::documentProperty].toString();
    }

    void setStreaming (AgateProcessor& p, bool streaming)
    {
        stream::StreamSettings s;
        s.loadIntoRam = ! streaming;
        s.preloadFrames = 4096;
        p.getInstrumentHost().setStreamSettings (s);
    }

    /** Collects what the processor sends to a CLAP host. */
    struct OutputQueue
    {
        std::vector<clap_event_note> notes;
        clap_output_events events { this, [] (const clap_output_events* list, const clap_event_header_t* e)
                                    {
                                        if (e->type == CLAP_EVENT_NOTE_END)
                                            static_cast<OutputQueue*> (list->ctx)->notes.push_back (*reinterpret_cast<const clap_event_note*> (e));
                                        return true;
                                    } };
    };

    clap_event_note clapNote (uint16_t type, int time, int32_t id, int16_t key, double velocity = 1.0)
    {
        clap_event_note e {};
        e.header = { sizeof (clap_event_note), (uint32_t) time, CLAP_CORE_EVENT_SPACE_ID, type, 0 };
        e.note_id = id;
        e.port_index = 0;
        e.channel = 0;
        e.key = key;
        e.velocity = velocity;
        return e;
    }

    double rms (const juce::AudioBuffer<float>& b, int channel, int start, int n)
    {
        double sum = 0.0;
        for (int i = start; i < start + n; ++i)
            sum += (double) b.getSample (channel, i) * b.getSample (channel, i);
        return std::sqrt (sum / std::max (1, n));
    }
} // namespace

TEST_CASE ("Integration: a zone at its root plays its file to the bit, resident and streaming", "[integration][identity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto bits = GENERATE (16, 24, 32);
    const auto file = temp.dir.getChildFile ("identity-" + juce::String (bits) + ".wav");
    REQUIRE (writeWav (file, testSignal (30000, (unsigned) bits), hostRate, bits));
    const auto decoded = readAudio (file);

    for (const auto streaming : { false, true })
        for (const auto blockSize : { 7, 64, 512 })
        {
            INFO ((streaming ? "streaming" : "resident") << ", " << bits << "-bit, block " << blockSize);

            AgateProcessor p;
            p.prepareToPlay (hostRate, blockSize);
            // Offline a streaming voice waits for its data; the render tier reads plane E at r = 1 as every tier does.
            p.setNonRealtime (streaming);
            setStreaming (p, streaming);
            p.setInstrumentData (oneZone (file, 60), {});
            REQUIRE (waitUntilSettled (p));

            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
            const auto total = decoded.getNumSamples() + 2000;
            const auto out = render (p, midi, total, blockSize);

            int wrong = 0, firstWrong = -1;
            for (int i = 0; i < total; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    const auto expected = i < decoded.getNumSamples() ? decoded.getSample (c, i) : 0.0f;
                    const auto got = out.getSample (c, i);
                    if (! juce::exactlyEqual (got, expected) || std::signbit (got) != std::signbit (expected))
                    {
                        if (firstWrong < 0)
                            firstWrong = i;
                        ++wrong;
                    }
                }

            INFO ("first wrong sample " << firstWrong);
            CHECK (wrong == 0);
            CHECK (p.getTelemetry().underruns.load() == 0);
        }
}

TEST_CASE ("Integration: an offline render waits for the instrument, whatever the message thread does", "[integration][offline]")
{
    // Review M1b: a bounce started right after a load rendered silence until the message thread had run.
    TempFolder folder;
    const auto wav = folder.dir.getChildFile ("long.wav");
    REQUIRE (writeWav (wav, testSignal (48000 * 5, 41u), hostRate, 24));

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);

    const auto bounce = [&] (bool settledFirst, std::uint64_t* revision = nullptr)
    {
        AgateProcessor p;
        REQUIRE (p.setBusesLayout (layout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        p.setNonRealtime (true);
        p.prepareToPlay (hostRate, 512);
        setStreaming (p, true);
        p.setInstrumentData (oneZone (wav, 60), {});
        if (settledFirst)
            REQUIRE (waitUntilSettled (p));

        // Nothing services the host here: the render settles the instrument itself.
        auto out = render (p, midi, 48000, 512);
        if (revision != nullptr)
            *revision = p.getInstrumentHost().revision();
        return out;
    };

    std::uint64_t revision = 0;
    const auto unserviced = bounce (false, &revision);
    const auto settled = bounce (true);

    CHECK (revision > 0);
    CHECK (rms (unserviced, 0, 0, 48000) > 0.1);
    CHECK (firstDifference (unserviced, settled) < 0);
}

TEST_CASE ("Integration: the session's document loads the instrument, and a reload saves the same bytes", "[integration][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto file = temp.dir.getChildFile ("state.wav");
    REQUIRE (writeWav (file, testSignal (20000, 3u), hostRate, 24));
    const auto decoded = readAudio (file);

    juce::MemoryBlock saved;
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (oneZone (file, 60), {});
        REQUIRE (waitUntilSettled (p));
        CHECK (p.getInstrument()[formats::session::documentProperty].toString().contains ("\"format\": \"agate\""));
        saved = stateOf (p);
    }

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    restore (q, saved);
    REQUIRE (waitUntilSettled (q));
    CHECK (q.getInstrumentData().groups.size() == 1);
    CHECK (stateOf (q) == saved);

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
    const auto out = render (q, midi, 4000, 256);
    for (int i = 0; i < 4000; ++i)
        REQUIRE (juce::exactlyEqual (out.getSample (0, i), decoded.getSample (0, i)));
}

TEST_CASE ("Integration: the latched key switch is saved with the instrument and plays after a restore", "[integration][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto fileA = temp.dir.getChildFile ("a.wav");
    const auto fileB = temp.dir.getChildFile ("b.wav");
    REQUIRE (writeWav (fileA, testSignal (20000, 6u), hostRate, 24));
    REQUIRE (writeWav (fileB, testSignal (20000, 7u), hostRate, 24));
    const auto decodedA = readAudio (fileA);
    const auto decodedB = readAudio (fileB);
    const auto document = temp.dir.getChildFile ("Switched.agate");

    juce::MemoryBlock saved;
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (keySwitched (fileA, fileB), {});
        REQUIRE (waitUntilSettled (p));
        CHECK_FALSE (documentIn (stateOf (p)).contains ("latched"));

        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 25, (juce::uint8) 100), 0);
        midi.addEvent (juce::MidiMessage::noteOff (1, 25), 10);
        render (p, midi, 512, 256);

        saved = stateOf (p);
        CHECK (documentIn (saved).contains ("\"latched\": 25"));
        CHECK (stateOf (p) == saved);
        REQUIRE (p.saveInstrumentFile (document).wasOk());
        CHECK (document.loadFileAsString().contains ("\"latched\": 25"));
    }

    SECTION ("the session")
    {
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        restore (q, saved);
        REQUIRE (waitUntilSettled (q));
        CHECK (stateOf (q) == saved);

        // A host's reset after the restore keeps the articulation.
        q.reset();
        CHECK (playsFile (q, decodedB));
        CHECK (stateOf (q) == saved);
    }

    SECTION ("the document")
    {
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        q.loadInstrumentFile (document);
        REQUIRE (waitUntilSettled (q));
        CHECK (playsFile (q, decodedB));
        CHECK (documentIn (stateOf (q)).contains ("\"latched\": 25"));
    }

    SECTION ("a key switch pressed after the restore is the one saved next")
    {
        AgateProcessor q;
        q.prepareToPlay (hostRate, 256);
        restore (q, saved);
        REQUIRE (waitUntilSettled (q));

        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 24, (juce::uint8) 100), 0);
        render (q, midi, 512, 256);
        CHECK_FALSE (documentIn (stateOf (q)).contains ("latched"));

        AgateProcessor r;
        r.prepareToPlay (hostRate, 256);
        restore (r, stateOf (q));
        REQUIRE (waitUntilSettled (r));
        CHECK (playsFile (r, decodedA));
    }
}

TEST_CASE ("Integration: a state saved before the latch was saved loads with keySwitchDefault", "[integration][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto fileA = temp.dir.getChildFile ("a.wav");
    const auto fileB = temp.dir.getChildFile ("b.wav");
    REQUIRE (writeWav (fileA, testSignal (20000, 8u), hostRate, 24));
    REQUIRE (writeWav (fileB, testSignal (20000, 9u), hostRate, 24));
    const auto decodedA = readAudio (fileA);

    // B latched when the session was saved; a build before this change wrote the same document without the latch.
    auto state = [&]
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (keySwitched (fileA, fileB), {});
        REQUIRE (waitUntilSettled (p));

        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 25, (juce::uint8) 100), 0);
        render (p, midi, 512, 256);
        return treeOf (stateOf (p));
    }();

    auto child = state.getChildWithName (stateKeys::instrument);
    auto read = formats::readDocument (child[formats::session::documentProperty].toString());
    REQUIRE (read.result.wasOk());
    REQUIRE (read.instrument.voice.keySwitch.has_value());
    CHECK (read.instrument.voice.keySwitch->latched == 25);
    read.instrument.voice.keySwitch->latched.reset();
    const auto older = formats::writeDocument (read.instrument);
    REQUIRE_FALSE (older.contains ("latched"));
    child.setProperty (formats::session::documentProperty, older, nullptr);
    const auto olderState = save (state);

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    restore (q, olderState);
    REQUIRE (waitUntilSettled (q));
    CHECK (stateOf (q) == olderState);
    CHECK (playsFile (q, decodedA));
}

TEST_CASE ("Integration: an .agate file opens, sets the parameters from its globals and plays", "[integration][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto wav = temp.dir.getChildFile ("samples/file.wav");
    wav.getParentDirectory().createDirectory();
    REQUIRE (writeWav (wav, testSignal (20000, 4u), hostRate, 24));

    const auto document = temp.dir.getChildFile ("Instrument.agate");
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, 256);
        p.setInstrumentData (oneZone (wav, 60), {});
        REQUIRE (waitUntilSettled (p));
        setParam (p, params::ampRelease, 420.0f);
        REQUIRE (p.saveInstrumentFile (document).wasOk());
        REQUIRE (waitUntilSettled (p));
    }

    // Moved with its samples: found by the path relative to the document.
    const auto moved = temp.dir.getChildFile ("moved");
    REQUIRE (temp.dir.getChildFile ("samples").copyDirectoryTo (moved.getChildFile ("samples")));
    REQUIRE (document.copyFileTo (moved.getChildFile ("Instrument.agate")));
    REQUIRE (temp.dir.getChildFile ("samples").deleteRecursively());

    AgateProcessor q;
    q.prepareToPlay (hostRate, 256);
    q.loadInstrumentFile (moved.getChildFile ("Instrument.agate"));
    REQUIRE (waitUntilSettled (q));

    CHECK_THAT (plainValue (q, params::ampRelease), Catch::Matchers::WithinRel (420.0f, 1.0e-4f));    // through the normalised value, as a host stores it
    REQUIRE (q.getInstrumentHost().sampleLocations().size() == 1);
    CHECK (q.getInstrumentHost().sampleLocations()[0].status == formats::SampleStatus::found);
    CHECK (q.getInstrument()[formats::session::documentPathProperty].toString() == moved.getChildFile ("Instrument.agate").getFullPathName());

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
    const auto out = render (q, midi, 4000, 256);
    CHECK (rms (out, 0, 0, 4000) > 0.1);
}

TEST_CASE ("Integration: a missing sample leaves its zone silent and marked, and the rest plays", "[integration][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto present = temp.dir.getChildFile ("present.wav");
    REQUIRE (writeWav (present, testSignal (20000, 5u), hostRate, 24));

    auto instrument = oneZone (present, 60);
    instrument.groups[0].zones[0].keyHi = 63;
    instrument.samples.push_back (sampleRef ("s00000002", temp.dir.getChildFile ("gone.wav")));
    auto gone = zoneOf ("z00000002", "s00000002", 64);
    gone.keyLo = 64;
    instrument.groups[0].zones.push_back (gone);
    engine::assignHandles (instrument);

    AgateProcessor p;
    p.prepareToPlay (hostRate, 128);
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));

    const auto applied = p.getInstrumentData();
    const auto& zones = applied.groups[0].zones;
    CHECK_FALSE (zones[0].missing);
    CHECK (zones[1].missing);

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 70, (juce::uint8) 100), 0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 2000);
    const auto out = render (p, midi, 6000, 128);
    CHECK (juce::exactlyEqual (rms (out, 0, 0, 2000), 0.0));
    CHECK (rms (out, 0, 2000, 4000) > 0.05);
}

TEST_CASE ("Integration: CLAP note IDs, a tuning expression at the note-on, chokes and note end", "[integration][clap]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto file = temp.dir.getChildFile ("clap.wav");
    REQUIRE (writeWav (file, testSignal (48000, 6u), hostRate, 24));

    auto make = [&]
    {
        auto p = std::make_unique<AgateProcessor>();
        p->prepareToPlay (hostRate, 256);
        p->setInstrumentData (oneZone (file, 60), {});
        REQUIRE (waitUntilSettled (*p));
        return p;
    };

    auto block = [] (AgateProcessor& p)
    {
        juce::AudioBuffer<float> b (2, 256);
        juce::MidiBuffer none;
        p.processBlock (b, none);
        return b;
    };

    SECTION ("a tuning of +12 at the note-on's sample sounds as the key an octave up, from the first sample")
    {
        auto a = make();
        auto b = make();

        const auto onA = clapNote (CLAP_EVENT_NOTE_ON, 10, 42, 60);
        a->handleDirectEvent (&onA.header, 0);
        clap_event_note_expression tune {};
        tune.header = { sizeof (tune), 10, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_EXPRESSION, 0 };
        tune.expression_id = CLAP_NOTE_EXPRESSION_TUNING;
        tune.note_id = 42;
        tune.port_index = 0;
        tune.channel = 0;
        tune.key = 60;
        tune.value = 12.0;
        a->handleDirectEvent (&tune.header, 0);

        const auto onB = clapNote (CLAP_EVENT_NOTE_ON, 10, 7, 72);
        b->handleDirectEvent (&onB.header, 0);

        for (int i = 0; i < 20; ++i)
        {
            const auto x = block (*a);
            const auto y = block (*b);
            INFO ("block " << i);
            REQUIRE (firstDifference (x, y) == -1);
        }
    }

    SECTION ("a choke by note ID ends the voice within its fade, and the host hears NOTE_END for that ID")
    {
        auto p = make();
        const auto on = clapNote (CLAP_EVENT_NOTE_ON, 0, 42, 60);
        p->handleDirectEvent (&on.header, 0);
        const auto other = clapNote (CLAP_EVENT_NOTE_ON, 0, 43, 64);
        p->handleDirectEvent (&other.header, 0);
        block (*p);
        CHECK (p->getTelemetry().activeVoices.load() == 2);

        auto choke = clapNote (CLAP_EVENT_NOTE_CHOKE, 5, 42, -1);
        choke.channel = -1;
        p->handleDirectEvent (&choke.header, 0);

        OutputQueue queue;
        for (int i = 0; i < 4 && queue.notes.empty(); ++i)
        {
            block (*p);
            p->addOutboundEventsToQueue (&queue.events, {}, 0);
        }

        REQUIRE (queue.notes.size() == 1);
        CHECK (queue.notes[0].note_id == 42);
        CHECK (queue.notes[0].key == 60);
        CHECK (p->getTelemetry().activeVoices.load() == 1);
    }

    SECTION ("per-note macro modulation reaches only its note")
    {
        // Macro 1 → Pitch +12 st; one note plays, and the host modulates note `target` by the full range.
        auto renderNote = [&] (std::int32_t target)
        {
            auto instrument = oneZone (file, 60);
            auto& slot = instrument.matrix[0];
            slot.source.source = engine::ModSource::macro;
            slot.source.number = 1;
            slot.target = engine::ModTarget::pitch;
            slot.amount = 12.0f;

            AgateProcessor p;
            p.prepareToPlay (hostRate, 256);
            p.setInstrumentData (instrument, {});
            REQUIRE (waitUntilSettled (p));

            const auto on = clapNote (CLAP_EVENT_NOTE_ON, 0, 2, 67);
            p.handleDirectEvent (&on.header, 0);
            block (p);

            if (target >= 0)
                if (auto* macro = dynamic_cast<MacroParameter*> (p.getState().getParameter (params::macro1)))
                    macro->applyPolyphonicModulation (target, 0, 0, -1, 100.0);

            juce::AudioBuffer<float> out (2, 256 * 40);
            for (int i = 0; i < 40; ++i)
            {
                const auto x = block (p);
                for (int c = 0; c < 2; ++c)
                    out.copyFrom (c, i * 256, x, c, 0, 256);
            }
            return out;
        };

        const auto plain = renderNote (-1);
        CHECK (firstDifference (plain, renderNote (1)) == -1);
        CHECK (firstDifference (plain, renderNote (2)) >= 0);
    }
}
