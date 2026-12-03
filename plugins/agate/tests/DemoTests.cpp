// A demo instrument from the committed VSCO excerpts (tests/corpus), played through the processor:
// three groups on three MIDI channels, loops, velocity layers, a one-shot, files at 44.1 kHz under a
// 48 kHz host. Set AGATE_DEMO_WAV to a path to keep the real-time render for listening.

#include "support/InstrumentRig.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <tuple>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr double hostRate = 48000.0;
    constexpr double fileRate = 44100.0;

    juce::File corpus (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

    engine::Zone loopedZone (const juce::String& id, const juce::String& sample, int root, int keyLo, int keyHi)
    {
        auto z = zoneOf (id, sample, root);
        z.keyLo = keyLo;
        z.keyHi = keyHi;
        z.loop.mode = engine::LoopMode::forward;
        z.loop.start = (std::int64_t) (1.0 * fileRate);
        z.loop.end = (std::int64_t) (2.7 * fileRate);
        z.loop.crossfade = (std::int64_t) (0.3 * fileRate);
        z.loop.crossfadeShape = engine::LoopCrossfadeShape::equalPower;
        return z;
    }

    engine::Instrument demoInstrument()
    {
        juce::Random rng (2026);
        auto instrument = engine::newInstrument (rng);
        instrument.meta.name = "Corpus ensemble";

        const std::pair<const char*, const char*> files[] {
            { "s00000001", "vsco-PSBassoon_A#1_v2_1.flac" },
            { "s00000002", "vsco-ViolaEns_susvib_B2_v2_1.flac" },
            { "s00000003", "vsco-LLVln_ArcoVib_G4_f.flac" },
            { "s00000004", "vsco-Sum_SHTrumpet_sus_C3_v1_rr1.flac" },
            { "s00000005", "vsco-Sum_SHTrumpet_sus_C3_v3_rr1.flac" },
            { "s00000006", "vsco-UR1_C3_f_RR2.flac" },
        };
        for (const auto& [id, name] : files)
            instrument.samples.push_back (sampleRef (id, corpus (name)));

        // Roots are the corpus's labels (tests/corpus/excerpts.tsv).
        auto& ensemble = instrument.groups[0];
        ensemble.name = "Ensemble";
        ensemble.levelDb = -1.0f;
        ensemble.rules.channel = engine::IntRange { 1, 1 };
        ensemble.offsets.envTime[0][4] = 0.6f;
        ensemble.zones.push_back (loopedZone ("z00000001", "s00000001", 46, 0, 50));
        ensemble.zones.push_back (loopedZone ("z00000002", "s00000002", 59, 51, 62));
        ensemble.zones.push_back (loopedZone ("z00000003", "s00000003", 67, 63, 127));

        engine::Group trumpet;
        trumpet.id = "g00000002";
        trumpet.name = "Trumpet";
        trumpet.levelDb = 0.0f;
        trumpet.pan = 0.25f;
        trumpet.output = 1;                 // Out 2, off in this layout: it plays through Main
        trumpet.rules.channel = engine::IntRange { 2, 2 };
        trumpet.offsets.envTime[0][4] = 0.3f;
        auto soft = loopedZone ("z00000004", "s00000004", 60, 48, 84);
        soft.velHi = 90;
        auto loud = loopedZone ("z00000005", "s00000005", 60, 48, 84);
        loud.velLo = 91;
        trumpet.zones = { soft, loud };
        instrument.groups.push_back (trumpet);

        engine::Group piano;
        piano.id = "g00000003";
        piano.name = "Upright";
        piano.levelDb = -2.0f;
        piano.pan = -0.25f;
        piano.rules.channel = engine::IntRange { 3, 3 };
        auto key = zoneOf ("z00000006", "s00000006", 48);
        key.keyLo = 24;
        key.keyHi = 96;
        key.oneShot = true;
        piano.zones.push_back (key);
        instrument.groups.push_back (piano);

        engine::assignHandles (instrument);
        return instrument;
    }

    int at (double seconds) { return (int) std::lround (seconds * hostRate); }

    /** Five chords with a bass, a trumpet line over them with a bend, piano arpeggios; all released by 12.6 s. */
    juce::MidiBuffer phrase()
    {
        juce::MidiBuffer midi;
        auto note = [&] (int channel, int key, int velocity, double on, double off)
        {
            midi.addEvent (juce::MidiMessage::noteOn (channel, key, (juce::uint8) velocity), at (on));
            midi.addEvent (juce::MidiMessage::noteOff (channel, key), at (off));
        };

        const int chords[][4] { { 38, 57, 66, 69 }, { 35, 54, 66, 71 }, { 31, 55, 67, 71 }, { 33, 57, 64, 73 }, { 38, 57, 66, 74 } };
        for (int c = 0; c < 5; ++c)
            for (int i = 0; i < 4; ++i)
                note (1, chords[c][i], 70 + 8 * i, 2.4 * c + 0.01 * i, c == 4 ? 12.0 : 2.4 * (c + 1) - 0.05);

        const std::tuple<int, int, double, double> line[] {
            { 69, 80, 0.6, 1.8 }, { 71, 96, 1.8, 2.4 }, { 74, 100, 2.4, 4.2 }, { 73, 84, 4.2, 4.8 },
            { 71, 92, 4.8, 6.6 }, { 67, 76, 6.6, 7.2 }, { 69, 104, 7.2, 9.2 }, { 73, 88, 9.6, 10.6 }, { 74, 110, 10.6, 12.2 },
        };
        for (const auto& [key, velocity, on, off] : line)
            note (2, key, velocity, on, off);

        for (int i = 0; i <= 16; ++i)
            midi.addEvent (juce::MidiMessage::pitchWheel (2, 8192 + (int) (900.0 * std::sin (i * 0.4))), at (10.6 + 0.1 * i));

        for (int c = 0; c < 5; ++c)
            for (int i = 0; i < 4; ++i)
                note (3, chords[c][i] + 12, 60 + 10 * i, 2.4 * c + 0.3 * i + 0.15, 2.4 * c + 0.3 * i + 0.4);

        return midi;
    }

    struct Render
    {
        juce::AudioBuffer<float> audio;
        int activeAtEnd = 0;
        std::uint32_t underruns = 0;
    };

    Render play (bool offline, bool streaming, int blockSize, double seconds)
    {
        AgateProcessor p;
        p.prepareToPlay (hostRate, blockSize);
        p.setNonRealtime (offline);

        stream::StreamSettings settings;
        settings.loadIntoRam = ! streaming;
        settings.preloadFrames = 8192;
        p.getInstrumentHost().setStreamSettings (settings);
        p.setInstrumentData (demoInstrument(), {});
        REQUIRE (waitUntilSettled (p));

        for (const auto& l : p.getInstrumentHost().sampleLocations())
            REQUIRE (l.status == formats::SampleStatus::found);

        Render r;
        r.audio = render (p, phrase(), at (seconds), blockSize);
        r.activeAtEnd = p.getTelemetry().activeVoices.load();
        r.underruns = p.getTelemetry().underruns.load();
        return r;
    }

    float peakOf (const juce::AudioBuffer<float>& b)
    {
        auto peak = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            peak = std::max (peak, b.getMagnitude (c, 0, b.getNumSamples()));
        return peak;
    }

    double rmsOf (const juce::AudioBuffer<float>& b, int start, int n)
    {
        double sum = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = start; i < start + n; ++i)
                sum += (double) b.getSample (c, i) * b.getSample (c, i);
        return std::sqrt (sum / (2.0 * n));
    }
} // namespace

TEST_CASE ("Demo: a corpus instrument plays a phrase cleanly and every voice ends", "[integration][demo]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double seconds = 14.5;

    const auto live = play (false, false, 256, seconds);
    const auto& audio = live.audio;

    CHECK (allFinite (audio));

    const auto peak = peakOf (audio);
    INFO ("peak " << juce::Decibels::gainToDecibels (peak) << " dBFS");
    CHECK (peak < 1.0f);
    CHECK (peak > 0.05f);

    // Sound in every second of the phrase, silence (exact zeros) once the releases are over.
    for (double s = 0.1; s < 12.0; s += 1.0)
    {
        INFO ("second " << s);
        CHECK (rmsOf (audio, at (s), at (1.0)) > 1.0e-3);
    }

    const auto tail = at (seconds) - at (13.9);
    CHECK (juce::exactlyEqual (rmsOf (audio, at (13.9), tail), 0.0));
    CHECK (live.activeAtEnd == 0);
    CHECK (live.underruns == 0);

    if (const auto* path = std::getenv ("AGATE_DEMO_WAV"))
    {
        const juce::File file (juce::String::fromUTF8 (path));
        file.getParentDirectory().createDirectory();
        juce::AudioBuffer<float> main (2, audio.getNumSamples());
        for (int c = 0; c < 2; ++c)
            main.copyFrom (c, 0, audio, c, 0, audio.getNumSamples());
        REQUIRE (writeWav (file, main, hostRate, 24));
        std::printf ("demo: %s, %.1f s, peak %.2f dBFS, RMS %.2f dBFS over 0-12 s\n", file.getFullPathName().toRawUTF8(), seconds,
                     juce::Decibels::gainToDecibels (peak), juce::Decibels::gainToDecibels ((float) rmsOf (audio, 0, at (12.0))));
    }
}

TEST_CASE ("Demo: streaming renders the same bits as resident memory, offline", "[integration][demo][stream]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double seconds = 13.0;

    const auto resident = play (true, false, 512, seconds);
    const auto streamed = play (true, true, 512, seconds);

    INFO ("first difference at sample " << firstDifference (resident.audio, streamed.audio));
    CHECK (firstDifference (resident.audio, streamed.audio) == -1);
    CHECK (streamed.underruns == 0);
}

TEST_CASE ("Demo: the render does not depend on the block size", "[integration][demo][determinism]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double seconds = 13.0;

    const auto reference = play (false, false, 512, seconds);
    for (const auto blockSize : { 7, 64, 333 })
    {
        INFO ("block " << blockSize);
        CHECK (firstDifference (reference.audio, play (false, false, blockSize, seconds).audio) == -1);
    }
}
