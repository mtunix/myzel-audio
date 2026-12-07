// The audio thread allocates nothing: every operator new on the calling thread is counted while
// processBlock runs (CLAUDE.md, "Audio thread").

#include "common/testing/Allocations.h"
#include "support/InstrumentRig.h"

#include "dsp/engine/InstrumentModel.h"

#include <catch2/catch_test_macros.hpp>

#include <clap/events.h>

#include <random>

using namespace agate;
using namespace agate::testing;

TEST_CASE ("Allocation: the counter sees an allocation", "[processor][realtime]")
{
    // Guards the test below against a counter that never counts (a build that bypasses the replacement).
    // Through a volatile pointer: the compiler may drop a new/delete pair it can see whole.
    static int* volatile sink = nullptr;
    long counted = 0;
    {
        const myzel::testing::CountAllocations count;
        sink = new int (3);
        counted = count.count();
    }
    delete sink;
    CHECK (counted == 1);
}

TEST_CASE ("Allocation: processBlock allocates nothing while notes arrive and every parameter is automated", "[processor][realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto& record : { juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo() })
        for (const auto aux : { 0u, 0xffu })
        {
            AgateProcessor p;
            REQUIRE (p.setBusesLayout (layout (record, juce::AudioChannelSet::stereo(), aux)));
            p.prepareToPlay (48000.0, 4096);

            const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            auto buffer = noise (channels, 4096, 5u);
            std::mt19937 rng (17u);
            std::uniform_real_distribution<float> unit (0.0f, 1.0f);
            std::uniform_int_distribution<int> length (1, 4096);
            const auto& parameters = p.getParameters();

            long counted = 0;
            for (int block = 0; block < 200; ++block)
            {
                // Parameter changes and the MIDI buffer come from the host's side, outside the count.
                for (int k = 0; k < 3; ++k)
                    parameters[(int) (unit (rng) * (float) parameters.size()) % parameters.size()]->setValueNotifyingHost (unit (rng));

                const auto n = length (rng);
                auto midi = busyMidi (n, (unsigned) block);
                juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), 0, n);

                const myzel::testing::CountAllocations count;
                p.processBlock (view, midi);
                counted += count.count();
            }

            INFO ("record " << record.getDescription() << ", aux mask " << (int) aux);
            CHECK (counted == 0);
        }
}

TEST_CASE ("Allocation: with an instrument loaded, playing, streaming, CLAP events and per-note modulation allocate nothing", "[processor][realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    const auto file = temp.dir.getChildFile ("allocation.wav");
    REQUIRE (writeWav (file, noise (2, 96000, 9u), 44100.0, 24));

    juce::Random ids (3);
    auto instrument = engine::newInstrument (ids);
    instrument.samples.push_back (sampleRef ("s00000001", file));
    auto zone = zoneOf ("z00000001", "s00000001", 60);
    zone.loop.mode = engine::LoopMode::forward;
    zone.loop.start = 20000;
    zone.loop.end = 90000;
    zone.loop.crossfade = 4000;
    instrument.groups[0].zones.push_back (zone);
    instrument.matrix[0].source.source = engine::ModSource::macro;
    instrument.matrix[0].source.number = 1;
    instrument.matrix[0].target = engine::ModTarget::pitch;
    instrument.matrix[0].amount = 2.0f;
    engine::assignHandles (instrument);

    for (const auto streaming : { false, true })
    {
        INFO ((streaming ? "streaming" : "resident"));

        AgateProcessor p;
        p.prepareToPlay (48000.0, 512);
        stream::StreamSettings settings;
        settings.loadIntoRam = ! streaming;
        settings.preloadFrames = 4096;
        p.getInstrumentHost().setStreamSettings (settings);
        p.setInstrumentData (instrument, {});
        REQUIRE (waitUntilSettled (p));

        auto* macro = dynamic_cast<MacroParameter*> (p.getState().getParameter (params::macro1));
        REQUIRE (macro != nullptr);

        juce::AudioBuffer<float> buffer (2, 512);
        std::mt19937 rng (23u);
        std::uniform_int_distribution<int> length (1, 512);

        long counted = 0;
        for (int block = 0; block < 400; ++block)
        {
            const auto n = length (rng);
            auto midi = busyMidi (n, (unsigned) block);
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, 0, n);

            clap_event_note note {};
            note.header = { sizeof (note), 0, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) (block % 2 == 0 ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
            note.note_id = block / 2;
            note.channel = 0;
            note.key = (int16_t) (48 + block % 24);
            note.velocity = 0.8;

            clap_event_note_expression expression {};
            expression.header = { sizeof (expression), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_EXPRESSION, 0 };
            expression.expression_id = CLAP_NOTE_EXPRESSION_TUNING;
            expression.note_id = block / 2;
            expression.channel = 0;
            expression.key = note.key;
            expression.value = 0.5;

            const myzel::testing::CountAllocations count;
            p.handleDirectEvent (&note.header, 0);
            p.handleDirectEvent (&expression.header, 0);
            macro->applyPolyphonicModulation (block / 2, 0, 0, note.key, 30.0);
            macro->applyMonophonicModulation (10.0);
            p.processBlock (view, midi);
            counted += count.count();
        }

        CHECK (counted == 0);
        // The loop runs far faster than real time, so a streaming voice may outrun its loader here.
        if (! streaming)
            CHECK (p.getTelemetry().underruns.load() == 0);
    }
}
