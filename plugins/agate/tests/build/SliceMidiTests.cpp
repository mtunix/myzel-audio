#include "BuildKit.h"

#include "dsp/build/Quick.h"
#include "dsp/build/SliceMidi.h"
#include "support/ScratchFolder.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate;
using namespace agate::build;

namespace
{
    /** Four slices one second apart on a 4 s sound at 48 kHz, from key 36. */
    engine::Instrument fourSlices (std::optional<engine::FlexSettings> flex)
    {
        juce::Random random (2);
        auto i = engine::newInstrument (random);
        engine::SampleRef s;
        s.id = "s00000001";
        s.name = "Break 96bpm.wav";
        s.absolutePath = "/nowhere/Break 96bpm.wav";
        s.info = engine::SampleInfo { 192000, 48000.0, 2, 24, "wav" };
        i.samples.push_back (s);

        engine::Zone z;
        z.id = "z00000001";
        z.sampleId = s.id;
        i.groups.front().zones.push_back (z);
        engine::assignHandles (i);
        return applySlices (i, { 0, 48000, 96000, 144000 }, 192000, 48000.0, {}, flex, random);
    }

    std::vector<std::pair<double, int>> notesOf (const juce::MidiFile& file)
    {
        std::vector<std::pair<double, int>> notes;
        const auto* track = file.getTrack (0);
        for (int e = 0; e < track->getNumEvents(); ++e)
            if (const auto& m = track->getEventPointer (e)->message; m.isNoteOn())
                notes.emplace_back (m.getTimeStamp(), m.getNoteNumber());
        return notes;
    }
} // namespace

TEST_CASE ("Drag MIDI places each slice at its time at the host tempo", "[build][midi]")
{
    const auto i = fourSlices (std::nullopt);
    const auto file = sliceMidi (i, 120.0);
    REQUIRE (file.getNumTracks() == 1);
    CHECK (file.getTimeFormat() == sliceMidiTicksPerQuarter);

    // One second at 120 BPM is two quarter notes.
    const auto notes = notesOf (file);
    REQUIRE (notes.size() == 4);
    CHECK (notes[0] == std::pair<double, int> { 0.0, 36 });
    CHECK (notes[1] == std::pair<double, int> { 1920.0, 37 });
    CHECK (notes[3] == std::pair<double, int> { 5760.0, 39 });

    juce::MidiMessageSequence tempo;
    file.findAllTempoEvents (tempo);
    REQUIRE (tempo.getNumEvents() == 1);
    CHECK (juce::exactlyEqual (tempo.getEventPointer (0)->message.getTempoSecondsPerQuarterNote(), 0.5));

    const auto* track = file.getTrack (0);
    double lastOff = 0.0;
    for (int e = 0; e < track->getNumEvents(); ++e)
        if (const auto& m = track->getEventPointer (e)->message; m.isNoteOff())
            lastOff = std::max (lastOff, m.getTimeStamp());
    CHECK (juce::exactlyEqual (lastOff, 7680.0));
}

TEST_CASE ("Drag MIDI places slices that follow the tempo by their beats", "[build][midi]")
{
    engine::FlexSettings flex;
    flex.enabled = true;
    flex.mode = engine::FlexMode::followTempo;
    flex.tempo = 96.0;
    const auto notes = notesOf (sliceMidi (fourSlices (flex), 140.0));

    // One second at 96 BPM is 1.6 beats, wherever the host is.
    REQUIRE (notes.size() == 4);
    CHECK (juce::exactlyEqual (notes[1].first, 1536.0));
}

TEST_CASE ("Drag MIDI writes a file named after the sound, and nothing without slices", "[build][midi]")
{
    const agate::testing::ScratchFolder scratch ("agate-slice-midi");
    const auto dir = scratch.getChildFile ("midi");

    const auto file = writeSliceMidi (fourSlices (std::nullopt), 120.0, dir);
    REQUIRE (file.existsAsFile());
    CHECK (file.getFileName() == "Break 96bpm slices.mid");

    juce::FileInputStream in (file);
    juce::MidiFile back;
    REQUIRE (back.readFrom (in));
    CHECK (notesOf (back).size() == 4);

    juce::Random random (4);
    CHECK (writeSliceMidi (engine::newInstrument (random), 120.0, dir) == juce::File());
}
