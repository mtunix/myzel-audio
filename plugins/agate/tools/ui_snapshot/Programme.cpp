#include "Programme.h"

#include "support/ProcessorRig.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <tuple>

namespace agate::snapshot
{

namespace
{
    constexpr double fileRate = 44100.0;

    juce::File corpus (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

    engine::Zone loopedZone (const juce::String& id, const juce::String& name, const juce::String& sample, int root, int keyLo, int keyHi)
    {
        auto z = testing::zoneOf (id, sample, root);
        z.name = name;
        z.keyLo = keyLo;
        z.keyHi = keyHi;
        z.loop.mode = engine::LoopMode::forward;
        z.loop.start = (std::int64_t) (1.0 * fileRate);
        z.loop.end = (std::int64_t) (2.7 * fileRate);
        z.loop.crossfade = (std::int64_t) (0.3 * fileRate);
        z.loop.crossfadeShape = engine::LoopCrossfadeShape::equalPower;
        return z;
    }
}

engine::Instrument testInstrument()
{
    juce::Random rng (2026);
    auto instrument = engine::newInstrument (rng);
    instrument.meta.name = "Corpus ensemble";
    instrument.macroNames[0] = "Brightness";
    instrument.macroNames[1] = "Air";

    const std::pair<const char*, const char*> files[] {
        { "s00000001", "vsco-PSBassoon_A#1_v2_1.flac" },
        { "s00000002", "vsco-ViolaEns_susvib_B2_v2_1.flac" },
        { "s00000003", "vsco-LLVln_ArcoVib_G4_f.flac" },
        { "s00000004", "vsco-Sum_SHTrumpet_sus_C3_v1_rr1.flac" },
        { "s00000005", "vsco-Sum_SHTrumpet_sus_C3_v3_rr1.flac" },
        { "s00000006", "vsco-UR1_C3_f_RR2.flac" },
    };
    for (const auto& [id, name] : files)
        instrument.samples.push_back (testing::sampleRef (id, corpus (name)));

    auto& ensemble = instrument.groups[0];
    ensemble.name = "Ensemble";
    ensemble.levelDb = -1.0f;
    ensemble.rules.channel = engine::IntRange { 1, 1 };
    ensemble.offsets.envTime[0][4] = 0.6f;
    ensemble.zones.push_back (loopedZone ("z00000001", "Bassoon A#1", "s00000001", 46, 0, 50));
    ensemble.zones.push_back (loopedZone ("z00000002", "Viola B2", "s00000002", 59, 51, 62));
    ensemble.zones.push_back (loopedZone ("z00000003", "Violin G4", "s00000003", 67, 63, 127));

    engine::Group trumpet;
    trumpet.id = "g00000002";
    trumpet.name = "Trumpet";
    trumpet.tint = 1;
    trumpet.pan = 0.25f;
    trumpet.output = 1;
    trumpet.rules.channel = engine::IntRange { 2, 2 };
    trumpet.offsets.envTime[0][4] = 0.3f;
    trumpet.offsets.cutoff[0] = -12.0f;
    auto soft = loopedZone ("z00000004", "Trumpet C3 soft", "s00000004", 60, 48, 84);
    soft.velHi = 90;
    auto loud = loopedZone ("z00000005", "Trumpet C3 loud", "s00000005", 60, 48, 84);
    loud.velLo = 91;
    loud.fineTune = 6.0f;
    trumpet.zones = { soft, loud };
    instrument.groups.push_back (trumpet);

    engine::Group piano;
    piano.id = "g00000003";
    piano.name = "Upright";
    piano.tint = 2;
    piano.levelDb = -2.0f;
    piano.pan = -0.25f;
    piano.rules.channel = engine::IntRange { 3, 3 };
    auto key = testing::zoneOf ("z00000006", "s00000006", 48);
    key.name = "Upright C3";
    key.keyLo = 24;
    key.keyHi = 96;
    key.oneShot = true;
    piano.zones.push_back (key);
    instrument.groups.push_back (piano);

    instrument.voice.filters[0].mode = engine::FilterMode::lowpass;
    instrument.voice.filters[0].slope24 = true;

    engine::assignHandles (instrument);
    return instrument;
}

bool loadTestInstrument (AgateProcessor& p)
{
    p.setInstrumentData (testInstrument(), {});
    return testing::waitUntilSettled (p);
}

juce::MidiBuffer phrase (double rate)
{
    juce::MidiBuffer midi;
    const auto at = [rate] (double seconds) { return (int) std::lround (seconds * rate); };
    const auto note = [&] (int channel, int key, int velocity, double on, double off)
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

    for (int c = 0; c < 5; ++c)
        for (int i = 0; i < 4; ++i)
            note (3, chords[c][i] + 12, 60 + 10 * i, 2.4 * c + 0.3 * i + 0.15, 2.4 * c + 0.3 * i + 0.4);
    return midi;
}

juce::File slowFile()
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-snapshot").getChildFile ("Slow header.wav");
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::AudioBuffer<float> audio (1, 48000);
    for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample (0, i, 0.5f * std::exp (-0.0001f * (float) i) * (float) std::sin (0.03 * i));

    std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    if (const auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (400.0).withNumChannels (1).withBitsPerSample (16)))
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    return file;
}

} // namespace agate::snapshot
