// Edits while a streaming voice plays: each edit builds a snapshot, and the snapshots share one ring
// pool while the cap and the ring size stay (src/dsp/stream/NOTES.md, Rings), so an edit allocates
// the snapshot's tables and nothing like the pool's 49.5 MiB at cap 64.

#include "support/InstrumentRig.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>

#if defined (__GLIBC__)
 #include <malloc.h>
#endif

using namespace agate;
using namespace agate::testing;

namespace
{
    /** Bytes the allocator holds for the process (every thread), or −1 where it cannot say. */
    long long heapBytes()
    {
       #if defined (__GLIBC__)
        const auto m = mallinfo2();
        return (long long) (m.uordblks + m.hblkhd);
       #else
        return -1;
       #endif
    }
} // namespace

TEST_CASE ("Integration: edits during streaming playback share one ring pool and keep the voice playing", "[integration][stream]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    constexpr double rate = 48000.0;
    constexpr int block = 256;
    const auto file = temp.dir.getChildFile ("edits.wav");
    auto audio = noise (2, 10 * (int) rate, 41u);
    audio.applyGain (0.25f);
    REQUIRE (writeWav (file, audio, rate, 24));

    AgateProcessor p;
    p.prepareToPlay (rate, block);
    p.setNonRealtime (true);        // a streaming voice waits for its data, so an unpaced render never underruns

    stream::StreamSettings settings;
    settings.loadIntoRam = false;
    settings.preloadFrames = 4096;
    p.getInstrumentHost().setStreamSettings (settings);

    juce::Random ids (5);
    auto instrument = engine::newInstrument (ids);
    instrument.samples.push_back (sampleRef ("s00000001", file));
    instrument.groups[0].zones.push_back (zoneOf ("z00000001", "s00000001", 60));
    engine::assignHandles (instrument);
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));

    juce::MidiBuffer noteOn;
    noteOn.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
    render (p, noteOn, block, block);
    REQUIRE (p.getTelemetry().activeVoices.load() == 1);

    constexpr int edits = 20;
    long long worstEdit = 0;

    for (int e = 0; e < edits; ++e)
    {
        auto edited = p.getInstrumentData();
        edited.groups[0].zones[0].levelDb = -0.1f * (float) (e + 1);

        // From the edit to the published snapshot; the retired one still holds what it held.
        const auto before = heapBytes();
        p.setInstrumentData (edited, {});
        REQUIRE (waitUntilSettled (p));
        worstEdit = std::max (worstEdit, heapBytes() - before);

        const auto out = render (p, {}, 2048, block);
        CHECK (out.getMagnitude (0, 0, out.getNumSamples()) > 0.01f);
        CHECK (p.getTelemetry().activeVoices.load() == 1);
    }

    CHECK (p.getTelemetry().underruns.load() == 0);
    CHECK (p.getTelemetry().hardUnderruns.load() == 0);

    if (worstEdit >= 0)
    {
        std::printf ("Heap growth per edit while a voice streams (cap 64): at most %.1f KiB\n", (double) worstEdit / 1024.0);
        CHECK (worstEdit < 4 * 1024 * 1024);
    }
}
